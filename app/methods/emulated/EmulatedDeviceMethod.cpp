// The emulated device as one more way of connecting. MIT.
#include "EmulatedDeviceMethod.hpp"

#include <integration/qt/ConnectionSession.hpp>

namespace telemetry_client {
EmulatedDeviceMethod::EmulatedDeviceMethod(Session& session, QObject* parent)
    : ConnectionMethod(session, parent)
{
}

EmulatedDeviceMethod::~EmulatedDeviceMethod() = default;

QString EmulatedDeviceMethod::open(const QVariantMap&)
{
    // start() listens on a free local port before it returns.
    if (!device_.start()) {
        const auto reason = device_.error();
        return reason.isEmpty() ? tr("The emulated device could not start") : reason;
    }
    const auto address = device_.address();
    const auto colon = address.lastIndexOf(QLatin1Char(':'));
    const auto port = colon < 0 ? 0u : address.mid(colon + 1).toUInt();
    if (port == 0 || port > 65535 || !session().connectTcpReference(address.left(colon), quint16(port))) {
        const auto reason = session().lastError();
        device_.stop();
        return reason.isEmpty() ? tr("Could not connect to the emulated device") : reason;
    }
    return {};
}

void EmulatedDeviceMethod::close()
{
    device_.stop();
}
} // namespace telemetry_client
