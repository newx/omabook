#include "summarystore.h"

#include "core/models/book.h"

#include <QSqlError>
#include <QSqlQuery>

Result<QString> SummaryStore::get(qint64 bookId, const QString &chapter) const {
    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral("SELECT text FROM chapter_summaries WHERE book_id = :book AND chapter = :chapter")))
        return Error::db(query.lastError().text());
    query.bindValue(QStringLiteral(":book"), bookId);
    query.bindValue(QStringLiteral(":chapter"), chapter);
    if (!query.exec())
        return Error::db(query.lastError().text());
    return Result<QString>::ok(query.next() ? query.value(0).toString() : QString());
}

Result<void> SummaryStore::put(qint64 bookId, const QString &chapter, const QString &text, const QString &model) {
    QSqlQuery query(m_db);
    if (!query.prepare(QStringLiteral(
            "INSERT OR REPLACE INTO chapter_summaries (book_id, chapter, text, model, created_at) "
            "VALUES (:book, :chapter, :text, :model, :now)")))
        return Error::db(query.lastError().text());
    query.bindValue(QStringLiteral(":book"), bookId);
    query.bindValue(QStringLiteral(":chapter"), chapter);
    query.bindValue(QStringLiteral(":text"), text);
    query.bindValue(QStringLiteral(":model"), model);
    query.bindValue(QStringLiteral(":now"), nowIso8601());
    if (!query.exec())
        return Error::db(query.lastError().text());
    return VoidResult::ok();
}
