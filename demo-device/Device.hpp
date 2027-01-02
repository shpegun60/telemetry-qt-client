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
#include <optional>
#include <span>
#include <string>
namespace telemetry { class Workspace; struct ModelView; }
namespace emulator {
class ConfigStore;
struct Config {
    float Gain = 1.0f;
    bool Enabled = true;
    std::uint32_t SamplePeriodMs = 100;
};
// factor starts at 1: the default the device declares for it (BasicTree.hpp).
struct ScaleRequest { float value = 0, factor = 1; };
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
// The model the device serves, chosen before opening a listener. Basic is
// the tree above (measure, device, signals, control, demo), the one the
// checks count; Rich mounts power, types, actions, edge and waves after it
// (RichProfile.cpp); Large adds scale to Rich (LargeProfile.cpp). Every
// model starts with Basic's groups, so a path and an ID that Basic serves
// are the same in all three. A configuration file is served only with Basic.
enum class Profile : std::uint8_t { Basic, Rich, Large };
void setProfile(Profile profile) noexcept;
Profile profile() noexcept;
// The Fields a model serves.
std::size_t fieldCount(Profile profile) noexcept;
// The Service whose reply the device server holds back before sending it
// (Rich and Large: actions/Sweep), in the model in use.
std::optional<std::uint32_t> slowServiceId() noexcept;
telemetry::ModelView model() noexcept;
telemetry::Workspace& workspace() noexcept;
// The application's own files, which every model serves after its
// system files: a log, a settings table, a 1 MiB capture and a note.
std::array<resource::FileEntry, 4> demoFiles();
// What its files answer to a write, to be seen and to be checked. NoRoom: there is room for
// 16 KiB, which the small one fits into. Busy: not now, for five seconds from the first piece on.
enum class FileAnswer : std::uint8_t { Takes, NoRoom, Busy };
void setFileAnswer(FileAnswer answer) noexcept;
// /telemetry/values.bin for the model in use: every Field's value at each read.
resource::FileEntry valuesFile();
// /telemetry/modbus.bin for the model in use: the Basic tree's Modbus map, laid
// out from its Model. Rich and Large (and any other served model) declare no
// map: nothing is returned and the device lists no modbus.bin.
std::optional<resource::FileEntry> modbusFile();
std::span<const std::byte> descriptor() noexcept;
std::uint64_t fingerprint() noexcept;
bool modelSelfTest();
// A model served in place of the Basic tree: its model, workspace,
// Descriptor, fingerprint and values file, the number of its Fields and the
// Service the server answers slowly. The Rich and Large models are two; a
// check's is the third (LoadProfile.cpp, --watch-load), which only the
// standalone device and the recording check install, before opening a
// listener, and which wins over the chosen model.
struct ProfileOverride {
    const telemetry::ModelView* model = nullptr;
    telemetry::Workspace* workspace = nullptr;
    std::span<const std::byte> descriptor;
    std::uint64_t fingerprint = 0;
    resource::FileEntry values;
    std::size_t fields = 0;
    std::optional<std::uint32_t> slowService;
};
void setProfileOverride(const ProfileOverride* profile) noexcept;
const ProfileOverride& richProfile() noexcept;
const ProfileOverride& largeProfile() noexcept;
// Each model's paths, handles and values agree with its Descriptor.
bool richSelfTest();
bool largeSelfTest();
}
#endif
