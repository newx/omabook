// Asks a provider, on the thread that asks (CLAUDE.md, "Threading", 3).
#pragma once

#include "core/ai/aiwire.h"
#include "core/ai/provider.h"

#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QObject>
#include <QPointer>

#include <functional>

class QNetworkReply;

// One question on its way. Belongs to whoever asked it and dies with them.
class AiCall : public QObject {
    Q_OBJECT

public:
    using Done = std::function<void(const Result<QByteArray> &body, int status)>;

    AiCall(QNetworkAccessManager *network, const QNetworkRequest &request, const QByteArray &body, Done done,
           QObject *parent);
    ~AiCall() override;

    // The answer never arrives, not even as an error.
    void stop();

private:
    void send();
    void receive();

    QNetworkAccessManager *m_network;
    QNetworkRequest m_request;
    QByteArray m_body; // empty for a GET
    Done m_done;
    QPointer<QNetworkReply> m_reply;
    int m_attempt = 0;
};

class AiClient : public QObject {
    Q_OBJECT

public:
    explicit AiClient(QObject *parent = nullptr) : QObject(parent) { }

    void setProvider(const AiProvider &provider, const QString &key) {
        m_provider = provider;
        m_key = key;
    }
    void setModels(const QString &chat, const QString &embedding) {
        m_chatModel = chat;
        m_embeddingModel = embedding;
    }
    QString chatModel() const { return m_chatModel; }
    QString embeddingModel() const { return m_embeddingModel; }

    QPointer<AiCall> chat(const QString &instructions, const QString &text, int maxTokens, QObject *asker,
                          std::function<void(const Result<QString> &)> done);
    QPointer<AiCall> embed(const QStringList &texts, QObject *asker,
                           std::function<void(const Result<QList<QVector<float>>> &)> done);

    // An MP3 of `text` being read.
    QPointer<AiCall> speech(const QString &model, const QString &voice, const QString &text, QObject *asker,
                            std::function<void(const Result<QByteArray> &)> done);
    // What a speech server at home offers. A provider lists them by model.
    void voices(QObject *asker, std::function<void(const Result<QStringList> &)> done);

    enum class Models { Chat, Embedding, Speech };
    // Needs no key.
    void models(Models kind, QObject *asker, std::function<void(const Result<QList<AiModel>> &)> done);
    // Whether the key is good, which costs nothing to ask.
    void checkKey(QObject *asker, std::function<void(const Result<void> &)> done);

private:
    QNetworkRequest request(const QString &path) const;

    QNetworkAccessManager m_network;
    AiProvider m_provider;
    QString m_key;
    QString m_chatModel;
    QString m_embeddingModel;
};
