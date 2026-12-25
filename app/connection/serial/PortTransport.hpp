// A Telemetry device on a serial line, as the session's transport: the SDK's
// serial profile - COBS frames with a CRC, session.bin as over TCP - on a port
// opened off the window's thread, its failures in words. MIT.
#ifndef TELEMETRY_CLIENT_SERIAL_PORT_TRANSPORT_HPP
#define TELEMETRY_CLIENT_SERIAL_PORT_TRANSPORT_HPP
#pragma once

#include "PortLink.hpp"

#include <integration/qt/LinkTransport.hpp>
#include <QtCore/QTimer>

namespace telemetry_client::serial {
class PortTransport final : public telemetry::integration::qt::LinkTransport {
    Q_OBJECT
public:
    // port in its one spelling (portName()): the session knows the device to
    // recover by it.
    PortTransport(const PortSystem& system, const QString& port, qint32 baud, QObject* parent = nullptr);

    QString target() const override { return QStringLiteral("serial:") + port_; }
    void open(telemetry::integration::qt::Opening opening) override;
    void close() override;
    void setTimeout(int milliseconds) noexcept override;
    bool stage(telemetry::client::Packet packet) override;
    bool sendStaged() override;
    QString refusal(const telemetry::client::Packet& packet) const override;
    // How long finding out what the device is may take in all: as long as its
    // requests may, for the largest descriptor there can be. A device that
    // stops answering is found by the time of the one request.
    static int discoveryMs(qint32 baud) noexcept;

protected:
    int discoveryExchangeTimeoutMs(std::size_t requestBytes) const noexcept override;
    int packetTimeoutMs(const telemetry::client::Packet& packet) const noexcept override;

private:
    // A device's own time to answer, beside the time its bytes take.
    static constexpr int answerMs = 5000;
    // How long before a request's own limit a silent line is given up.
    static constexpr int earlierMs = 150;
    int lineMs(std::size_t requestBytes, std::size_t replyBytes) const noexcept;

    const QString port_;
    const qint32 baud_;
    int timeoutMs_ = 0; // zero: by the line's speed
    // Runs from each request sent. While the descriptor is read it ends before
    // the transport's own deadline, afterwards before the request's own limit:
    // both would end the connection without a word of the port.
    QTimer answer_;
    quint32 limitMs_ = 0; // of the staged request; zero when it has none
    bool heard_ = false;  // a byte came: ever while discovering, else since the request
    bool discovering_ = false;
};
} // namespace telemetry_client::serial
#endif
