// Tests for the AI core: what is sent, what is made of the answers, and the
// switches. Nothing here talks to a network.
#pragma once

#include <QtTest>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>

#include "core/ai/aiclient.h"
#include "core/ai/aiwire.h"
#include "core/ai/bookvectors.h"
#include "core/ai/features.h"
#include "core/ai/highlighter.h"
#include "core/ai/librarian.h"
#include "core/ai/passages.h"
#include "core/ai/prompts.h"
#include "core/ai/summarystore.h"
#include "core/ai/vectors.h"
#include "core/db/database.h"
#include "core/repo/bookrepository.h"
#include "core/repo/taxonomy.h"
#include "core/tts/chunker.h"
#include "core/tts/speechcache.h"

class AiTest : public QObject {
    Q_OBJECT

    static inline const QString kName = QStringLiteral("OpenRouter");

    static qint64 addBook(Database &db, const QString &title) {
        NewBook book;
        book.title = title;
        book.sourcePath = QStringLiteral("/b/") + title;
        book.fileHash = title;
        book.format = BookFormat::Epub;
        return BookRepository(db.connection()).insert(book).value();
    }

private slots:
    void everythingStartsOff() {
        auto db = Database::openForTest();
        SettingsRepository settings(db->connection());
        AiFeatures features = AiFeatures::load(settings);
        QVERIFY(!features.enabled());
        for (const AiFeature &feature : AiFeatures::all()) {
            QVERIFY(!features.allows(feature.id));
            QVERIFY2(!feature.name.isEmpty() && !feature.hint.isEmpty(), qPrintable(feature.id));
        }

        QVERIFY(features.setEnabled(settings, true).isOk());
        QVERIFY(features.choose(settings, QStringLiteral("nonsense"), true).isErr());
        QVERIFY(!features.allows(QStringLiteral("nonsense")));
        for (const AiFeature &feature : AiFeatures::all()) {
            QCOMPARE(features.allows(feature.id), feature.onByDefault);
            QVERIFY(features.choose(settings, feature.id, !feature.onByDefault).isOk());
        }
        features = AiFeatures::load(settings);
        QVERIFY(features.enabled());
        for (const AiFeature &feature : AiFeatures::all())
            QCOMPARE(features.allows(feature.id), !feature.onByDefault);

        // The one above wins, and the choices below it are still there after.
        QVERIFY(features.setEnabled(settings, false).isOk());
        for (const AiFeature &feature : AiFeatures::all()) {
            QVERIFY(!features.allows(feature.id));
            QCOMPARE(features.isChosen(feature.id), !feature.onByDefault);
        }
    }

    void chatAnswersAndTheirFailures() {
        const QJsonObject sent = QJsonDocument::fromJson(
            AiWire::chatBody(QStringLiteral("m"), QStringLiteral("be \"brief\""), QStringLiteral("hé"), 99)).object();
        QCOMPARE(sent.value(QStringLiteral("model")).toString(), QStringLiteral("m"));
        QCOMPARE(sent.value(QStringLiteral("messages")).toArray().at(1).toObject()
                     .value(QStringLiteral("content")).toString(), QStringLiteral("hé"));

        QCOMPARE(AiWire::readChat(200, "{\"choices\":[{\"message\":{\"content\":\" Hi \"}}]}", kName).value(),
                 QStringLiteral("Hi"));
        const auto problem = [](int status, const QByteArray &body) {
            return AiWire::readChat(status, body, kName).error().message;
        };
        QVERIFY(problem(401, "{}").contains(QStringLiteral("key")));
        QVERIFY(problem(402, "{}").contains(QStringLiteral("credit")));
        QVERIFY(problem(404, "{\"error\":{\"code\":404,\"message\":\"No such model\"}}").contains(QStringLiteral("No such model")));
        // An error dressed as a success, in both places it can be.
        QVERIFY(problem(200, "{\"error\":{\"code\":402,\"message\":\"x\"}}").contains(QStringLiteral("credit")));
        QVERIFY(problem(200, "{\"choices\":[{\"error\":{\"code\":502,\"message\":\"upstream\"}}]}").contains(QStringLiteral("upstream")));
        QVERIFY(problem(200, "{\"choices\":[{\"finish_reason\":\"length\",\"message\":{\"content\":null}}]}").contains(QStringLiteral("room")));
        QVERIFY(!problem(200, "<html>").isEmpty());
        QVERIFY(!problem(500, "").isEmpty());
    }

