// ReadingClock feeds the time spent in the reader into the database;
// ReadingStatsModel reads back what it adds up to.
#pragma once

#include "core/repo/readingsessions.h"

#include <QObject>
#include <QVariantList>
#include <QVariantMap>

class ReadingClock : public QObject {
    Q_OBJECT

public:
    explicit ReadingClock(QObject *parent = nullptr) : QObject(parent) { }
    ~ReadingClock() override { stop(); }

    Q_INVOKABLE void start(qint64 bookId);
    Q_INVOKABLE void touch();
    Q_INVOKABLE void setActive(bool active);
    Q_INVOKABLE void stop();

private:
    ReadingTracker m_tracker;
};

class ReadingStatsModel : public QObject {
    Q_OBJECT
    // [{label, minutes}], thirty of them, oldest first
    Q_PROPERTY(QVariantList days READ days NOTIFY changed)
    // {total, recent, average, streak, finished_month, finished_year}; the
    // first three are durations already in words.
    Q_PROPERTY(QVariantMap figures READ figures NOTIFY changed)
    // [{bookId, title, time}]
    Q_PROPERTY(QVariantList top_books READ topBooks NOTIFY changed)

public:
    explicit ReadingStatsModel(QObject *parent = nullptr) : QObject(parent) { }

    QVariantList days() const { return m_days; }
    QVariantMap figures() const { return m_figures; }
    QVariantList topBooks() const { return m_topBooks; }

    Q_INVOKABLE void reload();

signals:
    void changed();

private:
    QVariantList m_days;
    QVariantMap m_figures;
    QVariantList m_topBooks;
};
