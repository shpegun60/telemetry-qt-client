// The emulated device as one more way of connecting: open() starts the device
// inside the program and connects to it, close() closes it again. The user never
// manages it; its own window changes its inputs while connected. MIT.
#ifndef TELEMETRY_CLIENT_EMULATED_DEVICE_METHOD_HPP
#define TELEMETRY_CLIENT_EMULATED_DEVICE_METHOD_HPP
#pragma once

#include "../ConnectionMethod.hpp"

#include <DemoDevice.hpp>

namespace telemetry_client {
class EmulatedDeviceMethod final : public ConnectionMethod {
    Q_OBJECT
    // The device behind the method, for its window and for the checks.
    Q_PROPERTY(QObject* device READ device CONSTANT)
public:
    explicit EmulatedDeviceMethod(Session& session, QObject* parent = nullptr);
    ~EmulatedDeviceMethod() override;

    QString id() const override { return QStringLiteral("emulated"); }
    QString title() const override { return tr("Emulated device"); }
    QString description() const override { return tr("No hardware needed"); }
    QUrl deviceWindow() const override
    {
        return QUrl(QStringLiteral("qrc:/qt/qml/TelemetryClient/connection/emulated/EmulatedDeviceWindow.qml"));
    }
    QString deviceWindowTitle() const override { return tr("Emulated device settings"); }

    QString problem(const QVariantMap&) const override { return {}; }
    // Empty: the title names it, and it is always in the method list.
    QString label(const QVariantMap&) const override { return {}; }
    QString open(const QVariantMap& settings) override;
    void close() override;

    QObject* device() { return &device_; }

private:
    demo::DemoDevice device_;
    // The port of its first start. It comes back on the same port, so a
    // session that must recover an interrupted request finds it again.
    quint16 port_ = 0;
};
} // namespace telemetry_client
#endif