    void vectorsComeBackInOrderOrNotAtAll() {
        const auto read = [](const QByteArray &body, int expected) {
            return AiWire::readEmbeddings(200, body, kName, expected);
        };
        const auto swapped = read("{\"data\":[{\"index\":1,\"embedding\":[2,2]},{\"index\":0,\"embedding\":[1,1]}]}", 2);
        QVERIFY(swapped.isOk());
        QCOMPARE(swapped.value().at(0).at(0), 1.0f);
        QCOMPARE(swapped.value().at(1).at(0), 2.0f);
        QVERIFY(read("{\"data\":[{\"index\":0,\"embedding\":[1]}]}", 2).isErr());
        QVERIFY(read("{\"data\":[{\"index\":0,\"embedding\":[1]},{\"index\":0,\"embedding\":[1]}]}", 2).isErr());
        QVERIFY(read("{\"data\":[{\"index\":7,\"embedding\":[1]}]}", 1).isErr());
        QVERIFY(read("{\"data\":[{\"index\":0,\"embedding\":[]}]}", 1).isErr());
    }

    void modelsAreListedWithTheirPrice() {
        const auto models = AiWire::readModels(200,
            "{\"data\":[{\"id\":\"a/b\",\"context_length\":1000,\"pricing\":{\"prompt\":\"0.0000001\",\"completion\":\"0.0000005\"}},"
            "{\"id\":\"a/b:batch\",\"pricing\":{}},{\"id\":\"e\",\"pricing\":{\"prompt\":\"0.00000001\",\"completion\":\"0\"}},"
            "{\"id\":\"auto\",\"pricing\":{\"prompt\":\"-1\"}}]}", kName);
        QCOMPARE(models.value().size(), 3);
        QCOMPARE(models.value().at(0).priceLine(), QStringLiteral("$0.10 in, $0.50 out per million tokens"));
        QCOMPARE(models.value().at(1).priceLine(), QStringLiteral("$0.010 per million tokens"));
        QCOMPARE(models.value().at(2).priceLine(), QString());
        QVERIFY(AiWire::readModels(200, "{}", kName).isErr());
    }

    void jsonIsFoundInWhateverSurroundsIt_data() {
        QTest::addColumn<QString>("answer");
        QTest::addColumn<QByteArray>("expected");
        QTest::newRow("bare") << QStringLiteral("[1]") << QByteArray("[1]");
        QTest::newRow("fence") << QStringLiteral("Sure!\n```json\n[{\"a\": \"]\"}]\n```") << QByteArray("[{\"a\": \"]\"}]");
        QTest::newRow("aside first") << QStringLiteral("The quote [sic] is: [\"x\"] ok]") << QByteArray("[\"x\"]");
        QTest::newRow("escaped") << QStringLiteral("[\"a\\\"]\"]") << QByteArray("[\"a\\\"]\"]");
        QTest::newRow("cut short") << QStringLiteral("[{\"a\": 1}, {\"a\"") << QByteArray();
        QTest::newRow("none") << QStringLiteral("I cannot do that.") << QByteArray();
    }
    void jsonIsFoundInWhateverSurroundsIt() {
        QFETCH(QString, answer);
        QFETCH(QByteArray, expected);
        QCOMPARE(AiWire::jsonIn(answer, QLatin1Char('[')), expected);
    }

    void vectorsKeepTheirDirection() {
        const auto unpacked = Vectors::unpack(Vectors::pack({ 3, 4 }));
        QCOMPARE(unpacked.value(), (QVector<float> { 0.6f, 0.8f }));
        QCOMPARE(Vectors::likeness(unpacked.value(), unpacked.value()), 1.0f);
        QCOMPARE(Vectors::likeness({ 1, 0 }, { 0, 1 }), 0.0f);
        QCOMPARE(Vectors::likeness({ 1, 0 }, { 1, 0, 0 }), 0.0f);
        QCOMPARE(Vectors::unpack(Vectors::pack({ 0, 0 })).value(), (QVector<float> { 0, 0 }));
        QVERIFY(Vectors::unpack(QByteArray("abc")).isErr());
    }

