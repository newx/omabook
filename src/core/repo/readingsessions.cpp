#include "readingsessions.h"

#include <QHash>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

void ReadingTracker::start(qint64 bookId, const QDateTime &now) {
    m_bookId = bookId;
    m_running = true;
    begin(now);
}

void ReadingTracker::begin(const QDateTime &now) {
    m_rowId = 0;
    m_seconds = 0;
    m_startedAt = now;
    m_lastSeen = now;
}

Result<void> ReadingTracker::touch(QSqlDatabase &db, const QDateTime &now) {
    if (!m_running || m_bookId == 0)
        return VoidResult::ok();

    // A clock set back would otherwise take time away.
    m_seconds += qBound(qint64(0), m_lastSeen.secsTo(now), kLongestPage);
    m_lastSeen = now;
    const Result<void> saved = save(db, now);

    // Past midnight, the rest belongs to the new day.
    if (m_startedAt.toLocalTime().date() != now.toLocalTime().date())
        begin(now);
    return saved;
}

Result<void> ReadingTracker::pause(QSqlDatabase &db, const QDateTime &now) {
    const Result<void> saved = touch(db, now);
    m_running = false;
    return saved;
}

void ReadingTracker::resume(const QDateTime &now) {
    if (m_running || m_bookId == 0)
        return;

    m_running = true;
    m_lastSeen = now;
    // The pause may have run past midnight.
    if (m_startedAt.toLocalTime().date() != now.toLocalTime().date())
        begin(now);
}

Result<void> ReadingTracker::stop(QSqlDatabase &db, const QDateTime &now) {
    const Result<void> saved = pause(db, now);
    m_bookId = 0;
    return saved;
}

Result<void> ReadingTracker::save(QSqlDatabase &db, const QDateTime &now) {
    if (m_seconds < kShortestSession)
        return VoidResult::ok();

    QSqlQuery query(db);
    const QString sql = m_rowId == 0
        ? QStringLiteral("INSERT INTO reading_sessions (book_id, day, started_at, ended_at, seconds) "
                         "VALUES (:book, :day, :started, :ended, :seconds)")
        : QStringLiteral("UPDATE reading_sessions SET ended_at = :ended, seconds = :seconds WHERE id = :id");
    if (!query.prepare(sql))
        return Error::db(query.lastError().text());
    query.bindValue(QStringLiteral(":ended"), now.toUTC().toString(Qt::ISODate));
    query.bindValue(QStringLiteral(":seconds"), m_seconds);
    if (m_rowId == 0) {
        query.bindValue(QStringLiteral(":book"), m_bookId);
        query.bindValue(QStringLiteral(":day"), m_startedAt.toLocalTime().date().toString(Qt::ISODate));
        query.bindValue(QStringLiteral(":started"), m_startedAt.toUTC().toString(Qt::ISODate));
    } else {
        query.bindValue(QStringLiteral(":id"), m_rowId);
    }
    if (!query.exec())
        return Error::db(query.lastError().text());
    if (m_rowId == 0)
        m_rowId = query.lastInsertId().toLongLong();
    return VoidResult::ok();
}

qint64 ReadingStatsRepository::streakOf(const QList<QDate> &days, const QDate &today) {
    if (days.isEmpty() || days.first().daysTo(today) > 1)
        return 0;

    qint64 streak = 1;
    for (qsizetype i = 1; i < days.size() && days.at(i).daysTo(days.at(i - 1)) == 1; ++i)
        ++streak;
    return streak;
}

Result<ReadingStats> ReadingStatsRepository::read(const QDate &today) const {
    ReadingStats stats;
    const QDate first = today.addDays(-29);

    QHash<QDate, qint64> perDay;
    QList<QDate> daysRead;
    {
        QSqlQuery query(m_db);
        if (!query.exec(QStringLiteral("SELECT day, SUM(seconds) FROM reading_sessions "
                                        "GROUP BY day ORDER BY day DESC")))
            return Error::db(query.lastError().text());
        while (query.next()) {
            const QDate day = QDate::fromString(query.value(0).toString(), Qt::ISODate);
            const qint64 seconds = query.value(1).toLongLong();
            stats.totalSeconds += seconds;
            perDay.insert(day, seconds);
            daysRead.append(day);
        }
    }
    for (QDate day = first; day <= today; day = day.addDays(1)) {
        const qint64 seconds = perDay.value(day);
        stats.days.append(ReadingDay { day, seconds });
        stats.recentSeconds += seconds;
        if (seconds > 0)
            ++stats.daysRead;
    }
    stats.streak = streakOf(daysRead, today);

    {
        QSqlQuery query(m_db);
        if (!query.prepare(QStringLiteral(
                "SELECT b.id, b.title, SUM(s.seconds) AS total FROM reading_sessions s "
                "JOIN books b ON b.id = s.book_id WHERE s.day >= :first "
                "GROUP BY b.id ORDER BY total DESC LIMIT 5")))
            return Error::db(query.lastError().text());
        query.bindValue(QStringLiteral(":first"), first.toString(Qt::ISODate));
        if (!query.exec())
            return Error::db(query.lastError().text());
        while (query.next())
            stats.topBooks.append(BookTime { query.value(0).toLongLong(), query.value(1).toString(),
                                             query.value(2).toLongLong() });
    }

    const auto finishedSince = [this](const QDate &day) -> Result<qint64> {
        QSqlQuery query(m_db);
        if (!query.prepare(QStringLiteral("SELECT COUNT(*) FROM books WHERE status = 'finished' "
                                           "AND completed_at >= :since")))
            return Error::db(query.lastError().text());
        query.bindValue(QStringLiteral(":since"), day.startOfDay().toUTC().toString(Qt::ISODate));
        if (!query.exec() || !query.next())
            return Error::db(query.lastError().text());
        return Result<qint64>::ok(query.value(0).toLongLong());
    };
    const Result<qint64> month = finishedSince(QDate(today.year(), today.month(), 1));
    if (month.isErr())
        return month.error();
    const Result<qint64> year = finishedSince(QDate(today.year(), 1, 1));
    if (year.isErr())
        return year.error();
    stats.finishedThisMonth = month.value();
    stats.finishedThisYear = year.value();
    return Result<ReadingStats>::ok(stats);
}
