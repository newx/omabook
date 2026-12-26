#include "deviceservice.h"

#include "core/repo/bookrepository.h"
#include "core/repo/shelfrepository.h"
#include "core/repo/taxonomy.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <QXmlStreamWriter>

#include <algorithm>

const QString DeviceService::kUser = QStringLiteral("omabook");

namespace {

constexpr int kPageSize = 50;
const QString kAtom = QStringLiteral("http://www.w3.org/2005/Atom");
const QString kNavigation = QStringLiteral("application/atom+xml;profile=opds-catalog;kind=navigation");
const QString kAcquisition = QStringLiteral("application/atom+xml;profile=opds-catalog;kind=acquisition");

QString nowIso() {
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
}

QString mimeOf(BookFormat format) {
    switch (format) {
    case BookFormat::Epub: return QStringLiteral("application/epub+zip");
    case BookFormat::Pdf: return QStringLiteral("application/pdf");
    case BookFormat::Mobi: return QStringLiteral("application/x-mobipocket-ebook");
    case BookFormat::Azw3: return QStringLiteral("application/vnd.amazon.ebook");
    case BookFormat::Cbz: return QStringLiteral("application/vnd.comicbook+zip");
    }
    Q_UNREACHABLE_RETURN(QString());
}

// XML 1.0 has no way to write most control characters, and a title out of a
// broken file can hold one. A single one makes the whole catalogue unreadable.
QString clean(const QString &text) {
    QString kept;
    kept.reserve(text.size());
    for (const QChar &c : text) {
        if (c.unicode() >= 0x20 ? (c.unicode() != 0xFFFE && c.unicode() != 0xFFFF)
                                : (c == QLatin1Char('\n') || c == QLatin1Char('\t')))
            kept.append(c);
    }
    return kept;
}

HttpResponse json(int status, const QJsonObject &object) {
    HttpResponse response;
    response.status = status;
    response.contentType = QByteArrayLiteral("application/json");
    response.body = QJsonDocument(object).toJson(QJsonDocument::Compact);
    return response;
}

HttpResponse failed(const Error &error) {
    qWarning("device sync: %s", qUtf8Printable(error.message));
    return HttpResponse::text(500, QStringLiteral("The library could not be read."));
}

class Feed {
public:
    Feed(const QString &id, const QString &title, const QString &selfHref, const QString &kind) : m_xml(&m_body) {
        m_xml.writeStartDocument();
        m_xml.writeDefaultNamespace(kAtom);
        m_xml.writeStartElement(kAtom, QStringLiteral("feed"));
        m_xml.writeTextElement(kAtom, QStringLiteral("id"), QStringLiteral("urn:omabook:") + id);
        m_xml.writeTextElement(kAtom, QStringLiteral("title"), clean(title));
        m_xml.writeTextElement(kAtom, QStringLiteral("updated"), nowIso());
        link(QStringLiteral("self"), selfHref, kind);
        link(QStringLiteral("start"), QStringLiteral("/opds"), kNavigation);
        link(QStringLiteral("search"), QStringLiteral("/opds/search.xml"),
             QStringLiteral("application/opensearchdescription+xml"));
    }

    void link(const QString &rel, const QString &href, const QString &type) {
        m_xml.writeEmptyElement(kAtom, QStringLiteral("link"));
        m_xml.writeAttribute(QStringLiteral("rel"), rel);
        m_xml.writeAttribute(QStringLiteral("href"), href);
        m_xml.writeAttribute(QStringLiteral("type"), type);
    }

    void place(const QString &title, const QString &href, const QString &kind, qint64 count = -1) {
        m_xml.writeStartElement(kAtom, QStringLiteral("entry"));
        m_xml.writeTextElement(kAtom, QStringLiteral("id"), QStringLiteral("urn:omabook:") + href);
        m_xml.writeTextElement(kAtom, QStringLiteral("title"), clean(title));
        m_xml.writeTextElement(kAtom, QStringLiteral("updated"), nowIso());
        if (count >= 0)
            m_xml.writeTextElement(kAtom, QStringLiteral("content"),
                                   count == 1 ? QStringLiteral("1 book") : QStringLiteral("%1 books").arg(count));
        link(QStringLiteral("subsection"), href, kind);
        m_xml.writeEndElement();
    }

