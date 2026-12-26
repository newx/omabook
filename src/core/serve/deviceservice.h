// What a reading device can ask of the library (SPEC §5.18): an OPDS catalogue
// to find and fetch books from, and KOReader's progress sync.
#pragma once

#include "core/result.h"
#include "core/serve/http.h"

#include <QSqlDatabase>
#include <QString>

#include <functional>

class DeviceService {
public:
    // One user, because there is one library and one person reading it.
    static const QString kUser;

    // `password` is asked for on every request.
    DeviceService(QSqlDatabase &db, const QString &password) : m_db(db), m_password(password) { }

    HttpResponse handle(const HttpRequest &request);

    // Whether handling the last request moved a book's progress.
    bool movedProgress() const { return m_movedProgress; }

    // The name KOReader gives a file: MD5 over a kilobyte at 0, 1K, 4K, 16K and
    // so on to 1G, stopping at the end of the file. Empty if it cannot be read.
    static QString documentDigest(const QString &path);

    // Easy to type on an e-ink keyboard, and with nothing in it that can be
    // read as something else.
    static QString makePassword();

private:
    bool isAuthorised(const HttpRequest &request) const;

    HttpResponse root() const;
    HttpResponse list(const HttpRequest &request) const;
    HttpResponse section(const QString &kind) const;
    HttpResponse searchDescription() const;
    HttpResponse bookFile(qint64 bookId) const;
    HttpResponse cover(qint64 bookId) const;

    HttpResponse putProgress(const HttpRequest &request);
    HttpResponse getProgress(const QString &document);
    // Zero when no book in the library is this document.
    Result<qint64> bookFor(const QString &document);

    QSqlDatabase &m_db;
    QString m_password;
    bool m_movedProgress = false;
};
