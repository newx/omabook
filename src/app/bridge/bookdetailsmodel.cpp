#include "bookdetailsmodel.h"

#include "core/db/database.h"
#include "core/import/covers.h"
#include "core/repo/bookrepository.h"
#include "core/repo/shelfrepository.h"
#include "core/repo/taxonomy.h"

#include <QFileInfo>

namespace {

QString key(const char *name) { return QString::fromLatin1(name); }

QStringList splitAuthors(const QString &text) {
    QStringList authors;
    // A semicolon, because "Tolkien, J. R. R." is one author.
    for (const QString &part : text.split(QLatin1Char(';'))) {
        if (!part.trimmed().isEmpty())
            authors.append(part.simplified());
    }
    return authors;
}

} // namespace

BookDetailsModel::BookDetailsModel(QObject *parent) : QObject(parent) { }

void BookDetailsModel::load(qint64 bookId) {
    m_bookId = bookId;
    m_book.clear();
    m_tags.clear();
    m_shelves.clear();
    m_allShelves.clear();

    QSqlDatabase &db = Database::forCurrentThread().connection();
    const BookRepository books(db);
    const Result<std::optional<BookDetails>> found = books.details(bookId);
    if (found.isErr()) {
        qWarning("could not read book %lld: %s", bookId, qUtf8Printable(found.error().message));
        setError(found.error().message);
        emit changed();
        return;
    }
    if (!found.value().has_value()) {
        m_bookId = 0;
        emit changed();
        return;
    }

    const BookDetails &details = *found.value();
    const Book &book = details.book;
    const Result<bool> queued = books.isQueued(bookId);
    m_book = {
        { key("title"), book.title },
        { key("authors"), book.authors.join(QStringLiteral("; ")) },
        { key("description"), book.description },
        { key("publisher"), details.publisher },
        { key("published"), details.publishedDate },
        { key("language"), details.language },
        { key("isbn"), details.isbn13 },
        { key("series"), details.series },
        { key("series_index"), details.seriesIndex.has_value() ? QString::number(*details.seriesIndex) : QString() },
        { key("pages"), details.pageCount },
        { key("rating"), details.rating },
        { key("format"), toString(book.format) },
        { key("path"), book.sourcePath },
        { key("file_exists"), QFileInfo::exists(book.readablePath()) },
        { key("size"), book.fileSize },
        { key("cover"), book.coverPath.isEmpty() ? QString() : toFileUrl(book.coverPath) },
        { key("category"), details.categoryName },
        { key("status"), toString(book.status) },
        { key("progress"), book.progress },
        { key("favorite"), book.isFavorite },
        { key("queued"), queued.isOk() && queued.value() },
        { key("archived"), details.isArchived },
        { key("added"), book.addedAt.left(10) },
        { key("started"), details.startedAt.left(10) },
        { key("completed"), details.completedAt.left(10) },
        { key("text_quality"), book.textQuality.has_value() ? toString(*book.textQuality) : QString() },
    };

    const TagRepository tags(db);
    const Result<QList<TaxonomyEntry>> own = tags.forBook(bookId);
    if (own.isOk()) {
        for (const TaxonomyEntry &tag : own.value())
            m_tags.append(QVariantMap { { key("id"), tag.id }, { key("name"), tag.name } });
    }
    const Result<QStringList> tagNames = tags.names();
    m_allTags = tagNames.isOk() ? tagNames.value() : QStringList();
    const ShelfRepository shelves(db);
    const Result<QList<Shelf>> holding = shelves.forBook(bookId);
    if (holding.isOk()) {
        for (const Shelf &shelf : holding.value())
            m_shelves.append(QVariantMap { { key("id"), shelf.id }, { key("name"), shelf.name } });
    }
    const Result<QList<Shelf>> everyShelf = shelves.list();
    if (everyShelf.isOk()) {
        for (const Shelf &shelf : everyShelf.value()) {
            if (!shelf.isSmart())
                m_allShelves.append(shelf.name);
        }
    }
    const Result<QStringList> categoryNames = CategoryRepository(db).names();
    m_allCategories = categoryNames.isOk() ? categoryNames.value() : QStringList();

    emit changed();
}

