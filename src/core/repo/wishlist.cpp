#include "wishlist.h"

#include "core/online/bookmatch.h"
#include "core/repo/bookrepository.h"

#include <QDateTime>
#include <QFileInfo>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace {

QString now() {
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
}

// Padded, so that a search for " dune " only finds whole words.
QString padded(const QStringList &words) {
    return QLatin1Char(' ') + words.join(QLatin1Char(' ')) + QLatin1Char(' ');
}

QString digits(const QString &isbn) {
    QString kept;
    for (const QChar &c : isbn.toUpper()) {
        if ((c >= QLatin1Char('0') && c <= QLatin1Char('9')) || c == QLatin1Char('X'))
            kept.append(c);
    }
    return kept.size() == 10 || kept.size() == 13 ? kept : QString();
}

bool isLongEnoughToStandAlone(const QStringList &titleWords) {
    static const QSet<QString> filler {
        QStringLiteral("the"), QStringLiteral("a"),    QStringLiteral("an"),  QStringLiteral("of"),
        QStringLiteral("and"), QStringLiteral("to"),   QStringLiteral("in"),  QStringLiteral("for"),
        QStringLiteral("on"),  QStringLiteral("with"), QStringLiteral("by"),
    };
    int count = 0;
    qsizetype letters = 0;
    for (const QString &word : titleWords) {
        if (filler.contains(word))
            continue;
        ++count;
        letters += word.size();
    }
    return count >= 3 || letters >= 14;
}

} // namespace

bool WishlistRepository::matches(const Wish &wish, const Book &book, const QString &isbn13) {
    const QString isbn = digits(wish.isbn);
    if (!isbn.isEmpty() && isbn == digits(isbn13))
        return true;

    const QStringList wanted = BookMatches::titleWords(wish.title);
    if (wanted.isEmpty())
        return false;

    const QString haystack = padded(BookMatches::words(
        book.title + QLatin1Char(' ') + book.authors.join(QLatin1Char(' ')) + QLatin1Char(' ')
        + QFileInfo(book.sourcePath).completeBaseName().replace(QLatin1Char('_'), QLatin1Char(' '))));
    if (!haystack.contains(padded(wanted)))
        return false;
    if (isLongEnoughToStandAlone(wanted) || BookMatches::titleWords(book.title) == wanted)
        return true;

    // "Frank Herbert; Someone Else", or "Herbert, Frank".
    const QString first = wish.author.section(QLatin1Char(';'), 0, 0);
    const QStringList names = BookMatches::words(
        first.contains(QLatin1Char(',')) ? first.section(QLatin1Char(','), 0, 0) : first);
    return !names.isEmpty() && names.last().size() > 1
        && haystack.contains(padded(QStringList { names.last() }));
}

Result<QList<Wish>> WishlistRepository::list() const {
    QSqlQuery query(m_db);
    if (!query.exec(QStringLiteral("SELECT id, title, author, isbn, note, COALESCE(book_id, 0), "
                                    "acquired_at IS NOT NULL, COALESCE(not_book_id, 0) FROM wishlist "
                                    "ORDER BY acquired_at IS NOT NULL, COALESCE(acquired_at, added_at) DESC, "
                                    "id DESC")))
        return Error::db(query.lastError().text());
    QList<Wish> wishes;
    while (query.next()) {
        Wish wish;
        wish.id = query.value(0).toLongLong();
        wish.title = query.value(1).toString();
        wish.author = query.value(2).toString();
        wish.isbn = query.value(3).toString();
        wish.note = query.value(4).toString();
        wish.bookId = query.value(5).toLongLong();
        wish.acquired = query.value(6).toBool();
        wish.notBookId = query.value(7).toLongLong();
        wishes.append(wish);
    }
    return Result<QList<Wish>>::ok(wishes);
}

Result<qint64> WishlistRepository::countWanted() const {
    QSqlQuery query(m_db);
    if (!query.exec(QStringLiteral("SELECT COUNT(*) FROM wishlist WHERE acquired_at IS NULL")) || !query.next())
        return Error::db(query.lastError().text());
    return Result<qint64>::ok(query.value(0).toLongLong());
}

