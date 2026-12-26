#include "sidebarmodel.h"

#include "core/db/database.h"
#include "core/repo/bookrepository.h"
#include "core/repo/shelfrepository.h"
#include "core/repo/taxonomy.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

// [{"id":N,"name":"...","count":N}]. Built with QJsonDocument rather than
// string concatenation, which would need an escaper of its own.
QString toJson(const QList<TaxonomyEntry> &entries) {
    QJsonArray items;
    for (const TaxonomyEntry &entry : entries) {
        QJsonObject item;
        item.insert(QStringLiteral("id"), entry.id);
        item.insert(QStringLiteral("name"), entry.name);
        item.insert(QStringLiteral("count"), entry.bookCount);
        items.append(item);
    }
    return QString::fromUtf8(QJsonDocument(items).toJson(QJsonDocument::Compact));
}

QString toJson(const QList<Shelf> &shelves) {
    QJsonArray items;
    for (const Shelf &shelf : shelves) {
        items.append(QJsonObject {
            { QStringLiteral("id"), shelf.id },
            { QStringLiteral("name"), shelf.name },
            { QStringLiteral("count"), shelf.bookCount },
            { QStringLiteral("smart"), shelf.isSmart() },
        });
    }
    return QString::fromUtf8(QJsonDocument(items).toJson(QJsonDocument::Compact));
}

} // namespace

SidebarModel::SidebarModel(QObject *parent) : QObject(parent) { }

void SidebarModel::reload() {
    QSqlDatabase &db = Database::forCurrentThread().connection();

    const Result<FilterCounts> counts = BookRepository(db).counts();
    if (counts.isErr()) {
        qWarning("could not read library counts: %s", qUtf8Printable(counts.error().message));
        return;
    }

    // Categories and tags default to empty on their own failure rather than
    // aborting the whole reload -- the fixed-view counts above are the more
    // important half of the sidebar.
    const Result<QList<TaxonomyEntry>> categories = CategoryRepository(db).listWithCounts();
    const Result<QList<TaxonomyEntry>> tags = TagRepository(db).listWithCounts();

    setCountAll(static_cast<int>(counts.value().all));
    setCountFavorites(static_cast<int>(counts.value().favorites));
    setCountReading(static_cast<int>(counts.value().reading));
    setCountQueue(static_cast<int>(counts.value().queue));
    setCountCompleted(static_cast<int>(counts.value().completed));
    const int archived = static_cast<int>(counts.value().archived);
    if (m_countArchived != archived) {
        m_countArchived = archived;
        emit countArchivedChanged();
    }
    setCategoriesJson(categories.isOk() ? toJson(categories.value()) : QStringLiteral("[]"));
    const Result<QList<Shelf>> shelves = ShelfRepository(db).list();
    if (shelves.isErr())
        qWarning("could not read shelves: %s", qUtf8Printable(shelves.error().message));
    const QString shelvesJson = shelves.isOk() ? toJson(shelves.value()) : QStringLiteral("[]");
    if (m_shelvesJson != shelvesJson) {
        m_shelvesJson = shelvesJson;
        emit shelvesJsonChanged();
    }
    setTagsJson(tags.isOk() ? toJson(tags.value()) : QStringLiteral("[]"));
}

namespace {

qint64 idAfter(const QString &filter, const QString &prefix) {
    return filter.startsWith(prefix) ? filter.mid(prefix.size()).toLongLong() : 0;
}

QString messageOf(const Result<void> &result) {
    return result.isErr() ? result.error().message : QString();
}

} // namespace

QString SidebarModel::renameEntry(const QString &filter, const QString &name) {
    QSqlDatabase &db = Database::forCurrentThread().connection();
    if (const qint64 id = idAfter(filter, QStringLiteral("category:")))
        return messageOf(CategoryRepository(db).rename(id, name));
    if (const qint64 id = idAfter(filter, QStringLiteral("tag:")))
        return messageOf(TagRepository(db).rename(id, name));
    return QStringLiteral("That cannot be renamed.");
}

