#include "highlighter.h"

#include "core/ai/aiwire.h"
#include "core/import/epub.h"
#include "core/import/pdf.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <QVector>

namespace {

constexpr int kCharsPerMark = 6000;

// Letters and digits only, and where each came from.
struct Letters {
    QString text;
    QVector<qsizetype> at;

    explicit Letters(const QString &from) {
        for (qsizetype i = 0; i < from.size(); ++i) {
            if (!from.at(i).isLetterOrNumber())
                continue;
            text.append(from.at(i).toLower());
            at.append(i);
        }
    }
};

Error failure(const QSqlQuery &query) {
    return Error::db(query.lastError().text());
}

int marksFor(qsizetype size) {
    return int(qMax<qsizetype>(1, (size + kCharsPerMark - 1) / kCharsPerMark));
}

} // namespace

QStringList Highlighter::placesOf(BookFormat format, const QString &path) {
    if (format != BookFormat::Pdf) {
        const Result<QStringList> sections = Epub::sectionTexts(path);
        if (sections.isErr())
            qWarning("highlights: %s", qUtf8Printable(sections.error().message));
        return sections.isOk() ? sections.value() : QStringList();
    }
    const std::optional<int> pages = Pdf::pageCount(path);
    if (!pages || *pages <= 0)
        return {};
    // pdftotext ends every page with a form feed.
    QStringList texts = Pdf::extractText(path, 1, *pages).value_or(QString()).split(QLatin1Char('\f'));
    // Layout is spaces in a PDF, and spaces are paid for.
    static const QRegularExpression runs(QStringLiteral("[ \\t]{2,}"));
    for (QString &text : texts)
        text.replace(runs, QStringLiteral(" "));
    return texts.mid(0, *pages);
}

int Highlighter::partOf(int place, bool pdf) {
    return pdf ? place / kPagesPerPart : place;
}

int Highlighter::partCount(const QStringList &places, bool pdf) {
    return places.isEmpty() ? 0 : partOf(int(places.size()) - 1, pdf) + 1;
}

QStringList Highlighter::placesIn(int part, const QStringList &places, bool pdf) {
    return pdf ? places.mid(part * kPagesPerPart, kPagesPerPart) : places.mid(part, 1);
}

bool Highlighter::worthReading(const QStringList &places) {
    const QString text = places.join(QLatin1Char('\n')).trimmed();
    return text.size() >= kLeastText && !Pdf::looksLikeGibberish(text.left(kChunk));
}

QStringList Highlighter::chunks(const QStringList &places) {
    static const QRegularExpression sentenceEnd(QStringLiteral("[.!?…][\"'”’»)]?\\s"));
    QString rest = places.join(QStringLiteral("\n\n")).trimmed().left(kMaxPart);
    QStringList pieces;
    // A little over is better than a last piece of two lines.
    while (rest.size() > kChunk + kChunk / 4) {
        QRegularExpressionMatch match;
        qsizetype cut = rest.lastIndexOf(sentenceEnd, kChunk, &match);
        cut = cut > 0 ? cut + match.capturedLength() : rest.lastIndexOf(QLatin1Char(' '), kChunk);
        if (cut <= 0)
            cut = kChunk;
        pieces.append(rest.left(cut).trimmed());
        rest = rest.mid(cut).trimmed();
    }
    if (!rest.isEmpty())
        pieces.append(rest);
    return pieces;
}

Prompt Highlighter::prompt(const QString &chunk, const Whereabouts &where) {
    return { QStringLiteral(
                 "You prepare part of a book for someone about to read it. Mark only the passages a careful reader "
                 "would regret missing: a central claim, a key definition, a turning point, a conclusion the rest "
                 "depends on, or something easy to misread. Most paragraphs do not qualify, and an empty list is the "
                 "right answer when nothing stands out.\n\n"
                 "Reply with a JSON array of at most %1 and nothing else: [{\"quote\": \"...\", \"note\": \"...\"}]\n\n"
                 "- quote: copied exactly from the text, one or two sentences, under 300 characters.\n"
                 "- note: at most 30 words on why it matters or what to notice, in the language of the text. Never "
                 "tell what happens later.\n"
                 "- Never quote a heading, a caption or a title.\n"
                 "- For a copyright page, a table of contents, an index, adverts and the like, return [].")
                 .arg(marksFor(chunk.size())),
             QStringLiteral("Book: %1\nAuthor: %2\n\nText:\n").arg(where.title, where.author) + chunk };
}

QString Highlighter::locate(const QString &text, const QString &quote) {
    const Letters needle(quote);
    // Too short to be sure of.
    if (needle.text.size() < 12)
        return QString();
    const Letters hay(text);
    const qsizetype found = hay.text.indexOf(needle.text);
    if (found < 0)
        return QString();
    qsizetype last = hay.at.at(found + needle.text.size() - 1);
    // The full stop belongs to the sentence.
    while (last + 1 < text.size() && text.at(last + 1).isPunct())
        ++last;
    const qsizetype first = hay.at.at(found);
    return text.mid(first, last - first + 1).simplified();
}

