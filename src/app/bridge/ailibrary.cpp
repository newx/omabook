#include "ailibrary.h"

#include "core/ai/passages.h"
#include "core/db/database.h"
#include "core/repo/bookrepository.h"
#include "core/repo/shelfrepository.h"
#include "core/repo/taxonomy.h"

#include <QFutureWatcher>
#include <QUrl>
#include <QtConcurrent>

namespace {

const QString kSimilar = QStringLiteral("similar");
const QString kAskLibrary = QStringLiteral("ask_library");
const QString kFiling = QStringLiteral("filing");
constexpr int kMaxTokens = 6000;
constexpr int kBatch = 64;
constexpr int kSimilarShown = 8;
constexpr int kPerSearch = 20;
constexpr int kPerTitle = 2;
constexpr int kWithoutModel = 20;

QSqlDatabase &db() {
    return Database::forCurrentThread().connection();
}

std::optional<Librarian::Candidate> candidate(qint64 bookId) {
    const Result<std::optional<BookDetails>> found = BookRepository(db()).details(bookId);
    if (found.isErr())
        qWarning("library assistant: %s", qUtf8Printable(found.error().message));
    if (found.isErr() || !found.value())
        return std::nullopt;
    return Librarian::Candidate { found.value()->book, found.value()->categoryName };
}

} // namespace

void AiLibrary::setAi(AiSettings *ai) {
    if (m_ai == ai)
        return;
    m_ai = ai;
    // Another model, or a switch, changes what counts as compared.
    if (ai)
        connect(ai, &AiSettings::changed, this, [this] {
            if (!m_ai->allows(kSimilar))
                stopComparing();
            if (!m_ai->allows(kAskLibrary))
                stopAsking();
            loadSimilar();
        });
    emit aiChanged();
    loadSimilar();
}

QVariantMap AiLibrary::row(const Book &book, const QString &reason) {
    return { { QStringLiteral("id"), book.id },
             { QStringLiteral("title"), book.title },
             { QStringLiteral("authors"), book.authorLine() },
             { QStringLiteral("cover"),
               book.coverPath.isEmpty() ? QString() : QUrl::fromLocalFile(book.coverPath).toString() },
             { QStringLiteral("reason"), reason } };
}

// --- Books like this one ---------------------------------------------------

void AiLibrary::showBook(qint64 bookId) {
    if (bookId != m_bookId) {
        ++m_filingRun;
        if (m_filingCall)
            m_filingCall->stop();
        m_filing = false;
        m_filingStatus.clear();
        m_suggested = {};
        emit filingChanged();
        m_similarStatus.clear();
    }
    m_bookId = bookId;
    loadSimilar();
}

void AiLibrary::loadSimilar() {
    m_similar.clear();
    m_compared = false;
    m_uncompared = 0;
    if (m_ai && m_bookId > 0 && m_ai->allows(kSimilar)) {
        const BookVectors vectors(db());
        const QString model = m_ai->embeddingModel();
        const Result<QList<BookVectors::Pending>> pending = vectors.pending(model);
        Result<QList<qint64>> ids = vectors.similar(m_bookId, model, kSimilarShown);
        m_compared = ids.isOk() && !ids.value().isEmpty();
        if (ids.isOk() && !m_compared)
            ids = vectors.related(m_bookId, kSimilarShown);
        if (pending.isErr() || ids.isErr())
            m_similarStatus = pending.isErr() ? pending.error().message : ids.error().message;
        if (pending.isOk())
            m_uncompared = int(pending.value().size());
        if (ids.isOk()) {
            for (const qint64 id : ids.value()) {
                if (const auto found = candidate(id))
                    m_similar.append(row(found->book));
            }
        }
    }
    emit similarChanged();
}

void AiLibrary::embedPending(QPointer<AiCall> &call, std::function<void(int)> progress,
                             std::function<void(const Result<void> &)> done) {
    const QString model = m_ai->embeddingModel();
    const Result<QList<BookVectors::Pending>> pending = BookVectors(db()).pending(model);
    if (pending.isErr() || pending.value().isEmpty()) {
        done(pending.isErr() ? Result<void>(pending.error()) : VoidResult::ok());
        return;
    }
    progress(int(pending.value().size()));
    const QList<BookVectors::Pending> batch = pending.value().mid(0, kBatch);
    QStringList texts;
    for (const BookVectors::Pending &book : batch)
        texts.append(book.text);
    call = m_ai->client().embed(texts, this, [this, &call, model, batch, progress, done](
                                                 const Result<QList<QVector<float>>> &vectors) {
        if (vectors.isErr()) {
            done(vectors.error());
            return;
        }
        const Result<void> stored = BookVectors(db()).put(model, batch, vectors.value());
        if (stored.isErr())
            done(stored);
        else
            embedPending(call, progress, done);
    });
}

