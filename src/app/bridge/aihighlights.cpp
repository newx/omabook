#include "aihighlights.h"

#include "core/db/database.h"
#include "core/repo/bookrepository.h"

#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtConcurrent>

namespace {

const QString kHighlights = QStringLiteral("highlights");
constexpr int kMaxTokens = 4000;
// Leafing through a book is not reading it.
constexpr int kSettleMs = 3000;

QSqlDatabase &db() {
    return Database::forCurrentThread().connection();
}

QVariantMap row(const AiMark &mark) {
    return { { QStringLiteral("id"), mark.id },
             { QStringLiteral("quote"), mark.quote },
             { QStringLiteral("note"), mark.note },
             { QStringLiteral("place"), mark.place } };
}

} // namespace

AiHighlights::AiHighlights(QObject *parent) : QObject(parent) {
    m_settle.setSingleShot(true);
    m_settle.setInterval(kSettleMs);
    connect(&m_settle, &QTimer::timeout, this, &AiHighlights::lookAhead);
}

bool AiHighlights::allowed() const {
    return m_ai && m_ai->allows(kHighlights);
}

void AiHighlights::setAi(AiSettings *ai) {
    if (m_ai == ai)
        return;
    m_ai = ai;
    if (ai)
        connect(ai, &AiSettings::changed, this, [this] {
            if (!allowed())
                stop();
            // A new key or model may have put right what went wrong.
            m_halted = false;
            reloadMarks();
            m_settle.start();
        });
    emit aiChanged();
    reloadMarks();
}

void AiHighlights::setBookId(qint64 bookId) {
    if (m_bookId == bookId)
        return;
    stop();
    m_bookId = bookId;
    m_places.clear();
    m_skipped.clear();
    m_read = false;
    m_halted = false;
    m_unread = -1;
    emit bookIdChanged();
    reloadMarks();
}

void AiHighlights::setPlace(int place) {
    if (m_place == place)
        return;
    m_place = place;
    emit placeChanged();
    emit marksChanged();
    m_settle.start();
}

QVariantList AiHighlights::marks() const {
    QVariantList rows;
    for (const AiMark &mark : m_marks) {
        if (mark.place <= m_place)
            rows.prepend(row(mark));
    }
    return rows;
}

QString AiHighlights::marksJson() const {
    QJsonArray items;
    for (const AiMark &mark : m_marks)
        items.append(QJsonObject { { QStringLiteral("id"), mark.id },
                                   { QStringLiteral("place"), mark.place },
                                   { QStringLiteral("quote"), mark.quote } });
    return QString::fromUtf8(QJsonDocument(items).toJson(QJsonDocument::Compact));
}

QVariantMap AiHighlights::mark(qint64 id) const {
    for (const AiMark &mark : m_marks) {
        if (mark.id == id)
            return row(mark);
    }
    return {};
}

void AiHighlights::reloadMarks() {
    m_marks.clear();
    m_done.clear();
    if (m_bookId > 0 && allowed()) {
        const AiMarkStore store(db());
        const Result<QList<AiMark>> marks = store.forBook(m_bookId);
        const Result<QSet<int>> done = store.partsRead(m_bookId);
        if (marks.isErr() || done.isErr()) {
            m_status = marks.isErr() ? marks.error().message : done.error().message;
            emit statusChanged();
        } else {
            m_marks = marks.value();
            m_done = done.value();
        }
    }
    emit marksChanged();
}

void AiHighlights::drop(qint64 id) {
    const Result<void> removed = AiMarkStore(db()).remove(id);
    if (removed.isErr()) {
        m_status = removed.error().message;
        emit statusChanged();
    }
    reloadMarks();
}

void AiHighlights::withPlaces(std::function<void()> then) {
    if (m_read) {
        then();
        return;
    }
    const Result<std::optional<Book>> found = BookRepository(db()).find(m_bookId);
    if (found.isErr() || !found.value()) {
        finish(found.isErr() ? found.error().message : QStringLiteral("The book is no longer in the library."));
        return;
    }
    m_book = *found.value();
    m_pdf = m_book.format == BookFormat::Pdf;
    m_busy = true;
    emit statusChanged();
    auto *watcher = new QFutureWatcher<QStringList>(this);
    connect(watcher, &QFutureWatcher<QStringList>::finished, this, [this, watcher, then, run = m_generation] {
        watcher->deleteLater();
        if (run != m_generation)
            return;
        m_places = watcher->result();
        m_read = true;
        m_busy = false;
        countUnread();
        then();
    });
    watcher->setFuture(QtConcurrent::run(
        [format = m_book.format, path = m_book.readablePath()] { return Highlighter::placesOf(format, path); }));
}

