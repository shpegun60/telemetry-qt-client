// The connection methods this build offers. A plain list, built at start: a
// self-registering object in a static library can be dropped by the linker when
// nothing refers to it. MIT.
#include "Methods.hpp"

#include "tcp/TcpMethod.hpp"
#ifdef TELEMETRY_CLIENT_SERIAL
#include "serial/SerialMethod.hpp"
#endif
#ifdef TELEMETRY_CLIENT_EMULATED_DEVICE
#include "emulated/EmulatedDeviceMethod.hpp"
#endif

namespace telemetry_client {
std::vector<std::unique_ptr<ConnectionMethod>> makeConnectionMethods(ConnectionMethod::Session& session)
{
    std::vector<std::unique_ptr<ConnectionMethod>> methods;
#ifdef TELEMETRY_CLIENT_EMULATED_DEVICE
    methods.push_back(std::make_unique<EmulatedDeviceMethod>(session));
#endif
    methods.push_back(std::make_unique<TcpMethod>(session));
#ifdef TELEMETRY_CLIENT_SERIAL
    methods.push_back(std::make_unique<SerialMethod>(session));
#endif
    return methods;
}
} // namespace telemetry_client
