// Disconnect as the window offers it. MIT.
#ifndef TELEMETRY_CLIENT_CONNECTION_CLOSER_HPP
#define TELEMETRY_CLIENT_CONNECTION_CLOSER_HPP
#pragma once

#include <Telemetry/UX/QuietClose.hpp>
#include <integration/qt/ConnectionSession.hpp>

#include <QtCore/QObject>

namespace telemetry_client {
// The operator's Disconnect: the shared quiet close of the UX library, so a request on
// the wire is answered before the connection ends and no recovery is owed. A link that
// drops on its own, and the program's exit, do not go through it.
class ConnectionCloser final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool closing READ closing NOTIFY closingChanged)
public:
    explicit ConnectionCloser(telemetry::integration::qt::ConnectionSession* connection, QObject* parent = nullptr)
        : QObject(parent), quiet_(connection)
    {
        connect(&quiet_, &telemetry::ux::QuietClose::closingChanged, this, &ConnectionCloser::closingChanged);
    }
    bool closing() const { return quiet_.closing(); }
    Q_INVOKABLE void close() { quiet_.close(); }
Q_SIGNALS:
    void closingChanged();
private:
    telemetry::ux::QuietClose quiet_;
};
} // namespace telemetry_client
#endif
