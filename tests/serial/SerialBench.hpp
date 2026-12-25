// The serial ports of a bench that is not there: plugged in and pulled out,
// taken, forbidden or slow to open, with a device, a silent one or a talking
// one at the far end. No port of this computer is opened. MIT.
#ifndef TELEMETRY_CLIENT_TESTS_SERIAL_BENCH_HPP
#define TELEMETRY_CLIENT_TESTS_SERIAL_BENCH_HPP
#pragma once

#include "SerialPeer.hpp"
#include "connection/serial/Port.hpp"

#include <QtCore/QStringList>
#include <memory>

namespace telemetry_client::checks {
enum class FarEnd { Telemetry, Silent, Talker };

struct BenchPort {
    FarEnd farEnd = FarEnd::Telemetry;
    int baud = 115200; // the device's own; another one at this end is noise
    bool taken = false, forbidden = false;
    int openMs = 0; // how long the driver takes to open it
    PeerOptions peer;
};

class SerialBench final {
public:
    SerialBench();
    ~SerialBench();
    void plug(const serial::PortEntry& entry, const BenchPort& port = {});
    void unplug(const QString& name);
    void setTaken(const QString& name, bool taken);
    void setReplyAfter(const QString& name, int milliseconds);
    void sendStray(const QString& name);
    // How long looking for the ports takes.
    void setListMs(int milliseconds);
    // The next this many looks see what is there now and do not come back
    // before letLooksGo(), as when a driver does not answer.
    void holdLooks(int looks);
    void letLooksGo();
    serial::PortSystem system() const;
    // Of the port as it is plugged in now.
    quint64 requests(const QString& name) const;
    quint64 pushes(const QString& name) const;
    quint64 bytesToClient(const QString& name) const;
    quint64 bytesToDevice(const QString& name) const;
    // Opens that are under way or done and not closed.
    int openCount() const;
    int listCount() const;

    struct State;
private:
    std::shared_ptr<State> state_;
};
} // namespace telemetry_client::checks
#endif
