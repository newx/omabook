// DeviceServer -- the switch in Settings for reading devices (SPEC §5.18).
//
// Listens only while the app is open and the switch is on. There is no daemon
// behind it, and closing the window closes the port.
#pragma once

#include "core/serve/http.h"

#include <QObject>
#include <QString>
#include <QStringList>

class DeviceServer : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    // Why it is on and not listening; empty when all is well.
    Q_PROPERTY(QString error READ error NOTIFY changed)
    // "http://192.168.1.20:8642", one for each network this machine is on.
    Q_PROPERTY(QStringList addresses READ addresses NOTIFY changed)
    Q_PROPERTY(int port READ port CONSTANT)
    Q_PROPERTY(QString user READ user CONSTANT)
    // Shown, unlike other keys: it has to be typed into the device.
    Q_PROPERTY(QString password READ password NOTIFY changed)

public:
    explicit DeviceServer(QObject *parent = nullptr);

    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    QString error() const { return m_error; }
    QStringList addresses() const;
    int port() const { return m_port; }
    QString user() const;
    QString password() const { return m_password; }

    // Every device has to log in again afterwards.
    Q_INVOKABLE void renewPassword();

signals:
    void changed();
    // A device reported where it got to in some book.
    void progressMoved();

private:
    void start();

    HttpServer m_server;
    bool m_enabled = false;
    int m_port = 0;
    QString m_password;
    QString m_error;
};
