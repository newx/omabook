// What a smart shelf asks of a book. Every condition set has to hold; one left
// alone asks nothing.
#pragma once

#include "core/models/book.h"
#include "core/result.h"

#include <QSqlQuery>
#include <QString>
#include <optional>

struct ShelfRule {
    std::optional<BookStatus> status;
    std::optional<BookFormat> format;
    bool favorite = false;
    bool missingDetails = false; // no author, no description, or no cover
    int ratingMin = 0;           // 1-5; 0 = any, unrated included
    int addedWithinDays = 0;     // 0 = whenever
    qint64 categoryId = 0;
    qint64 tagId = 0;

    // A rule asking nothing would be a second "All".
    bool isEmpty() const;

    QString toJson() const;
    static Result<ShelfRule> fromJson(const QString &json);

    // An SQL condition over `books b`, and the values for its placeholders.
    QString where() const;
    void bind(QSqlQuery &query) const;
};