    void book(const Book &book) {
        const QString base = QStringLiteral("/opds/book/%1/").arg(book.id);
        m_xml.writeStartElement(kAtom, QStringLiteral("entry"));
        m_xml.writeTextElement(kAtom, QStringLiteral("id"), QStringLiteral("urn:omabook:book:%1").arg(book.id));
        m_xml.writeTextElement(kAtom, QStringLiteral("title"), clean(book.title));
        m_xml.writeTextElement(kAtom, QStringLiteral("updated"), book.addedAt);
        for (const QString &author : book.authors) {
            m_xml.writeStartElement(kAtom, QStringLiteral("author"));
            m_xml.writeTextElement(kAtom, QStringLiteral("name"), clean(author));
            m_xml.writeEndElement();
        }
        if (!book.description.isEmpty())
            m_xml.writeTextElement(kAtom, QStringLiteral("summary"), clean(book.description));
        if (!book.coverPath.isEmpty()) {
            link(QStringLiteral("http://opds-spec.org/image"), base + QStringLiteral("cover"),
                 QStringLiteral("image/jpeg"));
            link(QStringLiteral("http://opds-spec.org/image/thumbnail"), base + QStringLiteral("cover"),
                 QStringLiteral("image/jpeg"));
        }
        link(QStringLiteral("http://opds-spec.org/acquisition"), base + QStringLiteral("file"), mimeOf(book.format));
        m_xml.writeEndElement();
    }

    HttpResponse response(const QString &kind) {
        m_xml.writeEndElement();
        m_xml.writeEndDocument();
        HttpResponse out;
        out.contentType = kind.toLatin1() + "; charset=utf-8";
        out.body = m_body;
        return out;
    }

private:
    QByteArray m_body;
    QXmlStreamWriter m_xml;
};

} // namespace

QString DeviceService::documentDigest(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QString();

    // The first offset is KOReader's 1024 << -2, which its Lua makes zero.
    QCryptographicHash hash(QCryptographicHash::Md5);
    for (int i = -1; i <= 10; ++i) {
        const qint64 offset = i < 0 ? 0 : qint64(1024) << (2 * i);
        if (offset >= file.size() || !file.seek(offset))
            break;
        hash.addData(file.read(1024));
    }
    return QString::fromLatin1(hash.result().toHex());
}

QString DeviceService::makePassword() {
    const QString letters = QStringLiteral("abcdefghjkmnpqrstuvwxyz23456789");
    QString password;
    for (int i = 0; i < 12; ++i)
        password.append(letters.at(QRandomGenerator::system()->bounded(int(letters.size()))));
    return password;
}

bool DeviceService::isAuthorised(const HttpRequest &request) const {
    // An empty password would let everybody in.
    if (m_password.isEmpty())
        return false;

    const QByteArray basic = request.headers.value("authorization");
    if (basic.toLower().startsWith("basic "))
        return QByteArray::fromBase64(basic.mid(6).trimmed()) == (kUser + QLatin1Char(':') + m_password).toUtf8();

    // KOReader sends the MD5 of the password, never the password.
    const QByteArray expected =
        QCryptographicHash::hash(m_password.toUtf8(), QCryptographicHash::Md5).toHex();
    return request.headers.value("x-auth-user") == kUser.toUtf8()
        && request.headers.value("x-auth-key").toLower() == expected;
}

HttpResponse DeviceService::handle(const HttpRequest &request) {
    m_movedProgress = false;
    const bool reading = request.method == "GET" || request.method == "HEAD";

    // Answered before anything else, because KOReader offers it to someone who
    // has no account yet. 402 is what it takes for "no".
    if (request.path == QLatin1String("/users/create"))
        return json(402, { { QStringLiteral("message"),
                             QStringLiteral("Log in with the name and password shown in omabook's settings.") } });

    const bool isSync = request.path.startsWith(QLatin1String("/users/"))
        || request.path.startsWith(QLatin1String("/syncs/"));
    if (!isAuthorised(request)) {
        if (isSync)
            return json(401, { { QStringLiteral("message"), QStringLiteral("Wrong name or password.") } });
        HttpResponse refused = HttpResponse::text(401, QStringLiteral("Wrong name or password."));
        refused.headers.append({ QByteArrayLiteral("WWW-Authenticate"), QByteArrayLiteral("Basic realm=\"omabook\"") });
        return refused;
    }

    if (request.path == QLatin1String("/syncs/progress") && request.method == "PUT")
        return putProgress(request);
    if (!reading)
        return HttpResponse::text(405, QStringLiteral("Not possible."));
    if (request.path == QLatin1String("/users/auth"))
        return json(200, { { QStringLiteral("authorized"), QStringLiteral("OK") } });
    if (request.path.startsWith(QLatin1String("/syncs/progress/")))
        return getProgress(request.path.mid(16));

    if (request.path == QLatin1String("/opds") || request.path == QLatin1String("/opds/"))
        return root();
    if (request.path == QLatin1String("/opds/search.xml"))
        return searchDescription();
    if (request.path == QLatin1String("/opds/books"))
        return list(request);
    if (request.path == QLatin1String("/opds/shelves") || request.path == QLatin1String("/opds/categories"))
        return section(request.path.mid(6));

    static const QRegularExpression book(QStringLiteral("^/opds/book/(\\d+)/(file|cover)$"));
    const QRegularExpressionMatch match = book.match(request.path);
    if (match.hasMatch()) {
        const qint64 id = match.captured(1).toLongLong();
        return match.captured(2) == QLatin1String("file") ? bookFile(id) : cover(id);
    }
    return HttpResponse::text(404, QStringLiteral("There is nothing here."));
}

