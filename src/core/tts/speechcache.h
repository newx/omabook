// Spoken text, kept so that a page read twice is synthesized once.
#pragma once

#include "core/result.h"

#include <QByteArray>
#include <QString>

class SpeechCache {
public:
    explicit SpeechCache(const QString &directory) : m_directory(directory) { }

    // Where this text in this voice is, or would be. The playing speed is the
    // player's business and changes nothing here.
    QString pathFor(const QString &model, const QString &voice, const QString &text) const;
    bool has(const QString &path) const;
    Result<void> put(const QString &path, const QByteArray &audio);
    // Drops the longest unused until what is left fits. An hour of speech is
    // some 30 MB, and nobody would ever look here.
    void trim(qint64 mostBytes);

private:
    QString m_directory;
};
