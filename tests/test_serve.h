// Tests for what a reading device sees: HTTP, the catalogue, progress sync.
#pragma once

#include <QtTest>

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlQuery>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QXmlStreamReader>

#include "core/db/database.h"
#include "core/repo/bookrepository.h"
#include "core/serve/deviceservice.h"
#include "core/serve/http.h"

class ServeTest : public QObject {
    Q_OBJECT

    static constexpr const char *kPassword = "secret";

    static HttpRequest request(const QByteArray &method, const QString &target, const QByteArray &body = {}) {
        HttpRequest r = *HttpRequest::parse(method + ' ' + target.toUtf8() + " HTTP/1.1\r\n\r\n").value();
        r.headers.insert("x-auth-user", "omabook");
        r.headers.insert("x-auth-key", QCryptographicHash::hash(kPassword, QCryptographicHash::Md5).toHex());
        r.body = body;
        return r;
    }

    static QJsonObject json(const HttpResponse &response) {
        return QJsonDocument::fromJson(response.body).object();
    }

    static bool isWellFormed(const QByteArray &xml) {
        QXmlStreamReader reader(xml);
        while (!reader.atEnd())
            reader.readNext();
        return !reader.hasError();
    }

    static qint64 addBook(Database &db, const QString &title, const QString &path) {
        NewBook book;
        book.title = title;
        book.sourcePath = path;
        book.fileHash = path;
        book.format = BookFormat::Epub;
        return BookRepository(db.connection()).insert(book).value();
    }

private slots:
    void requestsAreReadAsTheyArrive() {
        QVERIFY(!HttpRequest::parse("GET /opds HT").value().has_value());
        QVERIFY(!HttpRequest::parse("PUT /x HTTP/1.1\r\nContent-Length: 5\r\n\r\nabc").value().has_value());
        const HttpRequest full = *HttpRequest::parse(
            "PUT /a%20b?q=one+two%2B HTTP/1.1\r\nContent-Length: 5\r\nX-Auth-User: Me\r\n\r\nabcde").value();
        QCOMPARE(full.path, QStringLiteral("/a b"));
        QCOMPARE(full.query.queryItemValue(QStringLiteral("q"), QUrl::FullyDecoded), QStringLiteral("one two+"));
        QCOMPARE(full.headers.value("x-auth-user"), QByteArray("Me"));
        QCOMPARE(full.body, QByteArray("abcde"));

        QVERIFY(HttpRequest::parse("hello\r\n\r\n").isErr());
        QVERIFY(HttpRequest::parse(QByteArray(20000, 'a')).isErr());
        QVERIFY(HttpRequest::parse("PUT / HTTP/1.1\r\nContent-Length: 99999999\r\n\r\n").isErr());
        QVERIFY(HttpRequest::parse("PUT / HTTP/1.1\r\nContent-Length: -1\r\n\r\n").isErr());
    }