HttpResponse DeviceService::root() const {
    const Result<FilterCounts> counts = BookRepository(m_db).counts();
    if (counts.isErr())
        return failed(counts.error());

    Feed feed(QStringLiteral("root"), QStringLiteral("omabook"), QStringLiteral("/opds"), kNavigation);
    const QString books = QStringLiteral("/opds/books?filter=");
    feed.place(QStringLiteral("All books"), books + QStringLiteral("all"), kAcquisition, counts.value().all);
    feed.place(QStringLiteral("Reading queue"), books + QStringLiteral("queue"), kAcquisition, counts.value().queue);
    feed.place(QStringLiteral("Reading"), books + QStringLiteral("reading"), kAcquisition, counts.value().reading);
    feed.place(QStringLiteral("Favorites"), books + QStringLiteral("favorites"), kAcquisition,
               counts.value().favorites);
    feed.place(QStringLiteral("Shelves"), QStringLiteral("/opds/shelves"), kNavigation);
    feed.place(QStringLiteral("Categories"), QStringLiteral("/opds/categories"), kNavigation);
    return feed.response(kNavigation);
}

HttpResponse DeviceService::section(const QString &kind) const {
    const bool shelves = kind == QLatin1String("shelves");
    Feed feed(kind, shelves ? QStringLiteral("Shelves") : QStringLiteral("Categories"),
              QStringLiteral("/opds/") + kind, kNavigation);
    if (shelves) {
        const Result<QList<Shelf>> all = ShelfRepository(m_db).list();
        if (all.isErr())
            return failed(all.error());
        for (const Shelf &shelf : all.value())
            feed.place(shelf.name, QStringLiteral("/opds/books?filter=shelf:%1").arg(shelf.id), kAcquisition,
                       shelf.bookCount);
    } else {
        const Result<QList<TaxonomyEntry>> all = CategoryRepository(m_db).listWithCounts();
        if (all.isErr())
            return failed(all.error());
        for (const TaxonomyEntry &entry : all.value())
            feed.place(entry.name, QStringLiteral("/opds/books?filter=category:%1").arg(entry.id), kAcquisition,
                       entry.bookCount);
    }
    return feed.response(kNavigation);
}

HttpResponse DeviceService::list(const HttpRequest &request) const {
    const QString search =
        request.query.queryItemValue(QStringLiteral("q"), QUrl::FullyDecoded).trimmed();
    const QString filterText = request.query.queryItemValue(QStringLiteral("filter"), QUrl::FullyDecoded);
    const BookRepository repository(m_db);

    QList<Book> books;
    QString title;
    if (!search.isEmpty()) {
        const Result<SearchResult> found = repository.search(search, BookSort::Title);
        if (found.isErr())
            return failed(found.error());
        books = found.value().books;
        title = QStringLiteral("Search: ") + search;
    } else {
        const Result<QList<Book>> found =
            repository.list(LibraryFilter::parse(filterText), BookSort::RecentlyAdded);
        if (found.isErr())
            return failed(found.error());
        books = found.value();
        title = QStringLiteral("Books");
    }

    const qsizetype start = std::max(0, request.query.queryItemValue(QStringLiteral("start")).toInt());
    const auto href = [&](qsizetype from) {
        QUrlQuery query;
        if (!search.isEmpty())
            query.addQueryItem(QStringLiteral("q"), QString::fromLatin1(QUrl::toPercentEncoding(search)));
        else
            query.addQueryItem(QStringLiteral("filter"), QString::fromLatin1(QUrl::toPercentEncoding(filterText)));
        query.addQueryItem(QStringLiteral("start"), QString::number(from));
        return QStringLiteral("/opds/books?") + query.toString(QUrl::FullyEncoded);
    };

    Feed feed(href(start), title, href(start), kAcquisition);
    if (start + kPageSize < books.size())
        feed.link(QStringLiteral("next"), href(start + kPageSize), kAcquisition);
    if (start > 0)
        feed.link(QStringLiteral("previous"), href(std::max<qsizetype>(0, start - kPageSize)), kAcquisition);
    for (const Book &book : books.mid(start, kPageSize))
        feed.book(book);
    return feed.response(kAcquisition);
}

