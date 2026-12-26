#include "librarian.h"

#include "core/ai/aiwire.h"
#include "core/repo/taxonomy.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

#include <algorithm>

namespace {

constexpr int kMaxTags = 5;

QStringList strings(const QJsonValue &value, int most) {
    QStringList list;
    for (const QJsonValue &entry : value.toArray()) {
        const QString text = entry.toString().simplified().left(120);
        if (!text.isEmpty() && !list.contains(text, Qt::CaseInsensitive) && list.size() < most)
            list.append(text);
    }
    return list;
}

QString line(const Librarian::Candidate &candidate) {
    QString text = candidate.book.title;
    if (!candidate.book.authors.isEmpty())
        text += QStringLiteral(" by ") + candidate.book.authorLine();
    if (!candidate.category.isEmpty())
        text += QStringLiteral(" [%1]").arg(candidate.category);
    const QString about = candidate.book.description.simplified().left(160);
    return about.isEmpty() ? text : text + QStringLiteral(": ") + about;
}

// The name in `known` that is the same but for case and punctuation.
QString asKnown(const QString &name, const QStringList &known) {
    const QString slug = slugify(name);
    for (const QString &other : known) {
        if (slugify(other) == slug)
            return other;
    }
    return name;
}

} // namespace

Prompt Librarian::planPrompt(const QString &question) {
    return { QStringLiteral(
                 "Someone asks a question about their own ebook library. Prepare the search that will answer it.\n\n"
                 "Reply with JSON and nothing else: {\"searches\": [\"...\"], \"titles\": [\"...\"]}\n\n"
                 "searches: 3 to 6 short phrases. They run against titles, authors, categories, tags and descriptions.\n"
                 "- Name only the subject. Leave out words like \"best\", \"books\" or \"my library\".\n"
                 "- Spell out abbreviations, and give the abbreviation as a phrase of its own.\n"
                 "- Cover the subject itself, its foundations, its main parts, and its practice. No synonyms.\n"
                 "- If the question names a book or an author, search for that name.\n"
                 "- Write in English, and add a phrase in the language of the question if that is another.\n\n"
                 "titles: up to 8 well-known books on the subject, as \"Title, Author\", to see whether they are "
                 "there. An empty list if you know none."),
             question };
}

Librarian::Plan Librarian::readPlan(const QString &answer, const QString &question) {
    const QJsonObject object = QJsonDocument::fromJson(AiWire::jsonIn(answer, QLatin1Char('{'))).object();
    Plan plan { strings(object.value(QStringLiteral("searches")), kMaxSearches),
                strings(object.value(QStringLiteral("titles")), kMaxTitles) };
    if (plan.searches.isEmpty())
        plan.searches.append(question);
    return plan;
}

QList<qint64> Librarian::fuse(const QList<QList<qint64>> &lists, int limit) {
    // Reciprocal rank fusion, with the constant everybody uses.
    constexpr double kDamping = 60.0;
    QHash<qint64, double> scores;
    for (const QList<qint64> &list : lists) {
        for (qsizetype rank = 0; rank < list.size(); ++rank)
            scores[list.at(rank)] += 1.0 / (kDamping + double(rank) + 1.0);
    }
    QList<qint64> ids = scores.keys();
    std::sort(ids.begin(), ids.end(), [&scores](qint64 a, qint64 b) {
        const double left = scores.value(a), right = scores.value(b);
        return left != right ? left > right : a < b;
    });
    return ids.mid(0, limit);
}

Prompt Librarian::selectPrompt(const QString &question, const QList<Candidate> &candidates) {
    QString text = QStringLiteral("Question: ") + question + QStringLiteral("\n\nCandidates:\n");
    for (qsizetype i = 0; i < candidates.size(); ++i)
        text += QStringLiteral("%1. ").arg(i + 1) + line(candidates.at(i)) + QLatin1Char('\n');
    return { QStringLiteral(
                 "Someone asks a question about their own ebook library. A search found the numbered candidates; many "
                 "are not relevant. Pick the books that answer the question, best first.\n\n"
                 "Reply with JSON and nothing else: {\"picks\": [{\"number\": 1, \"reason\": \"...\"}], "
                 "\"explanation\": \"...\", \"shelf_name\": \"...\"}\n\n"
                 "- Pick only books whose main subject is what was asked. A few good picks beat a long list.\n"
                 "- For \"best\" or \"recommend\", at most 10. If every book on a subject is asked for, all of them, "
                 "up to 25.\n"
                 "- The same book can be listed twice. Pick it once.\n"
                 "- If nothing is relevant, return no picks and say so in the explanation.\n"
                 "- reason: one sentence, at most 15 words.\n"
                 "- explanation: 2 to 4 sentences to the reader on what the selection and its order rest on, and "
                 "which to start with. Mention only books you picked, by title. You know these books only from the "
                 "list and general knowledge, so do not claim to have read them.\n"
                 "- shelf_name: 2 to 5 words for this selection.\n"
                 "- Write in the language of the question, in plain text."),
             text };
}

