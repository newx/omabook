// Tests for reading the online catalogues, and for the file that keeps keys.
#pragma once

#include <QtTest>

#include <QFileInfo>
#include <QTemporaryDir>
#include <QUrlQuery>

#include "core/online/bookmatch.h"
#include "core/repo/keystore.h"

class OnlineTest : public QObject {
    Q_OBJECT

private slots:
    void searchTitlesLoseFileNameDebris_data() {
        QTest::addColumn<QString>("title");
        QTest::addColumn<QString>("expected");
        QTest::newRow("plain") << QStringLiteral("Flatland") << QStringLiteral("Flatland");
        QTest::newRow("subtitle") << QStringLiteral("Flatland: A Romance") << QStringLiteral("Flatland");
        QTest::newRow("edition") << QStringLiteral("Pro Git (2nd Edition)") << QStringLiteral("Pro Git");
        QTest::newRow("file") << QStringLiteral("pro_git.pdf") << QStringLiteral("pro git");
        QTest::newRow("all brackets") << QStringLiteral("[sic]") << QStringLiteral("[sic]");
        QTest::newRow("leading colon") << QStringLiteral(":wq") << QStringLiteral(":wq");
    }
    void searchTitlesLoseFileNameDebris() {
        QFETCH(QString, title);
        QFETCH(QString, expected);
        QCOMPARE(BookMatches::searchTitle(title), expected);
    }

    void searchUrlsSurviveAwkwardTitles() {
        const QUrl url = BookMatches::openLibrarySearch(QStringLiteral("C++ & You = 100%"), QStringLiteral("A+B"), QString());
        const QUrlQuery query(url);
        QCOMPARE(query.queryItemValue(QStringLiteral("title"), QUrl::FullyDecoded), QStringLiteral("C++ & You = 100%"));
        QCOMPARE(query.queryItemValue(QStringLiteral("author"), QUrl::FullyDecoded), QStringLiteral("A+B"));
        // A bare plus means a space to a server.
        QVERIFY(url.toEncoded().contains("C%2B%2B%20%26%20You"));
        QVERIFY(QUrlQuery(BookMatches::openLibrarySearch(QStringLiteral("x"), QString(), QStringLiteral("9780140435313")))
                    .hasQueryItem(QStringLiteral("isbn")));
    }

