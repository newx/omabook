// OnlineMetadata -- look a book up in Open Library, and in Google Books when
// there is a key for it.
//
// Off until switched on in Settings, and `enabled` is checked here rather than
// trusted to the screen: this is one of the few places in the app that talks
// to anybody, and it sends the title and author of a book when it does.
#pragma once

#include "core/online/bookmatch.h"

#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QVariantList>

#include <functional>

class OnlineMetadata : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool has_google_key READ hasGoogleKey NOTIFY hasGoogleKeyChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString status_line READ statusLine NOTIFY statusLineChanged)
    // [{source, title, authors, published, publisher, pages, thumbnail}]
    Q_PROPERTY(QVariantList results READ results NOTIFY resultsChanged)
    // Working through the whole library, as against looking up one book.
    Q_PROPERTY(bool filling READ filling NOTIFY busyChanged)

public:
    explicit OnlineMetadata(QObject *parent = nullptr);

    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    bool hasGoogleKey() const { return m_hasGoogleKey; }
    bool busy() const { return m_busy; }
    bool filling() const { return m_filling; }
    QString statusLine() const { return m_statusLine; }
    QVariantList results() const;

    // Empty forgets the key. Returns why it could not be stored, or "".
    Q_INVOKABLE QString setGoogleKey(const QString &key);

    Q_INVOKABLE void search(qint64 bookId);
    // `mode` is "blanks", "everything" or "cover".
    Q_INVOKABLE void apply(int index, const QString &mode);
    // Fill the blanks of every book that has some, from matches that leave no
    // doubt. One book at a time and unhurried: Open Library is run on donations.
    Q_INVOKABLE void fillLibrary();
    Q_INVOKABLE void stop();

signals:
    void enabledChanged();
    void hasGoogleKeyChanged();
    void busyChanged();
    void statusLineChanged();
    void resultsChanged();
    // `bookId` is not what it was.
    void applied(qint64 bookId);

private:
    using Found = std::function<void(const QList<BookMatch> &matches, const QString &error)>;

    void find(const Book &book, const QString &isbn, Found done);
    void get(const QUrl &url, const QByteArray &googleKey,
             std::function<void(const Result<QByteArray> &)> done);
    void applyMatch(qint64 bookId, const BookMatch &match, const QString &mode,
                    std::function<void(const QString &error)> done);
    void fillNext();
    void finishFilling();
    void setBusy(bool busy);
    void setStatusLine(const QString &statusLine);

    QNetworkAccessManager m_network;
    bool m_enabled = false;
    bool m_hasGoogleKey = false;
    bool m_busy = false;
    bool m_filling = false;
    // Bumped by every new search and by stop(), so an answer that arrives
    // after the question changed is recognised and dropped.
    int m_generation = 0;
    QString m_statusLine;
    qint64 m_bookId = 0;
    QList<BookMatch> m_matches;
    QList<qint64> m_pending;
    int m_checked = 0;
    int m_filled = 0;
};
