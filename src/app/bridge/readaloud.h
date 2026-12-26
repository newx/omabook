// ReadAloud -- the reading loop: page by page, one piece ahead of the voice
// (SPEC §5.4).
//
// Three voices. A model at the provider, a Kokoro server on this machine, and
// the desktop's own. The first two speak the same API and share everything but
// the address; the last is a QML type, and is handed text instead of a file.
// QML owns the players, and this never touches QtMultimedia.
#pragma once

#include "aisettings.h"

#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QVariantList>

class ReadAloud : public QObject {
    Q_OBJECT
    Q_PROPERTY(AiSettings *ai READ ai WRITE setAi NOTIFY aiChanged)
    // For the text of a PDF page, which the page itself cannot give.
    Q_PROPERTY(qint64 book_id MEMBER m_bookId NOTIFY bookIdChanged)
    Q_PROPERTY(bool speaking READ speaking NOTIFY changed)
    Q_PROPERTY(bool paused READ paused NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)

    // "provider", "local" or "system".
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY settingsChanged)
    Q_PROPERTY(QString local_address READ localAddress CONSTANT)
    Q_PROPERTY(QString model READ model NOTIFY settingsChanged)
    Q_PROPERTY(QString voice READ voice NOTIFY settingsChanged)
    // 0.5 to 2.
    Q_PROPERTY(double speed READ speed WRITE setSpeed NOTIFY settingsChanged)
    // Empty until loadVoices() has answered.
    Q_PROPERTY(QStringList models READ models NOTIFY voicesChanged)
    Q_PROPERTY(QStringList voices READ voices NOTIFY voicesChanged)
    // What the model costs, or why there is no list.
    Q_PROPERTY(QString voices_note READ voicesNote NOTIFY voicesChanged)

public:
    explicit ReadAloud(QObject *parent = nullptr);

    AiSettings *ai() const { return m_ai; }
    void setAi(AiSettings *ai);
    bool speaking() const { return m_speaking; }
    bool paused() const { return m_paused; }
    QString status() const { return m_status; }

    QString source() const { return m_source; }
    void setSource(const QString &source);
    QString localAddress() const;
    QString model() const;
    QString voice() const;
    double speed() const { return m_speed; }
    void setSpeed(double speed);
    QStringList models() const;
    QStringList voices() const;
    QString voicesNote() const;

    // Empty goes back to the usual one. Another model has other voices.
    Q_INVOKABLE void setModel(const QString &model);
    Q_INVOKABLE void setVoice(const QString &voice);
    Q_INVOKABLE void loadVoices();

    // `onward` turns the page at the end of it, until the book ends. A PDF
    // page has a number instead of text.
    Q_INVOKABLE void start(const QString &text, int pdfPage, bool onward);
    Q_INVOKABLE void stop();
    Q_INVOKABLE void togglePause();
    // After pageWanted().
    Q_INVOKABLE void nextPage(const QString &text, int pdfPage);
    Q_INVOKABLE void endOfBook();
    // From the player.
    Q_INVOKABLE void pieceFinished();
    Q_INVOKABLE void playerFailed(const QString &message);

signals:
    void aiChanged();
    void bookIdChanged();
    void changed();
    void settingsChanged();
    void voicesChanged();

    void playFile(const QString &path);
    void sayText(const QString &text);
    void pauseWanted(bool paused);
    // Now, and not at the end of the piece.
    void silenceWanted();
    void pageWanted();

private:
    void readPage(const QString &text, int pdfPage);
    void speakPage(const QString &text);
    void speak();
    // Has the piece made unless it is there already.
    void fetch(qsizetype index);
    void fail(const QString &message);
    void end(const QString &status);
    QString textAt(qsizetype index) const { return m_pieces.value(index); }
    QString pathAt(qsizetype index) const;
    AiClient &client();
    QString settingName(const QString &what) const;

    AiSettings *m_ai = nullptr;
    AiClient m_local;
    qint64 m_bookId = 0;

    bool m_speaking = false;
    bool m_paused = false;
    bool m_onward = false;
    QString m_status;
    QStringList m_pieces;
    qsizetype m_at = 0;
    // The voice is waiting for this piece to be made.
    bool m_waiting = false;
    qsizetype m_fetching = -1;
    int m_blankPages = 0;
    int m_generation = 0;
    QPointer<AiCall> m_call;

    QString m_source;
    double m_speed = 1.0;
    QList<AiModel> m_models;
    QStringList m_localVoices;
    QString m_voicesProblem;
};
