#include "passages.h"

#include "core/ai/vectors.h"
#include "core/import/epub.h"
#include "core/import/pdf.h"

#include <QHash>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>

#include <algorithm>
#include <cmath>

namespace {

constexpr qsizetype kTarget = 1200;
constexpr qsizetype kLeast = 120;

Error failure(const QSqlQuery &query) {
    return Error::db(query.lastError().text());
}

// Runs `work` as one write, or not at all.
template <typename Work>
Result<void> inOneWrite(QSqlDatabase &db, Work work) {
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("BEGIN IMMEDIATE")))
        return failure(query);
    const Result<void> done = work();
    if (done.isOk() && query.exec(QStringLiteral("COMMIT")))
        return VoidResult::ok();
    const Error error = done.isErr() ? done.error() : failure(query);
    query.exec(QStringLiteral("ROLLBACK"));
    return error;
}

} // namespace

QString PassageStore::textOf(BookFormat format, const QString &path) {
    if (format == BookFormat::Pdf) {
        const std::optional<int> pages = Pdf::pageCount(path);
        return pages && *pages > 0 ? Pdf::extractText(path, 1, *pages).value_or(QString()) : QString();
    }
    const Result<QString> text = Epub::extractText(path);
    if (text.isErr())
        qWarning("passages: %s", qUtf8Printable(text.error().message));
    return text.isOk() ? text.value() : QString();
}

QStringList PassageStore::split(const QString &text) {
    static const QRegularExpression paragraphs(QStringLiteral("\\n\\s*\\n|\\f"));
    QStringList passages;
    QString current;
    for (const QString &raw : text.split(paragraphs)) {
        const QString paragraph = raw.simplified();
        if (paragraph.isEmpty())
            continue;
        if (current.size() + paragraph.size() > kTarget && current.size() >= kLeast) {
            passages.append(current);
            current.clear();
        }
        if (!current.isEmpty())
            current.append(QLatin1Char(' '));
        current.append(paragraph);
        // A page with no paragraphs at all, as some PDFs come out.
        while (current.size() > kTarget * 2) {
            qsizetype cut = current.lastIndexOf(QLatin1Char(' '), kTarget);
            if (cut < kLeast)
                cut = kTarget;
            passages.append(current.left(cut));
            current = current.mid(cut).trimmed();
        }
    }
    // A short tail belongs with what came before it.
    if (current.size() < kLeast && !passages.isEmpty() && !current.isEmpty())
        passages.last().append(QLatin1Char(' ') + current);
    else if (!current.isEmpty())
        passages.append(current);
    return passages;
}

Result<void> PassageStore::put(qint64 bookId, const QStringList &passages) {
    return inOneWrite(m_db, [&]() -> Result<void> {
        QSqlQuery query(m_db);
        if (!query.prepare(QStringLiteral("DELETE FROM book_chunks WHERE book_id = :book")))
            return failure(query);
        query.bindValue(QStringLiteral(":book"), bookId);
        if (!query.exec())
            return failure(query);
        if (!query.prepare(QStringLiteral("INSERT INTO book_chunks (book_id, ordinal, text) "
                                           "VALUES (:book, :ordinal, :text)")))
            return failure(query);
        for (int i = 0; i < passages.size(); ++i) {
            query.bindValue(QStringLiteral(":book"), bookId);
            query.bindValue(QStringLiteral(":ordinal"), i);
            query.bindValue(QStringLiteral(":text"), passages.at(i));
            if (!query.exec())
                return failure(query);
        }
        return VoidResult::ok();
    });
}

Result<PassageStore::Coverage> PassageStore::coverage(qint64 bookId, const QString &model) const {
    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral(
            "SELECT COUNT(*), COUNT(e.chunk_id) FROM book_chunks c "
            "LEFT JOIN chunk_embeddings e ON e.chunk_id = c.id AND e.model = :model WHERE c.book_id = :book")))
        return failure(query);
    query.bindValue(QStringLiteral(":model"), model);
    query.bindValue(QStringLiteral(":book"), bookId);
    if (!query.exec() || !query.next())
        return failure(query);
    return Result<Coverage>::ok({ query.value(0).toInt(), query.value(1).toInt() });
}

Result<QList<Passage>> PassageStore::unembedded(qint64 bookId, const QString &model, int limit) const {
    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral(
            "SELECT c.id, c.ordinal, c.text FROM book_chunks c "
            "LEFT JOIN chunk_embeddings e ON e.chunk_id = c.id AND e.model = :model "
            "WHERE c.book_id = :book AND e.chunk_id IS NULL ORDER BY c.ordinal LIMIT :limit")))
        return failure(query);
    query.bindValue(QStringLiteral(":model"), model);
    query.bindValue(QStringLiteral(":book"), bookId);
    query.bindValue(QStringLiteral(":limit"), limit);
    if (!query.exec())
        return failure(query);
    QList<Passage> passages;
    while (query.next())
        passages.append({ query.value(0).toLongLong(), query.value(1).toInt(), query.value(2).toString(), 0 });
    return Result<QList<Passage>>::ok(passages);
}

