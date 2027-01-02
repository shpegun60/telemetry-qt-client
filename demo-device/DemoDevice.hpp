// The demo device: a simulated Telemetry device served on 127.0.0.1 inside the
// process that owns it. The client starts it when the user connects to the
// emulated device and stops it on Disconnect; its settings window changes the
// simulated inputs. The windowless telemetry-demo-device serves it in a process
// of its own. MIT.
#ifndef TELEMETRY_CLIENT_DEMO_DEVICE_HPP
#define TELEMETRY_CLIENT_DEMO_DEVICE_HPP
#pragma once
#include "DeviceStats.hpp"
#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QTimer>
#include <QtCore/QThread>
#include <cstdint>
#include <memory>

class DeviceServer;
namespace emulator {
enum class Profile : std::uint8_t; // Device.hpp: Basic, Rich, Large
enum class FileAnswer : std::uint8_t; // Device.hpp: Takes, NoRoom, Busy
}

namespace demo {
class DemoEngine;
// The model a device starts with unless it is told otherwise: Rich, for
// people trying the program. A process of checks chooses Basic, the model
// they count, before it makes its first device.
emulator::Profile defaultProfile() noexcept;
void setDefaultProfile(emulator::Profile profile) noexcept;

class DemoDevice final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(QString address READ address NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    // The simulated inputs, as the old emulator window offered them.
    Q_PROPERTY(double voltage READ voltage WRITE setVoltage NOTIFY valuesChanged)
    Q_PROPERTY(double current READ current WRITE setCurrent NOTIFY valuesChanged)
    Q_PROPERTY(bool advancing READ advancing WRITE setAdvancing NOTIFY valuesChanged)
    // What the device holds now, refreshed while it runs.
    Q_PROPERTY(double power READ power NOTIFY valuesChanged)
    Q_PROPERTY(quint64 counter READ counter NOTIFY valuesChanged)
    Q_PROPERTY(double gain READ gain NOTIFY valuesChanged)
    Q_PROPERTY(bool enabled READ enabled NOTIFY valuesChanged)
    Q_PROPERTY(int samplePeriodMs READ samplePeriodMs NOTIFY valuesChanged)
    Q_PROPERTY(quint64 writes READ writes NOTIFY valuesChanged)
    Q_PROPERTY(quint64 commands READ commands NOTIFY valuesChanged)
    Q_PROPERTY(quint64 services READ services NOTIFY valuesChanged)
    Q_PROPERTY(quint64 requests READ requests NOTIFY valuesChanged)
    Q_PROPERTY(bool clientConnected READ clientConnected NOTIFY valuesChanged)
    // Which unit it is and what its user calls it: its identity file.
    Q_PROPERTY(QString deviceId READ deviceId NOTIFY identityChanged)
    Q_PROPERTY(QString deviceName READ deviceName WRITE setDeviceName NOTIFY identityChanged)
    // Newest first, bounded: requests the device served and what it did.
    Q_PROPERTY(QStringList activity READ activity NOTIFY activityChanged)
    // The model it serves: "rich", "basic" or "large". A new one takes effect
    // when the device starts again; the emulated-device connection restarts
    // it and connects again at once.
    Q_PROPERTY(QString profile READ profileName WRITE setProfileName NOTIFY profileChanged)
public:
    struct Options {
        quint16 port = 0;           // 0: a free port
        emulator::Profile profile = defaultProfile(); // the model it serves
        bool batch = true;          // advertise Mixed Batch beside ReadMany
        bool readMany = true;       // off: neither ReadMany nor Batch (Basic model only)
        bool trace = false;         // print Encoded reply summaries to stdout
        bool paused = false;        // the simulated Counter does not advance
        std::size_t pushFrameBytes = 0; // a push smaller than the device's own (checks); 0: whole
        QString configFile;         // opt-in persistence of device.Config
        QString deviceId;           // empty: one derived from this computer
        bool withoutId = false;     // says no ID, as a board whose firmware has none (checks)
        emulator::FileAnswer files{}; // what its files say to a write; Takes
        QString deviceName = QStringLiteral("Emulated device");
        // The device runs on a thread of its own, so a busy window cannot stop
        // it producing. Off: it lives on the calling thread, which a check that
        // must intervene between a request and its reply needs.
        bool ownThread = true;
    };

    explicit DemoDevice(QObject* parent = nullptr);
    ~DemoDevice() override;

    // Listens on 127.0.0.1 and starts the simulation. Emits ready(address).
    bool start(const Options& options);
    Q_INVOKABLE bool start();
    // Closes the listener and any client, and stops the simulation.
    Q_INVOKABLE void stop();
    // Returns the configuration and values to their defaults (control.Reset).
    Q_INVOKABLE void resetValues();

    bool running() const;
    QString address() const; // "127.0.0.1:<port>" while running
    QString error() const;
    // The port it listens on while running; 0 otherwise.
    quint16 port() const;
    // Only a device kept on the calling thread (Options::ownThread off) has a
    // server to hand out; otherwise null, for the server belongs to its thread.
    DeviceServer* server() const;
    // What the device produced and when, on its own clock: read from any
    // thread, nothing else of the device touched.
    DeviceStats& stats() noexcept { return stats_; }
    const DeviceStats& stats() const noexcept { return stats_; }

    double voltage() const;
    void setVoltage(double value);
    double current() const;
    void setCurrent(double value);
    bool advancing() const;
    void setAdvancing(bool value);
    double power() const;
    quint64 counter() const;
    double gain() const;
    bool enabled() const;
    int samplePeriodMs() const;
    quint64 writes() const;
    quint64 commands() const;
    quint64 services() const;
    quint64 requests() const;
    bool clientConnected() const;
    QStringList activity() const;
    emulator::Profile profile() const { return profile_; }
    void setProfile(emulator::Profile profile);
    QString profileName() const;
    void setProfileName(const QString& name);
    // The Fields a model serves ("rich", "basic" or "large"); 0 for another name.
    Q_INVOKABLE int fieldCount(const QString& profile) const;
    QString deviceId() const { return deviceId_; }
    QString deviceName() const { return deviceName_; }
    // The name the device itself serves now, read from the device.
    QString servedName() const;
    // A name the identity file can carry (UTF-8, at most 64 bytes, no control
    // characters); otherwise it is kept as it was.
    void setDeviceName(const QString& name);
    // "EMU-" and eight hex digits from this computer's id: the same on every
    // start, different on another computer. Every emulated device on one
    // computer has it, so two at once would share a folder - a demo's limit; a
    // computer without a machine id uses its host name instead.
    static QString machineDeviceId();

Q_SIGNALS:
    void stateChanged();
    void valuesChanged();
    void activityChanged();
    void ready(QString address);
    void identityChanged();
    void profileChanged();

private:
    // Calls the device where it lives: directly when that is this thread, else
    // by a queued call this thread waits for. The device never waits for this
    // thread, so a window that is busy cannot hold it, and it is never touched
    // from here.
    template<class F>
    auto onDevice(F&& call) const;
    void retireThread();

    DeviceStats stats_;
    std::unique_ptr<DemoEngine> engine_;
    std::unique_ptr<QThread> thread_;
    QTimer refresh_;
    bool running_ = false;
    quint16 port_ = 0;
    QString error_;
    QStringList activity_;
    QString deviceId_, deviceName_;
    emulator::Profile profile_;
    bool advancing_ = true;
};
} // namespace demo
#endif
