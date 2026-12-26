// AiSettings -- the switches, the key and the models, and the one client that
// everything AI goes through (SPEC §5.5).
//
// Off until switched on. Every feature asks `allows()` here before it sends
// anything: a hidden button is a courtesy, this is the check.
#pragma once

#include "core/ai/aiclient.h"
#include "core/ai/features.h"

#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class AiSettings : public QObject {
    Q_OBJECT
    // The switch above all the others.
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    // Switched on and with a key to work with.
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    // [{id, name, hint, on}], for Settings.
    Q_PROPERTY(QVariantList features READ features NOTIFY changed)
    // {feature id: usable now}, for everything else: `ai.can.summaries`.
    Q_PROPERTY(QVariantMap can READ can NOTIFY changed)

    // [{value, label}]
    Q_PROPERTY(QVariantList providers READ providers CONSTANT)
    Q_PROPERTY(QString provider READ provider WRITE setProvider NOTIFY changed)
    Q_PROPERTY(QString provider_name READ providerName NOTIFY changed)
    Q_PROPERTY(QString keys_page READ keysPage NOTIFY changed)
    Q_PROPERTY(bool has_key READ hasKey NOTIFY changed)
    Q_PROPERTY(QString key_status READ keyStatus NOTIFY changed)

    Q_PROPERTY(QString chat_model READ chatModel NOTIFY changed)
    Q_PROPERTY(QString embedding_model READ embeddingModel NOTIFY changed)
    // Names to pick from; empty until loadModels() has answered.
    Q_PROPERTY(QStringList chat_models READ chatModels NOTIFY modelsChanged)
    Q_PROPERTY(QStringList embedding_models READ embeddingModels NOTIFY modelsChanged)

public:
    explicit AiSettings(QObject *parent = nullptr);

    bool enabled() const { return m_features.enabled(); }
    void setEnabled(bool enabled);
    bool ready() const { return enabled() && hasKey(); }
    QVariantList features() const;
    QVariantMap can() const;

    QVariantList providers() const;
    QString provider() const { return m_provider.id; }
    void setProvider(const QString &id);
    QString providerName() const { return m_provider.name; }
    QString keysPage() const { return m_provider.keysPage; }
    bool hasKey() const { return m_hasKey; }
    QString keyStatus() const { return m_keyStatus; }

    QString chatModel() const { return m_client.chatModel(); }
    QString embeddingModel() const { return m_client.embeddingModel(); }
    QStringList chatModels() const { return names(m_chatModels); }
    QStringList embeddingModels() const { return names(m_embeddingModels); }

    Q_INVOKABLE void setFeature(const QString &id, bool on);
    // Empty forgets it. A new one is tried out, which costs nothing.
    Q_INVOKABLE void setKey(const QString &key);
    // Empty goes back to the provider's default.
    Q_INVOKABLE void setChatModel(const QString &model);
    Q_INVOKABLE void setEmbeddingModel(const QString &model);
    // Once per run and provider, when there is a list to show them in.
    Q_INVOKABLE void loadModels();
    // What a model costs, or that nobody has heard of it.
    Q_INVOKABLE QString modelNote(const QString &model, bool forEmbedding) const;

    // For the features, in C++.
    bool allows(const QString &feature) const {
        return (hasKey() || !AiFeatures::needsKey(feature)) && m_features.allows(feature);
    }
    // Why not, as a sentence.
    QString refusal(const QString &feature) const;
    AiClient &client() { return m_client; }

signals:
    void changed();
    void modelsChanged();

private:
    void useProvider(const QString &id);
    void setModel(const QString &setting, const QString &model);
    static QStringList names(const QList<AiModel> &models);

    AiFeatures m_features;
    AiProvider m_provider;
    AiClient m_client;
    bool m_hasKey = false;
    QString m_keyStatus;
    bool m_askedForModels = false;
    QList<AiModel> m_chatModels;
    QList<AiModel> m_embeddingModels;
};