void AiLibrary::compareBooks() {
    if (m_comparing || !m_ai)
        return;
    if (!m_ai->allows(kSimilar)) {
        m_similarStatus = m_ai->refusal(kSimilar);
        emit similarChanged();
        return;
    }
    m_comparing = true;
    embedPending(m_compareCall, [this](int left) {
        m_similarStatus = left == 1 ? QStringLiteral("Comparing, 1 book to go…")
                                    : QStringLiteral("Comparing, %1 books to go…").arg(left);
        emit similarChanged();
    }, [this](const Result<void> &result) {
        m_comparing = false;
        m_similarStatus = result.isErr() ? result.error().message : QString();
        loadSimilar();
    });
}

void AiLibrary::stopComparing() {
    if (!m_comparing)
        return;
    if (m_compareCall)
        m_compareCall->stop();
    m_comparing = false;
    m_similarStatus.clear();
    loadSimilar();
}

// --- Questions about the library -------------------------------------------

void AiLibrary::sayAnswer(const QString &status) {
    m_answerStatus = status;
    emit answerChanged();
}

void AiLibrary::endAsking(const QString &status) {
    m_asking = false;
    sayAnswer(status);
}

void AiLibrary::stopAsking() {
    if (!m_asking)
        return;
    if (m_askCall)
        m_askCall->stop();
    endAsking(QString());
}

void AiLibrary::ask(const QString &question) {
    const QString asked = question.trimmed();
    if (asked.isEmpty() || !m_ai)
        return;
    stopAsking();
    m_question = asked;
    m_answer.clear();
    m_picks.clear();
    m_shelfName.clear();
    if (!m_ai->allows(kAskLibrary)) {
        endAsking(m_ai->refusal(kAskLibrary));
        return;
    }
    m_asking = true;
    sayAnswer(QStringLiteral("Working out what to look for…"));
    const Prompt prompt = Librarian::planPrompt(asked);
    m_askCall = m_ai->client().chat(prompt.instructions, prompt.text, kMaxTokens, this,
                                    [this, asked](const Result<QString> &answer) {
        if (answer.isErr())
            qWarning("library assistant: %s", qUtf8Printable(answer.error().message));
        const Librarian::Plan plan =
            Librarian::readPlan(answer.isOk() ? answer.value() : QString(), asked);
        embedPending(m_askCall, [this](int left) {
            sayAnswer(QStringLiteral("Comparing books, once: %1 to go…").arg(left));
        }, [this, plan](const Result<void> &embedded) {
            sayAnswer(QStringLiteral("Searching…"));
            if (embedded.isErr()) {
                // Words still find books.
                qWarning("library assistant: %s", qUtf8Printable(embedded.error().message));
                search(plan, {});
                return;
            }
            m_askCall = m_ai->client().embed(plan.searches + plan.titles, this,
                                             [this, plan](const Result<QList<QVector<float>>> &vectors) {
                if (vectors.isErr())
                    qWarning("library assistant: %s", qUtf8Printable(vectors.error().message));
                search(plan, vectors.isOk() ? vectors.value() : QList<QVector<float>>());
            });
        });
    });
}

void AiLibrary::search(const Librarian::Plan &plan, const QList<QVector<float>> &vectors) {
    const BookVectors store(db());
    const BookRepository books(db());
    QList<QList<qint64>> lists;
    const auto byMeaning = [&](qsizetype index, int limit) {
        if (index >= vectors.size())
            return;
        const Result<QList<qint64>> found = store.nearest(m_ai->embeddingModel(), vectors.at(index), limit);
        if (found.isOk())
            lists.append(found.value());
        else
            qWarning("library assistant: %s", qUtf8Printable(found.error().message));
    };
    for (qsizetype i = 0; i < plan.searches.size(); ++i) {
        byMeaning(i, kPerSearch);
        const Result<SearchResult> found = books.search(plan.searches.at(i), BookSort::Title);
        if (found.isErr()) {
            qWarning("library assistant: %s", qUtf8Printable(found.error().message));
            continue;
        }
        QList<qint64> ids;
        for (const Book &book : found.value().books.mid(0, kPerSearch))
            ids.append(book.id);
        lists.append(ids);
    }
    // A title that is not here brings its neighbours, which can be ignored.
    for (qsizetype i = 0; i < plan.titles.size(); ++i)
        byMeaning(plan.searches.size() + i, kPerTitle);

    QList<Librarian::Candidate> candidates;
    for (const qint64 id : Librarian::fuse(lists, Librarian::kMaxCandidates)) {
        if (const auto found = candidate(id))
            candidates.append(*found);
    }
    if (candidates.isEmpty()) {
        endAsking(QStringLiteral("Nothing in the library matches that."));
        return;
    }
    select(candidates);
}