    void openLibraryKeepsOnlyWhatIsTrueOfOneEdition() {
        const auto parsed = BookMatches::parseOpenLibrary(R"({"docs":[
            {"key":"/works/OL1W","title":"Flatland","author_name":["Edwin Abbott"],"cover_i":42,
             "first_publish_year":1884,"isbn":["9780140435313","0465011233"],"language":["eng","fre"],
             "publisher":["Dover","Penguin"],"number_of_pages_median":96},
            {"key":"/works/OL2W/../../evil","title":"Rare","isbn":["9780140435313"],"publisher":["One"]},
            {"key":"/works/OL3W"}]})");
        QVERIFY(parsed.isOk());
        QCOMPARE(parsed.value().size(), 2);
        const BookMatch &first = parsed.value().at(0);
        QVERIFY(first.isbn13.isEmpty() && first.publisher.isEmpty() && first.language.isEmpty());
        QCOMPARE(first.publishedDate, QStringLiteral("1884"));
        QVERIFY(first.coverUrl.toString().endsWith(QStringLiteral("/b/id/42-L.jpg?default=false")));
        QVERIFY(first.descriptionUrl.toString().endsWith(QStringLiteral("/works/OL1W.json")));
        const BookMatch &second = parsed.value().at(1);
        QCOMPARE(second.isbn13, QStringLiteral("9780140435313"));
        QVERIFY(second.descriptionUrl.isEmpty());

        QVERIFY(BookMatches::parseOpenLibrary("<html>busy</html>").isErr());
    }

    void openLibraryDescriptionsComeInTwoShapes() {
        QCOMPARE(BookMatches::parseOpenLibraryDescription(R"({"description":"A square speaks."})"),
                 QStringLiteral("A square speaks."));
        QCOMPARE(BookMatches::parseOpenLibraryDescription(
                     R"({"description":{"type":"/type/text","value":"A square.\r\n\r\n----------\r\nAlso in: X"}})"),
                 QStringLiteral("A square."));
        QCOMPARE(BookMatches::parseOpenLibraryDescription(R"({"description":"A square. ([source][1])\n[1]: x"})"),
                 QStringLiteral("A square."));
        QCOMPARE(BookMatches::parseOpenLibraryDescription("{}"), QString());
    }

    void googleBooksIsReadAndItsMarkupRemoved() {
        // The \/ is for moc, which takes a bare // for a comment even in here and
        // then never sees the end of the class.
        const auto parsed = BookMatches::parseGoogleBooks(R"({"items":[{"id":"g1","volumeInfo":{
            "title":"Flatland","subtitle":"A Romance","authors":["Edwin A. Abbott"],"publisher":"Dover",
            "publishedDate":"1992-09-21","language":"en","pageCount":83,
            "description":"<p>Shapes &amp; <b>lines</b>.</p><p>More.</p>",
            "industryIdentifiers":[{"type":"ISBN_10","identifier":"048627263X"},{"type":"ISBN_13","identifier":"9780486272634"}],
            "imageLinks":{"thumbnail":"http:\/\/books.google.com/books/content?id=g1"}}}]})");
        QVERIFY(parsed.isOk());
        const BookMatch match = parsed.value().first();
        QCOMPARE(match.title, QStringLiteral("Flatland: A Romance"));
        QCOMPARE(match.isbn13, QStringLiteral("9780486272634"));
        QCOMPARE(match.description, QStringLiteral("Shapes & lines.\nMore."));
        QCOMPARE(match.coverUrl.scheme(), QStringLiteral("https"));
        QCOMPARE(BookMatches::parseGoogleBooks(R"({"totalItems":0})").value().size(), 0);
    }

    void onlyAnUnmistakableMatchIsConfident() {
        Book book;
        book.title = QStringLiteral("Gödel, Escher, Bach: an Eternal Golden Braid");
        book.authors = QStringList { QStringLiteral("Hofstadter, Douglas R.") };
        BookMatch match;
        match.title = QStringLiteral("Godel, Escher, Bach");
        match.authors = QStringList { QStringLiteral("Douglas Hofstadter") };
        QVERIFY(BookMatches::isConfident(book, match));

        match.title = QStringLiteral("Godel, Escher, Bach Companion");
        QVERIFY(!BookMatches::isConfident(book, match));
        match.title = book.title;
        match.authors = QStringList { QStringLiteral("Somebody Else") };
        QVERIFY(!BookMatches::isConfident(book, match));
        // Nothing to corroborate the title with.
        book.authors.clear();
        QVERIFY(!BookMatches::isConfident(book, match));
    }

    void mergingFillsBlanksUnlessToldToReplace() {
        BookDetails details;
        details.book.title = QStringLiteral("My title");
        details.series = QStringLiteral("Mine");
        BookMatch match;
        match.title = QStringLiteral("Their title");
        match.authors = QStringList { QStringLiteral("Them") };
        match.publisher = QStringLiteral("Dover");

        const BookEdit filled = BookMatches::merged(details, match, false);
        QCOMPARE(filled.title, QStringLiteral("My title"));
        QCOMPARE(filled.authors, match.authors);
        QCOMPARE(filled.publisher, QStringLiteral("Dover"));

        details.publisher = QStringLiteral("Old");
        details.language = QStringLiteral("en");
        const BookEdit replaced = BookMatches::merged(details, match, true);
        QCOMPARE(replaced.title, QStringLiteral("Their title"));
        QCOMPARE(replaced.publisher, QStringLiteral("Dover"));
        // What the match does not know is never erased by it.
        QCOMPARE(replaced.language, QStringLiteral("en"));
        QCOMPARE(replaced.series, QStringLiteral("Mine"));
    }

    void keysArePrivateAndABrokenFileIsNotOverwritten() {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("sub/keys.json"));
        KeyStore keys(path);
        QCOMPARE(keys.get(QStringLiteral("a")), QString());
        QVERIFY(keys.set(QStringLiteral("a"), QStringLiteral(" one ")).isOk());
        QVERIFY(keys.set(QStringLiteral("b"), QStringLiteral("two")).isOk());
        QCOMPARE(keys.get(QStringLiteral("a")), QStringLiteral("one"));
        const auto others = QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ReadOther
            | QFileDevice::WriteOther;
        QVERIFY(!(QFileInfo(path).permissions() & others));
        QVERIFY(keys.set(QStringLiteral("a"), QString()).isOk());
        QCOMPARE(keys.get(QStringLiteral("a")), QString());
        QCOMPARE(keys.get(QStringLiteral("b")), QStringLiteral("two"));

        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("not json");
        file.close();
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("not valid")));
        QCOMPARE(keys.get(QStringLiteral("b")), QString());
        QVERIFY(keys.set(QStringLiteral("a"), QStringLiteral("x")).isErr());
    }
};
