#include "deviceserver.h"

#include "core/db/database.h"
#include "core/repo/keystore.h"
#include "core/repo/settingsrepository.h"
#include "core/serve/deviceservice.h"

#include <QNetworkInterface>

namespace {

const QString kEnabledKey = QStringLiteral("device_server");
const QString kPasswordKey = QStringLiteral("device_password");
constexpr int kDefaultPort = 8642;

} // namespace

DeviceServer::DeviceServer(QObject *parent)
    : QObject(parent),
      m_server([this](const HttpRequest &request) {
          DeviceService service(Database::forCurrentThread().connection(), m_password);
          const HttpResponse response = service.handle(request);
          if (service.movedProgress())
              emit progressMoved();
          return response;
      }),
      m_port(qEnvironmentVariableIntValue("OMABOOK_DEVICE_PORT")),
      m_password(KeyStore().get(kPasswordKey)) {
    if (m_port <= 0 || m_port > 65535)
        m_port = kDefaultPort;
    m_enabled = SettingsRepository(Database::forCurrentThread().connection())
                    .getOr(kEnabledKey, QString()) == QLatin1String("on");
    if (m_enabled)
        start();
}

QString DeviceServer::user() const {
    return DeviceService::kUser;
}

QStringList DeviceServer::addresses() const {
    // Containers and virtual machines put up networks of their own, which no
    // e-reader is on.
    static const QStringList inside { QStringLiteral("docker"), QStringLiteral("br-"), QStringLiteral("veth"),
                                      QStringLiteral("virbr"), QStringLiteral("podman") };
    QStringList found;
    for (const QNetworkInterface &interface : QNetworkInterface::allInterfaces()) {
        const auto flags = interface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning)
            || (flags & QNetworkInterface::IsLoopBack))
            continue;
        const bool isInside = std::any_of(inside.cbegin(), inside.cend(), [&](const QString &prefix) {
            return interface.name().startsWith(prefix);
        });
        if (isInside)
            continue;
        for (const QNetworkAddressEntry &entry : interface.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol)
                found.append(QStringLiteral("http://%1:%2").arg(entry.ip().toString()).arg(m_port));
        }
    }
    return found;
}

void DeviceServer::setEnabled(bool enabled) {
    if (m_enabled == enabled)
        return;

    const Result<void> saved = SettingsRepository(Database::forCurrentThread().connection())
                                   .set(kEnabledKey, enabled ? QStringLiteral("on") : QStringLiteral("off"));
    m_error = saved.isErr() ? saved.error().message : QString();
    if (saved.isOk()) {
        m_enabled = enabled;
        if (enabled)
            start();
        else
            m_server.close();
    }
    emit changed();
}

void DeviceServer::start() {
    if (m_password.isEmpty())
        renewPassword();
    if (m_password.isEmpty())
        return; // m_error says why
    const Result<void> listening = m_server.listen(static_cast<quint16>(m_port));
    m_error = listening.isErr() ? listening.error().message : QString();
    if (listening.isErr())
        qWarning("device sync: %s", qUtf8Printable(m_error));
}

void DeviceServer::renewPassword() {
    const QString password = DeviceService::makePassword();
    const Result<void> saved = KeyStore().set(kPasswordKey, password);
    if (saved.isErr())
        m_error = saved.error().message;
    else
        m_password = password;
    emit changed();
}
