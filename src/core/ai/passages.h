// A book's text cut into passages, and finding the ones a question is about
// (SPEC §5.7).
#pragma once

#include "core/models/book.h"
#include "core/result.h"

#include <QSqlDatabase>
#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

struct Passage {
    qint64 id = 0;
    int ordinal = 0;
    QString text;
    float score = 0;
};

class PassageStore {
public:
    explicit PassageStore(QSqlDatabase &db) : m_db(db) { }

    // The book's text in reading order, or empty when it has none, as a scan
    // does. Slow, and touches no database, so it can run anywhere.
    static QString textOf(BookFormat format, const QString &path);

    // Cut at paragraphs, a paragraph or two to a passage: small enough to be a
    // precise answer, large enough to make sense alone.
    static QStringList split(const QString &text);

    // Replaces whatever the book had.
    Result<void> put(qint64 bookId, const QStringList &passages);

    struct Coverage {
        int total = 0;
        int embedded = 0; // with the model asked about
    };
    Result<Coverage> coverage(qint64 bookId, const QString &model) const;
    // Those `model` has not seen yet.
    Result<QList<Passage>> unembedded(qint64 bookId, const QString &model, int limit) const;
    Result<void> putVectors(const QString &model, const QList<Passage> &passages,
                            const QList<QVector<float>> &vectors);

    // The passages closest to the question, in reading order. Without a vector
    // it goes by words alone. `before` keeps to the passages ahead of that one.
    Result<QList<Passage>> find(qint64 bookId, const QString &question, const QString &model,
                                const std::optional<QVector<float>> &vector, int limit,
                                std::optional<int> before) const;

    // The first passage somebody this far in has not finished. Errs on the
    // early side: a missing passage costs an answer, an extra one the ending.
    static int unreadFrom(double fraction, int total);

    // Terms for an FTS5 query, quoted so punctuation cannot be read as syntax.
    static QString ftsTerms(const QString &question);

private:
    QSqlDatabase &m_db;
};
