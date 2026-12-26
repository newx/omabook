// Tests for the AI core: what is sent, what is made of the answers, and the
// switches. Nothing here talks to a network.
#pragma once

#include <QtTest>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>

#include "core/ai/aiclient.h"
#include "core/ai/aiwire.h"
#include "core/ai/features.h"
#include "core/db/database.h"

class AiTest : public QObject {
    Q_OBJECT

    static inline const QString kName = QStringLiteral("OpenRouter");

private slots:
    void everythingStartsOff() {
        auto db = Database::openForTest();
        SettingsRepository settings(db->connection());
        AiFeatures features = AiFeatures::load(settings);
        QVERIFY(!features.enabled());
        for (const AiFeature &feature : AiFeatures::all()) {
            QVERIFY(!features.allows(feature.id));
            QVERIFY2(!feature.name.isEmpty() && !feature.hint.isEmpty(), qPrintable(feature.id));
        }

        QVERIFY(features.setEnabled(settings, true).isOk());
        QVERIFY(features.choose(settings, QStringLiteral("nonsense"), true).isErr());
        QVERIFY(!features.allows(QStringLiteral("nonsense")));
        for (const AiFeature &feature : AiFeatures::all()) {
            QCOMPARE(features.allows(feature.id), feature.onByDefault);
            QVERIFY(features.choose(settings, feature.id, !feature.onByDefault).isOk());
        }
        features = AiFeatures::load(settings);
        QVERIFY(features.enabled());
        for (const AiFeature &feature : AiFeatures::all())
            QCOMPARE(features.allows(feature.id), !feature.onByDefault);

        // The one above wins, and the choices below it are still there after.
        QVERIFY(features.setEnabled(settings, false).isOk());
        for (const AiFeature &feature : AiFeatures::all()) {
            QVERIFY(!features.allows(feature.id));
            QCOMPARE(features.isChosen(feature.id), !feature.onByDefault);
        }
    }

    void chatAnswersAndTheirFailures() {
        const QJsonObject sent = QJsonDocument::fromJson(
            AiWire::chatBody(QStringLiteral("m"), QStringLiteral("be \"brief\""), QStringLiteral("hé"), 99)).object();
        QCOMPARE(sent.value(QStringLiteral("model")).toString(), QStringLiteral("m"));
        QCOMPARE(sent.value(QStringLiteral("messages")).toArray().at(1).toObject()
                     .value(QStringLiteral("content")).toString(), QStringLiteral("hé"));

        QCOMPARE(AiWire::readChat(200, "{\"choices\":[{\"message\":{\"content\":\" Hi \"}}]}", kName).value(),
                 QStringLiteral("Hi"));
        const auto problem = [](int status, const QByteArray &body) {
            return AiWire::readChat(status, body, kName).error().message;
        };
        QVERIFY(problem(401, "{}").contains(QStringLiteral("key")));
        QVERIFY(problem(402, "{}").contains(QStringLiteral("credit")));
        QVERIFY(problem(404, "{\"error\":{\"code\":404,\"message\":\"No such model\"}}").contains(QStringLiteral("No such model")));
        // An error dressed as a success, in both places it can be.
        QVERIFY(problem(200, "{\"error\":{\"code\":402,\"message\":\"x\"}}").contains(QStringLiteral("credit")));
        QVERIFY(problem(200, "{\"choices\":[{\"error\":{\"code\":502,\"message\":\"upstream\"}}]}").contains(QStringLiteral("upstream")));
        QVERIFY(problem(200, "{\"choices\":[{\"finish_reason\":\"length\",\"message\":{\"content\":null}}]}").contains(QStringLiteral("room")));
        QVERIFY(!problem(200, "<html>").isEmpty());
        QVERIFY(!problem(500, "").isEmpty());
    }

    void vectorsComeBackInOrderOrNotAtAll() {
        const auto read = [](const QByteArray &body, int expected) {
            return AiWire::readEmbeddings(200, body, kName, expected);
        };
        const auto swapped = read("{\"data\":[{\"index\":1,\"embedding\":[2,2]},{\"index\":0,\"embedding\":[1,1]}]}", 2);
        QVERIFY(swapped.isOk());
        QCOMPARE(swapped.value().at(0).at(0), 1.0f);
        QCOMPARE(swapped.value().at(1).at(0), 2.0f);
        QVERIFY(read("{\"data\":[{\"index\":0,\"embedding\":[1]}]}", 2).isErr());
        QVERIFY(read("{\"data\":[{\"index\":0,\"embedding\":[1]},{\"index\":0,\"embedding\":[1]}]}", 2).isErr());
        QVERIFY(read("{\"data\":[{\"index\":7,\"embedding\":[1]}]}", 1).isErr());
        QVERIFY(read("{\"data\":[{\"index\":0,\"embedding\":[]}]}", 1).isErr());
    }

