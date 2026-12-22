// The connection methods this build offers, in the order the window lists them.
// Adding a method: its own directory under connection/, one line in Methods.cpp,
// its files in app/CMakeLists.txt. MIT.
#ifndef TELEMETRY_CLIENT_METHODS_HPP
#define TELEMETRY_CLIENT_METHODS_HPP
#pragma once

#include "ConnectionMethod.hpp"

#include <memory>
#include <vector>

namespace telemetry_client {
std::vector<std::unique_ptr<ConnectionMethod>> makeConnectionMethods(ConnectionMethod::Session& session);
} // namespace telemetry_client
#endif
