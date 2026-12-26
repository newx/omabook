#include "bookvectors.h"

#include "core/ai/vectors.h"
#include "core/models/book.h"

#include <QCryptographicHash>
#include <QSqlError>
#include <QSqlQuery>

#include <algorithm>

namespace {

Error failure(const QSqlQuery &query) {
    return Error::db(query.lastError().text());
}

} // namespace

Result<QList<BookVectors::Pending>> BookVectors::pending(const QString &model) const {
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    if (!query.prepare(QStringLiteral(
            "SELECT b.id, b.title, b.authors, COALESCE(b.description, ''), COALESCE(c.name, ''), "
            "  COALESCE((SELECT group_concat(name, ', ') FROM "
            "    (SELECT t.name FROM book_tags bt JOIN tags t ON t.id = bt.tag_id "
            "     WHERE bt.book_id = b.id ORDER BY t.name)), ''), "
            "  COALESCE(e.source_hash, '') "
            "FROM books b LEFT JOIN categories c ON c.id = b.category_id "
            "LEFT JOIN book_embeddings e ON e.book_id = b.id AND e.model = :model ORDER BY b.id")))
        return failure(query);
    query.bindValue(QStringLiteral(":model"), model);
    if (!query.exec())
        return failure(query);

    QList<Pending> books;
    while (query.next()) {
        QStringList parts { query.value(1).toString(),
                            Book::decodeAuthors(query.value(2).toString()).join(QStringLiteral(", ")),
                            query.value(4).toString(), query.value(5).toString(),
                            // The opening carries the subject; some run to pages.
                            query.value(3).toString().simplified().left(1500) };
        parts.removeAll(QString());
        const QString text = parts.join(QLatin1Char('\n'));
        const QString hash = QString::fromLatin1(
            QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).toHex().left(16));
        if (hash != query.value(6).toString())
            books.append({ query.value(0).toLongLong(), text, hash });
    }
    return Result<QList<Pending>>::ok(books);
}

Result<void> BookVectors::put(const QString &model, const QList<Pending> &books,
                              const QList<QVector<float>> &vectors) {
    if (books.size() != vectors.size())
        return Error::decode(QStringLiteral("There are not as many vectors as books."));
    QSqlQuery query(m_db);
    // A book can have been removed while the answer was on its way.
    if (!query.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO book_embeddings (book_id, model, vector, source_hash) "
            "SELECT id, :model, :vector, :hash FROM books WHERE id = :book")))
        return failure(query);
    for (qsizetype i = 0; i < books.size(); ++i) {
        query.bindValue(QStringLiteral(":model"), model);
        query.bindValue(QStringLiteral(":vector"), Vectors::pack(vectors.at(i)));
        query.bindValue(QStringLiteral(":hash"), books.at(i).hash);
        query.bindValue(QStringLiteral(":book"), books.at(i).bookId);
        if (!query.exec())
            return failure(query);
    }
    return VoidResult::ok();
}

Result<QList<BookVectors::Stored>> BookVectors::all(const QString &model) const {
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    if (!query.prepare(QStringLiteral(
            "SELECT e.book_id, e.vector FROM book_embeddings e JOIN books b ON b.id = e.book_id "
            "WHERE e.model = :model AND b.archived_at IS NULL")))
        return failure(query);
    query.bindValue(QStringLiteral(":model"), model);
    if (!query.exec())
        return failure(query);
    QList<Stored> books;
    while (query.next()) {
        const Result<QVector<float>> vector = Vectors::unpack(query.value(1).toByteArray());
        if (vector.isErr())
            return vector.error();
        books.append({ query.value(0).toLongLong(), vector.value() });
    }
    return Result<QList<Stored>>::ok(books);
}

QList<qint64> BookVectors::closest(const QList<Stored> &books, const QVector<float> &to, int limit, qint64 except) {
    QList<QPair<float, qint64>> scored;
    for (const Stored &book : books) {
        if (book.bookId != except)
            scored.append({ Vectors::likeness(book.vector, to), book.bookId });
    }
    std::sort(scored.begin(), scored.end(), [](const auto &a, const auto &b) {
        return a.first != b.first ? a.first > b.first : a.second < b.second;
    });
    QList<qint64> ids;
    for (const auto &entry : scored.mid(0, limit))
        ids.append(entry.second);
    return ids;
}

Result<QList<qint64>> BookVectors::nearest(const QString &model, const QVector<float> &to, int limit) const {
    const Result<QList<Stored>> books = all(model);
    if (books.isErr())
        return books.error();
    const Result<QVector<float>> unit = Vectors::unpack(Vectors::pack(to));
    return Result<QList<qint64>>::ok(closest(books.value(), unit.value(), limit, 0));
}

Result<QList<qint64>> BookVectors::similar(qint64 bookId, const QString &model, int limit) const {
    QVector<float> own;
    {
        // Asked for by itself: an archived book has a page too.
        QSqlQuery query(m_db);
        if (!query.prepare(QStringLiteral("SELECT vector FROM book_embeddings WHERE book_id = :book AND model = :model")))
            return failure(query);
        query.bindValue(QStringLiteral(":book"), bookId);
        query.bindValue(QStringLiteral(":model"), model);
        if (!query.exec())
            return failure(query);
        if (!query.next())
            return Result<QList<qint64>>::ok({});
        const Result<QVector<float>> vector = Vectors::unpack(query.value(0).toByteArray());
        if (vector.isErr())
            return vector.error();
        own = vector.value();
    }
    const Result<QList<Stored>> books = all(model);
    if (books.isErr())
        return books.error();
    return Result<QList<qint64>>::ok(closest(books.value(), own, limit, bookId));
}

Result<QList<qint64>> BookVectors::related(qint64 bookId, int limit) const {
    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral(
            "WITH me AS (SELECT id, category_id FROM books WHERE id = :book) "
            "SELECT b.id, "
            "  (SELECT COUNT(*) FROM book_tags x JOIN book_tags y ON y.tag_id = x.tag_id "
            "   WHERE x.book_id = b.id AND y.book_id = me.id) AS shared, "
            "  (b.category_id IS NOT NULL AND b.category_id = me.category_id) AS same "
            "FROM books b JOIN me ON b.id <> me.id "
            "WHERE b.archived_at IS NULL AND (shared > 0 OR same) "
            "ORDER BY shared DESC, same DESC, b.title COLLATE NOCASE LIMIT :limit")))
        return failure(query);
    query.bindValue(QStringLiteral(":book"), bookId);
    query.bindValue(QStringLiteral(":limit"), limit);
    if (!query.exec())
        return failure(query);
    QList<qint64> ids;
    while (query.next())
        ids.append(query.value(0).toLongLong());
    return Result<QList<qint64>>::ok(ids);
}
