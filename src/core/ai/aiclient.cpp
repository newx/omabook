#include "aiclient.h"

#include <QNetworkReply>
#include <QTimer>

#include <algorithm>

namespace {

// A long chapter through a slow model takes a while, and nothing arrives until
// it is done.
constexpr int kTimeoutMs = 180000;
constexpr qint64 kMaxBytes = 64 * 1024 * 1024;
constexpr int kAttempts = 3;

} // namespace

AiCall::AiCall(QNetworkAccessManager *network, const QNetworkRequest &request, const QByteArray &body, Done done,
               QObject *parent)
    : QObject(parent), m_network(network), m_request(request), m_body(body), m_done(std::move(done)) {
    send();
}

AiCall::~AiCall() {
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
    }
}

void AiCall::stop() {
    m_done = nullptr;
    deleteLater();
    if (m_reply)
        m_reply->abort();
}

void AiCall::send() {
    ++m_attempt;
    m_reply = m_body.isEmpty() ? m_network->get(m_request) : m_network->post(m_request, m_body);
    connect(m_reply, &QNetworkReply::finished, this, &AiCall::receive);
    connect(m_reply, &QNetworkReply::downloadProgress, m_reply, [reply = m_reply.data()](qint64 received, qint64) {
        if (received > kMaxBytes)
            reply->abort();
    });
}

void AiCall::receive() {
    QNetworkReply *reply = m_reply;
    m_reply = nullptr;
    reply->deleteLater();
    if (!m_done)
        return;

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (AiWire::isPassing(status) && m_attempt < kAttempts) {
        const int asked = reply->rawHeader("Retry-After").toInt();
        QTimer::singleShot(std::clamp(asked, m_attempt * 2, 20) * 1000, this, [this] {
            if (m_done)
                send();
        });
        return;
    }

    const Done done = std::exchange(m_done, nullptr);
    deleteLater();
    // With a status there is a body, and the body says more than Qt does.
    if (status == 0)
        done(Error::net(QStringLiteral("Could not reach %1: %2").arg(m_request.url().host(), reply->errorString())), 0);
    else
        done(Result<QByteArray>::ok(reply->readAll()), status);
}

QNetworkRequest AiClient::request(const QString &path) const {
    QNetworkRequest request(QUrl(m_provider.baseUrl + path));
    // Names the program and nothing about whoever runs it.
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("omabook"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setTransferTimeout(kTimeoutMs);
    // The key goes to the provider, not to wherever the provider points.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    if (!m_key.isEmpty())
        request.setRawHeader("Authorization", "Bearer " + m_key.toUtf8());
    return request;
}

QPointer<AiCall> AiClient::chat(const QString &instructions, const QString &text, int maxTokens, QObject *asker,
                                std::function<void(const Result<QString> &)> done) {
    return new AiCall(&m_network, request(QStringLiteral("/chat/completions")),
                      AiWire::chatBody(m_chatModel, instructions, text, maxTokens),
                      [done, name = m_provider.name](const Result<QByteArray> &body, int status) {
                          done(body.isErr() ? Result<QString>(body.error())
                                            : AiWire::readChat(status, body.value(), name));
                      }, asker);
}

QPointer<AiCall> AiClient::embed(const QStringList &texts, QObject *asker,
                                 std::function<void(const Result<QList<QVector<float>>> &)> done) {
    return new AiCall(&m_network, request(QStringLiteral("/embeddings")),
                      AiWire::embeddingBody(m_embeddingModel, texts),
                      [done, name = m_provider.name, count = texts.size()](const Result<QByteArray> &body, int status) {
                          done(body.isErr() ? Result<QList<QVector<float>>>(body.error())
                                            : AiWire::readEmbeddings(status, body.value(), name, count));
                      }, asker);
}

QPointer<AiCall> AiClient::speech(const QString &model, const QString &voice, const QString &text, QObject *asker,
                                  std::function<void(const Result<QByteArray> &)> done) {
    return new AiCall(&m_network, request(QStringLiteral("/audio/speech")), AiWire::speechBody(model, voice, text),
                      [done, name = m_provider.name](const Result<QByteArray> &body, int status) {
                          done(body.isErr() ? body : AiWire::readSpeech(status, body.value(), name));
                      }, asker);
}

void AiClient::voices(QObject *asker, std::function<void(const Result<QStringList> &)> done) {
    new AiCall(&m_network, request(QStringLiteral("/audio/voices")), QByteArray(),
               [done, name = m_provider.name](const Result<QByteArray> &body, int status) {
                   done(body.isErr() ? Result<QStringList>(body.error())
                                     : AiWire::readVoices(status, body.value(), name));
               }, asker);
}

void AiClient::models(Models kind, QObject *asker, std::function<void(const Result<QList<AiModel>> &)> done) {
    const QString path = kind == Models::Embedding ? QStringLiteral("/embeddings/models")
        : kind == Models::Speech                   ? QStringLiteral("/models?output_modalities=speech")
                                                   : QStringLiteral("/models");
    new AiCall(&m_network, request(path), QByteArray(),
               [done, name = m_provider.name](const Result<QByteArray> &body, int status) {
                   done(body.isErr() ? Result<QList<AiModel>>(body.error())
                                     : AiWire::readModels(status, body.value(), name));
               }, asker);
}

void AiClient::checkKey(QObject *asker, std::function<void(const Result<void> &)> done) {
    new AiCall(&m_network, request(QStringLiteral("/key")), QByteArray(),
               [done, name = m_provider.name](const Result<QByteArray> &body, int status) {
                   if (body.isErr()) {
                       done(body.error());
                       return;
                   }
                   const QString problem = AiWire::errorIn(status, body.value(), name);
                   done(problem.isEmpty() ? VoidResult::ok() : Result<void>(Error::net(problem)));
               }, asker);
}
