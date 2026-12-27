// The demo device served inside the process that owns it. MIT.
#include "DemoDevice.hpp"

#include "DemoEngine.hpp"
#include "Device.hpp"
#include "DeviceServer.hpp"

#include <QtCore/QCoreApplication>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QMetaObject>
#include <QtCore/QSysInfo>
#include <wire/IdentityWire.hpp>

#include <array>
#include <type_traits>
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

template<class F>
auto DemoDevice::onDevice(F&& call) const
{
    using Result = std::invoke_result_t<F, DemoEngine&>;
    DemoEngine& engine = *engine_;
    if (engine.thread() == QThread::currentThread())
        return call(engine);
    if constexpr (std::is_void_v<Result>) {
        QMetaObject::invokeMethod(&engine, [&] { call(engine); }, Qt::BlockingQueuedConnection);
    } else {
        Result result{};
        QMetaObject::invokeMethod(&engine, [&] { result = call(engine); }, Qt::BlockingQueuedConnection);
        return result;
    }
}

DemoDevice::DemoDevice(QObject* parent)
    : QObject(parent), engine_(std::make_unique<DemoEngine>(&stats_)), profile_(defaultProfile())
{
    // What the device says arrives here queued, from whichever thread it is on.
    connect(engine_.get(), &DemoEngine::stateChanged, this, &DemoDevice::stateChanged);
    // A notice only: a name that travelled in the signal could be an older one
    // than the window has set since, so the current one is read from the device.
    connect(engine_.get(), &DemoEngine::identityRenamed, this, [this] {
        if (!running_)
            return;
        const auto name = servedName();
        if (name.isEmpty() || name == deviceName_)
            return;
        deviceName_ = name;
        Q_EMIT identityChanged();
    });
    connect(engine_.get(), &DemoEngine::activity, this, [this](const QDateTime& when, const QString& text) {
        activity_.prepend(when.toString(QStringLiteral("HH:mm:ss ")) + text);
        while (activity_.size() > 200)
            activity_.removeLast();
        Q_EMIT activityChanged();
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
    const auto id = options.withoutId ? QString() : options.deviceId.isEmpty() ? machineDeviceId() : options.deviceId;
    if (options.ownThread) {
        thread_ = std::make_unique<QThread>();
        thread_->setObjectName(QStringLiteral("emulated-device"));
        engine_->moveToThread(thread_.get());
        thread_->start();
    }
    const auto result = onDevice([&](DemoEngine& engine) { return engine.start(options, id); });
    if (!result.ok) {
        error_ = result.error;
        retireThread();
        Q_EMIT stateChanged();
        return false;
    }
    const bool identityMoved = deviceId_ != id || deviceName_ != options.deviceName;
    deviceId_ = id;
    deviceName_ = options.deviceName;
    if (identityMoved)
        Q_EMIT identityChanged();
    running_ = true;
    port_ = result.port;
    advancing_ = !options.paused;
    refresh_.start();
    Q_EMIT stateChanged();
    Q_EMIT valuesChanged();
    Q_EMIT ready(address());
    return true;
}

void DemoDevice::retireThread()
{
    if (!thread_)
        return;
    // The engine goes back to this thread from its own, then the thread ends:
    // quit, then wait, so nothing outlives the device and nothing is used after.
    const auto home = QThread::currentThread();
    QMetaObject::invokeMethod(engine_.get(), [this, home] { engine_->moveToThread(home); },
                              Qt::BlockingQueuedConnection);
    thread_->quit();
    thread_->wait();
    thread_.reset();
}

void DemoDevice::stop()
{
    refresh_.stop();
    onDevice([](DemoEngine& engine) { engine.stop(); });
    retireThread();
    running_ = false;
    port_ = 0;
    Q_EMIT stateChanged();
}

void DemoDevice::resetValues()
{
    onDevice([](DemoEngine& engine) { engine.resetValues(); });
    Q_EMIT valuesChanged();
}

bool DemoDevice::running() const
{
    return running_;
}

QString DemoDevice::address() const
{
    return running_ ? QStringLiteral("127.0.0.1:%1").arg(port_) : QString();
}

quint16 DemoDevice::port() const
{
    return port_;
}

QString DemoDevice::error() const
{
    return error_;
}

DeviceServer* DemoDevice::server() const
{
    return thread_ ? nullptr : engine_->server();
}

double DemoDevice::voltage() const
{
    return onDevice([](DemoEngine& engine) { return engine.read(); }).voltage;
}

void DemoDevice::setVoltage(double value)
{
    onDevice([value](DemoEngine& engine) { engine.setVoltage(value); });
    Q_EMIT valuesChanged();
}

double DemoDevice::current() const
{
    return onDevice([](DemoEngine& engine) { return engine.read(); }).current;
}

void DemoDevice::setCurrent(double value)
{
    onDevice([value](DemoEngine& engine) { engine.setCurrent(value); });
    Q_EMIT valuesChanged();
}

bool DemoDevice::advancing() const
{
    return advancing_;
}

void DemoDevice::setAdvancing(bool value)
{
    advancing_ = value;
    const bool on = running_ && advancing_;
    onDevice([on](DemoEngine& engine) { engine.setAdvancing(on); });
    Q_EMIT valuesChanged();
}

double DemoDevice::power() const
{
    return onDevice([](DemoEngine& engine) { return engine.read(); }).power;
}

quint64 DemoDevice::counter() const
{
    return onDevice([](DemoEngine& engine) { return engine.read(); }).counter;
}

double DemoDevice::gain() const
{
    return onDevice([](DemoEngine& engine) { return engine.read(); }).gain;
}

bool DemoDevice::enabled() const
{
    return onDevice([](DemoEngine& engine) { return engine.read(); }).enabled;
}

int DemoDevice::samplePeriodMs() const
{
    return onDevice([](DemoEngine& engine) { return engine.read(); }).samplePeriodMs;
}

quint64 DemoDevice::writes() const
{
    return onDevice([](DemoEngine& engine) { return engine.read(); }).writes;
}

quint64 DemoDevice::commands() const
{
    return onDevice([](DemoEngine& engine) { return engine.read(); }).commands;
}

quint64 DemoDevice::services() const
{
    return onDevice([](DemoEngine& engine) { return engine.read(); }).services;
}

quint64 DemoDevice::requests() const
{
    return onDevice([](DemoEngine& engine) { return engine.read(); }).requests;
}

bool DemoDevice::clientConnected() const
{
    return onDevice([](DemoEngine& engine) { return engine.read(); }).clientConnected;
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
    if (running_ && !onDevice([&name](DemoEngine& engine) { return engine.renameIdentity(name); }))
        return;
    deviceName_ = name;
    Q_EMIT identityChanged();
}

QString DemoDevice::servedName() const
{
    return running_ ? onDevice([](DemoEngine& engine) { return engine.identityName(); }) : QString();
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
