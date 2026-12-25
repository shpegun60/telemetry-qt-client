// The emulated device itself: its simulation clock, its server and its files,
// everything a request touches. A DemoDevice owns one and, unless told
// otherwise, moves it to a thread of its own, so a busy window cannot stop the
// device producing. Every member runs on the thread the engine lives on; the
// window reaches it only through DemoDevice, which calls into it by a blocking
// queued call and never touches what the engine owns. MIT.
#ifndef TELEMETRY_CLIENT_DEMO_ENGINE_HPP
#define TELEMETRY_CLIENT_DEMO_ENGINE_HPP
#pragma once
#include "DemoDevice.hpp"
#include <QtCore/QDateTime>
#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QTimer>
#include <memory>

namespace emulator {
class ConfigStore;
}

namespace demo {
class DemoEngine final : public QObject {
    Q_OBJECT
public:
    struct Result {
        bool ok = false;
        QString error;
        quint16 port = 0;
    };
    // What the device holds, read in one call.
    struct Values {
        double voltage = 0, current = 0, power = 0, gain = 0;
        bool enabled = false, clientConnected = false;
        quint64 counter = 0, writes = 0, commands = 0, services = 0, requests = 0;
        int samplePeriodMs = 0;
    };

    explicit DemoEngine(DeviceStats* stats);
    ~DemoEngine() override;

    Result start(const DemoDevice::Options& options, const QString& deviceId);
    void stop();
    void resetValues();
    Values read() const;
    void setVoltage(double value);
    void setCurrent(double value);
    void setAdvancing(bool on);
    bool renameIdentity(const QString& name);
    // The name the identity file serves now; empty when not running.
    QString identityName() const;
    // Only meaningful where the engine lives (checks that keep it on the
    // calling thread).
    DeviceServer* server() const;

Q_SIGNALS:
    void stateChanged();
    // A line of the device's activity, with the time the device took it.
    void activity(QDateTime when, QString message);
    // A client renamed the device. A notice only: identityName() has the name.
    void identityRenamed();

private:
    void followPeriod();

    DeviceStats* stats_;
    std::unique_ptr<emulator::ConfigStore> store_;
    std::unique_ptr<DeviceServer> server_;
    QTimer* simulation_; // a child: it moves with the engine
};
} // namespace demo
#endif
