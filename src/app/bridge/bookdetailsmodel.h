// BookDetailsModel -- one book, in full, for its page.
//
// The fields travel as a map rather than a property each: the page reads and
// writes them as a set, and nothing binds to one of them alone.
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class BookDetailsModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(qint64 book_id READ bookId NOTIFY changed)
    // Empty when nothing is loaded. Keys: title, authors, description,
    // publisher, published, language, isbn, series, series_index, pages,
    // format, path, file_exists, size, cover, category, status, progress,
    // favorite, queued, archived, added, started, completed, text_quality, rating.
    Q_PROPERTY(QVariantMap book READ book NOTIFY changed)
    // [{id, name}]
    Q_PROPERTY(QVariantList tags READ tags NOTIFY changed)
    // The hand-made shelves it is on, [{id, name}], and the names of all of them.
    Q_PROPERTY(QVariantList shelves READ shelves NOTIFY changed)
    Q_PROPERTY(QStringList all_shelves READ allShelves NOTIFY changed)
    Q_PROPERTY(QStringList all_tags READ allTags NOTIFY changed)
    Q_PROPERTY(QStringList all_categories READ allCategories NOTIFY changed)
    // Why the last change was refused; empty when it was not.
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit BookDetailsModel(QObject *parent = nullptr);

    qint64 bookId() const { return m_bookId; }
    QVariantMap book() const { return m_book; }
    QVariantList tags() const { return m_tags; }
    QVariantList shelves() const { return m_shelves; }
    QStringList allShelves() const { return m_allShelves; }
    QStringList allTags() const { return m_allTags; }
    QStringList allCategories() const { return m_allCategories; }
    QString error() const { return m_error; }

    Q_INVOKABLE void load(qint64 bookId);
    Q_INVOKABLE void reload() { load(m_bookId); }

    // Takes the editable subset of `book`'s keys. Returns whether it saved.
    Q_INVOKABLE bool save(const QVariantMap &fields);
    // An empty name takes the book out of its category.
    Q_INVOKABLE void setCategory(const QString &name);
    Q_INVOKABLE void addTag(const QString &name);
    Q_INVOKABLE void removeTag(qint64 tagId);
    // Makes the shelf if there is none by that name.
    Q_INVOKABLE void addToShelf(const QString &name);
    Q_INVOKABLE void removeFromShelf(qint64 shelfId);
    // Zero takes the rating off.
    Q_INVOKABLE void setRating(int rating);
    Q_INVOKABLE void setStatus(const QString &status);
    Q_INVOKABLE void setArchived(bool archived);

signals:
    void changed();
    void errorChanged();
    // Something the sidebar or the grid also shows has moved.
    void libraryChanged();

private:
    void setError(const QString &error);
    void finish(const QString &error);

    qint64 m_bookId = 0;
    QVariantMap m_book;
    QVariantList m_tags;
    QVariantList m_shelves;
    QStringList m_allShelves;
    QStringList m_allTags;
    QStringList m_allCategories;
    QString m_error;
};
