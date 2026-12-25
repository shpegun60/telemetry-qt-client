// A device on a serial port. MIT.
#include "SerialMethod.hpp"
#include "PortTransport.hpp"
#include "PortWords.hpp"

#include <integration/qt/ConnectionSession.hpp>
#include <integration/qt/SerialTransport.hpp>
#include <QtCore/QFuture>
#include <QtCore/QPromise>
#include <QtCore/QThread>

#include <algorithm>
#include <cmath>

namespace telemetry_client {
namespace {
using Transport = telemetry::integration::qt::SerialTransport;
using serial::PortWords;

// Empty when it is missing, and when it is no text: a stored number or list is
// not a port's name.
QString portOf(const QVariantMap& settings)
{
    const auto value = settings.value(QStringLiteral("port"));
    return value.typeId() == QMetaType::QString ? serial::portName(value.toString()) : QString();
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

// One look for the ports, on a thread of its own and not of the pool, which
// the program waits for at its end: a driver may not answer. The thread ends by
// itself, and what it finds too late finds nobody.
QFuture<QList<serial::PortEntry>> look(const serial::PortSystem& system)
{
    QPromise<QList<serial::PortEntry>> promise;
    auto found = promise.future();
    auto* thread = QThread::create([list = system.list, promise = std::move(promise)]() mutable {
        promise.start();
        promise.addResult(list());
        promise.finish();
    });
    thread->setObjectName(QStringLiteral("Serial port list"));
    QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
    return found;
}
} // namespace

SerialMethod::SerialMethod(Session& session, serial::PortSystem system, QObject* parent)
    : ConnectionMethod(session, parent), system_(std::move(system))
{}

SerialMethod::~SerialMethod()
{
    // The connection has ended; its port is let go on a thread of its own. A
    // driver that hangs does not hold the program.
    (void)serial::PortLink::waitUntilClosed(500);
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
            .arg(PortWords::rate(qint32(Transport::minBaudRate())), PortWords::rate(qint32(Transport::maxBaudRate())));
    return {};
}

QString SerialMethod::label(const QVariantMap& settings) const
{
    const auto port = portOf(settings);
    const auto baud = baudOf(settings);
    return port.isEmpty() || baud == 0 ? port : tr("%1 at %2 baud").arg(port, PortWords::rate(baud));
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
    if (session().connectTransport(
            std::make_unique<serial::PortTransport>(system_, portOf(settings), baudOf(settings))))
        return {};
    const auto reason = session().lastError();
    return reason.isEmpty() ? tr("The connection could not start") : reason;
}

QString SerialMethod::likelyPort() const
{
    const auto usb = std::count_if(found_.cbegin(), found_.cend(), [](const auto& port) { return port.usb; });
    return usb == 1 ? found_.first().name : QString();
}

void SerialMethod::setSystem(serial::PortSystem system)
{
    system_ = std::move(system);
}

void SerialMethod::findPorts()
{
    const bool looking = looks_ != answered_;
    if (looking && !patience_.hasExpired())
        return;
    patienceMs_ = looking ? 2 * patienceMs_ : firstPatienceMs;
    patience_.setRemainingTime(patienceMs_);
    look(system_).then(this, [this, number = ++looks_](QList<serial::PortEntry> found) {
        // A look given up may still answer, and is shown unless a later one
        // has: a driver that is only slow has its ports listed too.
        if (number < answered_)
            return;
        answered_ = number;
        setPorts(std::move(found));
    });
}

void SerialMethod::setPorts(QList<serial::PortEntry> found)
{
    serial::sortPorts(found);
    if (portsKnown_ && found == found_)
        return;
    portsKnown_ = true;
    found_ = std::move(found);
    ports_.clear();
    for (const auto& port : std::as_const(found_))
        ports_.append(QVariantMap{{QStringLiteral("name"), port.name},
                                  {QStringLiteral("description"), port.description},
                                  {QStringLiteral("usb"), port.usb}});
    Q_EMIT portsChanged();
}
} // namespace telemetry_client