Result<void> PassageStore::putVectors(const QString &model, const QList<Passage> &passages,
                                      const QList<QVector<float>> &vectors) {
    if (passages.size() != vectors.size())
        return Error::decode(QStringLiteral("There are not as many vectors as passages."));
    return inOneWrite(m_db, [&]() -> Result<void> {
        QSqlQuery query(m_db);
        if (!query.prepare(QStringLiteral("INSERT OR REPLACE INTO chunk_embeddings (chunk_id, model, vector) "
                                           "VALUES (:chunk, :model, :vector)")))
            return failure(query);
        for (qsizetype i = 0; i < passages.size(); ++i) {
            query.bindValue(QStringLiteral(":chunk"), passages.at(i).id);
            query.bindValue(QStringLiteral(":model"), model);
            query.bindValue(QStringLiteral(":vector"), Vectors::pack(vectors.at(i)));
            if (!query.exec())
                return failure(query);
        }
        return VoidResult::ok();
    });
}

Result<QList<Passage>> PassageStore::find(qint64 bookId, const QString &question, const QString &model,
                                          const std::optional<QVector<float>> &vector, int limit,
                                          std::optional<int> before) const {
    QHash<qint64, Passage> found;
    const int end = before.value_or(INT_MAX);

    if (vector) {
        const Result<QVector<float>> asked = Vectors::unpack(Vectors::pack(*vector));
        QSqlQuery query(m_db);
        if (!query.prepare(QStringLiteral(
                "SELECT c.id, c.ordinal, c.text, e.vector FROM book_chunks c "
                "JOIN chunk_embeddings e ON e.chunk_id = c.id AND e.model = :model "
                "WHERE c.book_id = :book AND c.ordinal < :end")))
            return failure(query);
        query.bindValue(QStringLiteral(":model"), model);
        query.bindValue(QStringLiteral(":book"), bookId);
        query.bindValue(QStringLiteral(":end"), end);
        if (!query.exec())
            return failure(query);
        QList<Passage> close;
        while (query.next()) {
            const Result<QVector<float>> stored = Vectors::unpack(query.value(3).toByteArray());
            if (stored.isErr())
                return stored.error();
            close.append({ query.value(0).toLongLong(), query.value(1).toInt(), query.value(2).toString(),
                           Vectors::likeness(asked.value(), stored.value()) });
        }
        std::sort(close.begin(), close.end(), [](const Passage &a, const Passage &b) { return a.score > b.score; });
        for (const Passage &passage : close.mid(0, limit))
            found.insert(passage.id, passage);
    }

    const QString terms = ftsTerms(question);
    if (!terms.isEmpty()) {
        QSqlQuery query(m_db);
        if (!query.prepare(QStringLiteral(
                "SELECT c.id, c.ordinal, c.text, chunks_fts.rank FROM chunks_fts "
                "JOIN book_chunks c ON c.id = chunks_fts.rowid "
                "WHERE chunks_fts MATCH :terms AND c.book_id = :book AND c.ordinal < :end "
                "ORDER BY chunks_fts.rank LIMIT :limit")))
            return failure(query);
        query.bindValue(QStringLiteral(":terms"), terms);
        query.bindValue(QStringLiteral(":book"), bookId);
        query.bindValue(QStringLiteral(":end"), end);
        query.bindValue(QStringLiteral(":limit"), limit);
        if (!query.exec())
            return failure(query);
        while (query.next()) {
            // Rank is a negative BM25 with no upper end. Brought into 0..1, and
            // set a little below likeness: words are the corrective here.
            const double strength = std::max(-query.value(3).toDouble(), 0.0);
            const float score = float(strength / (strength + 4.0) * 0.85);
            Passage &passage = found[query.value(0).toLongLong()];
            if (passage.id == 0)
                passage = { query.value(0).toLongLong(), query.value(1).toInt(), query.value(2).toString(), 0 };
            passage.score = std::max(passage.score, score);
        }
    }

    QList<Passage> best = found.values();
    std::sort(best.begin(), best.end(), [](const Passage &a, const Passage &b) {
        return a.score != b.score ? a.score > b.score : a.ordinal < b.ordinal;
    });
    best = best.mid(0, limit);
    std::sort(best.begin(), best.end(), [](const Passage &a, const Passage &b) { return a.ordinal < b.ordinal; });
    return Result<QList<Passage>>::ok(best);
}

int PassageStore::unreadFrom(double fraction, int total) {
    if (fraction >= 0.98)
        return total;
    // The page's idea of how far in this is and the text's differ a little.
    return std::clamp(int(std::floor((fraction - 0.01) * total)), 0, total);
}

QString PassageStore::ftsTerms(const QString &question) {
    static const QRegularExpression spaces(QStringLiteral("\\s+"));
    static const QRegularExpression punctuation(QStringLiteral("[^\\p{L}\\p{N}\\p{M}]+"));
    QStringList terms;
    for (QString word : question.split(spaces, Qt::SkipEmptyParts)) {
        // "don't" is two tokens to FTS5, so it has to stay two words here.
        word = word.replace(punctuation, QStringLiteral(" ")).trimmed();
        // Very short words match nearly everything.
        if (word.size() > 2)
            terms.append(QLatin1Char('"') + word + QLatin1Char('"'));
    }
    return terms.join(QStringLiteral(" OR "));
}
