// Native Telemetry Model and Descriptor for this application. SPDX-License-Identifier: MIT
#include "Device.hpp"
#include "ConfigStore.hpp"
#include <telemetry/Telemetry.hpp>
#include <telemetry/descriptor/Descriptor.hpp>
#include <integration/tcp/Server.hpp>
#include <resource/BytesFile.hpp>
#include <resource/FileSystem.hpp>
#include <array>
#include <cmath>
#include <utility>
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
constexpr telemetry::Model nativeModel{fields, commands, services};
constexpr telemetry::descriptor::Descriptor nativeDescriptor{nativeModel};
constexpr auto descriptorBytes = telemetry::descriptor::packDescriptor<nativeDescriptor>();
constexpr telemetry::FieldCatalogTable extendedFields{
    telemetry::group("measure", measurements), telemetry::group("device", configuration),
    telemetry::group("signals", signals)};
constexpr telemetry::Model extendedModel{extendedFields, commands, services};
constexpr telemetry::descriptor::Descriptor extendedDescriptor{extendedModel};
constexpr auto extendedBytes = telemetry::descriptor::packDescriptor<extendedDescriptor>();
constexpr telemetry::Model persistentNativeModel{fields, persistentCommands, services};
constexpr telemetry::descriptor::Descriptor persistentNativeDescriptor{persistentNativeModel};
constexpr auto persistentNativeBytes = telemetry::descriptor::packDescriptor<persistentNativeDescriptor>();
constexpr telemetry::Model persistentExtendedModel{extendedFields, persistentCommands, services};
constexpr telemetry::descriptor::Descriptor persistentExtendedDescriptor{persistentExtendedModel};
constexpr auto persistentExtendedBytes = telemetry::descriptor::packDescriptor<persistentExtendedDescriptor>();
constexpr auto scratchBytes = [] {
    auto size = nativeModel.maxScratch();
    for (const auto other : {extendedModel.maxScratch(), persistentNativeModel.maxScratch(),
                             persistentExtendedModel.maxScratch()})
        if (other > size) size = other;
    return size;
}();
alignas(std::max_align_t) std::array<std::byte, scratchBytes> scratch{};
telemetry::Workspace nativeWorkspace{scratch};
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
}
Device& device() noexcept { return state; }
void setLegacyProfile(bool value) noexcept { legacy = value; }
bool legacyProfile() noexcept { return legacy; }
telemetry::ModelView model() noexcept {
    return state.configStore ? (legacy ? persistentNativeModel.view() : persistentExtendedModel.view())
                             : (legacy ? nativeModel.view() : extendedModel.view());
}
telemetry::Workspace& workspace() noexcept { return nativeWorkspace; }
resource::FileSystemView files() noexcept {
    return state.configStore ? (legacy ? persistentNativeFiles.view() : persistentExtendedFiles.view())
                             : (legacy ? nativeFiles.view() : extendedFiles.view());
}
std::span<const std::byte> descriptor() noexcept {
    if (state.configStore)
        return legacy ? std::span<const std::byte>{persistentNativeBytes} : std::span<const std::byte>{persistentExtendedBytes};
    return legacy ? std::span<const std::byte>{descriptorBytes} : std::span<const std::byte>{extendedBytes};
}
std::uint64_t fingerprint() noexcept {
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
    return result.status() == telemetry::ServiceStatus::Ok && result.value().result == 10.0f &&
           descriptorBytes.size() >= 64 && extendedBytes.size() > descriptorBytes.size() &&
           local.readSignal<0>() == 230.0 && local.readSignal<64>() == 294.0;
}
}
