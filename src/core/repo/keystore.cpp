#include "keystore.h"

#include "core/db/database.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace {

Result<QJsonObject> readAll(const QString &path) {
    QFile file(path);
    if (!file.exists())
        return Result<QJsonObject>::ok(QJsonObject());
    if (!file.open(QIODevice::ReadOnly))
        return Error::io(QStringLiteral("Could not read %1: %2").arg(path, file.errorString()));

    QJsonParseError problem;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &problem);
    if (problem.error != QJsonParseError::NoError)
        return Error::decode(QStringLiteral("%1 is not valid: %2").arg(path, problem.errorString()));
    return Result<QJsonObject>::ok(document.object());
}

} // namespace

QString KeyStore::defaultPath() {
    return Db::dataDir() + QStringLiteral("/keys.json");
}

QString KeyStore::get(const QString &name) const {
    const Result<QJsonObject> keys = readAll(m_path);
    if (keys.isErr()) {
        qWarning("keys: %s", qUtf8Printable(keys.error().message));
        return QString();
    }
    return keys.value().value(name).toString();
}

Result<void> KeyStore::set(const QString &name, const QString &key) {
    // A file that does not parse is refused rather than replaced: it may hold
    // keys that exist nowhere else.
    const Result<QJsonObject> existing = readAll(m_path);
    if (existing.isErr())
        return existing.error();

    QJsonObject keys = existing.value();
    if (key.trimmed().isEmpty())
        keys.remove(name);
    else
        keys.insert(name, key.trimmed());

    QDir().mkpath(QFileInfo(m_path).absolutePath());
    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly))
        return Error::io(QStringLiteral("Could not write %1: %2").arg(m_path, file.errorString()));
    // Before the contents, so there is no moment when others can read them.
    if (!file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
        file.cancelWriting();
        return Error::io(QStringLiteral("Could not make %1 private, so the key was not saved.").arg(m_path));
    }
    file.write(QJsonDocument(keys).toJson());
    if (!file.commit())
        return Error::io(QStringLiteral("Could not save %1: %2").arg(m_path, file.errorString()));
    return VoidResult::ok();
}
