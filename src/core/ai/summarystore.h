// Chapter summaries, kept so that each is paid for once.
#pragma once

#include "core/result.h"

#include <QSqlDatabase>
#include <QString>

class SummaryStore {
public:
    explicit SummaryStore(QSqlDatabase &db) : m_db(db) { }

    // Empty when there is none.
    Result<QString> get(qint64 bookId, const QString &chapter) const;
    Result<void> put(qint64 bookId, const QString &chapter, const QString &text, const QString &model);

private:
    QSqlDatabase &m_db;
};
