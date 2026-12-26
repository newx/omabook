#include "readingstats.h"

#include "core/db/database.h"

#include <QLocale>

namespace {

void report(const Result<void> &result) {
    if (result.isErr())
        qWarning("could not record reading time: %s", qUtf8Printable(result.error().message));
}

QString inWords(qint64 seconds) {
    const qint64 minutes = (seconds + 30) / 60;
    if (minutes < 60)
        return QStringLiteral("%1 min").arg(minutes);
    if (minutes % 60 == 0)
        return QStringLiteral("%1 h").arg(minutes / 60);
    return QStringLiteral("%1 h %2 min").arg(minutes / 60).arg(minutes % 60);
}

} // namespace

void ReadingClock::start(qint64 bookId) {
    m_tracker.start(bookId, QDateTime::currentDateTime());
}

void ReadingClock::touch() {
    report(m_tracker.touch(Database::forCurrentThread().connection(), QDateTime::currentDateTime()));
}

void ReadingClock::setActive(bool active) {
    if (active)
        m_tracker.resume(QDateTime::currentDateTime());
    else
        report(m_tracker.pause(Database::forCurrentThread().connection(), QDateTime::currentDateTime()));
}

void ReadingClock::stop() {
    report(m_tracker.stop(Database::forCurrentThread().connection(), QDateTime::currentDateTime()));
}

void ReadingStatsModel::reload() {
    const Result<ReadingStats> read =
        ReadingStatsRepository(Database::forCurrentThread().connection()).read(QDate::currentDate());
    if (read.isErr()) {
        qWarning("could not read reading stats: %s", qUtf8Printable(read.error().message));
        return;
    }

    const ReadingStats &stats = read.value();
    m_days.clear();
    for (const ReadingDay &day : stats.days) {
        m_days.append(QVariantMap {
            { QStringLiteral("label"), QLocale().toString(day.day, QStringLiteral("ddd d MMM")) },
            { QStringLiteral("minutes"), static_cast<double>(day.seconds) / 60.0 },
            { QStringLiteral("time"), inWords(day.seconds) },
        });
    }
    m_topBooks.clear();
    for (const BookTime &book : stats.topBooks) {
        m_topBooks.append(QVariantMap {
            { QStringLiteral("bookId"), book.bookId },
            { QStringLiteral("title"), book.title },
            { QStringLiteral("time"), inWords(book.seconds) },
        });
    }
    m_figures = {
        { QStringLiteral("total"), inWords(stats.totalSeconds) },
        { QStringLiteral("recent"), inWords(stats.recentSeconds) },
        { QStringLiteral("average"), inWords(stats.daysRead > 0 ? stats.recentSeconds / stats.daysRead : 0) },
        { QStringLiteral("streak"), stats.streak },
        { QStringLiteral("finished_month"), stats.finishedThisMonth },
        { QStringLiteral("finished_year"), stats.finishedThisYear },
    };
    emit changed();
}
