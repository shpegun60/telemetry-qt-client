// Explicit end-to-end checks for the standalone local emulator. MIT.
#ifndef TELEMETRY_LOCAL_CLIENT_SMOKE_TEST_HPP
#define TELEMETRY_LOCAL_CLIENT_SMOKE_TEST_HPP
#pragma once
class QString;
namespace telemetry::integration::qt { class ConnectionSession; }
namespace telemetry::ux { class DynamicConfiguratorProvider; }

// Explicitly requested test against the separate, disposable device emulator.
// It performs real mutations; normal application startup never runs this test.
bool runEmulatorSmoke(telemetry::integration::qt::ConnectionSession& connection,
                      telemetry::ux::DynamicConfiguratorProvider& provider,
                      const QString& host, unsigned short port);
#endif
