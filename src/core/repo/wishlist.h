// The wishlist, and recognising a wish when it turns up (SPEC §5.17).
#pragma once

#include "core/models/book.h"
#include "core/result.h"

#include <QList>
#include <QSqlDatabase>
#include <QString>

struct Wish {
    qint64 id = 0;
    QString title;
    QString author;
    QString isbn;
    QString note;
    qint64 bookId = 0; // 0 = not in the library, or no longer
    bool acquired = false;
    qint64 notBookId = 0; // a book it was mistaken for
};

class WishlistRepository {
public:
    explicit WishlistRepository(QSqlDatabase &db) : m_db(db) { }

    // Wanted first, then what has arrived; newest first in each.
    Result<QList<Wish>> list() const;
    Result<qint64> countWanted() const;
    // Refused when it is already there.
    Result<qint64> add(const Wish &wish);
    Result<void> remove(qint64 id);
    // Got by some other road, or not after all: then the book it was tied to
    // is remembered as the wrong one.
    Result<void> setAcquired(qint64 id, bool acquired);

    // Look for every wanted book in the library and tie the found ones to it.
    // Returns how many were found.
    Result<int> reconcile();

    // Whether this book is that wish. An equal ISBN is; otherwise the main
    // title has to appear whole in the book's title, author or file name. A
    // short title turns up inside unrelated ones, so "Dune" must also be the
    // book's entire main title, or come with the author's surname. An older
    // edition counts: having the second is having the book.
    static bool matches(const Wish &wish, const Book &book, const QString &isbn13);

private:
    QSqlDatabase &m_db;
};
