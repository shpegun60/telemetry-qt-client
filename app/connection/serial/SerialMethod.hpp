// A device on a serial port: the port and its baud rate, the SDK's serial
// profile on the line. MIT.
#ifndef TELEMETRY_CLIENT_SERIAL_METHOD_HPP
#define TELEMETRY_CLIENT_SERIAL_METHOD_HPP
#pragma once

#include "../ConnectionMethod.hpp"
#include "Port.hpp"

#include <QtCore/QDeadlineTimer>
#include <QtCore/QVariantList>

namespace telemetry_client {
class SerialMethod final : public ConnectionMethod {
    Q_OBJECT
    // The ports found last: {name, description, usb} each, those on USB first.
    Q_PROPERTY(QVariantList ports READ ports NOTIFY portsChanged)
    // False until the ports were looked for once.
    Q_PROPERTY(bool portsKnown READ portsKnown NOTIFY portsChanged)
    // The only port on USB, which is likely the device; empty when there is
    // none, or more than one. Offered in the form, never connected by itself.
    Q_PROPERTY(QString likelyPort READ likelyPort NOTIFY portsChanged)
public:
    static constexpr int defaultBaud = 115200;
    // How long the ports are looked for before the next look is let in. Each
    // look held by a driver doubles it, so they do not pile up.
    static constexpr int firstPatienceMs = 5000;
    explicit SerialMethod(Session& session, serial::PortSystem system = serial::PortSystem::computer(),
                          QObject* parent = nullptr);
    ~SerialMethod() override;

    QString id() const override { return QStringLiteral("serial"); }
    QString title() const override { return tr("Serial"); }
    QString description() const override { return tr("Port and baud rate"); }
    QUrl settingsForm() const override { return QUrl(QStringLiteral("qrc:/qt/qml/TelemetryClient/connection/serial/SerialSettings.qml")); }

    QVariantMap defaults() const override;
    QString problem(const QVariantMap& settings) const override;
    QString label(const QVariantMap& settings) const override;
    QString folderName(const QVariantMap& settings) const override;
    QString open(const QVariantMap& settings) override;

    QVariantList ports() const { return ports_; }
    bool portsKnown() const { return portsKnown_; }
    QString likelyPort() const;
    // Looks for the ports again, off this thread; portsChanged() follows when
    // they are not the same.
    Q_INVOKABLE void findPorts();
    // The one spelling of a typed port ("com6" is COM6 on Windows).
    Q_INVOKABLE QString portName(const QString& typed) const { return serial::portName(typed); }
    // Another set of ports, for a check; before the first findPorts().
    void setSystem(serial::PortSystem system);

Q_SIGNALS:
    void portsChanged();

private:
    void setPorts(QList<serial::PortEntry> found);

    serial::PortSystem system_;
    QList<serial::PortEntry> found_;
    QVariantList ports_;
    bool portsKnown_ = false;
    quint64 looks_ = 0, answered_ = 0; // the last look started, the newest that answered
    qint64 patienceMs_ = firstPatienceMs;
    QDeadlineTimer patience_;
};
} // namespace telemetry_client
#endif