QList<int> AiHighlights::partsLeft() const {
    QList<int> parts;
    for (int part = 0; part < Highlighter::partCount(m_places, m_pdf); ++part) {
        if (!m_done.contains(part) && Highlighter::worthReading(Highlighter::placesIn(part, m_places, m_pdf)))
            parts.append(part);
    }
    return parts;
}

void AiHighlights::countUnread() {
    m_unread = int(partsLeft().size());
    emit statusChanged();
}

void AiHighlights::lookAhead() {
    if (!allowed() || m_halted || m_busy || m_place < 0 || m_bookId <= 0)
        return;
    withPlaces([this] {
        const int here = Highlighter::partOf(m_place, m_pdf);
        QList<int> wanted;
        // The next one with something in it: a picture between two chapters is
        // not the next chapter.
        for (int part = here; part < Highlighter::partCount(m_places, m_pdf); ++part) {
            if (!Highlighter::worthReading(Highlighter::placesIn(part, m_places, m_pdf)))
                continue;
            if (!m_done.contains(part) && !m_skipped.contains(part))
                wanted.append(part);
            if (part > here)
                break;
        }
        if (!wanted.isEmpty())
            queue(wanted);
    });
}

void AiHighlights::markBook() {
    if (m_busy || !m_ai)
        return;
    if (!allowed()) {
        m_status = m_ai->refusal(kHighlights);
        emit statusChanged();
        return;
    }
    m_halted = false;
    m_skipped.clear();
    withPlaces([this] {
        if (partsLeft().isEmpty() && !m_done.isEmpty()) {
            const Result<void> forgotten = AiMarkStore(db()).forget(m_bookId);
            if (forgotten.isErr()) {
                finish(forgotten.error().message);
                return;
            }
            reloadMarks();
        }
        const QList<int> parts = partsLeft();
        if (parts.isEmpty())
            finish(QStringLiteral("This book has no text to read. It may be a scan."));
        else
            queue(parts);
    });
}

void AiHighlights::queue(const QList<int> &parts) {
    m_queue = parts;
    m_busy = true;
    nextPart();
}

void AiHighlights::nextPart() {
    if (m_queue.isEmpty()) {
        finish(QString());
        // The reader may have moved on in the meantime.
        m_settle.start();
        return;
    }
    m_status = m_queue.size() == 1 ? QStringLiteral("Reading ahead…")
                                   : QStringLiteral("Reading, %1 parts to go…").arg(m_queue.size());
    emit statusChanged();
    const int part = m_queue.takeFirst();
    sendChunk(part, Highlighter::chunks(Highlighter::placesIn(part, m_places, m_pdf)), 0, {});
}

void AiHighlights::sendChunk(int part, const QStringList &chunks, int index, QList<AiMark> found) {
    if (index >= chunks.size()) {
        const Result<void> stored = AiMarkStore(db()).put(m_bookId, part, found);
        if (stored.isErr()) {
            m_halted = true;
            finish(stored.error().message);
            return;
        }
        reloadMarks();
        countUnread();
        nextPart();
        return;
    }
    const Prompt prompt =
        Highlighter::prompt(chunks.at(index), { m_book.title, m_book.authorLine(), QString() });
    m_call = m_ai->client().chat(prompt.instructions, prompt.text, kMaxTokens, this,
                                 [this, part, chunks, index, found](const Result<QString> &answer) {
        if (answer.isErr()) {
            m_halted = true;
            finish(answer.error().message);
            return;
        }
        const Result<QList<AiMark>> marks =
            Highlighter::read(answer.value(), Highlighter::placesIn(part, m_places, m_pdf),
                              m_pdf ? part * Highlighter::kPagesPerPart : part, chunks.at(index).size());
        if (marks.isErr()) {
            // One odd answer should not end a whole book.
            qWarning("highlights: part %d: %s", part, qUtf8Printable(marks.error().message));
            m_skipped.insert(part);
            nextPart();
            return;
        }
        QList<AiMark> all = found;
        for (const AiMark &mark : marks.value()) {
            const bool repeated = std::any_of(all.cbegin(), all.cend(),
                                              [&mark](const AiMark &other) { return other.quote == mark.quote; });
            if (!repeated)
                all.append(mark);
        }
        sendChunk(part, chunks, index + 1, all);
    });
}

void AiHighlights::finish(const QString &status) {
    m_queue.clear();
    m_busy = false;
    m_status = status;
    emit statusChanged();
}

void AiHighlights::stop() {
    ++m_generation;
    m_settle.stop();
    if (!m_busy)
        return;
    if (m_call)
        m_call->stop();
    // Stopped by hand: it should not start again at the next page.
    m_halted = true;
    finish(QString());
}
