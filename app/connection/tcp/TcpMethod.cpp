// A device on the network: host and port, the TCP profile's own framing. MIT.
#include "TcpMethod.hpp"

#include <integration/qt/ConnectionSession.hpp>
#include <cmath>

namespace telemetry_client {
namespace {
QString hostOf(const QVariantMap& settings)
{
    return settings.value(QStringLiteral("host")).toString().trimmed();
}

// 0 when the port is missing or out of range.
int portOf(const QVariantMap& settings)
{
    bool ok = false;
    const auto value = settings.value(QStringLiteral("port")).toDouble(&ok);
    // Imported settings can contain finite JSON numbers outside int's range;
    // QML/C++ callers can also provide NaN or infinity. Validate before casting.
    if (!ok || !std::isfinite(value) || value < 1 || value > 65535)
        return 0;
    const auto port = int(value);
    return value == port ? port : 0;
}
} // namespace

QVariantMap TcpMethod::defaults() const
{
    return {{QStringLiteral("host"), QString()}, {QStringLiteral("port"), defaultPort}};
}

QString TcpMethod::problem(const QVariantMap& settings) const
{
    if (hostOf(settings).isEmpty())
        return tr("Enter a host");
    if (portOf(settings) == 0)
        return tr("Enter a port from 1 to 65535");
    return {};
}

QString TcpMethod::label(const QVariantMap& settings) const
{
    // Host names ignore case, and the session lowercases them too.
    const auto host = hostOf(settings).toLower();
    const auto port = QString::number(portOf(settings));
    // An IPv6 address carries colons of its own.
    return host.contains(QLatin1Char(':')) ? QLatin1Char('[') + host + QStringLiteral("]:") + port
                                           : host + QLatin1Char(':') + port;
}

QString TcpMethod::folderName(const QVariantMap& settings) const
{
    // An IPv6 address's colons become dashes: a folder name cannot hold them.
    auto host = hostOf(settings).toLower();
    host.replace(QLatin1Char(':'), QLatin1Char('-'));
    return QStringLiteral("TCP %1 port %2").arg(host).arg(portOf(settings));
}

QString TcpMethod::open(const QVariantMap& settings)
{
    if (const auto missing = problem(settings); !missing.isEmpty())
        return missing;
    if (session().connectTcpReference(hostOf(settings), quint16(portOf(settings))))
        return {};
    const auto reason = session().lastError();
    return reason.isEmpty() ? tr("The connection could not start") : reason;
}
} // namespace telemetry_client