Result<QList<AiMark>> Highlighter::read(const QString &answer, const QStringList &places, int firstPlace,
                                        qsizetype chunkSize) {
    const QByteArray json = AiWire::jsonIn(answer, QLatin1Char('['));
    if (json.isEmpty())
        return Error::decode(QStringLiteral("The model did not answer with a list of passages."));
    QList<AiMark> marks;
    for (const QJsonValue &value : QJsonDocument::fromJson(json).array()) {
        if (marks.size() >= marksFor(chunkSize))
            break;
        const QString quote = value[QStringLiteral("quote")].toString().simplified();
        if (quote.size() < 15 || quote.size() > 400)
            continue;
        // One that is not there word for word is a paraphrase, and there would
        // be nothing on the page to paint.
        for (qsizetype i = 0; i < places.size(); ++i) {
            const QString found = locate(places.at(i), quote);
            if (found.isEmpty())
                continue;
            marks.append({ 0, firstPlace + int(i), found,
                           Prompts::plain(value[QStringLiteral("note")].toString()).simplified().left(300) });
            break;
        }
    }
    return Result<QList<AiMark>>::ok(marks);
}

Result<QList<AiMark>> AiMarkStore::forBook(qint64 bookId) const {
    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral(
            "SELECT id, place, quote, note FROM ai_highlights WHERE book_id = :book ORDER BY place, id")))
        return failure(query);
    query.bindValue(QStringLiteral(":book"), bookId);
    if (!query.exec())
        return failure(query);
    QList<AiMark> marks;
    while (query.next())
        marks.append({ query.value(0).toLongLong(), query.value(1).toInt(), query.value(2).toString(),
                       query.value(3).toString() });
    return Result<QList<AiMark>>::ok(marks);
}

Result<QSet<int>> AiMarkStore::partsRead(qint64 bookId) const {
    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral("SELECT part FROM ai_highlight_passes WHERE book_id = :book")))
        return failure(query);
    query.bindValue(QStringLiteral(":book"), bookId);
    if (!query.exec())
        return failure(query);
    QSet<int> parts;
    while (query.next())
        parts.insert(query.value(0).toInt());
    return Result<QSet<int>>::ok(parts);
}

Result<void> AiMarkStore::put(qint64 bookId, int part, const QList<AiMark> &marks) {
    QSqlQuery begin(m_db);
    if (!begin.exec(QStringLiteral("BEGIN IMMEDIATE")))
        return failure(begin);
    const auto undo = [this](const QSqlQuery &failed) {
        const Error error = failure(failed);
        QSqlQuery(m_db).exec(QStringLiteral("ROLLBACK"));
        return error;
    };
    QSqlQuery pass(m_db);
    if (!pass.prepare(QStringLiteral("INSERT OR IGNORE INTO ai_highlight_passes (book_id, part) VALUES (:book, :part)")))
        return undo(pass);
    pass.bindValue(QStringLiteral(":book"), bookId);
    pass.bindValue(QStringLiteral(":part"), part);
    if (!pass.exec())
        return undo(pass);
    QSqlQuery insert(m_db);
    if (!insert.prepare(QStringLiteral(
            "INSERT INTO ai_highlights (book_id, place, quote, note) VALUES (:book, :place, :quote, :note)")))
        return undo(insert);
    for (const AiMark &mark : marks) {
        insert.bindValue(QStringLiteral(":book"), bookId);
        insert.bindValue(QStringLiteral(":place"), mark.place);
        insert.bindValue(QStringLiteral(":quote"), mark.quote);
        // A null string would bind as NULL.
        insert.bindValue(QStringLiteral(":note"), mark.note.isNull() ? QStringLiteral("") : mark.note);
        if (!insert.exec())
            return undo(insert);
    }
    QSqlQuery commit(m_db);
    if (!commit.exec(QStringLiteral("COMMIT")))
        return undo(commit);
    return VoidResult::ok();
}

Result<void> AiMarkStore::remove(qint64 id) {
    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral("DELETE FROM ai_highlights WHERE id = :id")))
        return failure(query);
    query.bindValue(QStringLiteral(":id"), id);
    if (!query.exec())
        return failure(query);
    return VoidResult::ok();
}

Result<void> AiMarkStore::forget(qint64 bookId) {
    for (const QString &sql : { QStringLiteral("DELETE FROM ai_highlights WHERE book_id = :book"),
                                QStringLiteral("DELETE FROM ai_highlight_passes WHERE book_id = :book") }) {
        QSqlQuery query(m_db);
        if (!query.prepare(sql))
            return failure(query);
        query.bindValue(QStringLiteral(":book"), bookId);
        if (!query.exec())
            return failure(query);
    }
    return VoidResult::ok();
}
