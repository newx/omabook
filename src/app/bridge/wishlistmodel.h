// WishlistModel -- the books wanted, for the wishlist page.
#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

class WishlistModel : public QObject {
    Q_OBJECT
    // [{id, title, author, note, bookId, acquired}], wanted first
    Q_PROPERTY(QVariantList wishes READ wishes NOTIFY changed)
    Q_PROPERTY(int count_wanted READ countWanted NOTIFY changed)

public:
    explicit WishlistModel(QObject *parent = nullptr);

    QVariantList wishes() const { return m_wishes; }
    int countWanted() const { return m_countWanted; }

    // Also looks for the wanted books among those in the library.
    Q_INVOKABLE void reload();
    // Each returns why it was refused, or "".
    Q_INVOKABLE QString add(const QString &title, const QString &author, const QString &note);
    Q_INVOKABLE void remove(qint64 id);
    Q_INVOKABLE void setAcquired(qint64 id, bool acquired);

signals:
    void changed();

private:
    void read();

    QVariantList m_wishes;
    int m_countWanted = 0;
};