    void textIsCutAtParagraphsAndNoneIsLost() {
        QCOMPARE(PassageStore::split(QString()), QStringList());
        QCOMPARE(PassageStore::split(QStringLiteral(" One\nline. \n\n Two. ")), QStringList { QStringLiteral("One line. Two.") });

        QStringList paragraphs;
        for (int i = 0; i < 40; ++i)
            paragraphs.append(QStringLiteral("Paragraph %1 ").arg(i) + QStringLiteral("word ").repeated(60).trimmed());
        const QStringList passages = PassageStore::split(paragraphs.join(QStringLiteral("\n \n")));
        QCOMPARE(passages.join(QLatin1Char(' ')), paragraphs.join(QLatin1Char(' ')));
        for (const QString &passage : passages)
            QVERIFY(passage.size() >= 120 && passage.size() <= 2400);

        // One endless paragraph, with and without anywhere to cut it.
        const QString endless = QStringLiteral("word ").repeated(3000).trimmed();
        QCOMPARE(PassageStore::split(endless).join(QLatin1Char(' ')), endless);
        QCOMPARE(PassageStore::split(QString(9000, QLatin1Char('x'))).join(QString()).size(), 9000);
    }

    void questionsBecomeSafeSearches() {
        QCOMPARE(PassageStore::ftsTerms(QStringLiteral("What is \"NEAR\" the Pequod?")),
                 QStringLiteral("\"What\" OR \"NEAR\" OR \"the\" OR \"Pequod\""));
        QCOMPARE(PassageStore::ftsTerms(QStringLiteral("don't")), QStringLiteral("\"don t\""));
        QCOMPARE(PassageStore::ftsTerms(QStringLiteral("* ( ) -")), QString());
    }

    void passagesAreFoundAndTheEndingIsKept() {
        auto db = Database::openForTest();
        const qint64 book = addBook(*db, QStringLiteral("A"));
        const qint64 other = addBook(*db, QStringLiteral("B"));
        PassageStore store(db->connection());
        QVERIFY(store.put(other, { QStringLiteral("the lighthouse again") }).isOk());
        QVERIFY(store.put(book, { QStringLiteral("old"), QStringLiteral("older") }).isOk());
        QVERIFY(store.put(book, { QStringLiteral("a harbour"), QStringLiteral("the lighthouse stood"),
                                  QStringLiteral("nothing here"), QStringLiteral("the lighthouse fell") }).isOk());

        const QString m = QStringLiteral("m");
        QCOMPARE(store.coverage(book, m).value().total, 4);
        QCOMPARE(store.coverage(book, m).value().embedded, 0);
        const auto texts = [](const Result<QList<Passage>> &found) {
            QStringList list;
            for (const Passage &passage : found.value())
                list.append(passage.text);
            return list;
        };
        // By words alone, before there are any vectors.
        const QString question = QStringLiteral("what about the lighthouse?");
        QCOMPARE(texts(store.find(book, question, m, std::nullopt, 8, std::nullopt)),
                 (QStringList { QStringLiteral("the lighthouse stood"), QStringLiteral("the lighthouse fell") }));
        QCOMPARE(texts(store.find(book, question, m, std::nullopt, 8, 3)), QStringList { QStringLiteral("the lighthouse stood") });
        QVERIFY(store.find(book, question, m, std::nullopt, 8, 0).value().isEmpty());

        const QList<Passage> first = store.unembedded(book, m, 3).value();
        QCOMPARE(first.size(), 3);
        QVERIFY(store.putVectors(m, first, { { 1, 0 }, { 0, 1 }, { 1, 0.1f } }).isOk());
        QVERIFY(store.putVectors(m, first, { { 1, 0 } }).isErr());
        QCOMPARE(store.unembedded(book, m, 9).value().size(), 1);
        QCOMPARE(store.unembedded(book, QStringLiteral("another"), 9).value().size(), 4);
        // By meaning: no word in common, and in reading order.
        QCOMPARE(texts(store.find(book, QStringLiteral("xyz"), m, QVector<float> { 5, 0 }, 2, std::nullopt)),
                 (QStringList { QStringLiteral("a harbour"), QStringLiteral("nothing here") }));

        QCOMPARE(PassageStore::unreadFrom(0, 100), 0);
        QCOMPARE(PassageStore::unreadFrom(0.5, 100), 49);
        QCOMPARE(PassageStore::unreadFrom(1, 100), 100);

        QVERIFY(BookRepository(db->connection()).deleteBook(book).isOk());
        QVERIFY(store.find(book, question, m, std::nullopt, 8, std::nullopt).value().isEmpty());
        QCOMPARE(store.coverage(other, m).value().total, 1);
    }

