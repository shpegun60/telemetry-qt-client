// The demo device served inside the process that owns it. MIT.
#include "DemoDevice.hpp"

#include "ConfigStore.hpp"
#include "Device.hpp"
#include "DeviceServer.hpp"

#include <QtCore/QCoreApplication>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QSysInfo>
#include <wire/IdentityWire.hpp>

#include <array>
#include <chrono>
#include <utility>

namespace demo {
namespace {
emulator::Profile startingProfile = emulator::Profile::Rich;

constexpr std::array<std::pair<emulator::Profile, const char*>, 3> profileNames{
    {{emulator::Profile::Rich, "rich"}, {emulator::Profile::Basic, "basic"}, {emulator::Profile::Large, "large"}}};

bool profileNamed(const QString& name, emulator::Profile& profile)
{
    for (const auto& [value, text] : profileNames)
        if (name == QLatin1String(text)) {
            profile = value;
            return true;
        }
    return false;
}
} // namespace

emulator::Profile defaultProfile() noexcept
{
    return startingProfile;
}

void setDefaultProfile(emulator::Profile profile) noexcept
{
    startingProfile = profile;
}

DemoDevice::DemoDevice(QObject* parent) : QObject(parent), profile_(defaultProfile())
{
    simulation_.setTimerType(Qt::PreciseTimer);
    connect(&simulation_, &QTimer::timeout, this, [this] {
        auto& device = emulator::device();
        ++device.counter;
        stats_.ticked(static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()));
        // The period is a configuration Field: follow a write to it.
        const auto period = static_cast<int>(device.config.SamplePeriodMs);
        if (period > 0 && simulation_.interval() != period)
            simulation_.setInterval(period);
    });
    // The settings window shows what the device holds; clients change it too.
    refresh_.setInterval(100);
    connect(&refresh_, &QTimer::timeout, this, &DemoDevice::valuesChanged);
}

DemoDevice::~DemoDevice()
{
    stop();
}

bool DemoDevice::start()
{
    Options options;
    options.profile = profile_;
    return start(options);
}

