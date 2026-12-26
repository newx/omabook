#include "onlinemetadata.h"

#include "core/db/database.h"
#include "core/import/covers.h"
#include "core/repo/bookrepository.h"
#include "core/repo/keystore.h"
#include "core/repo/settingsrepository.h"

#include <QCryptographicHash>
#include <QImageReader>
#include <QBuffer>
#include <QNetworkReply>
#include <QTimer>

#include <memory>

namespace {

const QString kEnabledKey = QStringLiteral("online_metadata");
const QString kGoogleKey = QStringLiteral("google_books");
constexpr int kTimeoutMs = 20000;
constexpr int kPauseMs = 1000;
// The same cap as a cover inside a book file (SPEC §5.2).
constexpr qint64 kMaxBytes = 12 * 1024 * 1024;

bool isImage(const QByteArray &bytes) {
    QBuffer buffer;
    buffer.setData(bytes);
    buffer.open(QIODevice::ReadOnly);
    return QImageReader(&buffer).canRead();
}

} // namespace

OnlineMetadata::OnlineMetadata(QObject *parent)
    : QObject(parent),
      m_enabled(SettingsRepository(Database::forCurrentThread().connection())
                    .getOr(kEnabledKey, QString()) == QLatin1String("on")),
      m_hasGoogleKey(!KeyStore().get(kGoogleKey).isEmpty()) { }

void OnlineMetadata::setEnabled(bool enabled) {
    if (m_enabled == enabled)
        return;

    const Result<void> saved = SettingsRepository(Database::forCurrentThread().connection())
                                   .set(kEnabledKey, enabled ? QStringLiteral("on") : QStringLiteral("off"));
    if (saved.isErr()) {
        setStatusLine(saved.error().message);
        return;
    }
    m_enabled = enabled;
    if (!enabled)
        stop();
    emit enabledChanged();
}

QString OnlineMetadata::setGoogleKey(const QString &key) {
    const Result<void> saved = KeyStore().set(kGoogleKey, key);
    if (saved.isErr())
        return saved.error().message;
    m_hasGoogleKey = !key.trimmed().isEmpty();
    emit hasGoogleKeyChanged();
    return QString();
}

QVariantList OnlineMetadata::results() const {
    QVariantList list;
    for (const BookMatch &match : m_matches) {
        list.append(QVariantMap {
            { QStringLiteral("source"), match.source },
            { QStringLiteral("title"), match.title },
            { QStringLiteral("authors"), match.authors.join(QStringLiteral(", ")) },
            { QStringLiteral("published"), match.publishedDate },
            { QStringLiteral("publisher"), match.publisher },
            { QStringLiteral("pages"), match.pageCount },
            { QStringLiteral("thumbnail"), match.thumbnailUrl },
        });
    }
    return list;
}

void OnlineMetadata::get(const QUrl &url, const QByteArray &googleKey,
                         std::function<void(const Result<QByteArray> &)> done) {
    QNetworkRequest request(url);
    // Names the program and nothing about whoever runs it.
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("omabook"));
    request.setTransferTimeout(kTimeoutMs);
    // A header, not the address: addresses end up in logs.
    if (!googleKey.isEmpty())
        request.setRawHeader("X-goog-api-key", googleKey);

    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
        if (received > kMaxBytes)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        reply->deleteLater();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString host = reply->url().host();
        if (code == 429)
            done(Error::net(QStringLiteral("%1 is asking for fewer requests. Try again later.").arg(host)));
        else if (code == 400 || code == 401 || code == 403)
            done(Error::net(QStringLiteral("%1 refused the request. Check the key.").arg(host)));
        else if (reply->error() != QNetworkReply::NoError)
            done(Error::net(QStringLiteral("Could not reach %1: %2").arg(host, reply->errorString())));
        else
            done(Result<QByteArray>::ok(reply->readAll()));
    });
}

