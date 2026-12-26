#include "wishlistmodel.h"

#include "core/db/database.h"
#include "core/repo/wishlist.h"

#include <QVariantMap>

namespace {

WishlistRepository repository() {
    return WishlistRepository(Database::forCurrentThread().connection());
}

} // namespace

WishlistModel::WishlistModel(QObject *parent) : QObject(parent) {
    reload();
}

void WishlistModel::reload() {
    const Result<int> found = repository().reconcile();
    if (found.isErr())
        qWarning("wishlist: %s", qUtf8Printable(found.error().message));
    read();
}

void WishlistModel::read() {
    const Result<QList<Wish>> wishes = repository().list();
    if (wishes.isErr()) {
        qWarning("wishlist: %s", qUtf8Printable(wishes.error().message));
        return;
    }

    m_wishes.clear();
    m_countWanted = 0;
    for (const Wish &wish : wishes.value()) {
        m_wishes.append(QVariantMap {
            { QStringLiteral("id"), wish.id },
            { QStringLiteral("title"), wish.title },
            { QStringLiteral("author"), wish.author },
            { QStringLiteral("note"), wish.note },
            { QStringLiteral("bookId"), wish.bookId },
            { QStringLiteral("acquired"), wish.acquired },
        });
        if (!wish.acquired)
            ++m_countWanted;
    }
    emit changed();
}

QString WishlistModel::add(const QString &title, const QString &author, const QString &note) {
    Wish wish;
    wish.title = title;
    wish.author = author;
    wish.note = note;
    const Result<qint64> added = repository().add(wish);
    if (added.isErr())
        return added.error().message;
    reload(); // it may be in the library already
    return QString();
}

void WishlistModel::remove(qint64 id) {
    const Result<void> removed = repository().remove(id);
    if (removed.isErr())
        qWarning("wishlist: %s", qUtf8Printable(removed.error().message));
    read();
}

void WishlistModel::setAcquired(qint64 id, bool acquired) {
    const Result<void> set = repository().setAcquired(id, acquired);
    if (set.isErr())
        qWarning("wishlist: %s", qUtf8Printable(set.error().message));
    read();
}