Result<qint64> WishlistRepository::add(const Wish &wish) {
    const QString title = wish.title.simplified();
    const QString key = BookMatches::titleWords(title).join(QLatin1Char(' '));
    if (key.isEmpty())
        return Error::decode(QStringLiteral("A wish needs a title."));

    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral("INSERT INTO wishlist (title, title_key, author, isbn, note, added_at) "
                                       "VALUES (:title, :key, :author, :isbn, :note, :now)")))
        return Error::db(query.lastError().text());
    // Null strings bind as NULL, and these columns refuse it.
    const auto text = [](const QString &value) { return QStringLiteral("") + value.simplified(); };
    query.bindValue(QStringLiteral(":title"), title);
    query.bindValue(QStringLiteral(":key"), key);
    query.bindValue(QStringLiteral(":author"), text(wish.author));
    query.bindValue(QStringLiteral(":isbn"), text(wish.isbn));
    query.bindValue(QStringLiteral(":note"), text(wish.note));
    query.bindValue(QStringLiteral(":now"), now());
    if (!query.exec()) {
        if (query.lastError().nativeErrorCode() == QLatin1String("2067")) // SQLITE_CONSTRAINT_UNIQUE
            return Error::db(QStringLiteral("%1 is already on the list.").arg(title));
        return Error::db(query.lastError().text());
    }
    return Result<qint64>::ok(query.lastInsertId().toLongLong());
}

Result<void> WishlistRepository::remove(qint64 id) {
    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral("DELETE FROM wishlist WHERE id = :id")))
        return Error::db(query.lastError().text());
    query.bindValue(QStringLiteral(":id"), id);
    if (!query.exec())
        return Error::db(query.lastError().text());
    return VoidResult::ok();
}

Result<void> WishlistRepository::setAcquired(qint64 id, bool acquired) {
    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral("UPDATE wishlist SET acquired_at = :at, "
                                       "not_book_id = CASE WHEN :keep THEN not_book_id "
                                       "ELSE COALESCE(book_id, not_book_id) END, "
                                       "book_id = CASE WHEN :keep2 THEN book_id END WHERE id = :id")))
        return Error::db(query.lastError().text());
    query.bindValue(QStringLiteral(":id"), id);
    query.bindValue(QStringLiteral(":at"), acquired ? QVariant(now()) : QVariant());
    query.bindValue(QStringLiteral(":keep"), acquired);
    query.bindValue(QStringLiteral(":keep2"), acquired);
    if (!query.exec())
        return Error::db(query.lastError().text());
    return VoidResult::ok();
}

Result<int> WishlistRepository::reconcile() {
    const Result<QList<Wish>> wishes = list();
    if (wishes.isErr())
        return wishes.error();
    // Most of the time there is nothing to look for, and the library is not read.
    if (wishes.value().isEmpty() || wishes.value().first().acquired)
        return Result<int>::ok(0);

    BookRepository repository(m_db);
    const Result<QList<Book>> books = repository.list(LibraryFilter::all(), BookSort::Title);
    if (books.isErr())
        return books.error();

    QHash<qint64, QString> isbns;
    {
        QSqlQuery query(m_db);
        if (!query.exec(QStringLiteral("SELECT id, isbn13 FROM books WHERE COALESCE(isbn13, '') != ''")))
            return Error::db(query.lastError().text());
        while (query.next())
            isbns.insert(query.value(0).toLongLong(), query.value(1).toString());
    }

    int found = 0;
    QSqlQuery update(m_db);
    if (!update.prepare(QStringLiteral("UPDATE wishlist SET book_id = :book, acquired_at = :now WHERE id = :id")))
        return Error::db(update.lastError().text());
    for (const Wish &wish : wishes.value()) {
        if (wish.acquired)
            break; // wanted ones come first
        for (const Book &book : books.value()) {
            if (book.id == wish.notBookId || !matches(wish, book, isbns.value(book.id)))
                continue;
            update.bindValue(QStringLiteral(":book"), book.id);
            update.bindValue(QStringLiteral(":now"), now());
            update.bindValue(QStringLiteral(":id"), wish.id);
            if (!update.exec())
                return Error::db(update.lastError().text());
            ++found;
            break;
        }
    }
    return Result<int>::ok(found);
}