void OnlineMetadata::find(const Book &book, const QString &isbn, Found done) {
    const QString author = book.authors.value(0);
    struct Search {
        int waiting = 0;
        QList<BookMatch> google;
        QList<BookMatch> openLibrary;
        QStringList errors;
    };
    auto search = std::make_shared<Search>();
    const auto settle = [search, done] {
        if (--search->waiting > 0)
            return;
        const QList<BookMatch> all = search->google + search->openLibrary;
        // One source failing is not worth interrupting for while the other
        // answered; both failing is.
        done(all, all.isEmpty() ? search->errors.join(QLatin1Char(' ')) : QString());
        for (const QString &error : std::as_const(search->errors))
            qWarning("online metadata: %s", qUtf8Printable(error));
    };

    search->waiting = m_hasGoogleKey ? 2 : 1;
    get(BookMatches::openLibrarySearch(book.title, author, isbn), QByteArray(),
        [search, settle](const Result<QByteArray> &answer) {
            const Result<QList<BookMatch>> parsed = answer.isErr()
                ? Result<QList<BookMatch>>(answer.error()) : BookMatches::parseOpenLibrary(answer.value());
            if (parsed.isOk())
                search->openLibrary = parsed.value();
            else
                search->errors.append(parsed.error().message);
            settle();
        });
    if (!m_hasGoogleKey)
        return;
    get(BookMatches::googleBooksSearch(book.title, author, isbn), KeyStore().get(kGoogleKey).toUtf8(),
        [search, settle](const Result<QByteArray> &answer) {
            const Result<QList<BookMatch>> parsed = answer.isErr()
                ? Result<QList<BookMatch>>(answer.error()) : BookMatches::parseGoogleBooks(answer.value());
            if (parsed.isOk())
                search->google = parsed.value();
            else
                search->errors.append(parsed.error().message);
            settle();
        });
}

void OnlineMetadata::search(qint64 bookId) {
    if (!m_enabled || m_filling)
        return;

    m_bookId = bookId;
    m_matches.clear();
    emit resultsChanged();

    const auto details = BookRepository(Database::forCurrentThread().connection()).details(bookId);
    if (details.isErr() || !details.value().has_value()) {
        setStatusLine(QStringLiteral("That book is no longer in the library."));
        return;
    }

    const Book book = details.value()->book;
    const QString isbn = details.value()->isbn13;
    const int generation = ++m_generation;
    setBusy(true);
    setStatusLine(QStringLiteral("Looking…"));

    const auto show = [this, generation](const QList<BookMatch> &matches, const QString &error) {
        if (generation != m_generation)
            return;
        m_matches = matches;
        setBusy(false);
        setStatusLine(!error.isEmpty() ? error
                      : matches.isEmpty() ? QStringLiteral("Nothing found.") : QString());
        emit resultsChanged();
    };
    find(book, isbn, [this, book, isbn, generation, show](const QList<BookMatch> &matches, const QString &error) {
        // An ISBN names one edition, which may simply not be catalogued, and
        // authors get spelt many ways: ask once more with only the title.
        if (matches.isEmpty() && error.isEmpty() && generation == m_generation) {
            Book titleOnly = book;
            titleOnly.authors.clear();
            find(titleOnly, QString(), show);
            return;
        }
        show(matches, error);
    });
}

void OnlineMetadata::apply(int index, const QString &mode) {
    if (!m_enabled || m_busy || index < 0 || index >= m_matches.size())
        return;

    const qint64 bookId = m_bookId;
    setBusy(true);
    setStatusLine(QStringLiteral("Fetching…"));
    applyMatch(bookId, m_matches.at(index), mode, [this, bookId](const QString &error) {
        setBusy(false);
        setStatusLine(error);
        emit applied(bookId);
    });
}

void OnlineMetadata::applyMatch(qint64 bookId, const BookMatch &match, const QString &mode,
                                std::function<void(const QString &)> done) {
    const auto found = BookRepository(Database::forCurrentThread().connection()).details(bookId);
    if (found.isErr() || !found.value().has_value()) {
        done(QStringLiteral("That book is no longer in the library."));
        return;
    }
    const BookDetails details = *found.value();
    const bool replace = mode == QLatin1String("everything");
    const bool wantsText = mode != QLatin1String("cover");
    const bool wantsCover = mode != QLatin1String("blanks") || details.book.coverPath.isEmpty();

    const auto fetchCover = [this, bookId, match, details, wantsCover, done] {
        if (!wantsCover || match.coverUrl.isEmpty()) {
            done(wantsCover && !details.book.coverPath.isEmpty()
                     ? QStringLiteral("That edition has no cover, so the one here was kept.") : QString());
            return;
        }
        get(match.coverUrl, QByteArray(), [bookId, details, done](const Result<QByteArray> &answer) {
            if (answer.isErr() || !isImage(answer.value())) {
                done(QStringLiteral("The cover could not be fetched."));
                return;
            }
            // A name of its own: covers are otherwise named by the book's hash
            // and never rewritten, which would keep the old one.
            const QString name = details.book.fileHash + QLatin1Char('-')
                + QString::fromLatin1(QCryptographicHash::hash(answer.value(), QCryptographicHash::Sha256)
                                          .toHex().left(12));
            const Result<QString> path = store(name, Cover { answer.value(), QStringLiteral("jpg") });
            const Result<void> saved = path.isErr()
                ? Result<void>(path.error())
                : BookRepository(Database::forCurrentThread().connection()).setCover(bookId, path.value());
            done(saved.isErr() ? saved.error().message : QString());
        });
    };
    if (!wantsText) {
        fetchCover();
        return;
    }

    const auto saveText = [bookId, details, replace, fetchCover, done](const BookMatch &complete) {
        BookRepository books(Database::forCurrentThread().connection());
        Result<void> saved = books.updateDetails(bookId, BookMatches::merged(details, complete, replace));
        if (saved.isOk() && complete.pageCount > 0 && details.pageCount == 0)
            saved = books.setPageCount(bookId, complete.pageCount);
        if (saved.isErr()) {
            done(saved.error().message);
            return;
        }
        fetchCover();
    };
    const bool wantsDescription = replace || details.book.description.trimmed().isEmpty();
    if (!match.description.isEmpty() || match.descriptionUrl.isEmpty() || !wantsDescription) {
        saveText(match);
        return;
    }
    get(match.descriptionUrl, QByteArray(), [match, saveText](const Result<QByteArray> &answer) {
        BookMatch complete = match;
        // Without it the rest is still worth having.
        if (answer.isOk())
            complete.description = BookMatches::parseOpenLibraryDescription(answer.value());
        saveText(complete);
    });
}