void AiLibrary::select(const QList<Librarian::Candidate> &candidates) {
    sayAnswer(QStringLiteral("Choosing from %1 books…").arg(candidates.size()));
    const Prompt prompt = Librarian::selectPrompt(m_question, candidates);
    m_askCall = m_ai->client().chat(prompt.instructions, prompt.text, kMaxTokens, this,
                                    [this, candidates](const Result<QString> &answer) {
        const Result<Librarian::Selection> selection = answer.isErr()
            ? Result<Librarian::Selection>(answer.error())
            : Librarian::readSelection(answer.value(), candidates);
        if (selection.isErr()) {
            // The books are the answer and the words are extra: what the search
            // found is still worth showing.
            for (const Librarian::Candidate &found : candidates.mid(0, kWithoutModel))
                m_picks.append(row(found.book));
            endAsking(selection.error().message + QStringLiteral(" These are the closest matches."));
            return;
        }
        for (const Librarian::Pick &pick : selection.value().picks) {
            for (const Librarian::Candidate &found : candidates) {
                if (found.book.id == pick.bookId)
                    m_picks.append(row(found.book, pick.reason));
            }
        }
        m_answer = selection.value().explanation;
        m_shelfName = selection.value().shelfName;
        endAsking(m_picks.isEmpty() && m_answer.isEmpty() ? QStringLiteral("Nothing in the library answers that.")
                                                          : QString());
    });
}

QString AiLibrary::saveAsShelf(const QString &name) {
    if (m_picks.isEmpty())
        return QStringLiteral("There are no books to put on it.");
    ShelfRepository shelves(db());
    const Result<qint64> shelf = shelves.create(name, std::nullopt);
    if (shelf.isErr())
        return shelf.error().message;
    QString problem;
    for (const QVariant &pick : std::as_const(m_picks)) {
        const Result<void> added =
            shelves.addBook(shelf.value(), pick.toMap().value(QStringLiteral("id")).toLongLong());
        if (added.isErr())
            problem = added.error().message;
    }
    emit libraryChanged();
    return problem;
}

// --- Where a book belongs --------------------------------------------------

void AiLibrary::suggestFiling() {
    if (m_filing || !m_ai || m_bookId <= 0)
        return;
    m_suggested = {};
    const std::optional<Librarian::Candidate> book = candidate(m_bookId);
    if (!m_ai->allows(kFiling) || !book) {
        m_filingStatus = book ? m_ai->refusal(kFiling) : QStringLiteral("The book is no longer in the library.");
        emit filingChanged();
        return;
    }
    m_filing = true;
    m_filingStatus = QStringLiteral("Thinking…");
    emit filingChanged();
    if (!book->book.description.trimmed().isEmpty()) {
        sendFiling(*book, QString());
        return;
    }
    // Without a description the opening has to do.
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher, book, run = m_filingRun] {
        watcher->deleteLater();
        if (run == m_filingRun)
            sendFiling(*book, watcher->result());
    });
    watcher->setFuture(QtConcurrent::run([format = book->book.format, path = book->book.readablePath()] {
        return PassageStore::textOf(format, path).left(6000);
    }));
}

void AiLibrary::sendFiling(const Librarian::Candidate &book, const QString &opening) {
    const Result<QStringList> categories = CategoryRepository(db()).names();
    const Result<QStringList> tags = TagRepository(db()).names();
    const Result<QList<TaxonomyEntry>> own = TagRepository(db()).forBook(book.book.id);
    if (categories.isErr() || tags.isErr() || own.isErr()) {
        m_filing = false;
        m_filingStatus = QStringLiteral("The categories and tags could not be read.");
        emit filingChanged();
        return;
    }
    QStringList ownTags;
    for (const TaxonomyEntry &tag : own.value())
        ownTags.append(tag.name);
    const Prompt prompt = Librarian::filingPrompt(book, opening, categories.value(), tags.value());
    m_filingCall = m_ai->client().chat(prompt.instructions, prompt.text, kMaxTokens, this,
        [this, categories = categories.value(), tags = tags.value(), category = book.category, ownTags](
            const Result<QString> &answer) {
        m_filing = false;
        const Result<Librarian::Filing> filing = answer.isErr()
            ? Result<Librarian::Filing>(answer.error())
            : Librarian::readFiling(answer.value(), categories, tags, category, ownTags);
        if (filing.isOk())
            m_suggested = filing.value();
        m_filingStatus = filing.isErr() ? filing.error().message
            : m_suggested.category.isEmpty() && m_suggested.tags.isEmpty() ? QStringLiteral("Nothing to add.")
                                                                          : QString();
        emit filingChanged();
    });
}

void AiLibrary::dropCategory() {
    m_suggested.category.clear();
    emit filingChanged();
}

void AiLibrary::dropTag(const QString &tag) {
    m_suggested.tags.removeAll(tag);
    emit filingChanged();
}
