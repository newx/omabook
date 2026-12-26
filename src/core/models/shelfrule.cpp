#include "shelfrule.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

bool ShelfRule::isEmpty() const {
    return !status.has_value() && !format.has_value() && !favorite && !missingDetails && ratingMin == 0
        && addedWithinDays == 0 && categoryId == 0 && tagId == 0;
}

QString ShelfRule::toJson() const {
    QJsonObject object;
    if (status.has_value())
        object.insert(QStringLiteral("status"), toString(*status));
    if (format.has_value())
        object.insert(QStringLiteral("format"), toString(*format));
    if (favorite)
        object.insert(QStringLiteral("favorite"), true);
    if (missingDetails)
        object.insert(QStringLiteral("missing_details"), true);
    if (ratingMin > 0)
        object.insert(QStringLiteral("rating_min"), ratingMin);
    if (addedWithinDays > 0)
        object.insert(QStringLiteral("added_within_days"), addedWithinDays);
    if (categoryId > 0)
        object.insert(QStringLiteral("category_id"), categoryId);
    if (tagId > 0)
        object.insert(QStringLiteral("tag_id"), tagId);
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

Result<ShelfRule> ShelfRule::fromJson(const QString &json) {
    QJsonParseError problem;
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8(), &problem);
    if (problem.error != QJsonParseError::NoError || !document.isObject())
        return Error::decode(QStringLiteral("This shelf's rule could not be read."));

    const QJsonObject object = document.object();
    ShelfRule rule;
    const QString status = object.value(QStringLiteral("status")).toString();
    if (!status.isEmpty()) {
        const Result<BookStatus> parsed = fromString<BookStatus>(status);
        if (parsed.isErr())
            return parsed.error();
        rule.status = parsed.value();
    }
    const QString format = object.value(QStringLiteral("format")).toString();
    if (!format.isEmpty()) {
        const Result<BookFormat> parsed = fromString<BookFormat>(format);
        if (parsed.isErr())
            return parsed.error();
        rule.format = parsed.value();
    }
    rule.favorite = object.value(QStringLiteral("favorite")).toBool();
    rule.missingDetails = object.value(QStringLiteral("missing_details")).toBool();
    rule.ratingMin = qBound(0, object.value(QStringLiteral("rating_min")).toInt(), 5);
    rule.addedWithinDays = qMax(0, object.value(QStringLiteral("added_within_days")).toInt());
    rule.categoryId = object.value(QStringLiteral("category_id")).toInteger();
    rule.tagId = object.value(QStringLiteral("tag_id")).toInteger();
    return Result<ShelfRule>::ok(rule);
}

QString ShelfRule::where() const {
    QStringList conditions;
    if (status.has_value())
        conditions << QStringLiteral("b.status = :ruleStatus");
    if (format.has_value())
        conditions << QStringLiteral("b.format = :ruleFormat");
    if (favorite)
        conditions << QStringLiteral("b.is_favorite = 1");
    if (missingDetails)
        conditions << QStringLiteral("(b.authors = '[]' OR COALESCE(b.description, '') = '' "
                                     "OR COALESCE(b.cover_path, '') = '')");
    if (ratingMin > 0)
        conditions << QStringLiteral("b.rating >= :ruleRating");
    if (addedWithinDays > 0)
        conditions << QStringLiteral("b.added_at >= :ruleAddedSince");
    if (categoryId > 0)
        conditions << QStringLiteral("b.category_id = :ruleCategory");
    if (tagId > 0)
        conditions << QStringLiteral("EXISTS (SELECT 1 FROM book_tags rt "
                                     "WHERE rt.book_id = b.id AND rt.tag_id = :ruleTag)");
    return conditions.isEmpty() ? QStringLiteral("1 = 1") : conditions.join(QStringLiteral(" AND "));
}

void ShelfRule::bind(QSqlQuery &query) const {
    if (status.has_value())
        query.bindValue(QStringLiteral(":ruleStatus"), toString(*status));
    if (format.has_value())
        query.bindValue(QStringLiteral(":ruleFormat"), toString(*format));
    if (ratingMin > 0)
        query.bindValue(QStringLiteral(":ruleRating"), ratingMin);
    if (addedWithinDays > 0)
        query.bindValue(QStringLiteral(":ruleAddedSince"),
                        QDateTime::currentDateTimeUtc().addDays(-addedWithinDays).toString(Qt::ISODate));
    if (categoryId > 0)
        query.bindValue(QStringLiteral(":ruleCategory"), categoryId);
    if (tagId > 0)
        query.bindValue(QStringLiteral(":ruleTag"), tagId);
}