    void summariesAreKeptPerChapter() {
        auto db = Database::openForTest();
        const qint64 book = addBook(*db, QStringLiteral("A"));
        SummaryStore store(db->connection());
        QCOMPARE(store.get(book, QStringLiteral("1-2")).value(), QString());
        QVERIFY(store.put(book, QStringLiteral("1-2"), QStringLiteral("one"), QStringLiteral("m")).isOk());
        QVERIFY(store.put(book, QStringLiteral("1-2"), QStringLiteral("two"), QStringLiteral("m")).isOk());
        QCOMPARE(store.get(book, QStringLiteral("1-2")).value(), QStringLiteral("two"));
        QCOMPARE(store.get(book, QStringLiteral("2-3")).value(), QString());
    }

    void answersLoseTheirMarkup() {
        const auto plain = [](const char *text) { return Prompts::plain(QString::fromUtf8(text)); };
        QCOMPARE(plain("A section of *Notes on Falling* by Tomas."), QStringLiteral("A section of Notes on Falling by Tomas."));
        QCOMPARE(plain("**Time**: the *fourth*, he says."), QStringLiteral("Time: the fourth, he says."));
        QCOMPARE(plain("**The *Nautilus* sinks**"), QStringLiteral("The Nautilus sinks"));
        QCOMPARE(plain("***Both***, __strong__ and `code`"), QStringLiteral("Both, strong and code"));
        QCOMPARE(plain("## Summary\n* one\n  * two\n- three"), QStringLiteral("Summary\n- one\n  - two\n- three"));
        // Not markup.
        for (const char *text : { "2 * 3 * 4", "a*b*c", "a footnote* and another*", "snake_case_name, __init__.py",
                                  "C# and #1", "- one\n- two" })
            QCOMPARE(plain(text), QString::fromUtf8(text));
    }

    void questionsAreCapped() {
        const QString huge(500000, QLatin1Char('a'));
        const Whereabouts where { QStringLiteral("T"), QString(), QString() };
        QVERIFY(Prompts::aboutSelection(QStringLiteral("explain"), huge, huge, where).text.size() < 6000);
        QVERIFY(Prompts::chapterSummary(huge, where).text.size() < 201000);
        QVERIFY(!Prompts::pageSummary(QStringLiteral("x"), where).text.contains(QStringLiteral("Author")));
        QVERIFY(Prompts::askBook(QStringLiteral("q"), {}, where, true).instructions.contains(QStringLiteral("not finished")));
        QVERIFY(!Prompts::askBook(QStringLiteral("q"), {}, where, false).instructions.contains(QStringLiteral("not finished")));
    }

    void booksAreComparedOnceAndAgainWhenTheyChange() {
        auto db = Database::openForTest();
        const qint64 a = addBook(*db, QStringLiteral("A"));
        const qint64 b = addBook(*db, QStringLiteral("B"));
        const qint64 c = addBook(*db, QStringLiteral("C"));
        TagRepository tags(db->connection());
        QVERIFY(tags.attach(a, tags.ensure(QStringLiteral("Sea")).value(), QStringLiteral("user")).isOk());
        QVERIFY(tags.attach(c, tags.ensure(QStringLiteral("Sea")).value(), QStringLiteral("user")).isOk());

        BookVectors vectors(db->connection());
        const QString m = QStringLiteral("m");
        QCOMPARE(vectors.related(a, 9).value(), QList<qint64> { c });
        QVERIFY(vectors.similar(a, m, 9).value().isEmpty());

        const QList<BookVectors::Pending> all = vectors.pending(m).value();
        QCOMPARE(all.size(), 3);
        QCOMPARE(all.first().text, QStringLiteral("A\nSea"));
        QVERIFY(vectors.put(m, all, { { 1, 0 } }).isErr());
        QVERIFY(vectors.put(m, all, { { 1, 0 }, { 0.9f, 0.1f }, { 0, 1 } }).isOk());
        QVERIFY(vectors.pending(m).value().isEmpty());
        QCOMPARE(vectors.similar(a, m, 9).value(), (QList<qint64> { b, c }));
        QCOMPARE(vectors.nearest(m, { 0, 7 }, 1).value(), QList<qint64> { c });
        QCOMPARE(vectors.pending(QStringLiteral("other")).value().size(), 3);
        QVERIFY(vectors.similar(a, QStringLiteral("other"), 9).value().isEmpty());

        QVERIFY(tags.attach(b, tags.ensure(QStringLiteral("New")).value(), QStringLiteral("user")).isOk());
        QCOMPARE(vectors.pending(m).value().size(), 1);
        QVERIFY(BookRepository(db->connection()).setArchived(b, true).isOk());
        QCOMPARE(vectors.similar(a, m, 9).value(), QList<qint64> { c });

        // Removed while the answer was on its way.
        QVERIFY(BookRepository(db->connection()).deleteBook(c).isOk());
        QVERIFY(vectors.put(m, { all.last() }, { { 1, 1 } }).isOk());
        QVERIFY(vectors.similar(a, m, 9).value().isEmpty());
    }