bool BookDetailsModel::save(const QVariantMap &fields) {
    BookEdit edit;
    edit.title = fields.value(key("title")).toString();
    edit.authors = splitAuthors(fields.value(key("authors")).toString());
    edit.description = fields.value(key("description")).toString();
    edit.publisher = fields.value(key("publisher")).toString();
    edit.publishedDate = fields.value(key("published")).toString();
    edit.language = fields.value(key("language")).toString();
    edit.isbn13 = fields.value(key("isbn")).toString();
    edit.series = fields.value(key("series")).toString();

    const QString index = fields.value(key("series_index")).toString().trimmed();
    if (!index.isEmpty()) {
        bool ok = false;
        const double number = index.toDouble(&ok);
        if (!ok) {
            setError(QStringLiteral("The place in the series has to be a number."));
            return false;
        }
        edit.seriesIndex = number;
    }

    const Result<void> saved =
        BookRepository(Database::forCurrentThread().connection()).updateDetails(m_bookId, edit);
    finish(saved.isErr() ? saved.error().message : QString());
    return saved.isOk();
}

void BookDetailsModel::setCategory(const QString &name) {
    CategoryRepository categories(Database::forCurrentThread().connection());
    qint64 id = 0;
    if (!name.trimmed().isEmpty()) {
        const Result<qint64> ensured = categories.ensure(name);
        if (ensured.isErr()) {
            finish(ensured.error().message);
            return;
        }
        id = ensured.value();
    }
    const Result<void> assigned = categories.assign(m_bookId, id);
    finish(assigned.isErr() ? assigned.error().message : QString());
}

void BookDetailsModel::addTag(const QString &name) {
    if (name.trimmed().isEmpty())
        return;

    TagRepository tags(Database::forCurrentThread().connection());
    const Result<qint64> id = tags.ensure(name);
    if (id.isErr()) {
        finish(id.error().message);
        return;
    }
    const Result<void> attached = tags.attach(m_bookId, id.value(), QStringLiteral("manual"));
    finish(attached.isErr() ? attached.error().message : QString());
}

void BookDetailsModel::removeTag(qint64 tagId) {
    const Result<void> detached =
        TagRepository(Database::forCurrentThread().connection()).detach(m_bookId, tagId);
    finish(detached.isErr() ? detached.error().message : QString());
}

void BookDetailsModel::addToShelf(const QString &name) {
    const QString wanted = name.simplified();
    if (wanted.isEmpty())
        return;

    ShelfRepository shelves(Database::forCurrentThread().connection());
    const Result<QList<Shelf>> all = shelves.list();
    if (all.isErr()) {
        finish(all.error().message);
        return;
    }
    qint64 id = 0;
    for (const Shelf &shelf : all.value()) {
        if (shelf.name.compare(wanted, Qt::CaseInsensitive) == 0)
            id = shelf.id;
    }
    if (id == 0) {
        const Result<qint64> created = shelves.create(wanted, std::nullopt);
        if (created.isErr()) {
            finish(created.error().message);
            return;
        }
        id = created.value();
    }
    const Result<void> added = shelves.addBook(id, m_bookId);
    finish(added.isErr() ? added.error().message : QString());
}

void BookDetailsModel::removeFromShelf(qint64 shelfId) {
    const Result<void> removed =
        ShelfRepository(Database::forCurrentThread().connection()).removeBook(shelfId, m_bookId);
    finish(removed.isErr() ? removed.error().message : QString());
}

void BookDetailsModel::setRating(int rating) {
    const Result<void> set =
        BookRepository(Database::forCurrentThread().connection()).setRating(m_bookId, rating);
    finish(set.isErr() ? set.error().message : QString());
}

void BookDetailsModel::setStatus(const QString &status) {
    const Result<BookStatus> parsed = fromString<BookStatus>(status);
    if (parsed.isErr()) {
        finish(parsed.error().message);
        return;
    }
    const Result<void> set =
        BookRepository(Database::forCurrentThread().connection()).setStatus(m_bookId, parsed.value());
    finish(set.isErr() ? set.error().message : QString());
}

void BookDetailsModel::setArchived(bool archived) {
    const Result<void> set =
        BookRepository(Database::forCurrentThread().connection()).setArchived(m_bookId, archived);
    finish(set.isErr() ? set.error().message : QString());
}

void BookDetailsModel::finish(const QString &error) {
    setError(error);
    reload();
    emit libraryChanged();
}

void BookDetailsModel::setError(const QString &error) {
    if (m_error == error)
        return;

    m_error = error;
    emit errorChanged();
}