Result<Librarian::Selection> Librarian::readSelection(const QString &answer, const QList<Candidate> &candidates) {
    const QByteArray json = AiWire::jsonIn(answer, QLatin1Char('{'));
    if (json.isEmpty())
        return Error::decode(QStringLiteral("The model did not answer with a list of books."));
    const QJsonObject object = QJsonDocument::fromJson(json).object();
    if (!object.value(QStringLiteral("picks")).isArray())
        return Error::decode(QStringLiteral("The model did not answer with a list of books."));

    Selection selection;
    QSet<qint64> seen;
    for (const QJsonValue &value : object.value(QStringLiteral("picks")).toArray()) {
        const QJsonObject pick = value.toObject();
        // Some write the number as a string.
        const int number = pick.value(QStringLiteral("number")).toVariant().toInt();
        if (number < 1 || number > candidates.size() || selection.picks.size() >= kMaxPicks)
            continue;
        const qint64 id = candidates.at(number - 1).book.id;
        if (seen.contains(id))
            continue;
        seen.insert(id);
        selection.picks.append({ id, Prompts::plain(pick.value(QStringLiteral("reason")).toString()).simplified().left(200) });
    }
    selection.explanation = Prompts::plain(object.value(QStringLiteral("explanation")).toString()).trimmed();
    selection.shelfName = object.value(QStringLiteral("shelf_name")).toString().simplified().left(60);
    return Result<Selection>::ok(selection);
}

Prompt Librarian::filingPrompt(const Candidate &book, const QString &opening, const QStringList &categories,
                               const QStringList &tags) {
    QString text = QStringLiteral("Title: ") + book.book.title + QStringLiteral("\nAuthor: ") + book.book.authorLine();
    if (!book.category.isEmpty())
        text += QStringLiteral("\nFiled now under: ") + book.category;
    if (!book.book.description.isEmpty())
        text += QStringLiteral("\nDescription: ") + book.book.description.simplified().left(1500);
    else if (!opening.isEmpty())
        text += QStringLiteral("\nHow it begins: ") + opening.simplified().left(3000);
    text += QStringLiteral("\n\nCategories in use: ") + categories.join(QStringLiteral(", "))
        + QStringLiteral("\nTags in use: ") + tags.mid(0, 200).join(QStringLiteral(", "));
    return { QStringLiteral(
                 "File a book in a personal library.\n\n"
                 "Reply with JSON and nothing else: {\"category\": \"...\", \"tags\": [\"...\"]}\n\n"
                 "- category: the one shelf it belongs on, broad, such as History or Computing. Use one that is in "
                 "use if any fits; make a new one only if none does.\n"
                 "- tags: 2 to 5 of what it is about, narrower than the category. Use those in use where they fit, "
                 "spelled the same.\n"
                 "- Never a person's name, a format, a language, or a word like \"book\" or \"bestseller\".\n"
                 "- If you cannot tell what the book is about, use an empty category and no tags."),
             text };
}

Result<Librarian::Filing> Librarian::readFiling(const QString &answer, const QStringList &categories,
                                                const QStringList &tags, const QString &ownCategory,
                                                const QStringList &ownTags) {
    const QByteArray json = AiWire::jsonIn(answer, QLatin1Char('{'));
    if (json.isEmpty())
        return Error::decode(QStringLiteral("The model did not answer with a category and tags."));
    const QJsonObject object = QJsonDocument::fromJson(json).object();

    Filing filing;
    const QString category = object.value(QStringLiteral("category")).toString().simplified().left(60);
    if (!slugify(category).isEmpty() && slugify(category) != slugify(ownCategory))
        filing.category = asKnown(category, categories);
    QSet<QString> seen;
    for (const QString &own : ownTags)
        seen.insert(slugify(own));
    for (const QString &tag : strings(object.value(QStringLiteral("tags")), kMaxTags)) {
        const QString slug = slugify(tag);
        if (slug.isEmpty() || seen.contains(slug))
            continue;
        seen.insert(slug);
        filing.tags.append(asKnown(tag, tags));
    }
    return Result<Filing>::ok(filing);
}
