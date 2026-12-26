#include "aisettings.h"

#include "core/db/database.h"
#include "core/repo/keystore.h"

namespace {

const QString kProviderKey = QStringLiteral("ai_provider");
const QString kChatModel = QStringLiteral("ai_chat_model.");
const QString kEmbeddingModel = QStringLiteral("ai_embedding_model.");

SettingsRepository settings() {
    return SettingsRepository(Database::forCurrentThread().connection());
}

} // namespace

AiSettings::AiSettings(QObject *parent) : QObject(parent), m_features(AiFeatures::load(settings())) {
    useProvider(settings().getOr(kProviderKey, QString()));
}

void AiSettings::useProvider(const QString &id) {
    m_provider = AiProviders::byId(id);
    const QString key = KeyStore().get(AiProviders::keyName(m_provider));
    m_hasKey = !key.isEmpty();
    m_client.setProvider(m_provider, key);
    // An empty setting is a model taken back out, not a model called "".
    const auto model = [this](const QString &setting, const QString &standard) {
        const QString chosen = settings().getOr(setting + m_provider.id, QString());
        return chosen.isEmpty() ? standard : chosen;
    };
    m_client.setModels(model(kChatModel, m_provider.chatModel),
                       model(kEmbeddingModel, m_provider.embeddingModel));
}

void AiSettings::setEnabled(bool enabled) {
    if (enabled == m_features.enabled())
        return;
    SettingsRepository repository = settings();
    const Result<void> saved = m_features.setEnabled(repository, enabled);
    if (saved.isErr())
        qWarning("AI settings: %s", qUtf8Printable(saved.error().message));
    emit changed();
}

void AiSettings::setFeature(const QString &id, bool on) {
    SettingsRepository repository = settings();
    const Result<void> saved = m_features.choose(repository, id, on);
    if (saved.isErr())
        qWarning("AI settings: %s", qUtf8Printable(saved.error().message));
    emit changed();
}

QVariantList AiSettings::features() const {
    QVariantList list;
    for (const AiFeature &feature : AiFeatures::all())
        list.append(QVariantMap { { QStringLiteral("id"), feature.id },
                                  { QStringLiteral("name"), feature.name },
                                  { QStringLiteral("hint"), feature.hint },
                                  { QStringLiteral("on"), m_features.isChosen(feature.id) } });
    return list;
}

QVariantMap AiSettings::can() const {
    QVariantMap usable;
    for (const AiFeature &feature : AiFeatures::all())
        usable.insert(feature.id, allows(feature.id));
    return usable;
}

QString AiSettings::refusal(const QString &feature) const {
    if (!m_features.allows(feature))
        return QStringLiteral("This is switched off in Settings.");
    return m_hasKey || !AiFeatures::needsKey(feature) ? QString() : QStringLiteral("Add your %1 key in Settings first.").arg(m_provider.name);
}

QVariantList AiSettings::providers() const {
    QVariantList list;
    for (const AiProvider &provider : AiProviders::all())
        list.append(QVariantMap { { QStringLiteral("value"), provider.id },
                                  { QStringLiteral("label"), provider.name } });
    return list;
}

void AiSettings::setProvider(const QString &id) {
    if (id == m_provider.id)
        return;
    SettingsRepository repository = settings();
    const Result<void> saved = repository.set(kProviderKey, id);
    if (saved.isErr()) {
        qWarning("AI settings: %s", qUtf8Printable(saved.error().message));
        return;
    }
    useProvider(id);
    m_keyStatus.clear();
    m_askedForModels = false;
    m_chatModels.clear();
    m_embeddingModels.clear();
    emit changed();
    emit modelsChanged();
}

void AiSettings::setKey(const QString &key) {
    const QString trimmed = key.trimmed();
    const Result<void> saved = KeyStore().set(AiProviders::keyName(m_provider), trimmed);
    if (saved.isErr()) {
        m_keyStatus = saved.error().message;
        emit changed();
        return;
    }
    m_hasKey = !trimmed.isEmpty();
    m_client.setProvider(m_provider, trimmed);
    m_keyStatus = m_hasKey ? QStringLiteral("Trying the key…") : QString();
    emit changed();
    if (!m_hasKey)
        return;
    m_client.checkKey(this, [this, provider = m_provider.id](const Result<void> &answer) {
        if (provider != m_provider.id || !m_hasKey)
            return;
        m_keyStatus = answer.isErr() ? answer.error().message : QStringLiteral("The key works.");
        emit changed();
    });
}

void AiSettings::setModel(const QString &setting, const QString &model) {
    SettingsRepository repository = settings();
    const Result<void> saved = repository.set(setting + m_provider.id, model.trimmed());
    if (saved.isErr())
        qWarning("AI settings: %s", qUtf8Printable(saved.error().message));
    useProvider(m_provider.id);
    emit changed();
}

void AiSettings::setChatModel(const QString &model) {
    setModel(kChatModel, model);
}

void AiSettings::setEmbeddingModel(const QString &model) {
    setModel(kEmbeddingModel, model);
}

void AiSettings::loadModels() {
    if (m_askedForModels || !enabled())
        return;
    m_askedForModels = true;
    for (const bool forEmbedding : { false, true }) {
        m_client.models(forEmbedding ? AiClient::Models::Embedding : AiClient::Models::Chat, this,
                        [this, forEmbedding, provider = m_provider.id](const Result<QList<AiModel>> &answer) {
            if (provider != m_provider.id)
                return;
            if (answer.isErr()) {
                // The names can still be typed, so this is not worth a dialog.
                qWarning("AI models: %s", qUtf8Printable(answer.error().message));
                m_askedForModels = false;
                return;
            }
            (forEmbedding ? m_embeddingModels : m_chatModels) = answer.value();
            emit modelsChanged();
        });
    }
}

QString AiSettings::modelNote(const QString &model, bool forEmbedding) const {
    const QList<AiModel> &models = forEmbedding ? m_embeddingModels : m_chatModels;
    if (models.isEmpty())
        return QString();
    for (const AiModel &known : models) {
        if (known.id == model)
            return known.priceLine();
    }
    return QStringLiteral("%1 does not list this one.").arg(m_provider.name);
}

QStringList AiSettings::names(const QList<AiModel> &models) {
    QStringList list;
    for (const AiModel &model : models)
        list.append(model.id);
    return list;
}
