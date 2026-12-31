// A device on a serial port: the port and its baud rate, for the SDK's
// SerialTransport, and the ports of this computer to choose from. MIT.
#ifndef TELEMETRY_CLIENT_SERIAL_METHOD_HPP
#define TELEMETRY_CLIENT_SERIAL_METHOD_HPP
#pragma once

#include "../ConnectionMethod.hpp"

#include <integration/qt/SerialPorts.hpp>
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
    explicit SerialMethod(Session& session, QObject* parent = nullptr);

    QString id() const override { return QStringLiteral("serial"); }
    QString title() const override { return tr("Serial"); }
    QString description() const override { return tr("Port and baud rate"); }
    QUrl settingsForm() const override { return QUrl(QStringLiteral("qrc:/qt/qml/TelemetryClient/connection/serial/SerialSettings.qml")); }

    QVariantMap defaults() const override;
    QString problem(const QVariantMap& settings) const override;
    QString label(const QVariantMap& settings) const override;
    QString folderName(const QVariantMap& settings) const override;
    QString open(const QVariantMap& settings) override;

    QVariantList ports() const;
    bool portsKnown() const { return portsKnown_; }
    QString likelyPort() const;
    // Looks for the ports again, off this thread; portsChanged() follows when
    // they are not the same.
    Q_INVOKABLE void findPorts() { ports_.look(); }
    // The one spelling of a typed port ("com6" is COM6 on Windows).
    Q_INVOKABLE QString portName(const QString& typed) const { return Ports::portName(typed); }

Q_SIGNALS:
    void portsChanged();

private:
    using Ports = telemetry::integration::qt::SerialPorts;
    Ports ports_;
    bool portsKnown_ = false;
};
} // namespace telemetry_client
#endif
