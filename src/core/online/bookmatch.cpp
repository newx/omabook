#include "bookmatch.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QUrlQuery>

namespace {

QString fromEnvironment(const char *name, const QString &fallback) {
    const QString value = qEnvironmentVariable(name);
    return value.isEmpty() ? fallback : value;
}

QStringList strings(const QJsonValue &value) {
    QStringList out;
    for (const QJsonValue &item : value.toArray()) {
        if (!item.toString().trimmed().isEmpty())
            out.append(item.toString().simplified());
    }
    return out;
}

// Google sends descriptions as HTML.
QString plainText(QString text) {
    static const QRegularExpression breaks(QStringLiteral("<\\s*(br|/p|/li)\\b[^>]*>"),
                                           QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression tags(QStringLiteral("<[^>]*>"));
    static const QRegularExpression blankRuns(QStringLiteral("\\n{3,}"));
    text.replace(breaks, QStringLiteral("\n"));
    text.remove(tags);
    text.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));
    text.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    text.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
    text.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    text.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    text.replace(QStringLiteral("&amp;"), QStringLiteral("&")); // last, or it makes new ones
    text.replace(blankRuns, QStringLiteral("\n\n"));
    return text.trimmed();
}

// Lowercase words with accents folded, so "Gödel" and "Godel" are one name.
QStringList words(const QString &text) {
    QString folded;
    for (const QChar &c : text.normalized(QString::NormalizationForm_KD).toLower()) {
        if (c.isLetterOrNumber())
            folded.append(c);
        else if (!c.isMark() && c != QLatin1Char('\'') && c != QChar(0x2019))
            folded.append(QLatin1Char(' '));
    }
    return folded.split(QLatin1Char(' '), Qt::SkipEmptyParts);
}

QStringList titleWords(const QString &title) {
    QStringList list = words(BookMatches::searchTitle(title));
    if (list.size() > 1 && (list.first() == QLatin1String("the") || list.first() == QLatin1String("a")
                            || list.first() == QLatin1String("an")))
        list.removeFirst();
    return list;
}

Result<QJsonObject> parseObject(const QByteArray &json, const QString &source) {
    QJsonParseError problem;
    const QJsonDocument document = QJsonDocument::fromJson(json, &problem);
    if (problem.error != QJsonParseError::NoError || !document.isObject())
        return Error::net(QStringLiteral("%1 sent something that is not an answer.").arg(source));
    return Result<QJsonObject>::ok(document.object());
}

QString orKeep(const QString &current, const QString &found, bool replace) {
    if (found.isEmpty())
        return current;
    return replace || current.trimmed().isEmpty() ? found : current;
}

} // namespace

namespace BookMatches {

QString openLibraryBase() {
    return fromEnvironment("OMABOOK_OPENLIBRARY_URL", QStringLiteral("https://openlibrary.org"));
}

QString openLibraryCoversBase() {
    return fromEnvironment("OMABOOK_COVERS_URL", QStringLiteral("https://covers.openlibrary.org"));
}

QString googleBooksBase() {
    return fromEnvironment("OMABOOK_GOOGLE_BOOKS_URL", QStringLiteral("https://www.googleapis.com/books/v1"));
}

QString searchTitle(const QString &title) {
    static const QRegularExpression brackets(QStringLiteral("[\\(\\[\\{][^\\)\\]\\}]*[\\)\\]\\}]"));
    static const QRegularExpression extension(QStringLiteral("\\.(epub|pdf|mobi|azw3)$"),
                                              QRegularExpression::CaseInsensitiveOption);
    QString cleaned = title;
    cleaned.remove(extension);
    cleaned.replace(QLatin1Char('_'), QLatin1Char(' '));
    const QString unbracketed = QString(cleaned).remove(brackets).simplified();
    if (!unbracketed.isEmpty())
        cleaned = unbracketed;

    const qsizetype colon = cleaned.indexOf(QLatin1Char(':'));
    if (colon > 0)
        cleaned = cleaned.left(colon);
    return cleaned.simplified();
}

QUrl openLibrarySearch(const QString &title, const QString &author, const QString &isbn) {
    QUrlQuery query;
    if (!isbn.isEmpty()) {
        query.addQueryItem(QStringLiteral("isbn"), isbn);
    } else {
        query.addQueryItem(QStringLiteral("title"),
                           QString::fromLatin1(QUrl::toPercentEncoding(searchTitle(title))));
        if (!author.isEmpty())
            query.addQueryItem(QStringLiteral("author"),
                               QString::fromLatin1(QUrl::toPercentEncoding(author)));
    }
    query.addQueryItem(QStringLiteral("limit"), QStringLiteral("8"));
    query.addQueryItem(QStringLiteral("fields"),
                       QStringLiteral("key,title,subtitle,author_name,first_publish_year,publisher,"
                                      "language,isbn,cover_i,number_of_pages_median"));
    QUrl url(openLibraryBase() + QStringLiteral("/search.json"));
    url.setQuery(query);
    return url;
}

QUrl googleBooksSearch(const QString &title, const QString &author, const QString &isbn) {
    QString text;
    if (!isbn.isEmpty()) {
        text = QStringLiteral("isbn:%1").arg(isbn);
    } else {
        // The quotes delimit the phrase, so none may come from the title.
        text = QStringLiteral("intitle:\"%1\"").arg(searchTitle(title).remove(QLatin1Char('"')));
        if (!author.isEmpty())
            text += QStringLiteral(" inauthor:\"%1\"").arg(QString(author).remove(QLatin1Char('"')));
    }
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("q"), QString::fromLatin1(QUrl::toPercentEncoding(text)));
    query.addQueryItem(QStringLiteral("maxResults"), QStringLiteral("8"));
    query.addQueryItem(QStringLiteral("printType"), QStringLiteral("books"));
    QUrl url(googleBooksBase() + QStringLiteral("/volumes"));
    url.setQuery(query);
    return url;
}

