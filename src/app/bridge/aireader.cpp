#include "aireader.h"

#include "core/ai/summarystore.h"
#include "core/ai/vectors.h"
#include "core/db/database.h"
#include "core/import/pdf.h"
#include "core/repo/bookrepository.h"

#include <QFutureWatcher>
#include <QRegularExpression>
#include <QtConcurrent>

namespace {

// Room for a model that thinks before it answers. The length of the answer is
// asked for in words, in the prompt.
constexpr int kMaxTokens = 4000;
constexpr int kPassages = 8;
constexpr int kBatch = 32;
constexpr int kChapterTimeoutMs = 20000;
// A page of a scan gives a line or two of noise.
constexpr qsizetype kLeastText = 40;

const QString kExplain = QStringLiteral("explain");
const QString kSummaries = QStringLiteral("summaries");
const QString kAskBook = QStringLiteral("ask_book");

QSqlDatabase &db() {
    return Database::forCurrentThread().connection();
}

QString excerpt(const QString &text) {
    return text.size() <= 160 ? text : text.left(159) + QStringLiteral("…");
}

} // namespace

AiReader::AiReader(QObject *parent) : QObject(parent) {
    m_chapterTimer.setSingleShot(true);
    m_chapterTimer.setInterval(kChapterTimeoutMs);
    connect(&m_chapterTimer, &QTimer::timeout, this,
            [this] { fail(QStringLiteral("The book did not hand over the chapter's text.")); });
}

