// The emulated device's own side. MIT.
#include "DemoEngine.hpp"

#include "ConfigStore.hpp"
#include "Device.hpp"
#include "DeviceServer.hpp"

#include <QtCore/QCoreApplication>

#include <chrono>

namespace demo {
DemoEngine::DemoEngine(DeviceStats* stats) : stats_(stats), simulation_(new QTimer(this))
{
    simulation_->setTimerType(Qt::PreciseTimer);
    connect(simulation_, &QTimer::timeout, this, [this] {
        auto& device = emulator::device();
        ++device.counter;
        stats_->ticked(static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
                .count()));
    });
}

DemoEngine::~DemoEngine() = default;

// The period is a configuration Field, written by a client's request or put
// back by a reset. A new one begins now: the step under way may have a minute
// left of the period before.
void DemoEngine::followPeriod()
{
    const auto period = static_cast<int>(emulator::device().config.SamplePeriodMs);
    if (period > 0 && simulation_->interval() != period)
        simulation_->setInterval(period);
}

DemoEngine::Result DemoEngine::start(const DemoDevice::Options& options, const QString& id)
{
    Result result;
    // The device model is process-lived; the profile is chosen before listening.
    emulator::setProfile(options.profile);
    emulator::setFileAnswer(options.files);
    auto& device = emulator::device();
    if (!options.configFile.isEmpty()) {
        store_ = std::make_unique<emulator::ConfigStore>(options.configFile);
        QString failure;
        if (!store_->load(device.config, failure)) {
            result.error = QStringLiteral("Configuration load failed: ") + failure;
            store_.reset();
            return result;
        }
        device.storedConfig = device.config;
        device.configStore = store_.get();
    }
    auto server = std::make_unique<DeviceServer>();
    server->setTraceEnabled(options.trace);
    stats_->reset();
    server->setStats(stats_);
    server->setBatchEnabled(options.batch);
    server->setReadManyEnabled(options.readMany);
    server->setPushFrameBytes(options.pushFrameBytes);
    const auto firmware = QCoreApplication::applicationVersion();
    if (!options.withoutId && !server->setIdentity(id, options.deviceName, QStringLiteral("Telemetry demo device"),
                             firmware.isEmpty() ? QStringLiteral("demo") : firmware)) {
        result.error = QStringLiteral("The device id or name cannot be served: ") + id;
        device.configStore = nullptr;
        store_.reset();
        return result;
    }
    if (!server->listen(options.port)) {
        result.error = server->errorString();
        device.configStore = nullptr;
        store_.reset();
        return result;
    }
    connect(server.get(), &DeviceServer::stateChanged, this, &DemoEngine::stateChanged);
    // It comes after every request served, a write of the period among them.
    connect(server.get(), &DeviceServer::stateChanged, this, &DemoEngine::followPeriod);
    // A client renamed the device: the window shows the name it now serves.
    connect(server.get(), &DeviceServer::identityRenamed, this, &DemoEngine::identityRenamed);
    connect(server.get(), &DeviceServer::activity, this,
            [this](const QString& text) { Q_EMIT activity(QDateTime::currentDateTime(), text); });
    result.ok = true;
    result.port = server->port();
    server_ = std::move(server);
    simulation_->setInterval(static_cast<int>(device.config.SamplePeriodMs));
    if (!options.paused)
        simulation_->start();
    return result;
}

void DemoEngine::stop()
{
    simulation_->stop();
    if (server_) {
        server_->disconnectClient();
        server_->close();
        server_.reset();
    }
    emulator::device().configStore = nullptr;
    store_.reset();
}

void DemoEngine::resetValues()
{
    (void)emulator::device().reset();
    followPeriod();
}

DemoEngine::Values DemoEngine::read() const
{
    auto& device = emulator::device();
    Values values;
    values.voltage = device.voltage;
    values.current = device.current;
    values.power = device.readPower();
    values.gain = device.config.Gain;
    values.enabled = device.config.Enabled;
    values.samplePeriodMs = static_cast<int>(device.config.SamplePeriodMs);
    values.counter = device.counter;
    values.writes = device.writes;
    values.commands = device.commands;
    values.services = device.services;
    values.requests = server_ ? server_->requests() : 0;
    values.clientConnected = server_ && server_->connected();
    return values;
}

void DemoEngine::setVoltage(double value)
{
    emulator::device().voltage = static_cast<float>(value);
}

void DemoEngine::setCurrent(double value)
{
    emulator::device().current = static_cast<float>(value);
}

void DemoEngine::setAdvancing(bool on)
{
    if (on && server_)
        simulation_->start();
    else
        simulation_->stop();
}

bool DemoEngine::renameIdentity(const QString& name)
{
    return !server_ || server_->renameIdentity(name);
}

QString DemoEngine::identityName() const
{
    return server_ ? server_->identityName() : QString();
}

DeviceServer* DemoEngine::server() const
{
    return server_.get();
}
} // namespace demo
