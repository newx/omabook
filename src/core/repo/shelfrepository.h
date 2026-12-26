// Shelves: books gathered by hand, or by a rule (SPEC §5.15).
#pragma once

#include "core/models/shelfrule.h"
#include "core/result.h"

#include <QList>
#include <QSqlDatabase>
#include <QString>
#include <optional>

struct Shelf {
    qint64 id = 0;
    QString name;
    std::optional<ShelfRule> rule; // absent = filled by hand
    qint64 bookCount = 0;

    bool isSmart() const { return rule.has_value(); }
};

// See BookRepository for why this takes a QSqlDatabase &.
class ShelfRepository {
public:
    explicit ShelfRepository(QSqlDatabase &db) : m_db(db) { }

    // Alphabetical, with how many books each holds. Empty shelves included:
    // someone made them.
    Result<QList<Shelf>> list() const;
    // bookCount is left at zero.
    Result<std::optional<Shelf>> find(qint64 id) const;

    Result<qint64> create(const QString &name, const std::optional<ShelfRule> &rule);
    // A smart shelf stays smart and a manual one manual: turning one into the
    // other would silently throw away a hand-made list.
    Result<void> update(qint64 id, const QString &name, const std::optional<ShelfRule> &rule);
    Result<void> remove(qint64 id);

    // Refused for a smart shelf, which nothing can be put on by hand.
    Result<void> addBook(qint64 shelfId, qint64 bookId);
    Result<void> removeBook(qint64 shelfId, qint64 bookId);
    // The manual shelves a book is on, by name.
    Result<QList<Shelf>> forBook(qint64 bookId) const;

private:
    QSqlDatabase &m_db;
};
