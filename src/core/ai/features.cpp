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
        // Sends without being asked each time, so it waits to be switched on.
        { QStringLiteral("highlights"), QStringLiteral("Highlights by AI"),
          QStringLiteral("Marks the passages worth noticing, each with a short note, in a colour of its own. While "
                         "you read, sends the chapter you are in and the next one, once each, without asking. The "
                         "rest of a book only when you press the button."),
          false },
        { QStringLiteral("similar"), QStringLiteral("Similar books"),
          QStringLiteral("On a book's page, the books most like it. When you press Compare books, sends the title, "
                         "author, tags and description of each book to the similarity model."),
          true },
        { QStringLiteral("ask_library"), QStringLiteral("Ask your library"),
          QStringLiteral("Answers a question with books you have, and says why. Sends the question, and the details "
                         "of the books that might answer it. The first question also compares the books."),
          true },
        { QStringLiteral("filing"), QStringLiteral("Category and tags"),
          QStringLiteral("Suggests them on a book's page, when asked. Sends the book's details, or its opening when it has no "
                         "description, and the names of your categories and tags. You choose what to take."),
          true },
        { QStringLiteral("read_aloud"), QStringLiteral("Read aloud"),
          QStringLiteral("Reads the page, or on to the end of the book, turning the pages. Sends the text it reads "
                         "to the voice you choose, which can be one on this computer."),
          true, false },
    };
    return features;
}

bool AiFeatures::needsKey(const QString &id) {
    for (const AiFeature &feature : all()) {
        if (feature.id == id)
            return feature.needsKey;
    }
    return true;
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
