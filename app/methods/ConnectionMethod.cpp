// One way of reaching a device. MIT.
#include "ConnectionMethod.hpp"

namespace telemetry_client {
ConnectionMethod::ConnectionMethod(Session& session, QObject* parent) : QObject(parent), session_(session) {}

ConnectionMethod::~ConnectionMethod() = default;
} // namespace telemetry_client