    void modelsAreListedWithTheirPrice() {
        const auto models = AiWire::readModels(200,
            "{\"data\":[{\"id\":\"a/b\",\"context_length\":1000,\"pricing\":{\"prompt\":\"0.0000001\",\"completion\":\"0.0000005\"}},"
            "{\"id\":\"a/b:batch\",\"pricing\":{}},{\"id\":\"e\",\"pricing\":{\"prompt\":\"0.00000001\",\"completion\":\"0\"}},"
            "{\"id\":\"auto\",\"pricing\":{\"prompt\":\"-1\"}}]}", kName);
        QCOMPARE(models.value().size(), 3);
        QCOMPARE(models.value().at(0).priceLine(), QStringLiteral("$0.10 in, $0.50 out per million tokens"));
        QCOMPARE(models.value().at(1).priceLine(), QStringLiteral("$0.010 per million tokens"));
        QCOMPARE(models.value().at(2).priceLine(), QString());
        QVERIFY(AiWire::readModels(200, "{}", kName).isErr());
    }

    void jsonIsFoundInWhateverSurroundsIt_data() {
        QTest::addColumn<QString>("answer");
        QTest::addColumn<QByteArray>("expected");
        QTest::newRow("bare") << QStringLiteral("[1]") << QByteArray("[1]");
        QTest::newRow("fence") << QStringLiteral("Sure!\n```json\n[{\"a\": \"]\"}]\n```") << QByteArray("[{\"a\": \"]\"}]");
        QTest::newRow("aside first") << QStringLiteral("The quote [sic] is: [\"x\"] ok]") << QByteArray("[\"x\"]");
        QTest::newRow("escaped") << QStringLiteral("[\"a\\\"]\"]") << QByteArray("[\"a\\\"]\"]");
        QTest::newRow("cut short") << QStringLiteral("[{\"a\": 1}, {\"a\"") << QByteArray();
        QTest::newRow("none") << QStringLiteral("I cannot do that.") << QByteArray();
    }
    void jsonIsFoundInWhateverSurroundsIt() {
        QFETCH(QString, answer);
        QFETCH(QByteArray, expected);
        QCOMPARE(AiWire::jsonIn(answer, QLatin1Char('[')), expected);
    }

    // Against a server of our own: the key travels, a busy provider is asked
    // again, a redirect is not followed, and a stopped call stays silent.
    void theClientOverARealSocket() {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QList<QByteArray> seen;
        QList<QByteArray> replies;
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            QTcpSocket *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                seen.append(socket->readAll());
                if (!replies.isEmpty())
                    socket->write(replies.takeFirst());
                socket->disconnectFromHost();
            });
        });
        const auto reply = [](const QByteArray &status, const QByteArray &body, const QByteArray &extra = {}) {
            return "HTTP/1.1 " + status + "\r\nConnection: close\r\n" + extra + "Content-Length: "
                + QByteArray::number(body.size()) + "\r\n\r\n" + body;
        };
        AiProvider provider = AiProviders::all().first();
        provider.baseUrl = QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
        AiClient client;
        client.setProvider(provider, QStringLiteral("sk-test"));

        int answers = 0;
        Result<void> last = VoidResult::ok();
        const auto note = [&](const Result<void> &answer) { ++answers; last = answer; };

        replies = { reply("429 Slow", "{}", "Retry-After: 0\r\n"), reply("200 OK", "{\"data\":{}}") };
        client.checkKey(this, note);
        QTRY_COMPARE_WITH_TIMEOUT(answers, 1, 6000);
        QVERIFY(last.isOk());
        QCOMPARE(seen.size(), 2);
        QVERIFY(seen.first().toLower().contains("authorization: bearer sk-test"));

        replies = { reply("302 Found", "", "Location: http://127.0.0.1:1/\r\n") };
        client.checkKey(this, note);
        QTRY_COMPARE_WITH_TIMEOUT(answers, 2, 4000);
        QVERIFY(last.isErr());

        replies = { reply("200 OK", "{\"choices\":[{\"message\":{\"content\":\"hi\"}}]}") };
        bool heard = false;
        QPointer<AiCall> call = client.chat(QString(), QString(), 1, this, [&](const Result<QString> &) { heard = true; });
        call->stop();
        QTRY_VERIFY(call.isNull());
        QTest::qWait(50);
        QVERIFY(!heard);
    }
};
