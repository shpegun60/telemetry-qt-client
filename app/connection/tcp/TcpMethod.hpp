// A device on the network: host and port, the TCP profile's own framing. MIT.
#ifndef TELEMETRY_CLIENT_TCP_METHOD_HPP
#define TELEMETRY_CLIENT_TCP_METHOD_HPP
#pragma once

#include "../ConnectionMethod.hpp"

namespace telemetry_client {
class TcpMethod final : public ConnectionMethod {
    Q_OBJECT
public:
    static constexpr int defaultPort = 5577;
    using ConnectionMethod::ConnectionMethod;

    QString id() const override { return QStringLiteral("tcp"); }
    QString title() const override { return tr("TCP"); }
    QString description() const override { return tr("Network address and port"); }
    QUrl settingsForm() const override { return QUrl(QStringLiteral("qrc:/qt/qml/TelemetryClient/connection/tcp/TcpSettings.qml")); }

    QVariantMap defaults() const override;
    QString problem(const QVariantMap& settings) const override;
    QString label(const QVariantMap& settings) const override;
    QString folderName(const QVariantMap& settings) const override;
    QString open(const QVariantMap& settings) override;
};
} // namespace telemetry_client
#endif
