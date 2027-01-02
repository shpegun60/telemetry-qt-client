// Asks the library what the device is called, and Recent who else is called so. MIT.
#include "DeviceNaming.hpp"
#include "connection/ConnectionHistory.hpp"

#include <Telemetry/UX/DeviceHere.hpp>
#include <Telemetry/UX/DeviceNames.hpp>
#include <integration/qt/ConnectionSession.hpp>

namespace telemetry_client {
using telemetry::ux::DeviceNames;
using Session = telemetry::integration::qt::ConnectionSession;

DeviceNaming::DeviceNaming(Session* connection, ConnectionHistory* history, QObject* parent)
    : QObject(parent), connection_(connection), history_(history)
{
    // Before whoever hears of it asks.
    connect(this, &DeviceNaming::changed, this, [this] { ++turn_; });
    connect(connection, &Session::identityChanged, this, &DeviceNaming::changed);
    connect(connection, &Session::stateChanged, this, &DeviceNaming::changed);
    connect(history, &ConnectionHistory::changed, this, &DeviceNaming::changed);
    connect(&DeviceNames::instance(), &DeviceNames::changed, this, &DeviceNaming::changed);
    connect(&DeviceNames::instance(), &DeviceNames::problemChanged, this, &DeviceNaming::changed);
}

bool DeviceNaming::here() const
{
    return (connection_->ready() || connection_->filesOnly()) && connection_->identityState() == Session::IdentityState::Known &&
           !connection_->deviceId().isEmpty() && !connection_->keepsName();
}

QString DeviceNaming::given() const
{
    return DeviceNames::instance().name(connection_->deviceId());
}

QString DeviceNaming::sign() const
{
    return signOf(telemetry::ux::deviceHere(*connection_));
}

QString DeviceNaming::signOf(const telemetry::ux::DeviceSaid& now) const
{
    if (now.id.isEmpty() || now.shown().isEmpty())
        return {};
    QStringList others;
    bool twin = false;
    for (const auto entries = history_->recent(); const auto& each : entries) {
        const auto entry = each.toMap();
        const telemetry::ux::DeviceSaid other{.id = entry.value(QStringLiteral("device")).toString(), .name = entry.value(QStringLiteral("name")).toString(),
                                            .keeps = entry.value(QStringLiteral("keeps")).toBool()};
        if (other.id.isEmpty() || other.id == now.id)
            continue;
        others << other.id;
        twin = twin || other.shown() == now.shown();
    }
    return twin || !now.sign().isEmpty() ? DeviceNames::instance().signOf(now.id, others) : QString();
}

QString DeviceNaming::problem() const
{
    return DeviceNames::instance().problem();
}

void DeviceNaming::look()
{
    DeviceNames::instance().reload();
    Q_EMIT changed();
}

QString DeviceNaming::give(const QString& name)
{
    const auto why = DeviceNames::instance().setName(connection_->deviceId(), name);
    Q_EMIT changed();
    return why;
}

QString DeviceNaming::called(const QString& id, const QString& own, bool keeps) const
{
    return telemetry::ux::DeviceSaid{.id = id, .name = own, .keeps = keeps}.shown();
}

QString DeviceNaming::told(const QString& id, const QString& own, bool keeps) const
{
    const telemetry::ux::DeviceSaid device{.id = id, .name = own, .keeps = keeps};
    return withSign(device.shown(), signOf(device));
}

namespace {
QVariantList devicesOf(const QVariantList& recent)
{
    QVariantList devices;
    for (const auto& each : recent) {
        const auto entry = each.toMap();
        QVariantMap device{{QStringLiteral("id"), entry.value(QStringLiteral("device"))}, {QStringLiteral("name"), entry.value(QStringLiteral("name"))}};
        if (const auto keeps = entry.value(QStringLiteral("keeps")); keeps.isValid())
            device.insert(QStringLiteral("keeps"), keeps);
        devices << device;
    }
    return devices;
}
} // namespace

QString DeviceNaming::withSign(const QString& name, const QString& sign) const
{
    return DeviceNames::withSign(name, sign);
}

QStringList DeviceNaming::calledAll(const QVariantList& recent) const
{
    return DeviceNames::instance().calledAll(devicesOf(recent));
}

QVariantList DeviceNaming::met() const
{
    return devicesOf(history_->recent());
}

QString DeviceNaming::problemOf(const QString& name) const
{
    return DeviceNames::problemOf(name);
}
} // namespace telemetry_client
