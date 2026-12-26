// AiReader -- explanations, summaries and questions about the open book
// (SPEC §5.6, §5.7). One thing at a time: a new request replaces the last.
#pragma once

#include "aisettings.h"
#include "core/ai/passages.h"
#include "core/ai/prompts.h"

#include <QObject>
#include <QPointer>
#include <QTimer>

#include <functional>

class AiReader : public QObject {
    Q_OBJECT
    Q_PROPERTY(AiSettings *ai MEMBER m_ai NOTIFY aiChanged)
    Q_PROPERTY(qint64 book_id MEMBER m_bookId NOTIFY bookIdChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // What it is doing, or what went wrong.
    Q_PROPERTY(QString status READ status NOTIFY changed)
    // What the answer below is: "Explanation", a chapter's name, the question.
    Q_PROPERTY(QString heading READ heading NOTIFY changed)
    Q_PROPERTY(QString answer READ answer NOTIFY changed)
    // Openings of the passages it was answered from.
    Q_PROPERTY(QStringList sources READ sources NOTIFY changed)
    // This summary is an earlier one, and can be asked for again.
    Q_PROPERTY(bool kept READ kept NOTIFY changed)

public:
    explicit AiReader(QObject *parent = nullptr);

    bool busy() const { return m_busy; }
    QString status() const { return m_status; }
    QString heading() const { return m_heading; }
    QString answer() const { return m_answer; }
    QStringList sources() const { return m_sources; }
    bool kept() const { return m_kept; }

    // `mode` is "explain", "context" or "define".
    Q_INVOKABLE void explain(const QString &mode, const QString &selection, const QString &surrounding,
                             const QString &chapter);
    // A PDF page has a number instead of text.
    Q_INVOKABLE void summarizePage(const QString &text, int pdfPage, const QString &chapter);

    // Two halves, because the page has to be asked for the chapter's text and
    // answers later. The first says so and starts the clock.
    Q_INVOKABLE bool awaitChapter();
    // `key` names the chapter within its book. An empty one says there is none.
    // For a PDF the pages stand in for the text.
    Q_INVOKABLE void summarizeChapter(const QString &key, const QString &title, const QString &text,
                                      int firstPage, int lastPage);
    // The last chapter summed up, afresh.
    Q_INVOKABLE void redoChapter();

    // `scope` is "page", "so_far" or "book".
    Q_INVOKABLE void ask(const QString &question, const QString &scope, const QString &pageText, int pdfPage,
                         double fraction);

    Q_INVOKABLE void stop();

signals:
    void aiChanged();
    void bookIdChanged();
    void changed();

private:
    struct Chapter {
        QString key, title, text;
        int firstPage = 0, lastPage = 0;
    };

    // False, with the reason on show, when the feature is off.
    bool begin(const QString &feature, const QString &heading, const QString &status);
    void fail(const QString &message);
    void say(const QString &status);
    void send(const Prompt &prompt, std::function<void(const QString &answer)> then = {});
    void sumUp(const Chapter &chapter);
    // `text`, or the pages when it is empty.
    void withText(const QString &text, int firstPage, int lastPage, std::function<void(const QString &)> then);
    // Cuts the book up and has it embedded, as far as that is not done yet.
    void prepare(std::function<void(int total)> then);
    void embedMore(int total, std::function<void(int total)> then);
    void answerFrom(const QString &question, bool soFar, double fraction, int total);
    std::optional<Book> book() const;
    Whereabouts whereabouts(const QString &chapter = QString()) const;

    // Runs `work` off this thread, and `then` here unless something else has
    // been asked in the meantime.
    template <typename Value>
    void offThread(std::function<Value()> work, std::function<void(const Value &)> then);

    AiSettings *m_ai = nullptr;
    qint64 m_bookId = 0;
    bool m_busy = false;
    bool m_kept = false;
    QString m_status;
    QString m_heading;
    QString m_answer;
    QStringList m_sources;
    Chapter m_chapter;
    QPointer<AiCall> m_call;
    QTimer m_chapterTimer;
    bool m_awaitingChapter = false;
    int m_generation = 0;
};
