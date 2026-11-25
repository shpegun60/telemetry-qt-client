// The Basic model's tree (descriptor v3.1): measure, device, signals, control
// and demo, the groups every model starts with. Every path the flat v3.0
// descriptor had stays (measure/Voltage, device/Config.Gain, signals/Signal01,
// control/Reset, control/Scale), and the Fields keep their IDs, since measure,
// device and signals are the first three groups; control's Commands and its
// Service are its group's. demo/adc adds a nested branch with subgroups,
// scoped type names and handles. The Rich and Large models mount these
// groups first and their own after them, so no ID here moves. MIT.
#ifndef TELEMETRY_CLIENT_EMULATOR_BASIC_TREE_HPP
#define TELEMETRY_CLIENT_EMULATOR_BASIC_TREE_HPP
#pragma once
#include "Device.hpp"

#include <telemetry/Telemetry.hpp>

#include <array>
#include <cstddef>
#include <utility>

namespace emulator::basic {
// The device these groups publish: one for the process, whichever model serves it.
inline constinit Device state;

inline constexpr auto signalNames = [] {
    std::array<std::array<char, 9>, 65> names{};
    for (std::size_t i = 0; i < names.size(); ++i) {
        names[i] = {'S', 'i', 'g', 'n', 'a', 'l', char('0' + (i + 1) / 10),
                    char('0' + (i + 1) % 10), '\0'};
    }
    return names;
}();

template<std::size_t... Index>
constexpr auto makeSignalsGroup(std::index_sequence<Index...>)
{
    return telemetry::group("signals",
                            telemetry::field<&Device::readSignal<Index>>(signalNames[Index].data(), state)...);
}

inline constexpr auto measureGroup = telemetry::group(
    "measure", telemetry::field<&Device::readVoltage>("Voltage", state),
    telemetry::field<&Device::readCurrent>("Current", state), telemetry::field<&Device::readPower>("Power", state),
    telemetry::field<&Device::readCounter>("Counter", state));
inline constexpr auto deviceGroup =
    telemetry::group("device", telemetry::field<&Device::readConfig, &Device::writeConfig>("Config", state));
inline constexpr auto signalsGroup = makeSignalsGroup(std::make_index_sequence<65>{});
inline constexpr auto controlGroup = telemetry::group(
    "control", telemetry::command<&Device::reset>("Reset", state),
    telemetry::command<&Device::setEnabled>("SetEnabled", state), telemetry::service<&Device::scale>("Scale", state));
// With a configuration file: control's Commands gain CommitConfiguration.
inline constexpr auto persistentControlGroup = telemetry::group(
    "control", telemetry::command<&Device::reset>("Reset", state),
    telemetry::command<&Device::setEnabled>("SetEnabled", state),
    telemetry::command<&Device::commitConfiguration>("CommitConfiguration", state),
    telemetry::service<&Device::scale>("Scale", state));
inline constexpr auto demoGroup = telemetry::group(
    "demo", telemetry::group(
                "adc",
                telemetry::group("channel1",
                                 telemetry::field<&Device::readDemoGain, &Device::writeDemoGain>("Gain", state)),
                telemetry::field<&Device::readDemoConfig, &Device::writeDemoConfig>("Config", state),
                telemetry::command<&Device::resetDemo>("Reset", state)));
} // namespace emulator::basic
#endif
