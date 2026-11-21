// Native Telemetry Model and Descriptor for this application. SPDX-License-Identifier: MIT
#include "Device.hpp"
#include "ConfigStore.hpp"
#include "TreeValuesFile.hpp"
#include <telemetry/Telemetry.hpp>
#include <telemetry/descriptor/Descriptor.hpp>
#include <integration/tcp/Server.hpp>
#include <resource/BytesFile.hpp>
#include <resource/FileSystem.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>
namespace emulator {
bool validConfig(const Config& value) noexcept
{
    return std::isfinite(value.Gain) && value.Gain >= 0 && value.Gain <= 10 &&
        value.SamplePeriodMs >= 1 && value.SamplePeriodMs <= 60000;
}
telemetry::WriteResult Device::writeConfig(const Config& value) noexcept
{
    ++writes;
    if (!validConfig(value))
        return telemetry::WriteResult::InvalidValue;
    config = value;
    return telemetry::WriteResult::Applied;
}
telemetry::CommandResult Device::commitConfiguration() noexcept
{
    ++commands;
    if (!configStore)
        return telemetry::CommandResult::Unavailable;
    QString error;
    if (!configStore->save(config, error)) {
        lastCommitError = error.isEmpty() ? std::string("unknown error") : error.toStdString();
        return telemetry::CommandResult::Failed;
    }
    storedConfig = config;
    lastCommitError.clear();
    return telemetry::CommandResult::Executed;
}
telemetry::CommandResult Device::reset() noexcept
{
    ++commands;
    counter = 0;
    config = configStore ? storedConfig : Config{};
    return telemetry::CommandResult::Executed;
}
telemetry::CommandResult Device::setEnabled(const EnableRequest& request) noexcept
{
    ++commands;
    config.Enabled = request.enabled;
    return telemetry::CommandResult::Executed;
}
telemetry::WriteResult Device::writeDemoGain(const float& value) noexcept
{
    ++writes;
    if (!std::isfinite(value) || value < 0 || value > 10)
        return telemetry::WriteResult::InvalidValue;
    demoGain = value;
    return telemetry::WriteResult::Applied;
}
telemetry::WriteResult Device::writeDemoConfig(const adc::Config& value) noexcept
{
    ++writes;
    if (value.RateHz < 1 || value.RateHz > 50000 || static_cast<unsigned>(value.mode) > 2)
        return telemetry::WriteResult::InvalidValue;
    demoConfig = value;
    return telemetry::WriteResult::Applied;
}
telemetry::CommandResult Device::resetDemo() noexcept
{
    ++commands;
    demoGain = 1.0f;
    demoConfig = {};
    return telemetry::CommandResult::Executed;
}
telemetry::ServiceResult<ScaleReply> Device::scale(const ScaleRequest& value) noexcept
{
    ++services;
    if (!std::isfinite(value.value) || !std::isfinite(value.factor) ||
        !std::isfinite(value.value * value.factor))
        return telemetry::ServiceResult<ScaleReply>::failure(telemetry::ServiceStatus::InvalidArgument);
    return telemetry::ServiceResult<ScaleReply>::success({value.value * value.factor});
}
namespace {
constinit Device state;
bool legacy = false;
const ProfileOverride* standIn = nullptr;
constexpr auto signalNames = [] {
    std::array<std::array<char, 9>, 65> names{};
    for (std::size_t i = 0; i < names.size(); ++i) {
        names[i] = {'S', 'i', 'g', 'n', 'a', 'l', char('0' + (i + 1) / 10),
                    char('0' + (i + 1) % 10), '\0'};
    }
    return names;
}();
template<std::size_t... Index>
constexpr auto makeSignals(std::index_sequence<Index...>)
{
    return telemetry::FieldTable{
        telemetry::field<&Device::readSignal<Index>>(signalNames[Index].data(), state)...};
}
constexpr auto signals = makeSignals(std::make_index_sequence<65>{});
// The same 65 Fields as one group of the tree (descriptor v3.1).
template<std::size_t... Index>
constexpr auto makeSignalsGroup(std::index_sequence<Index...>)
{
    return telemetry::group("signals",
                            telemetry::field<&Device::readSignal<Index>>(signalNames[Index].data(), state)...);
}
constexpr telemetry::FieldTable measurements{
    telemetry::field<&Device::readVoltage>("Voltage", state),
    telemetry::field<&Device::readCurrent>("Current", state),
    telemetry::field<&Device::readPower>("Power", state),
    telemetry::field<&Device::readCounter>("Counter", state)};
constexpr telemetry::FieldTable configuration{
    telemetry::field<&Device::readConfig, &Device::writeConfig>("Config", state)};
constexpr telemetry::FieldCatalogTable fields{
    telemetry::group("measure", measurements), telemetry::group("device", configuration)};
constexpr telemetry::CommandTable actions{
    telemetry::command<&Device::reset>("Reset", state),
    telemetry::command<&Device::setEnabled>("SetEnabled", state)};
constexpr telemetry::CommandCatalogTable commands{telemetry::group("control", actions)};
// The original profiles and command IDs remain unchanged. Persistence is
// advertised only when the application explicitly supplies a store path.
constexpr telemetry::CommandTable persistentActions{
    telemetry::command<&Device::reset>("Reset", state),
    telemetry::command<&Device::setEnabled>("SetEnabled", state),
    telemetry::command<&Device::commitConfiguration>("CommitConfiguration", state)};
constexpr telemetry::CommandCatalogTable persistentCommands{
    telemetry::group("control", persistentActions)};
constexpr telemetry::ServiceTable functions{telemetry::service<&Device::scale>("Scale", state)};
constexpr telemetry::ServiceCatalogTable services{telemetry::group("control", functions)};
// The legacy profile is the original fixture: the flat model, built
// without type names, so its bytes stay those of descriptor v3.0.
constexpr telemetry::Model nativeModel{fields, commands, services};
constexpr auto nativeDescriptor = telemetry::descriptor::withoutTypeNames(nativeModel);
constexpr auto descriptorBytes = telemetry::descriptor::packDescriptor<nativeDescriptor>();
// The default profiles are one tree of groups (descriptor v3.1), with the
// type names on: every path the flat model had stays (measure/Voltage,
// device/Config.Gain, signals/Signal01, control/Reset, control/Scale), and
// the Fields keep their IDs (measure, device and signals are the first three
// groups); control's Commands and its Service are its group's now. demo/adc
// adds a nested branch with subgroups, scoped type names and handles.
constexpr auto measureGroup = telemetry::group(
    "measure", telemetry::field<&Device::readVoltage>("Voltage", state),
    telemetry::field<&Device::readCurrent>("Current", state), telemetry::field<&Device::readPower>("Power", state),
    telemetry::field<&Device::readCounter>("Counter", state));
constexpr auto deviceGroup =
    telemetry::group("device", telemetry::field<&Device::readConfig, &Device::writeConfig>("Config", state));
constexpr auto signalsGroup = makeSignalsGroup(std::make_index_sequence<65>{});
constexpr auto controlGroup = telemetry::group(
    "control", telemetry::command<&Device::reset>("Reset", state),
    telemetry::command<&Device::setEnabled>("SetEnabled", state), telemetry::service<&Device::scale>("Scale", state));
constexpr auto persistentControlGroup = telemetry::group(
    "control", telemetry::command<&Device::reset>("Reset", state),
    telemetry::command<&Device::setEnabled>("SetEnabled", state),
    telemetry::command<&Device::commitConfiguration>("CommitConfiguration", state),
    telemetry::service<&Device::scale>("Scale", state));
constexpr auto demoGroup = telemetry::group(
    "demo", telemetry::group(
                "adc",
                telemetry::group("channel1",
                                 telemetry::field<&Device::readDemoGain, &Device::writeDemoGain>("Gain", state)),
                telemetry::field<&Device::readDemoConfig, &Device::writeDemoConfig>("Config", state),
                telemetry::command<&Device::resetDemo>("Reset", state)));
constexpr telemetry::Model extendedModel{measureGroup, deviceGroup, signalsGroup, controlGroup, demoGroup};
constexpr telemetry::descriptor::Descriptor extendedDescriptor{extendedModel};
constexpr auto extendedBytes = telemetry::descriptor::packDescriptor<extendedDescriptor>();
constexpr telemetry::Model persistentNativeModel{fields, persistentCommands, services};
constexpr auto persistentNativeDescriptor = telemetry::descriptor::withoutTypeNames(persistentNativeModel);
constexpr auto persistentNativeBytes = telemetry::descriptor::packDescriptor<persistentNativeDescriptor>();
constexpr telemetry::Model persistentExtendedModel{measureGroup, deviceGroup, signalsGroup, persistentControlGroup,
                                                   demoGroup};
constexpr telemetry::descriptor::Descriptor persistentExtendedDescriptor{persistentExtendedModel};
constexpr auto persistentExtendedBytes = telemetry::descriptor::packDescriptor<persistentExtendedDescriptor>();
// Named handles into the tree: each path is checked here, once, by the
// build; each reads, writes or calls without an ID or a string at run time.
constexpr auto demoGain = telemetry::endpoint<extendedModel, "demo/adc/channel1/Gain">;
constexpr auto demoRate = telemetry::endpoint<extendedModel, "demo/adc/Config.RateHz">;
constexpr auto demoReset = telemetry::endpoint<extendedModel, "demo/adc/Reset">;
constexpr auto configGain = telemetry::endpoint<extendedModel, "device/Config.Gain">;
constexpr auto scratchBytes = [] {
    auto size = nativeModel.maxScratch();
    for (const auto other : {extendedModel.maxScratch(), persistentNativeModel.maxScratch(),
                             persistentExtendedModel.maxScratch()})
        if (other > size) size = other;
    return size;
}();
alignas(std::max_align_t) std::array<std::byte, scratchBytes> scratch{};
telemetry::Workspace nativeWorkspace{scratch};
// Every Field's value as /telemetry/values.bin, sampled at each read: what the
// Viewer's Live reads. One per descriptor of the default profile; the legacy
// profile keeps the Descriptor alone.
// The tree's Fields: measure 4, device 1, signals 65, demo/adc 2.
constexpr std::size_t treeFields = 4 + 1 + 65 + 2;
const TreeValuesFile<treeFields> extendedValues{extendedDescriptor, nativeWorkspace};
const TreeValuesFile<treeFields> persistentExtendedValues{persistentExtendedDescriptor, nativeWorkspace};
constexpr resource::BytesFile descriptorFile{descriptorBytes};
constexpr auto nativeFiles = resource::filesystem(
    resource::file("/telemetry/descriptor.bin", descriptorFile));
constexpr resource::BytesFile extendedFile{extendedBytes};
constexpr auto extendedFiles = resource::filesystem(
    resource::file("/telemetry/descriptor.bin", extendedFile));
constexpr resource::BytesFile persistentNativeFile{persistentNativeBytes};
constexpr auto persistentNativeFiles = resource::filesystem(
    resource::file("/telemetry/descriptor.bin", persistentNativeFile));
constexpr resource::BytesFile persistentExtendedFile{persistentExtendedBytes};
constexpr auto persistentExtendedFiles = resource::filesystem(
    resource::file("/telemetry/descriptor.bin", persistentExtendedFile));

// Demo files the default profile serves after its own, so the Device files
// dock has something to show: a log, a settings table, a capture large enough
// for a progress bar, and a note saying what they are. Made once, on first use;
// the legacy profile keeps the Descriptor alone.
std::span<const std::byte> bytesOf(const std::string& text) noexcept
{
    return std::as_bytes(std::span<const char>(text.data(), text.size()));
}

std::string eventsText()
{
    static constexpr const char* events[] = {"started", "sample", "sample", "threshold", "sample"};
    std::string text = "time_ms,level,event,value\n";
    for (int i = 0; i < 240; ++i) {
        const char* event = events[i % 5];
        const char* level = event[0] == 't' ? "WARN" : "INFO";
        text += std::to_string(i * 250) + ',' + level + ',' + event + ',' +
            std::to_string(220 + (i * 37) % 23) + '\n';
    }
    return text;
}

std::vector<std::byte> captureBytes()
{
    // "TLMCAP01", the sample count, then little-endian int16 samples of a sine.
    constexpr std::size_t samples = 512 * 1024;
    std::vector<std::byte> bytes(16 + samples * 2);
    const char magic[] = "TLMCAP01";
    for (std::size_t i = 0; i < 8; ++i)
        bytes[i] = std::byte(magic[i]);
    for (std::size_t i = 0; i < 8; ++i)
        bytes[8 + i] = std::byte((std::uint64_t(samples) >> (8 * i)) & 0xffu);
    for (std::size_t i = 0; i < samples; ++i) {
        const auto value = std::int16_t(std::lround(12000.0 * std::sin(double(i) * 0.0245)));
        bytes[16 + 2 * i] = std::byte(std::uint16_t(value) & 0xffu);
        bytes[17 + 2 * i] = std::byte(std::uint16_t(value) >> 8);
    }
    return bytes;
}

// A demo file the client may write: the pieces of a write kept apart and
// applied when the final one completes the file, whose size never changes.
// With Savable it keeps what it was given (save() answers at once); without,
// a write lasts until the emulator closes, and the client says so.
template<bool Savable>
struct WritableFile {
    std::vector<std::byte> bytes, incoming;
    std::size_t taken = 0;
    unsigned saves = 0;