Result<QList<BookMatch>> parseOpenLibrary(const QByteArray &json) {
    const Result<QJsonObject> root = parseObject(json, QStringLiteral("Open Library"));
    if (root.isErr())
        return root.error();

    static const QRegularExpression workKey(QStringLiteral("^/works/OL\\d+W$"));
    QList<BookMatch> matches;
    for (const QJsonValue &value : root.value().value(QStringLiteral("docs")).toArray()) {
        const QJsonObject doc = value.toObject();
        BookMatch match;
        match.source = QStringLiteral("Open Library");
        match.key = doc.value(QStringLiteral("key")).toString();
        match.title = doc.value(QStringLiteral("title")).toString().simplified();
        if (match.title.isEmpty())
            continue;
        const QString subtitle = doc.value(QStringLiteral("subtitle")).toString().simplified();
        if (!subtitle.isEmpty())
            match.title += QStringLiteral(": ") + subtitle;
        match.authors = strings(doc.value(QStringLiteral("author_name")));

        // A result is a work, and these list every edition of it there has
        // ever been: Flatland comes with a hundred ISBNs. One entry is a fact
        // about this book; more is a fact about somebody else's copy.
        const QStringList publishers = strings(doc.value(QStringLiteral("publisher")));
        if (publishers.size() == 1)
            match.publisher = publishers.first();
        const QStringList languages = strings(doc.value(QStringLiteral("language")));
        if (languages.size() == 1)
            match.language = languages.first();
        const QStringList isbns = strings(doc.value(QStringLiteral("isbn")));
        if (isbns.size() == 1 && isbns.first().size() == 13)
            match.isbn13 = isbns.first();

        const int year = doc.value(QStringLiteral("first_publish_year")).toInt();
        if (year > 0)
            match.publishedDate = QString::number(year);
        match.pageCount = doc.value(QStringLiteral("number_of_pages_median")).toInt();

        const qint64 cover = doc.value(QStringLiteral("cover_i")).toInteger();
        if (cover > 0) {
            // default=false: a 404 for a missing cover, not a blank picture.
            const QString base = openLibraryCoversBase() + QStringLiteral("/b/id/%1-%2.jpg?default=false");
            match.coverUrl = QUrl(base.arg(cover).arg(QLatin1Char('L')));
            match.thumbnailUrl = QUrl(base.arg(cover).arg(QLatin1Char('M')));
        }
        if (workKey.match(match.key).hasMatch())
            match.descriptionUrl = QUrl(openLibraryBase() + match.key + QStringLiteral(".json"));
        matches.append(match);
    }
    return Result<QList<BookMatch>>::ok(matches);
}