    void questionsArePlannedAndAnswersChecked() {
        const QString q = QStringLiteral("what sea books?");
        QCOMPARE(Librarian::readPlan(QStringLiteral("no idea"), q).searches, QStringList { q });
        const auto plan = Librarian::readPlan(
            QStringLiteral("```{\"searches\":[\"tides\",\"Tides\",\"\",5,\"ports\"],\"titles\":[\"X, Y\"]}```"), q);
        QCOMPARE(plan.searches, (QStringList { QStringLiteral("tides"), QStringLiteral("ports") }));
        QCOMPARE(plan.titles.size(), 1);

        QCOMPARE(Librarian::fuse({ { 1, 2 }, { 3, 2 }, { 2 } }, 2), (QList<qint64> { 2, 1 }));
        QVERIFY(Librarian::fuse({}, 5).isEmpty());

        QList<Librarian::Candidate> books(3);
        for (int i = 0; i < 3; ++i) {
            books[i].book.id = 10 + i;
            books[i].book.title = QStringLiteral("T%1").arg(i);
        }
        QVERIFY(Librarian::selectPrompt(q, books).text.contains(QStringLiteral("3. T2")));
        const auto chosen = Librarian::readSelection(
            QStringLiteral("{\"picks\":[{\"number\":2,\"reason\":\"r\"},{\"number\":9},{\"number\":\"1\"},{\"number\":2}],"
                           "\"explanation\":\"e\",\"shelf_name\":\"s\"}"), books);
        QCOMPARE(chosen.value().picks.size(), 2);
        QCOMPARE(chosen.value().picks.first().bookId, 11);
        QCOMPARE(chosen.value().picks.last().bookId, 10);
        QVERIFY(Librarian::readSelection(QStringLiteral("Sure, T1 is good."), books).isErr());
        QVERIFY(Librarian::readSelection(QStringLiteral("{\"picks\":[],\"explanation\":\"none\"}"), books).value().picks.isEmpty());
    }

    void filingKeepsToNamesInUse() {
        const QStringList categories { QStringLiteral("Sci-Fi"), QStringLiteral("History") };
        const QStringList tags { QStringLiteral("Deep Sea") };
        const auto filing = Librarian::readFiling(
            QStringLiteral("{\"category\":\"sci fi\",\"tags\":[\"deep sea\",\"Whales\",\"whales\",\"Ports\"]}"),
            categories, tags, QString(), { QStringLiteral("ports") });
        QCOMPARE(filing.value().category, QStringLiteral("Sci-Fi"));
        QCOMPARE(filing.value().tags, (QStringList { QStringLiteral("Deep Sea"), QStringLiteral("Whales") }));
        // Where it is already is not a suggestion.
        QCOMPARE(Librarian::readFiling(QStringLiteral("{\"category\":\"history\"}"), categories, tags,
                                       QStringLiteral("History"), {}).value().category, QString());
        QVERIFY(Librarian::readFiling(QStringLiteral("?"), categories, tags, QString(), {}).isErr());
    }

    void aQuoteIsFoundByItsLetters() {
        const QString text = QStringLiteral("He said: \u201cThe  sea is\n deep and hyphen-\nated.\u201d Then he left.");
        QCOMPARE(Highlighter::locate(text, QStringLiteral("the sea is deep and hyphenated")),
                 QStringLiteral("The sea is deep and hyphen- ated.\u201d"));
        QCOMPARE(Highlighter::locate(text, QStringLiteral("the ocean is deep and hyphenated")), QString());
        QCOMPARE(Highlighter::locate(text, QStringLiteral("deep")), QString());
        QCOMPARE(Highlighter::locate(QString(), QStringLiteral("the sea is deep")), QString());
    }