    explicit WritableFile(std::vector<std::byte> initial) : bytes(std::move(initial)), incoming(bytes.size()) {}

    resource::FileSize size() const noexcept
    {
        return static_cast<resource::FileSize>(bytes.size());
    }

    resource::ReadResult read(resource::Cursor cursor, resource::Output output) const noexcept
    {
        return resource::BytesFile{std::span<const std::byte>(bytes)}.read(cursor, output);
    }

    resource::WriteResult write(resource::Cursor cursor, resource::Input in, bool final) noexcept
    {
        if (cursor == 0)
            taken = 0;
        if (cursor != taken || in.size() > bytes.size() - taken)
            return {resource::Status::InvalidCursor, cursor};
        std::copy(in.begin(), in.end(), incoming.begin() + static_cast<std::ptrdiff_t>(taken));
        taken += in.size();
        if (!final)
            return {resource::Status::Ok, taken, static_cast<std::uint32_t>(in.size())};
        if (taken != bytes.size()) {
            taken = 0;
            return {resource::Status::InvalidData, cursor};
        }
        bytes = incoming;
        taken = 0;
        return {resource::Status::Ok, bytes.size(), static_cast<std::uint32_t>(in.size()), true};
    }

    resource::SaveResult save(resource::Cursor cursor) noexcept
        requires Savable
    {
        ++saves;
        return {resource::Status::Ok, cursor, true};
    }
};

std::vector<std::byte> copyOf(const std::string& text)
{
    const auto bytes = bytesOf(text);
    return {bytes.begin(), bytes.end()};
}

struct DemoFiles {
    std::string events = eventsText();
    std::string settings =
        "name,value,unit,description\n"
        "Gain,2.5,,Multiplier applied to Voltage\n"
        "Enabled,1,,Whether Power is computed\n"
        "SamplePeriodMs,5,ms,Time between samples\n";
    std::string readme =
        "Demo files of the Telemetry Client's emulated device.\n"
        "\n"
        "/telemetry/descriptor.bin  the device's Descriptor (the protocol's own file)\n"
        "/telemetry/values.bin      every Field's value, read when the file is read\n"
        "/logs/events.csv           a made-up event log, 240 rows\n"
        "/config/settings.csv       the configuration's defaults, as a table;\n"
        "                           writable, and kept when written\n"
        "/data/capture.bin          1 MiB: \"TLMCAP01\", a 64-bit sample count,\n"
        "                           then int16 samples of a sine, little-endian;\n"
        "                           writable, kept until the emulator closes\n"
        "\n"
        "Only values.bin is live; the others are made once when the device starts.\n"
        "A written file keeps its size: the device cannot change it.\n";
    std::vector<std::byte> capture = captureBytes();
    resource::BytesFile eventsFile{bytesOf(events)};
    WritableFile<true> settingsFile{copyOf(settings)};
    resource::BytesFile readmeFile{bytesOf(readme)};
    WritableFile<false> captureFile{capture};
};

DemoFiles& demoContent()
{
    static DemoFiles files;
    return files;
}
}
std::array<resource::FileEntry, 4> demoFiles()
{
    auto& demo = demoContent();
    return {resource::file("/logs/events.csv", demo.eventsFile),
            resource::file("/config/settings.csv", demo.settingsFile),
            resource::file("/data/capture.bin", demo.captureFile),
            resource::file("/readme.txt", demo.readmeFile)};
}
resource::FileEntry valuesFile()
{
    if (standIn)
        return standIn->values;
    return state.configStore ? resource::file("/telemetry/values.bin", persistentExtendedValues)
                             : resource::file("/telemetry/values.bin", extendedValues);
}
Device& device() noexcept { return state; }
void setLegacyProfile(bool value) noexcept { legacy = value; }
void setProfileOverride(const ProfileOverride* profile) noexcept { standIn = profile; }
bool legacyProfile() noexcept { return legacy; }
telemetry::ModelView model() noexcept {
    if (standIn)
        return *standIn->model;
    return state.configStore ? (legacy ? persistentNativeModel.view() : persistentExtendedModel.view())
                             : (legacy ? nativeModel.view() : extendedModel.view());
}
telemetry::Workspace& workspace() noexcept { return standIn ? *standIn->workspace : nativeWorkspace; }
resource::FileSystemView files() noexcept {
    return state.configStore ? (legacy ? persistentNativeFiles.view() : persistentExtendedFiles.view())
                             : (legacy ? nativeFiles.view() : extendedFiles.view());
}
std::span<const std::byte> descriptor() noexcept {
    if (standIn)
        return standIn->descriptor;
    if (state.configStore)
        return legacy ? std::span<const std::byte>{persistentNativeBytes} : std::span<const std::byte>{persistentExtendedBytes};
    return legacy ? std::span<const std::byte>{descriptorBytes} : std::span<const std::byte>{extendedBytes};
}
std::uint64_t fingerprint() noexcept {
    if (standIn)
        return standIn->fingerprint;
    return state.configStore ? (legacy ? persistentNativeDescriptor.fingerprint() : persistentExtendedDescriptor.fingerprint())
                             : (legacy ? nativeDescriptor.fingerprint() : extendedDescriptor.fingerprint());
}
bool modelSelfTest()
{
    Device local;
    if (local.writeConfig({2.5f, true, 5}) != telemetry::WriteResult::Applied ||
        local.readPower() != 1150.0f)
        return false;
    const auto old = local.config;
    if (local.writeConfig({11.0f, false, 5}) != telemetry::WriteResult::InvalidValue ||
        local.config.Gain != old.Gain || local.config.Enabled != old.Enabled)
        return false;
    if (local.setEnabled({false}) != telemetry::CommandResult::Executed || local.readPower() != 0)
        return false;
    const auto result = local.scale({4.0f, 2.5f});
    // The handles act on the served device; it is put back as it was.
    const auto kept = std::make_pair(state.demoGain, state.demoConfig);
    const auto counted = std::make_pair(state.writes, state.commands);
    const bool handles = demoGain.write(2.5f) == telemetry::WriteResult::Applied && demoGain.read() == 2.5f &&
                         demoGain.write(11.0f) == telemetry::WriteResult::InvalidValue && demoRate.read() == 1000 &&
                         demoReset.call() == telemetry::CommandResult::Executed && demoGain.read() == 1.0f &&
                         configGain.read() == state.config.Gain;
    state.demoGain = kept.first;
    state.demoConfig = kept.second;
    state.writes = counted.first;
    state.commands = counted.second;
    // values.bin pairs with its descriptor by fingerprint (TreeValuesFile).
    const bool valuesPaired = extendedValues.fingerprint() == extendedDescriptor.fingerprint() &&
                              persistentExtendedValues.fingerprint() == persistentExtendedDescriptor.fingerprint() &&
                              extendedValues.fieldCount() == treeFields;
    return handles && valuesPaired && result.status() == telemetry::ServiceStatus::Ok && result.value().result == 10.0f &&
           descriptorBytes.size() >= 64 && extendedBytes.size() > descriptorBytes.size() &&
           local.readSignal<0>() == 230.0 && local.readSignal<64>() == 294.0;
}
}
