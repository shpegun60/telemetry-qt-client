// A device on a serial port. MIT.
#include "SerialMethod.hpp"

#include <integration/qt/ConnectionSession.hpp>
#include <integration/qt/SerialTransport.hpp>
#include <QtCore/QLocale>

#include <algorithm>
#include <cmath>

namespace telemetry_client {
namespace {
using Transport = telemetry::integration::qt::SerialTransport;

// "115,200": grouped the same on every computer, since it is in the connection's
// label, which is how Recent knows a target again.
QString grouped(qint32 baud)
{
    return QLocale(QLocale::English, QLocale::UnitedStates).toString(baud);
}

// Empty when it is missing, and when it is no text: a stored number or list is
// not a port's name.
QString portOf(const QVariantMap& settings)
{
    const auto value = settings.value(QStringLiteral("port"));
    return value.typeId() == QMetaType::QString ? telemetry::integration::qt::SerialPorts::portName(value.toString()) : QString();
}

// Zero when it is no number, no whole one, or out of the line's range. A stored
// text or true is no baud rate; JSON gives a double, QML an int or a double.
qint32 baudOf(const QVariantMap& settings)
{
    const auto value = settings.value(QStringLiteral("baud"));
    switch (value.typeId()) {
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
    case QMetaType::Double:
    case QMetaType::Float:
        break;
    default:
        return 0;
    }
    const auto rate = value.toDouble();
    // Before the cast: it may be infinite, or past an int.
    if (!std::isfinite(rate) || rate < Transport::minBaudRate() || rate > Transport::maxBaudRate())
        return 0;
    const auto whole = qint32(rate);
    return rate == whole ? whole : 0;
}
} // namespace

SerialMethod::SerialMethod(Session& session, QObject* parent) : ConnectionMethod(session, parent)
{
    connect(&ports_, &Ports::changed, this, [this] {
        portsKnown_ = true;
        Q_EMIT portsChanged();
    });
}

QVariantMap SerialMethod::defaults() const
{
    // No port: nobody has given one, which an empty text would not say.
    return {{QStringLiteral("baud"), defaultBaud}};
}

QString SerialMethod::problem(const QVariantMap& settings) const
{
    if (portOf(settings).isEmpty())
        return tr("Choose a port");
    if (baudOf(settings) == 0)
        return tr("Enter a baud rate from %1 to %2")
            .arg(grouped(qint32(Transport::minBaudRate())), grouped(qint32(Transport::maxBaudRate())));
    return {};
}

QString SerialMethod::label(const QVariantMap& settings) const
{
    const auto port = portOf(settings);
    const auto baud = baudOf(settings);
    return port.isEmpty() || baud == 0 ? port : tr("%1 at %2 baud").arg(port, grouped(baud));
}

QString SerialMethod::folderName(const QVariantMap& settings) const
{
    // "Serial COM6", "Serial ttyACM0": the same device at another rate keeps
    // its folder. A path under /dev keeps its slashes as dashes.
    auto port = portOf(settings);
    if (port.startsWith(QLatin1StringView("/dev/")))
        port.remove(0, 5);
    port.replace(QLatin1Char('/'), QLatin1Char('-'));
    return QStringLiteral("Serial %1").arg(port).trimmed();
}

QString SerialMethod::open(const QVariantMap& settings)
{
    if (const auto missing = problem(settings); !missing.isEmpty())
        return missing;
    auto transport = std::make_unique<Transport>();
    transport->setTarget(portOf(settings), baudOf(settings));
    if (session().connectTransport(std::move(transport)))
        return {};
    const auto reason = session().lastError();
    return reason.isEmpty() ? tr("The connection could not start") : reason;
}

QVariantList SerialMethod::ports() const
{
    QVariantList rows;
    for (const auto found = ports_.ports(); const auto& port : found)
        rows.append(QVariantMap{{QStringLiteral("name"), port.name},
                                {QStringLiteral("description"), port.description},
                                {QStringLiteral("usb"), port.usb}});
    return rows;
}

QString SerialMethod::likelyPort() const
{
    // Those on USB come first.
    const auto found = ports_.ports();
    const auto usb = std::ranges::count_if(found, [](const auto& port) { return port.usb; });
    return usb == 1 ? found.first().name : QString();
}
} // namespace telemetry_client