    void marksAreOnlyWhatTheBookSays() {
        const QStringList pages { QStringLiteral("Nothing to see on this page."),
                                  QStringLiteral("Tides follow the moon, and the sun a little.") };
        const auto marks = Highlighter::read(
            QStringLiteral("Sure: [{\"quote\":\"Tides follow the Moon and the sun\",\"note\":\"n\"},"
                           "{\"quote\":\"Tides are caused by the moon.\",\"note\":\"made up\"},{\"quote\":\"Tides\"},7]"),
            pages, 20, 12000);
        QCOMPARE(marks.value().size(), 1);
        QCOMPARE(marks.value().first().place, 21);
        QCOMPARE(marks.value().first().quote, QStringLiteral("Tides follow the moon, and the sun"));
        QVERIFY(Highlighter::read(QStringLiteral("[]"), pages, 0, 1).value().isEmpty());
        QVERIFY(Highlighter::read(QStringLiteral("Nothing stands out."), pages, 0, 1).isErr());
    }

    void aBookIsReadInParts() {
        const QStringList pages(41, QStringLiteral("x"));
        QCOMPARE(Highlighter::partCount(pages, true), 3);
        QCOMPARE(Highlighter::partCount(pages, false), 41);
        QCOMPARE(Highlighter::partCount({}, true), 0);
        QCOMPARE(Highlighter::placesIn(2, pages, true).size(), 1);
        QVERIFY(!Highlighter::worthReading(pages.mid(0, 20)));

        QString text;
        while (text.size() < 40000)
            text += QStringLiteral("A sentence of the usual sort, no. %1. ").arg(text.size());
        QVERIFY(Highlighter::worthReading({ text }));
        const QStringList chunks = Highlighter::chunks({ text });
        QVERIFY(chunks.size() >= 3);
        for (const QString &chunk : chunks) {
            QVERIFY(chunk.size() <= Highlighter::kChunk * 5 / 4);
            QVERIFY(chunk.startsWith(QStringLiteral("A sentence")) && chunk.endsWith(QLatin1Char('.')));
        }
        QCOMPARE(chunks.join(QLatin1Char(' ')), text.trimmed());
        // Nowhere to cut is no reason to go round for ever.
        QCOMPARE(Highlighter::chunks({ QString(30000, QLatin1Char('x')) }).join(QString()).size(), 30000);
    }

    void marksAreKeptApartFromNotes() {
        auto db = Database::openForTest();
        const qint64 book = addBook(*db, QStringLiteral("A"));
        AiMarkStore store(db->connection());
        QVERIFY(store.put(book, 3, { { 0, 3, QStringLiteral("q"), QString() }, { 0, 2, QStringLiteral("p"), QStringLiteral("n") } }).isOk());
        QVERIFY(store.put(book, 4, {}).isOk());
        QCOMPARE(store.partsRead(book).value(), (QSet<int> { 3, 4 }));
        const QList<AiMark> marks = store.forBook(book).value();
        QCOMPARE(marks.size(), 2);
        QCOMPARE(marks.first().quote, QStringLiteral("p"));
        QVERIFY(store.remove(marks.first().id).isOk());
        QCOMPARE(store.forBook(book).value().size(), 1);
        // The book went while the answer was on its way: nothing half done.
        QVERIFY(store.put(999, 0, {}).isErr());
        QVERIFY(store.put(book, 5, {}).isOk());
        QVERIFY(store.forget(book).isOk());
        QVERIFY(store.partsRead(book).value().isEmpty());
        QVERIFY(store.forBook(book).value().isEmpty());
    }

    void speechStartsWithASmallPiece() {
        QVERIFY(Tts::chunk(QStringLiteral("  \n ")).isEmpty());
        QCOMPARE(Tts::chunk(QStringLiteral("Line one\n\n  goes on.")), QStringList { QStringLiteral("Line one goes on.") });
        for (const QString &unit : { QStringLiteral("A short sentence here. "), QStringLiteral("word "),
                                     QStringLiteral("\u092e\u0939\u093e "), QStringLiteral("x") }) {
            const QString page = unit.repeated(3000 / unit.size());
            const QStringList pieces = Tts::chunk(page);
            QVERIFY(pieces.size() > 2);
            QVERIFY(pieces.first().size() <= Tts::FIRST_CHUNK_CHARS);
            for (const QString &piece : pieces)
                QVERIFY(piece.size() <= Tts::CHUNK_CHARS);
            QCOMPARE(pieces.join(QString()).remove(QLatin1Char(' ')), QString(page).remove(QLatin1Char(' ')));
        }
    }

