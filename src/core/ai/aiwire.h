// What goes to a provider and what comes back, as plain bytes and values.
#pragma once

#include "core/result.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVector>

struct AiModel {
    QString id;
    double promptPrice = -1; // dollars per million tokens; -1 when not given
    double answerPrice = -1;
    qint64 context = 0;
    QStringList voices; // of a speech model that lists them

    // "$0.10 in, $0.50 out per million tokens"
    QString priceLine() const;
};

namespace AiWire {

QByteArray chatBody(const QString &model, const QString &instructions, const QString &text, int maxTokens);
Result<QString> readChat(int status, const QByteArray &body, const QString &provider);

QByteArray embeddingBody(const QString &model, const QStringList &texts);
// One vector per text, in the order the texts were sent, or an error: a list
// with a gap in it would file every later vector under the wrong book.
Result<QList<QVector<float>>> readEmbeddings(int status, const QByteArray &body, const QString &provider,
                                             qsizetype expected);

QByteArray speechBody(const QString &model, const QString &voice, const QString &text);
Result<QByteArray> readSpeech(int status, const QByteArray &body, const QString &provider);
// Bare names in some builds of Kokoro's server, objects with an id in others.
Result<QStringList> readVoices(int status, const QByteArray &body, const QString &provider);

Result<QList<AiModel>> readModels(int status, const QByteArray &body, const QString &provider);

// nullopt-like: an empty message means the reply is not an error. OpenRouter
// can report one inside an HTTP 200, so the status alone does not say.
QString errorIn(int status, const QByteArray &body, const QString &provider);

// Worth trying again by itself: too many requests, or the model is down.
bool isPassing(int status);

// The first JSON value of the given kind, '{' or '[', in what a model wrote.
// They wrap it in a code fence or a sentence however firmly they are told not
// to. Empty when there is none.
QByteArray jsonIn(const QString &answer, QChar open);

} // namespace AiWire
