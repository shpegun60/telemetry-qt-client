// Application business values, separate from Qt and transport. SPDX-License-Identifier: MIT
#ifndef TELEMETRY_LOCAL_EMULATOR_DEVICE_HPP
#define TELEMETRY_LOCAL_EMULATOR_DEVICE_HPP
#pragma once
#include <telemetry/result/EndpointStatus.hpp>
#include <telemetry/result/ServiceResult.hpp>
#include <resource/File.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
namespace resource { class FileSystemView; }
namespace telemetry { class Workspace; struct ModelView; }
namespace emulator {
class ConfigStore;
struct Config {
    float Gain = 1.0f;
    bool Enabled = true;
    std::uint32_t SamplePeriodMs = 100;
};
struct ScaleRequest { float value, factor; };
struct ScaleReply { float result; };
struct EnableRequest { bool enabled; };
// The nested demo branch, demo/adc (descriptor v3.1's group tree): an ADC
// with one channel, its own Config and a Reset. Its type names come from
// their scope: adc::Config, adc::Mode.
namespace adc {
enum class Mode : std::uint8_t { Idle, Sampling, Hold };
struct Config {
    std::uint16_t RateHz = 1000;
    Mode mode = Mode::Idle;
    bool Averaging = false;
};
} // namespace adc
struct Device {
    Config config;
    ConfigStore* configStore = nullptr; // Borrowed; application owns it for the server lifetime.
    // With a store: the configuration as last loaded or committed. Reset returns
    // to it, so Reset then Commit never replaces the file with factory defaults.
    Config storedConfig;
    std::string lastCommitError; // Why the last Commit failed; empty after a success.
    float voltage = 230.0f, current = 2.0f;
    std::uint64_t counter = 0, writes = 0, commands = 0, services = 0;
    mutable std::uint64_t signalReads = 0;
    float readVoltage() const noexcept { return voltage; }
    float readCurrent() const noexcept { return current; }
    float readPower() const noexcept { return config.Enabled ? voltage * current * config.Gain : 0; }
    std::uint64_t readCounter() const noexcept { return counter; }
    template<std::size_t Index>
    double readSignal() const noexcept { ++signalReads; return static_cast<double>(voltage) + Index; }
    // demo/adc: channel1/Gain, Config, Reset.
    float demoGain = 1.0f;
    adc::Config demoConfig;
    float readDemoGain() const noexcept { return demoGain; }
    telemetry::WriteResult writeDemoGain(const float& value) noexcept;
    adc::Config readDemoConfig() const noexcept { return demoConfig; }
    telemetry::WriteResult writeDemoConfig(const adc::Config& value) noexcept;
    telemetry::CommandResult resetDemo() noexcept;
    Config readConfig() const noexcept { return config; }
    telemetry::WriteResult writeConfig(const Config& value) noexcept;
    telemetry::CommandResult reset() noexcept;
    telemetry::CommandResult setEnabled(const EnableRequest& request) noexcept;
    telemetry::CommandResult commitConfiguration() noexcept;
    telemetry::ServiceResult<ScaleReply> scale(const ScaleRequest& value) noexcept;
};
bool validConfig(const Config& config) noexcept;
// A single process-lived model/workspace is accessed only by the Qt owner thread.
Device& device() noexcept;
// Select only before opening a listener. Legacy keeps the original fixture
// Descriptor for compatibility checks; ordinary startup enables ReadMany.
void setLegacyProfile(bool legacy) noexcept;
bool legacyProfile() noexcept;
telemetry::ModelView model() noexcept;
telemetry::Workspace& workspace() noexcept;
resource::FileSystemView files() noexcept;
// The application's own files, which the default profile serves after its
// system files: a log, a settings table, a 1 MiB capture and a note.
std::array<resource::FileEntry, 4> demoFiles();
// /telemetry/values.bin for the model in use: every Field's value at each read.
resource::FileEntry valuesFile();
std::span<const std::byte> descriptor() noexcept;
std::uint64_t fingerprint() noexcept;
bool modelSelfTest();
// A profile that stands in for the demo's: its model, workspace, Descriptor,
// fingerprint and values file. Only the standalone device installs one, for a
// check (LoadProfile.cpp, --watch-load), before opening a listener; the
// client's own emulated device never has one.
struct ProfileOverride {
    const telemetry::ModelView* model = nullptr;
    telemetry::Workspace* workspace = nullptr;
    std::span<const std::byte> descriptor;
    std::uint64_t fingerprint = 0;
    resource::FileEntry values;
};
void setProfileOverride(const ProfileOverride* profile) noexcept;
}
#endif
