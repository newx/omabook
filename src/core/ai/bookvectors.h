// One vector for each book, from what is known about it (SPEC §5.8).
#pragma once

#include "core/result.h"

#include <QList>
#include <QSqlDatabase>
#include <QString>
#include <QVector>

class BookVectors {
public:
    struct Pending {
        qint64 bookId = 0;
        QString text;
        QString hash;
    };

    explicit BookVectors(QSqlDatabase &db) : m_db(db) { }

    // Title, authors, category, tags and description of every book that has no
    // vector from `model`, or has changed since.
    Result<QList<Pending>> pending(const QString &model) const;
    Result<void> put(const QString &model, const QList<Pending> &books, const QList<QVector<float>> &vectors);

    // Closest first, archived books left out.
    Result<QList<qint64>> nearest(const QString &model, const QVector<float> &to, int limit) const;
    // Empty when the book itself has no vector.
    Result<QList<qint64>> similar(qint64 bookId, const QString &model, int limit) const;
    // What there is to go by without vectors: shared tags, then category.
    Result<QList<qint64>> related(qint64 bookId, int limit) const;

private:
    struct Stored {
        qint64 bookId;
        QVector<float> vector;
    };
    Result<QList<Stored>> all(const QString &model) const;
    static QList<qint64> closest(const QList<Stored> &books, const QVector<float> &to, int limit, qint64 except);

    QSqlDatabase &m_db;
};