    void speechIsKeptByVoiceAndTextAndNotForEver() {
        QTemporaryDir dir;
        SpeechCache cache(dir.filePath(QStringLiteral("tts")));
        const QString a = cache.pathFor(QStringLiteral("m"), QStringLiteral("v"), QStringLiteral("one"));
        QVERIFY(a != cache.pathFor(QStringLiteral("m"), QStringLiteral("w"), QStringLiteral("one")));
        QVERIFY(a != cache.pathFor(QStringLiteral("mv"), QString(), QStringLiteral("one")));
        QVERIFY(!cache.has(a));
        QVERIFY(cache.put(a, QByteArray(100, 'x')).isOk());
        QVERIFY(cache.has(a));
        cache.trim(100);
        QVERIFY(cache.has(a));
        cache.trim(99);
        QVERIFY(!cache.has(a));
    }

    void soundIsToldFromAnError() {
        const QString us = QStringLiteral("Us");
        QCOMPARE(AiWire::readSpeech(200, "ID3\x04", us).value(), QByteArray("ID3\x04"));
        QVERIFY(AiWire::readSpeech(200, "", us).isErr());
        QVERIFY(AiWire::readSpeech(200, "{\"error\":{\"message\":\"no\"}}", us).isErr());
        QVERIFY(AiWire::readSpeech(401, "{}", us).isErr());
        const QStringList two { QStringLiteral("a"), QStringLiteral("b") };
        QCOMPARE(AiWire::readVoices(200, "{\"voices\":[\"a\",\"b\"]}", us).value(), two);
        QCOMPARE(AiWire::readVoices(200, "{\"voices\":[{\"id\":\"a\"},{\"id\":\"b\"}]}", us).value(), two);
        QVERIFY(AiWire::readVoices(200, "{}", us).isErr());
        // It can stay on this machine, and then there is no key to have.
        QVERIFY(!AiFeatures::needsKey(QStringLiteral("read_aloud")));
        QVERIFY(AiFeatures::needsKey(QStringLiteral("explain")));
    }

    // Against a server of our own: the key travels, a busy provider is asked
    // again, a redirect is not followed, and a stopped call stays silent.
    void theClientOverARealSocket() {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QList<QByteArray> seen;
        QList<QByteArray> replies;
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            QTcpSocket *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                seen.append(socket->readAll());
                if (!replies.isEmpty())
                    socket->write(replies.takeFirst());
                socket->disconnectFromHost();
            });
        });
        const auto reply = [](const QByteArray &status, const QByteArray &body, const QByteArray &extra = {}) {
            return "HTTP/1.1 " + status + "\r\nConnection: close\r\n" + extra + "Content-Length: "
                + QByteArray::number(body.size()) + "\r\n\r\n" + body;
        };
        AiProvider provider = AiProviders::all().first();
        provider.baseUrl = QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
        AiClient client;
        client.setProvider(provider, QStringLiteral("sk-test"));

        int answers = 0;
        Result<void> last = VoidResult::ok();
        const auto note = [&](const Result<void> &answer) { ++answers; last = answer; };

        replies = { reply("429 Slow", "{}", "Retry-After: 0\r\n"), reply("200 OK", "{\"data\":{}}") };
        client.checkKey(this, note);
        QTRY_COMPARE_WITH_TIMEOUT(answers, 1, 6000);
        QVERIFY(last.isOk());
        QCOMPARE(seen.size(), 2);
        QVERIFY(seen.first().toLower().contains("authorization: bearer sk-test"));

        replies = { reply("302 Found", "", "Location: http://127.0.0.1:1/\r\n") };
        client.checkKey(this, note);
        QTRY_COMPARE_WITH_TIMEOUT(answers, 2, 4000);
        QVERIFY(last.isErr());

        replies = { reply("200 OK", "{\"choices\":[{\"message\":{\"content\":\"hi\"}}]}") };
        bool heard = false;
        QPointer<AiCall> call = client.chat(QString(), QString(), 1, this, [&](const Result<QString> &) { heard = true; });
        call->stop();
        QTRY_VERIFY(call.isNull());
        QTest::qWait(50);
        QVERIFY(!heard);
    }
};