    void theDigestIsKOReaders() {
        QTemporaryDir dir;
        // 20 KB: samples at 0, 1K, 4K and 16K, then past the end.
        QByteArray bytes;
        for (int i = 0; i < 20 * 1024; ++i)
            bytes.append(char(i / 1024 + 1));
        const QString path = dir.filePath(QStringLiteral("a.bin"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(bytes);
        file.close();
        const QByteArray samples = bytes.mid(0, 1024) + bytes.mid(1024, 1024) + bytes.mid(4096, 1024)
            + bytes.mid(16384, 1024);
        QCOMPARE(DeviceService::documentDigest(path),
                 QString::fromLatin1(QCryptographicHash::hash(samples, QCryptographicHash::Md5).toHex()));
        QCOMPARE(DeviceService::documentDigest(QStringLiteral("/nowhere")), QString());
    }

    void nothingIsAnsweredWithoutThePassword() {
        auto db = Database::openForTest();
        DeviceService service(db->connection(), QString::fromLatin1(kPassword));
        for (const char *path : { "/opds", "/opds/book/1/file", "/syncs/progress/x", "/users/auth", "/nothing" }) {
            HttpRequest bare = request("GET", QString::fromLatin1(path));
            bare.headers.clear();
            QCOMPARE(service.handle(bare).status, 401);
            bare.headers.insert("x-auth-user", "omabook");
            bare.headers.insert("x-auth-key", "wrong");
            QCOMPARE(service.handle(bare).status, 401);
        }
        HttpRequest basic = request("GET", QStringLiteral("/opds"));
        basic.headers.clear();
        basic.headers.insert("authorization", "Basic " + QByteArray("omabook:secret").toBase64());
        QCOMPARE(service.handle(basic).status, 200);
        basic.headers.insert("authorization", "Basic " + QByteArray("omabook:").toBase64());
        QCOMPARE(service.handle(basic).status, 401);

        // With no password set, an empty one must not be the right one.
        DeviceService open(db->connection(), QString());
        QCOMPARE(open.handle(basic).status, 401);
        QCOMPARE(service.handle(request("POST", QStringLiteral("/users/create"))).status, 402);
        QCOMPARE(service.handle(request("DELETE", QStringLiteral("/opds"))).status, 405);
    }

    void theCatalogueSurvivesAwkwardTitles() {
        auto db = Database::openForTest();
        DeviceService service(db->connection(), QString::fromLatin1(kPassword));
        for (int i = 0; i < 60; ++i)
            addBook(*db, QStringLiteral("Book %1 <&> \u0001\u0008").arg(i), QStringLiteral("/b/%1").arg(i));

        for (const char *path : { "/opds", "/opds/shelves", "/opds/categories", "/opds/search.xml", "/opds/books",
                                  "/opds/books?q=book+7", "/opds/books?filter=nonsense&start=-5" }) {
            const HttpResponse response = service.handle(request("GET", QString::fromLatin1(path)));
            QCOMPARE(response.status, 200);
            QVERIFY2(isWellFormed(response.body), path);
        }
        const QByteArray first = service.handle(request("GET", QStringLiteral("/opds/books?filter=all"))).body;
        QCOMPARE(first.count("<entry>"), 50);
        QVERIFY(first.contains("rel=\"next\"") && first.contains("start=50"));
        const QByteArray second = service.handle(request("GET", QStringLiteral("/opds/books?filter=all&start=50"))).body;
        QCOMPARE(second.count("<entry>"), 10);
        QVERIFY(!second.contains("rel=\"next\""));
        QCOMPARE(service.handle(request("GET", QStringLiteral("/opds/book/999/file"))).status, 404);
        QCOMPARE(service.handle(request("GET", QStringLiteral("/opds/book/../../etc/passwd"))).status, 404);
    }

    void progressTravelsBothWays() {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("book.epub"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("a book");
        file.close();
        const QString document = DeviceService::documentDigest(path);

        auto db = Database::openForTest();
        const qint64 id = addBook(*db, QStringLiteral("A"), path);
        BookRepository books(db->connection());
        DeviceService service(db->connection(), QString::fromLatin1(kPassword));
        const QString mine = QStringLiteral("/syncs/progress/") + document;
        QCOMPARE(json(service.handle(request("GET", mine))), QJsonObject());

        const QByteArray sent = QStringLiteral(
            "{\"document\":\"%1\",\"progress\":\"/body/p[4]\",\"percentage\":0.4,"
            "\"device\":\"Kobo\",\"device_id\":\"k1\"}").arg(document).toUtf8();
        const HttpResponse put = service.handle(request("PUT", QStringLiteral("/syncs/progress"), sent));
        QCOMPARE(put.status, 200);
        QVERIFY(json(put).value(QStringLiteral("timestamp")).toInteger() > 0);
        QVERIFY(service.movedProgress());
        QCOMPARE(books.find(id).value()->progress, 0.4);
        QCOMPARE(books.find(id).value()->status, BookStatus::Reading);
        // The device's own pointer comes back to another device exactly.
        QCOMPARE(json(service.handle(request("GET", mine))).value(QStringLiteral("progress")).toString(),
                 QStringLiteral("/body/p[4]"));
        QVERIFY(!service.movedProgress());

        // Reading on here, later: now it is this position that is handed out.
        QSqlQuery later(db->connection());
        QVERIFY(later.exec(QStringLiteral("UPDATE reading_progress SET fraction = 0.6, "
                                          "updated_at = '2100-01-01T00:00:00Z'")));
        const QJsonObject here = json(service.handle(request("GET", mine)));
        QCOMPARE(here.value(QStringLiteral("percentage")).toDouble(), 0.6);
        QCOMPARE(here.value(QStringLiteral("progress")).toString(), QString());
        QCOMPARE(here.value(QStringLiteral("device")).toString(), QStringLiteral("omabook"));

        // A book that is not here is still passed between devices, and a PDF's
        // progress is a number.
        const QByteArray other = "{\"document\":\"ffff\",\"progress\":12,\"percentage\":0.1,\"device\":\"K\",\"device_id\":\"k\"}";
        QCOMPARE(service.handle(request("PUT", QStringLiteral("/syncs/progress"), other)).status, 200);
        QVERIFY(!service.movedProgress());
        QCOMPARE(json(service.handle(request("GET", QStringLiteral("/syncs/progress/ffff"))))
                     .value(QStringLiteral("progress")).toString(), QStringLiteral("12"));

        for (const char *bad : { "", "nonsense", "{\"document\":\"x\"}", "{\"percentage\":0.5}" })
            QCOMPARE(service.handle(request("PUT", QStringLiteral("/syncs/progress"), bad)).status, 400);
    }

    void aFileLargerThanAnyBufferArrivesWhole() {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("big"));
        const QByteArray bytes = QByteArray("0123456789abcdef").repeated(200000); // 3.2 MB
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(bytes);
        file.close();

        HttpServer server([&](const HttpRequest &) {
            HttpResponse response;
            response.filePath = path;
            return response;
        });
        QVERIFY(server.listen(0).isOk());

        const auto fetch = [&](const QByteArray &send) {
            QTcpSocket socket;
            QByteArray received;
            connect(&socket, &QTcpSocket::readyRead, &socket, [&] { received += socket.readAll(); });
            socket.connectToHost(QHostAddress::LocalHost, server.port());
            socket.write(send);
            QTest::qWaitFor([&] { return socket.state() == QAbstractSocket::UnconnectedState; }, 5000);
            return received + socket.readAll();
        };
        const QByteArray got = fetch("GET / HTTP/1.1\r\n\r\n");
        QVERIFY(got.startsWith("HTTP/1.1 200 OK\r\n"));
        QVERIFY(got.contains("Content-Length: 3200000\r\n"));
        QVERIFY(got.mid(got.indexOf("\r\n\r\n") + 4) == bytes);
        QVERIFY(fetch("HEAD / HTTP/1.1\r\n\r\n").endsWith("\r\n\r\n"));
        QVERIFY(fetch("rubbish\r\n\r\n").startsWith("HTTP/1.1 400"));

        server.close();
        QVERIFY(!server.isListening());
    }
};
