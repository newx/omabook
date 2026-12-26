#include "shelfrepository.h"

#include <QDateTime>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace {

Result<Shelf> buildShelf(const QSqlQuery &query) {
    Shelf shelf;
    shelf.id = query.value(0).toLongLong();
    shelf.name = query.value(1).toString();
    if (!query.value(2).isNull()) {
        const Result<ShelfRule> rule = ShelfRule::fromJson(query.value(2).toString());
        if (rule.isErr())
            return rule.error();
        shelf.rule = rule.value();
    }
    return Result<Shelf>::ok(shelf);
}

Error nameError(const QSqlQuery &query, const QString &name) {
    // 2067 is SQLITE_CONSTRAINT_UNIQUE, and the name is all that is unique.
    if (query.lastError().nativeErrorCode() == QLatin1String("2067"))
        return Error::db(QStringLiteral("There is already a shelf called %1.").arg(name));
    return Error::db(query.lastError().text());
}

Result<void> check(const QString &name, const std::optional<ShelfRule> &rule) {
    if (name.isEmpty())
        return Error::decode(QStringLiteral("A shelf needs a name."));
    if (rule.has_value() && rule->isEmpty())
        return Error::decode(QStringLiteral("Choose at least one thing for the shelf to look for."));
    return VoidResult::ok();
}

} // namespace

Result<QList<Shelf>> ShelfRepository::list() const {
    QList<Shelf> shelves;
    {
        QSqlQuery query(m_db);
        if (!query.exec(QStringLiteral(
                "SELECT s.id, s.name, s.rule, "
                "(SELECT COUNT(*) FROM shelf_items i JOIN books b ON b.id = i.book_id "
                " WHERE i.shelf_id = s.id AND b.archived_at IS NULL) "
                "FROM shelves s ORDER BY s.name")))
            return Error::db(query.lastError().text());
        while (query.next()) {
            const Result<Shelf> shelf = buildShelf(query);
            if (shelf.isErr()) {
                // One unreadable rule should not take the others with it.
                qWarning("shelf %lld: %s", query.value(0).toLongLong(),
                         qUtf8Printable(shelf.error().message));
                continue;
            }
            shelves.append(shelf.value());
            shelves.last().bookCount = query.value(3).toLongLong();
        }
    }

    for (Shelf &shelf : shelves) {
        if (!shelf.isSmart())
            continue;
        QSqlQuery query(m_db);
        if (!query.prepare(QStringLiteral("SELECT COUNT(*) FROM books b WHERE b.archived_at IS NULL AND (%1)")
                               .arg(shelf.rule->where())))
            return Error::db(query.lastError().text());
        shelf.rule->bind(query);
        if (!query.exec() || !query.next())
            return Error::db(query.lastError().text());
        shelf.bookCount = query.value(0).toLongLong();
    }
    return Result<QList<Shelf>>::ok(shelves);
}

Result<std::optional<Shelf>> ShelfRepository::find(qint64 id) const {
    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral("SELECT id, name, rule FROM shelves WHERE id = :id")))
        return Error::db(query.lastError().text());
    query.bindValue(QStringLiteral(":id"), id);
    if (!query.exec())
        return Error::db(query.lastError().text());
    if (!query.next())
        return Result<std::optional<Shelf>>::ok(std::nullopt);
    const Result<Shelf> shelf = buildShelf(query);
    if (shelf.isErr())
        return shelf.error();
    return Result<std::optional<Shelf>>::ok(shelf.value());
}

