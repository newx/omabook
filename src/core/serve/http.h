// As much HTTP as an e-reader needs to fetch a book: one request per
// connection, a small body, a reply from memory or from a file.
//
// Written here rather than taken from Qt HttpServer, which would be one more
// package to install for a feature that is off by default.
#pragma once

#include "core/result.h"

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QString>
#include <QTcpServer>
#include <QUrlQuery>

#include <functional>
#include <optional>

struct HttpRequest {
    QByteArray method;
    QString path; // decoded, without the query
    QUrlQuery query;
    QHash<QByteArray, QByteArray> headers; // names in lower case
    QByteArray body;

    // nullopt while there is more to come. An error is a request that will
    // never be right, however much more arrives.
    static Result<std::optional<HttpRequest>> parse(const QByteArray &received);

    static constexpr qsizetype kMaxHeader = 16 * 1024;
    static constexpr qsizetype kMaxBody = 64 * 1024;
};

struct HttpResponse {
    int status = 200;
    QByteArray contentType = QByteArrayLiteral("text/plain; charset=utf-8");
    QByteArray body;
    QString filePath; // sent instead of the body, when set
    QList<QPair<QByteArray, QByteArray>> headers;

    static HttpResponse text(int status, const QString &message);
};

class HttpServer : public QObject {
    Q_OBJECT

public:
    using Handler = std::function<HttpResponse(const HttpRequest &)>;

    explicit HttpServer(Handler handler, QObject *parent = nullptr);

    Result<void> listen(quint16 port);
    void close();
    bool isListening() const { return m_server.isListening(); }
    quint16 port() const { return m_server.serverPort(); }

private:
    void accept();
    void reply(class QTcpSocket *socket, const HttpResponse &response, bool withBody);

    QTcpServer m_server;
    Handler m_handler;
    int m_open = 0;
};