QString parseOpenLibraryDescription(const QByteArray &json) {
    const QJsonValue value =
        QJsonDocument::fromJson(json).object().value(QStringLiteral("description"));
    // Either a string, or {type, value}, depending on when it was entered.
    QString text = value.isObject() ? value.toObject().value(QStringLiteral("value")).toString()
                                    : value.toString();
    // Contributors sign off below a rule: "([source][1])", related editions.
    static const QRegularExpression rule(QStringLiteral("\\r?\\n\\s*-{4,}[\\s\\S]*$"));
    static const QRegularExpression source(QStringLiteral("\\(?\\[source\\][\\s\\S]*$"),
                                           QRegularExpression::CaseInsensitiveOption);
    text.remove(rule);
    text.remove(source);
    text.remove(QLatin1Char('\r'));
    return plainText(text);
}

Result<QList<BookMatch>> parseGoogleBooks(const QByteArray &json) {
    const Result<QJsonObject> root = parseObject(json, QStringLiteral("Google Books"));
    if (root.isErr())
        return root.error();

    QList<BookMatch> matches;
    for (const QJsonValue &value : root.value().value(QStringLiteral("items")).toArray()) {
        const QJsonObject item = value.toObject();
        const QJsonObject info = item.value(QStringLiteral("volumeInfo")).toObject();
        BookMatch match;
        match.source = QStringLiteral("Google Books");
        match.key = item.value(QStringLiteral("id")).toString();
        match.title = info.value(QStringLiteral("title")).toString().simplified();
        if (match.title.isEmpty())
            continue;
        const QString subtitle = info.value(QStringLiteral("subtitle")).toString().simplified();
        if (!subtitle.isEmpty())
            match.title += QStringLiteral(": ") + subtitle;
        match.authors = strings(info.value(QStringLiteral("authors")));
        match.publisher = info.value(QStringLiteral("publisher")).toString().simplified();
        match.publishedDate = info.value(QStringLiteral("publishedDate")).toString();
        match.language = info.value(QStringLiteral("language")).toString();
        match.description = plainText(info.value(QStringLiteral("description")).toString());
        match.pageCount = info.value(QStringLiteral("pageCount")).toInt();
        for (const QJsonValue &id : info.value(QStringLiteral("industryIdentifiers")).toArray()) {
            if (id.toObject().value(QStringLiteral("type")).toString() == QLatin1String("ISBN_13"))
                match.isbn13 = id.toObject().value(QStringLiteral("identifier")).toString();
        }
        const QString thumbnail = info.value(QStringLiteral("imageLinks")).toObject()
                                      .value(QStringLiteral("thumbnail")).toString();
        if (!thumbnail.isEmpty()) {
            QUrl url(thumbnail);
            // Google still hands these out as http.
            if (url.host().endsWith(QLatin1String(".google.com")))
                url.setScheme(QStringLiteral("https"));
            match.thumbnailUrl = url;
            match.coverUrl = url;
        }
        matches.append(match);
    }
    return Result<QList<BookMatch>>::ok(matches);
}

bool isConfident(const Book &book, const BookMatch &match) {
    const QStringList own = titleWords(book.title);
    if (own.isEmpty() || own != titleWords(match.title) || book.authors.isEmpty())
        return false;

    // Any word of a name, bar initials: "J. R. R. Tolkien" is also
    // "Tolkien, John Ronald Reuel".
    QSet<QString> names;
    for (const QString &word : words(book.authors.join(QLatin1Char(' ')))) {
        if (word.size() > 2)
            names.insert(word);
    }
    for (const QString &word : words(match.authors.join(QLatin1Char(' ')))) {
        if (names.contains(word))
            return true;
    }
    return false;
}

BookEdit merged(const BookDetails &details, const BookMatch &match, bool replace) {
    BookEdit edit;
    edit.title = orKeep(details.book.title, match.title, replace);
    edit.authors = match.authors.isEmpty() || (!replace && !details.book.authors.isEmpty())
        ? details.book.authors : match.authors;
    edit.description = orKeep(details.book.description, match.description, replace);
    edit.publisher = orKeep(details.publisher, match.publisher, replace);
    edit.publishedDate = orKeep(details.publishedDate, match.publishedDate, replace);
    edit.language = orKeep(details.language, match.language, replace);
    edit.isbn13 = orKeep(details.isbn13, match.isbn13, replace);
    edit.series = details.series;
    edit.seriesIndex = details.seriesIndex;
    return edit;
}

} // namespace BookMatches
