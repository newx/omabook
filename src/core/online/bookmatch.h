// What Open Library and Google Books know about a book, and how much of it to
// believe. Pure: URLs out, bytes in. The requests are made by the front end.
#pragma once

#include "core/models/book.h"
#include "core/result.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

struct BookMatch {
    QString source; // "Open Library" | "Google Books"
    QString key;    // the source's own id
    QString title;
    QStringList authors;
    QString publisher;
    QString publishedDate;
    QString language;
    QString isbn13;
    QString description;
    qint64 pageCount = 0;
    QUrl coverUrl;      // full size
    QUrl thumbnailUrl;  // for the list of matches
    QUrl descriptionUrl; // where a description can be had, when it is not here
};

namespace BookMatches {

// Base addresses, overridable by environment so tests and probes can point at
// a server of their own.
QString openLibraryBase();
QString openLibraryCoversBase();
QString googleBooksBase();

QUrl openLibrarySearch(const QString &title, const QString &author, const QString &isbn);
QUrl googleBooksSearch(const QString &title, const QString &author, const QString &isbn);

Result<QList<BookMatch>> parseOpenLibrary(const QByteArray &json);
Result<QList<BookMatch>> parseGoogleBooks(const QByteArray &json);
// The description out of an Open Library work record; empty when it has none.
QString parseOpenLibraryDescription(const QByteArray &json);

// A title as a search wants it: no file-name debris, no edition in brackets,
// no subtitle.
QString searchTitle(const QString &title);

// Lowercase words with accents folded, so "Gödel" and "Godel" are one name.
QStringList words(const QString &text);
// The words of the main title, without a leading article.
QStringList titleWords(const QString &title);

// Whether a match is this book beyond reasonable doubt: the same main title,
// and an author in common. This is what lets a match be used with nobody
// looking, so it would rather miss than guess.
bool isConfident(const Book &book, const BookMatch &match);

// The book's fields with the match's folded in. Without `replace` only blanks
// are filled.
BookEdit merged(const BookDetails &details, const BookMatch &match, bool replace);

} // namespace BookMatches