HttpResponse DeviceService::searchDescription() const {
    HttpResponse response;
    response.contentType = QByteArrayLiteral("application/opensearchdescription+xml");
    response.body = QByteArrayLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<OpenSearchDescription xmlns=\"http://a9.com/-/spec/opensearch/1.1/\">"
        "<ShortName>omabook</ShortName><Description>Search the library</Description>"
        "<Url type=\"application/atom+xml;profile=opds-catalog;kind=acquisition\" "
        "template=\"/opds/books?q={searchTerms}\"/></OpenSearchDescription>");
    return response;
}

HttpResponse DeviceService::bookFile(qint64 bookId) const {
    const Result<std::optional<Book>> found = BookRepository(m_db).find(bookId);
    if (found.isErr())
        return failed(found.error());
    if (!found.value().has_value())
        return HttpResponse::text(404, QStringLiteral("There is no such book."));

    // The file as it was imported, not the converted copy: its digest is what
    // ties the device's progress back to this book.
    const Book &book = *found.value();
    HttpResponse response;
    response.contentType = mimeOf(book.format).toLatin1();
    response.filePath = book.sourcePath;
    response.headers.append({ QByteArrayLiteral("Content-Disposition"),
                              "attachment; filename*=UTF-8''"
                                  + QUrl::toPercentEncoding(QFileInfo(book.sourcePath).fileName()) });
    return response;
}

HttpResponse DeviceService::cover(qint64 bookId) const {
    const Result<std::optional<Book>> found = BookRepository(m_db).find(bookId);
    if (found.isErr())
        return failed(found.error());
    if (!found.value().has_value() || found.value()->coverPath.isEmpty())
        return HttpResponse::text(404, QStringLiteral("There is no cover."));
    HttpResponse response;
    response.contentType = QByteArrayLiteral("image/jpeg");
    response.filePath = found.value()->coverPath;
    return response;
}

Result<qint64> DeviceService::bookFor(const QString &document) {
    const auto lookUp = [&]() -> Result<qint64> {
        QSqlQuery query(m_db);
        if (!query.prepare(QStringLiteral("SELECT id FROM books WHERE koreader_digest = :digest")))
            return Error::db(query.lastError().text());
        query.bindValue(QStringLiteral(":digest"), document);
        if (!query.exec())
            return Error::db(query.lastError().text());
        return Result<qint64>::ok(query.next() ? query.value(0).toLongLong() : 0);
    };
    const Result<qint64> known = lookUp();
    if (known.isErr() || known.value() > 0)
        return known;

    // Twelve kilobytes a book, and only for books not looked at before.
    QList<QPair<qint64, QString>> unread;
    {
        QSqlQuery query(m_db);
        if (!query.exec(QStringLiteral("SELECT id, source_path FROM books WHERE koreader_digest IS NULL")))
            return Error::db(query.lastError().text());
        while (query.next())
            unread.append({ query.value(0).toLongLong(), query.value(1).toString() });
    }
    if (unread.isEmpty())
        return known;
    {
        QSqlQuery query(m_db);
        if (!query.prepare(QStringLiteral("UPDATE books SET koreader_digest = :digest WHERE id = :id")))
            return Error::db(query.lastError().text());
        for (const auto &[id, path] : std::as_const(unread)) {
            const QString digest = documentDigest(path);
            if (digest.isEmpty())
                continue; // missing now, perhaps on a drive that comes back
            query.bindValue(QStringLiteral(":digest"), digest);
            query.bindValue(QStringLiteral(":id"), id);
            if (!query.exec())
                return Error::db(query.lastError().text());
        }
    }
    return lookUp();
}

