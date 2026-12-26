// How long was spent reading, and what it adds up to (SPEC §5.16).
#pragma once

#include "core/result.h"

#include <QDate>
#include <QDateTime>
#include <QList>
#include <QSqlDatabase>
#include <QString>

// Turns signs of reading into time.
//
// A book left open is not being read, so nothing counts wall-clock time.
// Turning a page is the evidence, and it vouches for the time since the last
// one, up to a limit; what lies beyond the limit was spent elsewhere. Written
// down as it goes, so a crash costs one page.
//
// Every call takes the time, which is what lets this be tested without waiting.
class ReadingTracker {
public:
    // The longest anyone is believed to look at one page.
    static constexpr qint64 kLongestPage = 5 * 60;
    // Opening a book to check something is not a reading session.
    static constexpr qint64 kShortestSession = 10;

    void start(qint64 bookId, const QDateTime &now);
    // A page was turned.
    Result<void> touch(QSqlDatabase &db, const QDateTime &now);
    // The window lost the desktop's attention, and got it back.
    Result<void> pause(QSqlDatabase &db, const QDateTime &now);
    void resume(const QDateTime &now);
    Result<void> stop(QSqlDatabase &db, const QDateTime &now);

private:
    Result<void> save(QSqlDatabase &db, const QDateTime &now);
    void begin(const QDateTime &now);

    qint64 m_bookId = 0;
    qint64 m_rowId = 0; // 0 until the session is long enough to keep
    bool m_running = false;
    QDateTime m_startedAt;
    QDateTime m_lastSeen;
    qint64 m_seconds = 0;
};

struct ReadingDay {
    QDate day;
    qint64 seconds = 0;
};

struct BookTime {
    qint64 bookId = 0;
    QString title;
    qint64 seconds = 0;
};

struct ReadingStats {
    QList<ReadingDay> days; // the last thirty, oldest first, empty ones included
    qint64 totalSeconds = 0;
    qint64 recentSeconds = 0;    // over `days`
    qint64 daysRead = 0;         // of `days`, how many had any
    qint64 streak = 0;           // days in a row, up to today or yesterday
    qint64 finishedThisMonth = 0;
    qint64 finishedThisYear = 0;
    QList<BookTime> topBooks;    // over `days`, most first, at most five
};

class ReadingStatsRepository {
public:
    explicit ReadingStatsRepository(QSqlDatabase &db) : m_db(db) { }

    Result<ReadingStats> read(const QDate &today) const;

    // Days in a row that end today, or yesterday: today is not over yet, so
    // not having read so far does not break anything. `days` newest first.
    static qint64 streakOf(const QList<QDate> &days, const QDate &today);

private:
    QSqlDatabase &m_db;
};
