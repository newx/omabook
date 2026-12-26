#include "speechcache.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>

QString SpeechCache::pathFor(const QString &model, const QString &voice, const QString &text) const {
    QCryptographicHash hash(QCryptographicHash::Sha256);
    for (const QString &part : { model, voice, text }) {
        hash.addData(part.toUtf8());
        // So that "ab" + "c" is not "a" + "bc".
        hash.addData(QByteArrayView("\0", 1));
    }
    return m_directory + QLatin1Char('/') + QString::fromLatin1(hash.result().toHex()).left(32)
        + QStringLiteral(".mp3");
}

bool SpeechCache::has(const QString &path) const {
    return QFileInfo(path).size() > 0;
}

Result<void> SpeechCache::put(const QString &path, const QByteArray &audio) {
    if (!QDir().mkpath(m_directory))
        return Error::io(QStringLiteral("%1 could not be made.").arg(m_directory));
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(audio) != audio.size() || !file.commit())
        return Error::io(QStringLiteral("The speech could not be saved: %1").arg(file.errorString()));
    return VoidResult::ok();
}

void SpeechCache::trim(qint64 mostBytes) {
    // Newest first.
    const QFileInfoList files =
        QDir(m_directory).entryInfoList({ QStringLiteral("*.mp3") }, QDir::Files, QDir::Time);
    qint64 total = 0;
    for (const QFileInfo &file : files) {
        total += file.size();
        if (total > mostBytes && !QFile::remove(file.filePath()))
            qWarning("could not remove %s", qUtf8Printable(file.filePath()));
    }
}