HttpResponse DeviceService::putProgress(const HttpRequest &request) {
    const QJsonObject sent = QJsonDocument::fromJson(request.body).object();
    const QString document = sent.value(QStringLiteral("document")).toString();
    const QJsonValue percentage = sent.value(QStringLiteral("percentage"));
    if (document.isEmpty() || !percentage.isDouble())
        return json(400, { { QStringLiteral("message"), QStringLiteral("A document and a percentage are needed.") } });
    const double fraction = std::clamp(percentage.toDouble(), 0.0, 1.0);

    const Result<qint64> bookId = bookFor(document);
    if (bookId.isErr())
        return failed(bookId.error());
    if (bookId.value() > 0) {
        // No position: KOReader's pointer is not one the reader here can use,
        // and it opens at the fraction instead.
        const Result<void> saved =
            BookRepository(m_db).saveProgress(bookId.value(), QStringLiteral(""), fraction);
        if (saved.isErr())
            return failed(saved.error());
        m_movedProgress = true;
    }

    const QDateTime now = QDateTime::currentDateTimeUtc();
    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral(
            "INSERT INTO device_progress (document, progress, percentage, device, device_id, updated_at) "
            "VALUES (:document, :progress, :percentage, :device, :deviceId, :now) "
            "ON CONFLICT(document) DO UPDATE SET progress = excluded.progress, "
            "percentage = excluded.percentage, device = excluded.device, device_id = excluded.device_id, "
            "updated_at = excluded.updated_at")))
        return failed(Error::db(query.lastError().text()));
    const auto text = [&](const char *key) {
        // A page number, for a PDF.
        const QVariant value = sent.value(QLatin1String(key)).toVariant();
        return QStringLiteral("") + value.toString();
    };
    query.bindValue(QStringLiteral(":document"), document);
    query.bindValue(QStringLiteral(":progress"), text("progress"));
    query.bindValue(QStringLiteral(":percentage"), fraction);
    query.bindValue(QStringLiteral(":device"), text("device"));
    query.bindValue(QStringLiteral(":deviceId"), text("device_id"));
    query.bindValue(QStringLiteral(":now"), now.toString(Qt::ISODate));
    if (!query.exec())
        return failed(Error::db(query.lastError().text()));
    return json(200, { { QStringLiteral("document"), document },
                       { QStringLiteral("timestamp"), now.toSecsSinceEpoch() } });
}

HttpResponse DeviceService::getProgress(const QString &document) {
    QJsonObject answer;
    QDateTime at;
    {
        QSqlQuery query(m_db);
        if (!query.prepare(QStringLiteral("SELECT progress, percentage, device, device_id, updated_at "
                                           "FROM device_progress WHERE document = :document")))
            return failed(Error::db(query.lastError().text()));
        query.bindValue(QStringLiteral(":document"), document);
        if (!query.exec())
            return failed(Error::db(query.lastError().text()));
        if (query.next()) {
            at = QDateTime::fromString(query.value(4).toString(), Qt::ISODate);
            answer = { { QStringLiteral("document"), document },
                       { QStringLiteral("progress"), query.value(0).toString() },
                       { QStringLiteral("percentage"), query.value(1).toDouble() },
                       { QStringLiteral("device"), query.value(2).toString() },
                       { QStringLiteral("device_id"), query.value(3).toString() },
                       { QStringLiteral("timestamp"), at.toSecsSinceEpoch() } };
        }
    }

    const Result<qint64> bookId = bookFor(document);
    if (bookId.isErr())
        return failed(bookId.error());
    if (bookId.value() > 0) {
        QSqlQuery query(m_db);
        if (!query.prepare(QStringLiteral("SELECT fraction, updated_at FROM reading_progress WHERE book_id = :id")))
            return failed(Error::db(query.lastError().text()));
        query.bindValue(QStringLiteral(":id"), bookId.value());
        if (!query.exec())
            return failed(Error::db(query.lastError().text()));
        if (query.next()) {
            const QDateTime here = QDateTime::fromString(query.value(1).toString(), Qt::ISODate);
            // On a tie it was the device that wrote both, and its own pointer
            // is the more exact of the two.
            if (!at.isValid() || here > at) {
                // An empty progress is KOReader's cue to go by the percentage.
                answer = { { QStringLiteral("document"), document },
                           { QStringLiteral("progress"), QString() },
                           { QStringLiteral("percentage"), query.value(0).toDouble() },
                           { QStringLiteral("device"), QStringLiteral("omabook") },
                           { QStringLiteral("device_id"), QStringLiteral("omabook") },
                           { QStringLiteral("timestamp"), here.toSecsSinceEpoch() } };
            }
        }
    }
    return json(200, answer);
}
