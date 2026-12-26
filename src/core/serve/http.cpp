#include "http.h"

#include <QFile>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>

#include <memory>

namespace {

constexpr int kMaxConnections = 32;
constexpr int kTimeoutMs = 60000;
constexpr qint64 kChunk = 256 * 1024;

QByteArray reason(int status) {
    switch (status) {
    case 200: return QByteArrayLiteral("OK");
    case 400: return QByteArrayLiteral("Bad Request");
    case 401: return QByteArrayLiteral("Unauthorized");
    case 402: return QByteArrayLiteral("Payment Required");
    case 404: return QByteArrayLiteral("Not Found");
    case 405: return QByteArrayLiteral("Method Not Allowed");
    default: return QByteArrayLiteral("Internal Server Error");
    }
}

} // namespace

HttpResponse HttpResponse::text(int status, const QString &message) {
    HttpResponse response;
    response.status = status;
    response.body = message.toUtf8();
    return response;
}

Result<std::optional<HttpRequest>> HttpRequest::parse(const QByteArray &received) {
    using Answer = Result<std::optional<HttpRequest>>;
    const qsizetype end = received.indexOf("\r\n\r\n");
    if (end < 0) {
        if (received.size() > kMaxHeader)
            return Error::net(QStringLiteral("The request header is too long."));
        return Answer::ok(std::nullopt);
    }
    if (end > kMaxHeader)
        return Error::net(QStringLiteral("The request header is too long."));

    const QList<QByteArray> lines = received.left(end).split('\n');
    const QList<QByteArray> first = lines.first().trimmed().split(' ');
    if (first.size() != 3 || !first.at(2).startsWith("HTTP/1.") || !first.at(1).startsWith('/'))
        return Error::net(QStringLiteral("That is not an HTTP request."));

    HttpRequest request;
    request.method = first.at(0);
    const qsizetype question = first.at(1).indexOf('?');
    const QByteArray path = question < 0 ? first.at(1) : first.at(1).left(question);
    request.path = QUrl::fromPercentEncoding(path);
    if (question >= 0) {
        // A form writes a space as a plus, which QUrlQuery leaves alone.
        request.query = QUrlQuery(QString::fromUtf8(first.at(1).mid(question + 1).replace('+', "%20")));
    }
    for (qsizetype i = 1; i < lines.size(); ++i) {
        const QByteArray line = lines.at(i).trimmed();
        const qsizetype colon = line.indexOf(':');
        if (colon <= 0)
            return Error::net(QStringLiteral("That is not an HTTP header."));
        request.headers.insert(line.left(colon).trimmed().toLower(), line.mid(colon + 1).trimmed());
    }
    if (request.headers.contains("transfer-encoding"))
        return Error::net(QStringLiteral("Chunked requests are not understood here."));

    qsizetype length = 0;
    if (request.headers.contains("content-length")) {
        bool ok = false;
        length = request.headers.value("content-length").toLongLong(&ok);
        if (!ok || length < 0 || length > kMaxBody)
            return Error::net(QStringLiteral("The request is too large."));
    }
    if (received.size() < end + 4 + length)
        return Answer::ok(std::nullopt);
    request.body = received.mid(end + 4, length);
    return Answer::ok(request);
}

HttpServer::HttpServer(Handler handler, QObject *parent)
    : QObject(parent), m_handler(std::move(handler)) {
    connect(&m_server, &QTcpServer::newConnection, this, &HttpServer::accept);
}

Result<void> HttpServer::listen(quint16 port) {
    if (!m_server.listen(QHostAddress::Any, port))
        return Error::net(QStringLiteral("Could not listen on port %1: %2").arg(port).arg(m_server.errorString()));
    return VoidResult::ok();
}

void HttpServer::close() {
    m_server.close();
    // Whoever is still being served stops too: off means off.
    const QList<QTcpSocket *> sockets = m_server.findChildren<QTcpSocket *>();
    for (QTcpSocket *socket : sockets)
        socket->abort();
}

void HttpServer::accept() {
    while (QTcpSocket *socket = m_server.nextPendingConnection()) {
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QObject::destroyed, this, [this] { --m_open; });
        if (++m_open > kMaxConnections) {
            socket->abort();
            socket->deleteLater();
            continue;
        }

        // Restarted by every sign of life, so a large book over slow Wi-Fi is
        // fine and a connection that says nothing is not kept.
        auto *idle = new QTimer(socket);
        idle->setSingleShot(true);
        idle->start(kTimeoutMs);
        connect(idle, &QTimer::timeout, socket, &QTcpSocket::abort);
        connect(socket, &QTcpSocket::bytesWritten, idle, [idle] { idle->start(kTimeoutMs); });

        auto received = std::make_shared<QByteArray>();
        auto answered = std::make_shared<bool>(false);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket, received, answered] {
            if (*answered) {
                socket->readAll();
                return;
            }
            received->append(socket->readAll());
            const Result<std::optional<HttpRequest>> request = HttpRequest::parse(*received);
            if (request.isErr()) {
                *answered = true;
                reply(socket, HttpResponse::text(400, request.error().message), true);
                return;
            }
            if (!request.value().has_value())
                return;
            *answered = true;
            reply(socket, m_handler(*request.value()), request.value()->method != "HEAD");
        });
    }
}

void HttpServer::reply(QTcpSocket *socket, const HttpResponse &response, bool withBody) {
    HttpResponse out = response;
    QFile *file = nullptr;
    qint64 length = out.body.size();
    if (!out.filePath.isEmpty()) {
        file = new QFile(out.filePath, socket);
        if (file->open(QIODevice::ReadOnly)) {
            length = file->size();
        } else {
            delete file;
            file = nullptr;
            out = HttpResponse::text(404, QStringLiteral("The file is missing."));
            length = out.body.size();
        }
    }

    QByteArray head = "HTTP/1.1 " + QByteArray::number(out.status) + ' ' + reason(out.status) + "\r\n";
    head += "Content-Type: " + out.contentType + "\r\n";
    head += "Content-Length: " + QByteArray::number(length) + "\r\n";
    head += "Connection: close\r\n";
    for (const auto &header : std::as_const(out.headers))
        head += header.first + ": " + header.second + "\r\n";
    socket->write(head + "\r\n");

    if (!withBody || !file) {
        if (withBody)
            socket->write(out.body);
        socket->disconnectFromHost();
        return;
    }

    // A piece at a time, as the last one leaves: a scanned PDF can be larger
    // than there is any reason to hold in memory.
    const auto pump = [socket, file] {
        if (socket->bytesToWrite() > kChunk)
            return;
        const QByteArray piece = file->read(kChunk);
        if (piece.isEmpty()) {
            file->close();
            socket->disconnectFromHost();
            return;
        }
        socket->write(piece);
    };
    connect(socket, &QTcpSocket::bytesWritten, file, [file, pump] {
        if (file->isOpen())
            pump();
    });
    pump();
}