template <typename Value>
void AiReader::offThread(std::function<Value()> work, std::function<void(const Value &)> then) {
    auto *watcher = new QFutureWatcher<Value>(this);
    connect(watcher, &QFutureWatcher<Value>::finished, this, [this, watcher, then, generation = m_generation] {
        watcher->deleteLater();
        if (generation == m_generation)
            then(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run(work));
}

bool AiReader::begin(const QString &feature, const QString &heading, const QString &status) {
    stop();
    m_heading = heading;
    m_answer.clear();
    m_sources.clear();
    m_kept = false;
    const bool allowed = m_ai && m_ai->allows(feature);
    m_busy = allowed;
    m_status = allowed ? status : m_ai ? m_ai->refusal(feature) : QString();
    emit changed();
    return allowed;
}

void AiReader::stop() {
    ++m_generation;
    if (m_call)
        m_call->stop();
    m_chapterTimer.stop();
    m_awaitingChapter = false;
    if (!m_busy)
        return;
    m_busy = false;
    m_status.clear();
    emit changed();
}

void AiReader::fail(const QString &message) {
    stop();
    m_status = message;
    emit changed();
}

void AiReader::say(const QString &status) {
    m_status = status;
    emit changed();
}

void AiReader::send(const Prompt &prompt, std::function<void(const QString &)> then) {
    m_call = m_ai->client().chat(prompt.instructions, prompt.text, kMaxTokens, this,
                                 [this, then](const Result<QString> &answer) {
        if (answer.isErr()) {
            fail(answer.error().message);
            return;
        }
        m_busy = false;
        m_status.clear();
        m_answer = Prompts::plain(answer.value());
        if (then)
            then(m_answer);
        emit changed();
    });
}

std::optional<Book> AiReader::book() const {
    const Result<std::optional<Book>> found = BookRepository(db()).find(m_bookId);
    if (found.isErr())
        qWarning("assistant: %s", qUtf8Printable(found.error().message));
    return found.isOk() ? found.value() : std::nullopt;
}

Whereabouts AiReader::whereabouts(const QString &chapter) const {
    const std::optional<Book> open = book();
    return open ? Whereabouts { open->title, open->authorLine(), chapter } : Whereabouts { {}, {}, chapter };
}

void AiReader::withText(const QString &text, int firstPage, int lastPage, std::function<void(const QString &)> then) {
    const auto check = [this, then](const QString &found) {
        // Layout is spaces in a PDF, and spaces are paid for.
        static const QRegularExpression runs(QStringLiteral("[ \\t]{2,}"));
        const QString tidy = QString(found).replace(runs, QStringLiteral(" ")).trimmed();
        if (tidy.size() < kLeastText)
            fail(QStringLiteral("There is not enough text here to work with."));
        else
            then(tidy);
    };
    if (!text.trimmed().isEmpty() || firstPage <= 0) {
        check(text);
        return;
    }
    const std::optional<Book> open = book();
    if (!open) {
        fail(QStringLiteral("The book is no longer in the library."));
        return;
    }
    offThread<QString>([path = open->readablePath(), firstPage, lastPage] {
        return Pdf::extractText(path, firstPage, lastPage).value_or(QString());
    }, check);
}

void AiReader::explain(const QString &mode, const QString &selection, const QString &surrounding,
                       const QString &chapter) {
    const QString heading = mode == QLatin1String("define") ? QStringLiteral("Meaning")
        : mode == QLatin1String("context")                  ? QStringLiteral("Context")
                                                            : QStringLiteral("Explanation");
    if (selection.trimmed().isEmpty() || !begin(kExplain, heading, QStringLiteral("Thinking…")))
        return;
    m_sources = { excerpt(selection.simplified()) };
    send(Prompts::aboutSelection(mode, selection, surrounding, whereabouts(chapter)));
}

void AiReader::summarizePage(const QString &text, int pdfPage, const QString &chapter) {
    if (!begin(kSummaries, QStringLiteral("This page"), QStringLiteral("Summing up the page…")))
        return;
    withText(text, pdfPage, pdfPage, [this, chapter](const QString &page) {
        send(Prompts::pageSummary(page, whereabouts(chapter)));
    });
}

bool AiReader::awaitChapter() {
    if (!begin(kSummaries, QStringLiteral("This chapter"), QStringLiteral("Reading the chapter…")))
        return false;
    m_awaitingChapter = true;
    m_chapterTimer.start();
    return true;
}

void AiReader::summarizeChapter(const QString &key, const QString &title, const QString &text, int firstPage,
                                int lastPage) {
    // Too late, or for a request that has been stopped.
    if (!m_awaitingChapter)
        return;
    m_awaitingChapter = false;
    m_chapterTimer.stop();
    if (key.isEmpty()) {
        fail(QStringLiteral("This book does not say where its chapters begin. Sum up the page instead."));
        return;
    }
    m_chapter = { key, title, text, firstPage, lastPage };
    m_heading = title.isEmpty() ? QStringLiteral("This chapter") : title;

    const Result<QString> stored = SummaryStore(db()).get(m_bookId, key);
    if (stored.isErr())
        qWarning("assistant: %s", qUtf8Printable(stored.error().message));
    if (stored.isOk() && !stored.value().isEmpty()) {
        m_busy = false;
        m_kept = true;
        m_status.clear();
        m_answer = stored.value();
        emit changed();
        return;
    }
    sumUp(m_chapter);
}

void AiReader::redoChapter() {
    if (m_chapter.key.isEmpty())
        return;
    if (begin(kSummaries, m_chapter.title.isEmpty() ? QStringLiteral("This chapter") : m_chapter.title, QString()))
        sumUp(m_chapter);
}

void AiReader::sumUp(const Chapter &chapter) {
    say(QStringLiteral("Summing up the chapter…"));
    withText(chapter.text, chapter.firstPage, chapter.lastPage, [this, chapter](const QString &text) {
        const bool cut = text.size() > Prompts::kMaxChapter;
        send(Prompts::chapterSummary(text, whereabouts(chapter.title)), [this, chapter, cut](const QString &answer) {
            const Result<void> saved = SummaryStore(db()).put(m_bookId, chapter.key, answer, m_ai->chatModel());
            if (saved.isErr())
                m_status = saved.error().message;
            else if (cut)
                m_status = QStringLiteral("The chapter is very long, and only the first part of it was read.");
        });
    });
}

void AiReader::ask(const QString &question, const QString &scope, const QString &pageText, int pdfPage,
                   double fraction) {
    const QString asked = question.trimmed();
    if (asked.isEmpty() || !begin(kAskBook, asked, QStringLiteral("Thinking…")))
        return;
    if (scope == QLatin1String("page")) {
        withText(pageText, pdfPage, pdfPage, [this, asked](const QString &page) {
            send(Prompts::askBook(asked, { page }, whereabouts(), true));
        });
        return;
    }
    // Anything unrecognised is the scope that cannot give the ending away.
    const bool soFar = scope != QLatin1String("book");
    prepare([this, asked, soFar, fraction](int total) { answerFrom(asked, soFar, fraction, total); });
}

void AiReader::prepare(std::function<void(int)> then) {
    const Result<PassageStore::Coverage> have =
        PassageStore(db()).coverage(m_bookId, m_ai->embeddingModel());
    if (have.isErr()) {
        fail(have.error().message);
        return;
    }
    if (have.value().total > 0) {
        embedMore(have.value().total, then);
        return;
    }
    const std::optional<Book> open = book();
    if (!open) {
        fail(QStringLiteral("The book is no longer in the library."));
        return;
    }
    say(QStringLiteral("Reading the book…"));
    offThread<QStringList>([format = open->format, path = open->readablePath()] {
        return PassageStore::split(PassageStore::textOf(format, path));
    }, [this, then](const QStringList &passages) {
        if (passages.isEmpty()) {
            fail(QStringLiteral("This book has no text to answer from. It may be a scan."));
            return;
        }
        const Result<void> stored = PassageStore(db()).put(m_bookId, passages);
        if (stored.isErr())
            fail(stored.error().message);
        else
            embedMore(int(passages.size()), then);
    });
}

void AiReader::embedMore(int total, std::function<void(int)> then) {
    const QString model = m_ai->embeddingModel();
    const Result<QList<Passage>> left = PassageStore(db()).unembedded(m_bookId, model, kBatch);
    const Result<PassageStore::Coverage> have = PassageStore(db()).coverage(m_bookId, model);
    if (left.isErr() || have.isErr()) {
        fail(left.isErr() ? left.error().message : have.error().message);
        return;
    }
    if (left.value().isEmpty()) {
        then(total);
        return;
    }
    say(QStringLiteral("Preparing the book, once: %1 of %2 passages").arg(have.value().embedded).arg(total));
    QStringList texts;
    for (const Passage &passage : left.value())
        texts.append(passage.text);
    m_call = m_ai->client().embed(texts, this, [this, model, total, then, passages = left.value()](
                                                   const Result<QList<QVector<float>>> &vectors) {
        if (vectors.isErr()) {
            // The passages can still be found by their words.
            qWarning("assistant: %s", qUtf8Printable(vectors.error().message));
            then(total);
            return;
        }
        const Result<void> stored = PassageStore(db()).putVectors(model, passages, vectors.value());
        if (stored.isErr())
            fail(stored.error().message);
        else
            embedMore(total, then);
    });
}

void AiReader::answerFrom(const QString &question, bool soFar, double fraction, int total) {
    say(QStringLiteral("Looking for the passages…"));
    const QString model = m_ai->embeddingModel();
    m_call = m_ai->client().embed({ question }, this, [this, question, soFar, fraction, total, model](
                                                          const Result<QList<QVector<float>>> &vectors) {
        std::optional<QVector<float>> vector;
        if (vectors.isOk())
            vector = vectors.value().first();
        else
            qWarning("assistant: %s", qUtf8Printable(vectors.error().message));

        const std::optional<int> before =
            soFar ? std::optional<int>(PassageStore::unreadFrom(fraction, total)) : std::nullopt;
        const Result<QList<Passage>> found =
            PassageStore(db()).find(m_bookId, question, model, vector, kPassages, before);
        if (found.isErr()) {
            fail(found.error().message);
            return;
        }
        if (found.value().isEmpty()) {
            fail(soFar ? QStringLiteral("Nothing in what you have read so far touches on that.")
                       : QStringLiteral("Nothing in the book touches on that."));
            return;
        }
        QStringList texts;
        for (const Passage &passage : found.value()) {
            texts.append(passage.text);
            m_sources.append(excerpt(passage.text));
        }
        say(QStringLiteral("Thinking…"));
        send(Prompts::askBook(question, texts, whereabouts(), soFar));
    });
}
