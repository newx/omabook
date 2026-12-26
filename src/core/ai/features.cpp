#include "features.h"

namespace {

const QString kEnabledKey = QStringLiteral("ai_enabled");

QString keyOf(const QString &id) {
    return QStringLiteral("ai_feature.") + id;
}

QString word(bool on) {
    return on ? QStringLiteral("on") : QStringLiteral("off");
}

} // namespace

const QList<AiFeature> &AiFeatures::all() {
    static const QList<AiFeature> features {
        { QStringLiteral("explain"), QStringLiteral("Explain a selection"),
          QStringLiteral("Select a word or a passage while reading to have it explained, put in context or "
                         "defined. Sends the selection and the text around it."),
          true },
        { QStringLiteral("summaries"), QStringLiteral("Summaries"),
          QStringLiteral("Sums up the page or the chapter you are on, when asked. Sends that text. A chapter's "
                         "summary is kept, so it is paid for once."),
          true },
        { QStringLiteral("ask_book"), QStringLiteral("Ask about a book"),
          QStringLiteral("Answers questions about the open book, and can keep to what you have read. The first "
                         "question sends the whole text to the similarity model, once; after that, only the "
                         "question and the passages that fit it."),
          true },
    };
    return features;
}

AiFeatures AiFeatures::load(const SettingsRepository &settings) {
    AiFeatures loaded;
    loaded.m_enabled = settings.getOr(kEnabledKey, QString()) == QLatin1String("on");
    for (const AiFeature &feature : all())
        loaded.m_chosen.insert(feature.id,
                               settings.getOr(keyOf(feature.id), word(feature.onByDefault)) == QLatin1String("on"));
    return loaded;
}

Result<void> AiFeatures::setEnabled(SettingsRepository &settings, bool enabled) {
    RETURN_IF_ERR(settings.set(kEnabledKey, word(enabled)));
    m_enabled = enabled;
    return VoidResult::ok();
}

Result<void> AiFeatures::choose(SettingsRepository &settings, const QString &id, bool on) {
    if (!m_chosen.contains(id))
        return Error::decode(QStringLiteral("There is no AI feature called %1.").arg(id));
    RETURN_IF_ERR(settings.set(keyOf(id), word(on)));
    m_chosen.insert(id, on);
    return VoidResult::ok();
}
