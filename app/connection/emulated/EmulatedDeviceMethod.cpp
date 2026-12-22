// The emulated device as one more way of connecting. MIT.
#include "EmulatedDeviceMethod.hpp"

#include <integration/qt/ConnectionSession.hpp>

namespace telemetry_client {
EmulatedDeviceMethod::EmulatedDeviceMethod(Session& session, QObject* parent)
    : ConnectionMethod(session, parent)
{
    // A model chosen in its window while connected: the device starts again
    // serving it, and the client connects again and reads its descriptor.
    connect(&device_, &demo::DemoDevice::profileChanged, this, [this] {
        if (device_.running())
            Q_EMIT reopenRequested();
    });
}

EmulatedDeviceMethod::~EmulatedDeviceMethod() = default;

QString EmulatedDeviceMethod::open(const QVariantMap&)
{
    // start() listens before it returns: on a free local port the first time,
    // then on the same one. Only when that port has been taken meanwhile and
    // nothing waits to be recovered there does it move to a new one.
    demo::DemoDevice::Options options;
    options.port = port_;
    options.paused = port_ != 0 && !device_.advancing();
    options.profile = device_.profile();
    // A name given in its window outlives the device's restart on each connect.
    if (!device_.deviceId().isEmpty())
        options.deviceName = device_.deviceName();
    bool started = device_.start(options);
    if (!started && port_ != 0 && !session().recoveryRequired()) {
        options.port = 0;
        started = device_.start(options);
    }
    if (!started) {
        const auto reason = device_.error();
        return reason.isEmpty() ? tr("The emulated device could not start") : reason;
    }
    const auto address = device_.address();
    const auto colon = address.lastIndexOf(QLatin1Char(':'));
    const auto port = colon < 0 ? 0u : address.mid(colon + 1).toUInt();
    port_ = quint16(port);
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