QString SidebarModel::removeEntry(const QString &filter) {
    QSqlDatabase &db = Database::forCurrentThread().connection();
    if (const qint64 id = idAfter(filter, QStringLiteral("category:")))
        return messageOf(CategoryRepository(db).remove(id));
    if (const qint64 id = idAfter(filter, QStringLiteral("tag:")))
        return messageOf(TagRepository(db).remove(id));
    if (const qint64 id = idAfter(filter, QStringLiteral("shelf:")))
        return messageOf(ShelfRepository(db).remove(id));
    return QStringLiteral("That cannot be deleted.");
}

QString SidebarModel::assignBook(const QString &filter, qint64 bookId) {
    QSqlDatabase &db = Database::forCurrentThread().connection();
    if (const qint64 id = idAfter(filter, QStringLiteral("category:")))
        return messageOf(CategoryRepository(db).assign(bookId, id));
    if (const qint64 id = idAfter(filter, QStringLiteral("tag:")))
        return messageOf(TagRepository(db).attach(bookId, id, QStringLiteral("manual")));
    if (const qint64 id = idAfter(filter, QStringLiteral("shelf:")))
        return messageOf(ShelfRepository(db).addBook(id, bookId));
    return QStringLiteral("A book cannot be dropped there.");
}

QVariantMap SidebarModel::shelf(qint64 id) const {
    const auto found = ShelfRepository(Database::forCurrentThread().connection()).find(id);
    if (found.isErr() || !found.value().has_value())
        return { { QStringLiteral("name"), QString() }, { QStringLiteral("smart"), false },
                 { QStringLiteral("rule"), QVariantMap() } };
    const Shelf &shelf = *found.value();
    const QVariantMap rule = shelf.isSmart()
        ? QJsonDocument::fromJson(shelf.rule->toJson().toUtf8()).object().toVariantMap() : QVariantMap();
    return { { QStringLiteral("name"), shelf.name }, { QStringLiteral("smart"), shelf.isSmart() },
             { QStringLiteral("rule"), rule } };
}

QVariantMap SidebarModel::saveShelf(qint64 id, const QString &name, bool smart, const QVariantMap &rule) {
    const auto answer = [](qint64 shelfId, const QString &error) {
        return QVariantMap { { QStringLiteral("id"), shelfId }, { QStringLiteral("error"), error } };
    };

    std::optional<ShelfRule> parsed;
    if (smart) {
        const Result<ShelfRule> read = ShelfRule::fromJson(
            QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(rule)).toJson()));
        if (read.isErr())
            return answer(0, read.error().message);
        parsed = read.value();
    }

    ShelfRepository shelves(Database::forCurrentThread().connection());
    if (id > 0)
        return answer(id, messageOf(shelves.update(id, name, parsed)));
    const Result<qint64> created = shelves.create(name, parsed);
    return created.isErr() ? answer(0, created.error().message) : answer(created.value(), QString());
}

void SidebarModel::setCountAll(int count) {
    if (m_countAll == count)
        return;

    m_countAll = count;
    emit countAllChanged();
}

void SidebarModel::setCountFavorites(int count) {
    if (m_countFavorites == count)
        return;

    m_countFavorites = count;
    emit countFavoritesChanged();
}

void SidebarModel::setCountReading(int count) {
    if (m_countReading == count)
        return;

    m_countReading = count;
    emit countReadingChanged();
}

void SidebarModel::setCountQueue(int count) {
    if (m_countQueue == count)
        return;

    m_countQueue = count;
    emit countQueueChanged();
}

void SidebarModel::setCountCompleted(int count) {
    if (m_countCompleted == count)
        return;

    m_countCompleted = count;
    emit countCompletedChanged();
}

void SidebarModel::setCategoriesJson(const QString &json) {
    if (m_categoriesJson == json)
        return;

    m_categoriesJson = json;
    emit categoriesJsonChanged();
}

void SidebarModel::setTagsJson(const QString &json) {
    if (m_tagsJson == json)
        return;

    m_tagsJson = json;
    emit tagsJsonChanged();
}