void OnlineMetadata::fillLibrary() {
    if (!m_enabled || m_busy)
        return;

    const Result<QList<Book>> books = BookRepository(Database::forCurrentThread().connection())
                                          .list(LibraryFilter::all(), BookSort::Title);
    if (books.isErr()) {
        setStatusLine(books.error().message);
        return;
    }
    m_pending.clear();
    for (const Book &book : books.value()) {
        if (book.description.trimmed().isEmpty() || book.coverPath.isEmpty())
            m_pending.append(book.id);
    }
    m_checked = 0;
    m_filled = 0;
    ++m_generation;
    m_filling = true;
    m_busy = true;
    emit busyChanged();
    fillNext();
}

void OnlineMetadata::fillNext() {
    if (!m_filling)
        return;
    if (m_pending.isEmpty()) {
        finishFilling();
        return;
    }

    const int generation = m_generation;
    const qint64 bookId = m_pending.takeFirst();
    const auto details = BookRepository(Database::forCurrentThread().connection()).details(bookId);
    if (details.isErr() || !details.value().has_value()) {
        fillNext();
        return;
    }
    const Book book = details.value()->book;
    ++m_checked;
    setStatusLine(QStringLiteral("%1 of %2: %3")
                      .arg(m_checked).arg(m_checked + m_pending.size()).arg(book.title));

    const auto next = [this, generation] {
        QTimer::singleShot(kPauseMs, this, [this, generation] {
            if (generation == m_generation)
                fillNext();
        });
    };
    find(book, details.value()->isbn13,
         [this, book, generation, next](const QList<BookMatch> &matches, const QString &error) {
        if (generation != m_generation)
            return;
        if (!error.isEmpty()) {
            // Offline, or told to slow down. The next book would fare no better.
            m_pending.clear();
            m_filling = false;
            setBusy(false);
            setStatusLine(error);
            return;
        }
        for (const BookMatch &match : matches) {
            if (!BookMatches::isConfident(book, match))
                continue;
            applyMatch(book.id, match, QStringLiteral("blanks"), [this, book, next](const QString &problem) {
                if (problem.isEmpty())
                    ++m_filled;
                else
                    qWarning("online metadata, book %lld: %s", book.id, qUtf8Printable(problem));
                emit applied(book.id);
                next();
            });
            return;
        }
        next();
    });
}

void OnlineMetadata::finishFilling() {
    m_filling = false;
    setBusy(false);
    setStatusLine(m_checked == 0
        ? QStringLiteral("Every book already has a description and a cover.")
        : QStringLiteral("Found details for %1 of %2 books.").arg(m_filled).arg(m_checked));
}

void OnlineMetadata::stop() {
    ++m_generation;
    m_pending.clear();
    if (m_filling)
        setStatusLine(QStringLiteral("Stopped. Found details for %1 of %2 books.").arg(m_filled).arg(m_checked));
    m_filling = false;
    setBusy(false);
}

void OnlineMetadata::setBusy(bool busy) {
    m_busy = busy;
    emit busyChanged();
}

void OnlineMetadata::setStatusLine(const QString &statusLine) {
    if (m_statusLine == statusLine)
        return;

    m_statusLine = statusLine;
    emit statusLineChanged();
}
