// AiLibrary -- books like this one, questions about the library, and where a
// book belongs in it (SPEC §5.8).
//
// Nothing here is sent without a button being pressed. Opening a book's page
// only reads what is already stored.
#pragma once

#include "aisettings.h"
#include "core/ai/bookvectors.h"
#include "core/ai/librarian.h"

#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QVariantList>

#include <functional>

class AiLibrary : public QObject {
    Q_OBJECT
    Q_PROPERTY(AiSettings *ai READ ai WRITE setAi NOTIFY aiChanged)

    // Books like the one whose page is open: [{id, title, authors, cover}].
    Q_PROPERTY(QVariantList similar READ similar NOTIFY similarChanged)
    // Whether those come from comparing books, or only from their tags.
    Q_PROPERTY(bool compared READ compared NOTIFY similarChanged)
    // Books not compared yet, or changed since.
    Q_PROPERTY(int uncompared READ uncompared NOTIFY similarChanged)
    Q_PROPERTY(bool comparing READ comparing NOTIFY similarChanged)
    Q_PROPERTY(QString similar_status READ similarStatus NOTIFY similarChanged)

    Q_PROPERTY(bool asking READ asking NOTIFY answerChanged)
    Q_PROPERTY(QString question READ question NOTIFY answerChanged)
    Q_PROPERTY(QString answer READ answer NOTIFY answerChanged)
    Q_PROPERTY(QString answer_status READ answerStatus NOTIFY answerChanged)
    // [{id, title, authors, cover, reason}]
    Q_PROPERTY(QVariantList picks READ picks NOTIFY answerChanged)
    Q_PROPERTY(QString shelf_name READ shelfName NOTIFY answerChanged)

    Q_PROPERTY(bool filing READ filing NOTIFY filingChanged)
    Q_PROPERTY(QString filing_status READ filingStatus NOTIFY filingChanged)
    // What the model would call it, less what it is called already.
    Q_PROPERTY(QString suggested_category READ suggestedCategory NOTIFY filingChanged)
    Q_PROPERTY(QStringList suggested_tags READ suggestedTags NOTIFY filingChanged)

public:
    explicit AiLibrary(QObject *parent = nullptr) : QObject(parent) { }

    AiSettings *ai() const { return m_ai; }
    void setAi(AiSettings *ai);

    QVariantList similar() const { return m_similar; }
    bool compared() const { return m_compared; }
    int uncompared() const { return m_uncompared; }
    bool comparing() const { return m_comparing; }
    QString similarStatus() const { return m_similarStatus; }
    bool asking() const { return m_asking; }
    QString question() const { return m_question; }
    QString answer() const { return m_answer; }
    QString answerStatus() const { return m_answerStatus; }
    QVariantList picks() const { return m_picks; }
    QString shelfName() const { return m_shelfName; }
    bool filing() const { return m_filing; }
    QString filingStatus() const { return m_filingStatus; }
    QString suggestedCategory() const { return m_suggested.category; }
    QStringList suggestedTags() const { return m_suggested.tags; }

    // The book whose page is open. Reads only.
    Q_INVOKABLE void showBook(qint64 bookId);
    // Sends the details of the books that have not been compared yet.
    Q_INVOKABLE void compareBooks();
    Q_INVOKABLE void stopComparing();

    Q_INVOKABLE void ask(const QString &question);
    Q_INVOKABLE void stopAsking();
    // Puts the picks on a new shelf. Returns why it could not, or "".
    Q_INVOKABLE QString saveAsShelf(const QString &name);

    Q_INVOKABLE void suggestFiling();
    // A suggestion has been taken up, or turned down.
    Q_INVOKABLE void dropCategory();
    Q_INVOKABLE void dropTag(const QString &tag);

signals:
    void aiChanged();
    void similarChanged();
    void answerChanged();
    void filingChanged();
    void libraryChanged();

private:
    // Embeds every book that needs it, a batch at a time.
    void embedPending(QPointer<AiCall> &call, std::function<void(int left)> progress,
                      std::function<void(const Result<void> &)> done);
    void loadSimilar();
    void search(const Librarian::Plan &plan, const QList<QVector<float>> &vectors);
    void select(const QList<Librarian::Candidate> &candidates);
    void sayAnswer(const QString &status);
    void endAsking(const QString &status);
    void sendFiling(const Librarian::Candidate &book, const QString &opening);
    static QVariantMap row(const Book &book, const QString &reason = QString());

    AiSettings *m_ai = nullptr;

    qint64 m_bookId = 0;
    QVariantList m_similar;
    bool m_compared = false;
    int m_uncompared = 0;
    bool m_comparing = false;
    QString m_similarStatus;
    QPointer<AiCall> m_compareCall;

    bool m_asking = false;
    QString m_question;
    QString m_answer;
    QString m_answerStatus;
    QVariantList m_picks;
    QString m_shelfName;
    QPointer<AiCall> m_askCall;

    bool m_filing = false;
    int m_filingRun = 0;
    QString m_filingStatus;
    Librarian::Filing m_suggested;
    QPointer<AiCall> m_filingCall;
};