Result<qint64> ShelfRepository::create(const QString &name, const std::optional<ShelfRule> &rule) {
    const QString cleaned = name.simplified();
    RETURN_IF_ERR(check(cleaned, rule));

    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral("INSERT INTO shelves (name, rule, created_at) "
                                       "VALUES (:name, :rule, :now)")))
        return Error::db(query.lastError().text());
    query.bindValue(QStringLiteral(":name"), cleaned);
    query.bindValue(QStringLiteral(":rule"), rule.has_value() ? QVariant(rule->toJson()) : QVariant());
    query.bindValue(QStringLiteral(":now"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    if (!query.exec())
        return nameError(query, cleaned);
    return Result<qint64>::ok(query.lastInsertId().toLongLong());
}

Result<void> ShelfRepository::update(qint64 id, const QString &name, const std::optional<ShelfRule> &rule) {
    const QString cleaned = name.simplified();
    RETURN_IF_ERR(check(cleaned, rule));

    const Result<std::optional<Shelf>> found = find(id);
    if (found.isErr())
        return found.error();
    if (!found.value().has_value())
        return Error::decode(QStringLiteral("That shelf no longer exists."));
    if (found.value()->isSmart() != rule.has_value())
        return Error::decode(QStringLiteral("A shelf cannot change between a rule and a list."));

    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral("UPDATE shelves SET name = :name, rule = :rule WHERE id = :id")))
        return Error::db(query.lastError().text());
    query.bindValue(QStringLiteral(":id"), id);
    query.bindValue(QStringLiteral(":name"), cleaned);
    query.bindValue(QStringLiteral(":rule"), rule.has_value() ? QVariant(rule->toJson()) : QVariant());
    if (!query.exec())
        return nameError(query, cleaned);
    return VoidResult::ok();
}

Result<void> ShelfRepository::remove(qint64 id) {
    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral("DELETE FROM shelves WHERE id = :id")))
        return Error::db(query.lastError().text());
    query.bindValue(QStringLiteral(":id"), id);
    if (!query.exec())
        return Error::db(query.lastError().text());
    return VoidResult::ok();
}

Result<void> ShelfRepository::addBook(qint64 shelfId, qint64 bookId) {
    const Result<std::optional<Shelf>> found = find(shelfId);
    if (found.isErr())
        return found.error();
    if (!found.value().has_value())
        return Error::decode(QStringLiteral("That shelf no longer exists."));
    if (found.value()->isSmart())
        return Error::decode(QStringLiteral("%1 fills itself from its rule.").arg(found.value()->name));

    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral(
            "INSERT OR IGNORE INTO shelf_items (shelf_id, book_id, position) VALUES (:shelf, :book, "
            "(SELECT COALESCE(MAX(position), 0) + 1 FROM shelf_items WHERE shelf_id = :shelf2))")))
        return Error::db(query.lastError().text());
    query.bindValue(QStringLiteral(":shelf"), shelfId);
    query.bindValue(QStringLiteral(":shelf2"), shelfId);
    query.bindValue(QStringLiteral(":book"), bookId);
    if (!query.exec())
        return Error::db(query.lastError().text());
    return VoidResult::ok();
}

Result<void> ShelfRepository::removeBook(qint64 shelfId, qint64 bookId) {
    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral("DELETE FROM shelf_items WHERE shelf_id = :shelf AND book_id = :book")))
        return Error::db(query.lastError().text());
    query.bindValue(QStringLiteral(":shelf"), shelfId);
    query.bindValue(QStringLiteral(":book"), bookId);
    if (!query.exec())
        return Error::db(query.lastError().text());
    return VoidResult::ok();
}

Result<QList<Shelf>> ShelfRepository::forBook(qint64 bookId) const {
    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral("SELECT s.id, s.name FROM shelves s "
                                       "JOIN shelf_items i ON i.shelf_id = s.id "
                                       "WHERE i.book_id = :id ORDER BY s.name")))
        return Error::db(query.lastError().text());
    query.bindValue(QStringLiteral(":id"), bookId);
    if (!query.exec())
        return Error::db(query.lastError().text());
    QList<Shelf> shelves;
    while (query.next()) {
        Shelf shelf;
        shelf.id = query.value(0).toLongLong();
        shelf.name = query.value(1).toString();
        shelves.append(shelf);
    }
    return Result<QList<Shelf>>::ok(shelves);
}
