// SidebarModel -- the fixed views, plus the collapsible Categories and Tags
// lists (SPEC §5.1).
//
// Kept separate from LibraryModel so each has one reason to change: this
// object answers "what can I filter by", the other "what am I looking at".
//
// The taxonomy lists are handed to QML as JSON rather than as two more
// QAbstractListModels: they are small, read-only, and rebuilt wholesale on
// every reload, so a list model's incremental-update machinery would be
// pure ceremony. The book grid, which is large and needs real row
// semantics, uses a proper model instead (LibraryModel).
#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

class SidebarModel : public QObject {
    Q_OBJECT
    // Snake case, and deliberately: the QML reads `sidebarData.count_all` and
    // `sidebarData.categories_json`, and the QML is the contract (CLAUDE.md,
    // "QML conventions"). The C++ accessors stay camelCase; only the
    // QML-visible token differs.
    Q_PROPERTY(int count_all READ countAll NOTIFY countAllChanged)
    Q_PROPERTY(int count_favorites READ countFavorites NOTIFY countFavoritesChanged)
    Q_PROPERTY(int count_reading READ countReading NOTIFY countReadingChanged)
    Q_PROPERTY(int count_queue READ countQueue NOTIFY countQueueChanged)
    Q_PROPERTY(int count_completed READ countCompleted NOTIFY countCompletedChanged)
    Q_PROPERTY(int count_archived READ countArchived NOTIFY countArchivedChanged)
    Q_PROPERTY(QString categories_json READ categoriesJson NOTIFY categoriesJsonChanged)
    // [{id, name, count, smart}]
    Q_PROPERTY(QString shelves_json READ shelvesJson NOTIFY shelvesJsonChanged)
    Q_PROPERTY(QString tags_json READ tagsJson NOTIFY tagsJsonChanged)

public:
    explicit SidebarModel(QObject *parent = nullptr);

    int countAll() const { return m_countAll; }
    int countFavorites() const { return m_countFavorites; }
    int countReading() const { return m_countReading; }
    int countQueue() const { return m_countQueue; }
    int countCompleted() const { return m_countCompleted; }
    int countArchived() const { return m_countArchived; }
    QString categoriesJson() const { return m_categoriesJson; }
    QString shelvesJson() const { return m_shelvesJson; }
    QString tagsJson() const { return m_tagsJson; }

    // Re-read the counts, categories and tags from the database.
    Q_INVOKABLE void reload();

    // Tidy the taxonomy. `filter` is the row's own string, "category:<id>" or
    // "tag:<id>", and for removing also "shelf:<id>". Each returns why it was refused, or "".
    Q_INVOKABLE QString renameEntry(const QString &filter, const QString &name);
    Q_INVOKABLE QString removeEntry(const QString &filter);
    // File a book under a row, which is what dropping it there means.
    Q_INVOKABLE QString assignBook(const QString &filter, qint64 bookId);

    // {name, smart, rule}. The rule's keys are ShelfRule's JSON ones.
    Q_INVOKABLE QVariantMap shelf(qint64 id) const;
    // Zero makes a new one. Returns {id, error}, one of them empty.
    Q_INVOKABLE QVariantMap saveShelf(qint64 id, const QString &name, bool smart, const QVariantMap &rule);

signals:
    void countAllChanged();
    void countFavoritesChanged();
    void countReadingChanged();
    void countQueueChanged();
    void countCompletedChanged();
    void countArchivedChanged();
    void categoriesJsonChanged();
    void tagsJsonChanged();
    void shelvesJsonChanged();

private:
    void setCountAll(int count);
    void setCountFavorites(int count);
    void setCountReading(int count);
    void setCountQueue(int count);
    void setCountCompleted(int count);
    void setCategoriesJson(const QString &json);
    void setTagsJson(const QString &json);

    int m_countAll = 0;
    int m_countFavorites = 0;
    int m_countReading = 0;
    int m_countQueue = 0;
    int m_countCompleted = 0;
    int m_countArchived = 0;
    QString m_categoriesJson = QStringLiteral("[]");
    QString m_shelvesJson = QStringLiteral("[]");
    QString m_tagsJson = QStringLiteral("[]");
};