bool DemoDevice::start(const Options& options)
{
    if (running()) {
        Q_EMIT ready(address());
        return true;
    }
    error_.clear();
    if (!options.configFile.isEmpty() && options.profile != emulator::Profile::Basic) {
        error_ = QStringLiteral("A configuration file is served only with the Basic model");
        Q_EMIT stateChanged();
        return false;
    }
    if (!options.readMany && options.profile != emulator::Profile::Basic) {
        error_ = QStringLiteral("A device without ReadMany is served only with the Basic model");
        Q_EMIT stateChanged();
        return false;
    }
    setProfile(options.profile);
    // The device model is process-lived; the profile is chosen before listening.
    emulator::setProfile(options.profile);
    auto& device = emulator::device();
    if (!options.configFile.isEmpty()) {
        store_ = std::make_unique<emulator::ConfigStore>(options.configFile);
        QString failure;
        if (!store_->load(device.config, failure)) {
            error_ = QStringLiteral("Configuration load failed: ") + failure;
            store_.reset();
            Q_EMIT stateChanged();
            return false;
        }
        device.storedConfig = device.config;
        device.configStore = store_.get();
    }
    auto server = std::make_unique<DeviceServer>();
    server->setTraceEnabled(options.trace);
    stats_.reset();
    server->setStats(&stats_);
    server->setBatchEnabled(options.batch);
    server->setReadManyEnabled(options.readMany);
    server->setPushFrameBytes(options.pushFrameBytes);
    const auto id = options.deviceId.isEmpty() ? machineDeviceId() : options.deviceId;
    const auto firmware = QCoreApplication::applicationVersion();
    if (!server->setIdentity(id, options.deviceName, QStringLiteral("Telemetry demo device"),
                             firmware.isEmpty() ? QStringLiteral("demo") : firmware)) {
        error_ = QStringLiteral("The device id or name cannot be served: ") + id;
        device.configStore = nullptr;
        store_.reset();
        Q_EMIT stateChanged();
        return false;
    }
    const bool identityMoved = deviceId_ != id || deviceName_ != options.deviceName;
    deviceId_ = id;
    deviceName_ = options.deviceName;
    if (identityMoved)
        Q_EMIT identityChanged();
    if (!server->listen(options.port)) {
        error_ = server->errorString();
        device.configStore = nullptr;
        store_.reset();
        Q_EMIT stateChanged();
        return false;
    }
    connect(server.get(), &DeviceServer::stateChanged, this, &DemoDevice::stateChanged);
    // A client renamed the device: its window shows the name it now serves.
    connect(server.get(), &DeviceServer::identityRenamed, this, [this] {
        const auto name = server_ ? server_->identityName() : QString{};
        if (name.isEmpty() || name == deviceName_)
            return;
        deviceName_ = name;
        Q_EMIT identityChanged();
    });
    connect(server.get(), &DeviceServer::activity, this, [this](const QString& text) {
        activity_.prepend(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss ")) + text);
        while (activity_.size() > 200)
            activity_.removeLast();
        Q_EMIT activityChanged();
    });
    server_ = std::move(server);
    advancing_ = !options.paused;
    simulation_.setInterval(static_cast<int>(device.config.SamplePeriodMs));
    if (advancing_)
        simulation_.start();
    refresh_.start();
    Q_EMIT stateChanged();
    Q_EMIT valuesChanged();
    Q_EMIT ready(address());
    return true;
}

void DemoDevice::stop()
{
    simulation_.stop();
    refresh_.stop();
    if (server_) {
        server_->disconnectClient();
        server_->close();
        server_.reset();
    }
    emulator::device().configStore = nullptr;
    store_.reset();
    Q_EMIT stateChanged();
}

void DemoDevice::resetValues()
{
    (void)emulator::device().reset();
    Q_EMIT valuesChanged();
}

bool DemoDevice::running() const
{
    return bool(server_);
}

QString DemoDevice::address() const
{
    return server_ ? QStringLiteral("127.0.0.1:%1").arg(server_->port()) : QString();
}

QString DemoDevice::error() const
{
    return error_;
}

DeviceServer* DemoDevice::server() const
{
    return server_.get();
}

double DemoDevice::voltage() const
{
    return emulator::device().voltage;
}

void DemoDevice::setVoltage(double value)
{
    emulator::device().voltage = static_cast<float>(value);
    Q_EMIT valuesChanged();
}

double DemoDevice::current() const
{
    return emulator::device().current;
}

void DemoDevice::setCurrent(double value)
{
    emulator::device().current = static_cast<float>(value);
    Q_EMIT valuesChanged();
}

bool DemoDevice::advancing() const
{
    return advancing_;
}

void DemoDevice::setAdvancing(bool value)
{
    advancing_ = value;
    if (running() && advancing_)
        simulation_.start();
    else
        simulation_.stop();
    Q_EMIT valuesChanged();
}

double DemoDevice::power() const
{
    return emulator::device().readPower();
}

quint64 DemoDevice::counter() const
{
    return emulator::device().counter;
}

double DemoDevice::gain() const
{
    return emulator::device().config.Gain;
}

bool DemoDevice::enabled() const
{
    return emulator::device().config.Enabled;
}

int DemoDevice::samplePeriodMs() const
{
    return static_cast<int>(emulator::device().config.SamplePeriodMs);
}

quint64 DemoDevice::writes() const
{
    return emulator::device().writes;
}

quint64 DemoDevice::commands() const
{
    return emulator::device().commands;
}

quint64 DemoDevice::services() const
{
    return emulator::device().services;
}

quint64 DemoDevice::requests() const
{
    return server_ ? server_->requests() : 0;
}

bool DemoDevice::clientConnected() const
{
    return server_ && server_->connected();
}

QStringList DemoDevice::activity() const
{
    return activity_;
}

void DemoDevice::setProfile(emulator::Profile profile)
{
    if (profile == profile_)
        return;
    profile_ = profile;
    Q_EMIT profileChanged();
}

QString DemoDevice::profileName() const
{
    for (const auto& [value, text] : profileNames)
        if (value == profile_)
            return QLatin1String(text);
    return {};
}

void DemoDevice::setProfileName(const QString& name)
{
    emulator::Profile profile;
    if (profileNamed(name, profile))
        setProfile(profile);
}

int DemoDevice::fieldCount(const QString& name) const
{
    emulator::Profile profile;
    return profileNamed(name, profile) ? static_cast<int>(emulator::fieldCount(profile)) : 0;
}

void DemoDevice::setDeviceName(const QString& name)
{
    const auto bytes = name.toUtf8();
    const std::string_view text(bytes.constData(), static_cast<std::size_t>(bytes.size()));
    if (name == deviceName_ || !telemetry::protocol::identity::validText(text))
        return;
    if (server_ && !server_->renameIdentity(name))
        return;
    deviceName_ = name;
    Q_EMIT identityChanged();
}

QString DemoDevice::machineDeviceId()
{
    auto source = QSysInfo::machineUniqueId();
    if (source.isEmpty())
        source = QSysInfo::machineHostName().toUtf8();
    const auto hash = QCryptographicHash::hash(source, QCryptographicHash::Sha256);
    return QStringLiteral("EMU-") + QString::fromLatin1(hash.left(4).toHex().toUpper());
}
} // namespace demo
