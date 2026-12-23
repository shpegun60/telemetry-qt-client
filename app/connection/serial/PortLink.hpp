// A serial port as the SDK's Link, opened, read and written on a thread of its
// own. MIT.
//
// The SDK's own serial link opens the port on the thread that asks, and a
// driver may take seconds to open one: a Bluetooth port whose device is off, an
// adapter that hangs. Here the window only asks; what the port does comes back
// as an event, and an open that takes too long is given up by the clock.
//
// One port is open once: a reconnect waits, on its own thread, until the
// connection before it has let the port go.
#ifndef TELEMETRY_CLIENT_SERIAL_PORT_LINK_HPP
#define TELEMETRY_CLIENT_SERIAL_PORT_LINK_HPP
#pragma once

#include "Port.hpp"

#include <integration/qt/Link.hpp>
#include <QtCore/QByteArray>
#include <QtCore/QTimer>

#include <deque>
#include <functional>
#include <memory>

namespace telemetry_client::serial {
class PortWorker;
class PortMailbox;

// The window's side of the port: the pieces received, in order, each with when
// it arrived, and the writes handed to the port's thread. What arrives before
// the first write answers nothing on this connection - the end of an earlier
// one, a device's start-up text - and is dropped.
class PortDevice final : public QIODevice {
public:
    PortDevice();
    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override { return available_ + QIODevice::bytesAvailable(); }
    qint64 bytesToWrite() const override { return toWrite_; }

private:
    friend class PortLink;
    friend class PortWorker;
    qint64 readData(char* data, qint64 size) override;
    qint64 writeData(const char* data, qint64 size) override;
    void receive(const QByteArray& bytes, qint64 arrivalNs);
    void written(qint64 bytes);
    void clear();

    struct Piece {
        QByteArray bytes;
        qint64 arrivalNs = 0;
        qsizetype offset = 0;
    };
    std::deque<Piece> pieces_;
    qint64 available_ = 0, toWrite_ = 0, lastArrival_ = 0;
    bool asked_ = false;
    std::function<void(QByteArray)> write_;
};

class PortLink final : public telemetry::integration::qt::Link {
    Q_OBJECT
public:
    // Less than the transport's own 10 s, so the reason is this one's.
    static constexpr int openLimitMs = 8000;
    PortLink(std::function<std::unique_ptr<Port>()> make, QString port, qint32 baud,
             int openLimit = openLimitMs);
    ~PortLink() override;

    QIODevice& device() noexcept override { return device_; }
    void open() override;
    void close() override;
    // True as soon as it is closed here: the port's thread lets the port go
    // by itself, and nothing it still reports is taken.
    bool quiescent() const noexcept override { return !open_ && !opening_ && device_.bytesToWrite() == 0; }
    QString peer() const override { return identity_; }
    // Half a frame would sit on the line before the next one.
    bool writesWholeFrames() const noexcept override { return true; }
    qint64 lastArrivalNs() const noexcept override { return device_.lastArrival_; }

    // Waits until every port is let go, at most this long: at the program's
    // end, so the system does not have to take a port back.
    static bool waitUntilClosed(int milliseconds);

private:
    friend class PortWorker;
    friend class PortMailbox;
    void lose(const PortProblem& problem);

    const QString port_;
    const qint32 baud_;
    PortDevice device_;
    QTimer openLimit_;
    std::shared_ptr<PortMailbox> mailbox_;
    PortWorker* worker_ = nullptr;
    QString identity_;
    quint64 generation_ = 0;
    bool open_ = false, opening_ = false;
};
} // namespace telemetry_client::serial
#endif
