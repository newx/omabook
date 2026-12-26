// AiHighlights -- passages worth noticing in the open book, picked out ahead
// of the reader (SPEC §5.8a).
//
// The one feature that sends text without being asked each time, which is why
// it starts switched off. By itself it reads the chapter on screen and the
// next one, each once; the rest of the book only on request.
#pragma once

#include "aisettings.h"
#include "core/ai/highlighter.h"

#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QVariantList>

#include <functional>

class AiHighlights : public QObject {
    Q_OBJECT
    Q_PROPERTY(AiSettings *ai READ ai WRITE setAi NOTIFY aiChanged)
    Q_PROPERTY(qint64 book_id READ bookId WRITE setBookId NOTIFY bookIdChanged)
    // The section or page on screen, from zero. -1 until the book is open.
    Q_PROPERTY(int place READ place WRITE setPlace NOTIFY placeChanged)
    // [{id, quote, note, place}], latest first, up to the place on screen: the
    // ones ahead would tell what is coming.
    Q_PROPERTY(QVariantList marks READ marks NOTIFY marksChanged)
    // Every one, for the page to paint.
    Q_PROPERTY(QString marks_json READ marksJson NOTIFY marksChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY statusChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    // Parts of the book not read yet; -1 until the book has been looked at.
    Q_PROPERTY(int unread READ unread NOTIFY statusChanged)

public:
    explicit AiHighlights(QObject *parent = nullptr);

    AiSettings *ai() const { return m_ai; }
    void setAi(AiSettings *ai);
    qint64 bookId() const { return m_bookId; }
    void setBookId(qint64 bookId);
    int place() const { return m_place; }
    void setPlace(int place);
    QVariantList marks() const;
    QString marksJson() const;
    bool busy() const { return m_busy; }
    QString status() const { return m_status; }
    int unread() const { return m_unread; }

    // Every part not read yet, or all of it again when there is none.
    Q_INVOKABLE void markBook();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void drop(qint64 id);
    // {id, quote, note, place}, or nothing.
    Q_INVOKABLE QVariantMap mark(qint64 id) const;

signals:
    void aiChanged();
    void bookIdChanged();
    void placeChanged();
    void marksChanged();
    void statusChanged();

private:
    bool allowed() const;
    void lookAhead();
    // The book's text, read once.
    void withPlaces(std::function<void()> then);
    void queue(const QList<int> &parts);
    void nextPart();
    void sendChunk(int part, const QStringList &chunks, int index, QList<AiMark> found);
    void finish(const QString &status);
    void reloadMarks();
    void countUnread();
    // Those worth reading that have not been.
    QList<int> partsLeft() const;

    AiSettings *m_ai = nullptr;
    qint64 m_bookId = 0;
    int m_place = -1;
    QList<AiMark> m_marks;
    bool m_busy = false;
    QString m_status;
    int m_unread = -1;

    Book m_book;
    bool m_pdf = false;
    bool m_read = false;
    QStringList m_places;
    QSet<int> m_done;
    // Answered with something unusable. Not tried again until asked.
    QSet<int> m_skipped;
    QList<int> m_queue;
    // After a failure it waits to be asked, rather than failing at every page.
    bool m_halted = false;
    int m_generation = 0;
    QPointer<AiCall> m_call;
    QTimer m_settle;
};
