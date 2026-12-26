// Picking out the passages of a book worth noticing (SPEC §5.8a).
#pragma once

#include "core/ai/prompts.h"
#include "core/models/book.h"
#include "core/result.h"

#include <QList>
#include <QSet>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>

struct AiMark {
    qint64 id = 0;
    int place = 0;
    QString quote;
    QString note;
};

// What is sent, and what is made of the answer. A *place* is a spine section
// of an EPUB or a page of a PDF; a *part* is what is read in one go, which is
// one section or twenty pages.
namespace Highlighter {

constexpr int kPagesPerPart = 20;
constexpr qsizetype kChunk = 12000;
constexpr qsizetype kMaxPart = 250000;
constexpr qsizetype kLeastText = 400;

// The text of every place, empty for one without any. Slow, and touches no
// database, so it can run anywhere.
QStringList placesOf(BookFormat format, const QString &path);

int partOf(int place, bool pdf);
int partCount(const QStringList &places, bool pdf);
QStringList placesIn(int part, const QStringList &places, bool pdf);
// A title page or a picture is not worth a request, nor is text that came out
// of a PDF as noise.
bool worthReading(const QStringList &places);

// Some books put everything in one section. Cut at the ends of sentences, so
// that no quote straddles two pieces.
QStringList chunks(const QStringList &places);

Prompt prompt(const QString &chunk, const Whereabouts &where);

// The marks in an answer that are really in the text, quoted as the book has
// them. `firstPlace` is where `places` starts.
Result<QList<AiMark>> read(const QString &answer, const QStringList &places, int firstPlace, qsizetype chunkSize);

// The stretch of `text` that says `quote`, whatever was done to its spacing,
// punctuation and case. Empty when it is not there.
QString locate(const QString &text, const QString &quote);

} // namespace Highlighter

class AiMarkStore {
public:
    explicit AiMarkStore(QSqlDatabase &db) : m_db(db) { }

    // In reading order.
    Result<QList<AiMark>> forBook(qint64 bookId) const;
    Result<QSet<int>> partsRead(qint64 bookId) const;
    // Both the marks and the fact that the part was read, or neither.
    Result<void> put(qint64 bookId, int part, const QList<AiMark> &marks);
    Result<void> remove(qint64 id);
    // The marks and the record of what was read.
    Result<void> forget(qint64 bookId);

private:
    QSqlDatabase &m_db;
};
