// The Basic model's tree (descriptor v3.1): measure, device, signals, control
// and demo, the groups every model starts with (measure/Voltage,
// device/Config.Gain, signals/Signal01, control/Reset, control/Scale). A
// group's number is its place in the tree, shared by the three kinds:
// measure 0, device 1, signals 2, control 3, so control/Reset is 0x30000.
// demo/adc adds a nested branch with subgroups, scoped type names and
// handles. The Rich and Large models mount these groups first and their own
// after them, so no ID here moves.
//
// The device declares what it accepts (VL-1), so the client shows a unit
// beside a value, a range in the editor's hint and a refusal before
// sending: measure's Voltage, Current and Power in V, A and W, Current held
// to 0 to 10 A so a current set above it reads past its range (VL-3), Counter
// left bare; device/Config's Gain and SamplePeriodMs with the ranges validConfig()
// keeps and their defaults; demo/adc's rate in Hz with its mode's default.
// MIT.
#ifndef TELEMETRY_CLIENT_EMULATOR_BASIC_TREE_HPP
#define TELEMETRY_CLIENT_EMULATOR_BASIC_TREE_HPP
#pragma once
#include "Device.hpp"

#include <telemetry/Telemetry.hpp>

#include <array>
#include <cstddef>
#include <utility>

// What device/Config and demo/adc/Config accept, as validConfig() and
// writeDemoConfig() check it; their defaults are the members' initialisers.
template<>
struct telemetry::reflection::TypeReflection<emulator::Config> {
    static constexpr auto limits = telemetry::memberLimits(
        telemetry::range("Gain", 0, 10), telemetry::unit("Gain", "V/V"), telemetry::step("Gain", 0.5),
        telemetry::range("SamplePeriodMs", 1, 60000), telemetry::unit("SamplePeriodMs", "ms"),
        telemetry::step("SamplePeriodMs", 10u), telemetry::defaults());
};
// control/Scale: a voltage, what it is multiplied by - 1 by default, so a call
// made at once scales by nothing rather than to zero - and the voltage it
// gives. An answer past 300 V is served and shown as past its range.
template<>
struct telemetry::reflection::TypeReflection<emulator::ScaleRequest> {
    static constexpr auto limits =
        telemetry::memberLimits(telemetry::unit("value", "V"), telemetry::unit("factor", "V/V"), telemetry::defaults("factor"));
};
template<>
struct telemetry::reflection::TypeReflection<emulator::ScaleReply> {
    static constexpr auto limits = telemetry::memberLimits(telemetry::unit("result", "V"), telemetry::range("result", 0, 300));
};
template<>
struct telemetry::reflection::TypeReflection<emulator::adc::Config> {
    static constexpr auto limits = telemetry::memberLimits(
        telemetry::range("RateHz", 1, 50000), telemetry::unit("RateHz", "Hz"), telemetry::defaults("RateHz", "mode"));
};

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
    "measure", telemetry::field<&Device::readVoltage>("Voltage", state).unit("V"),
    telemetry::field<&Device::readCurrent>("Current", state).unit("A").range(0, 10),
    telemetry::field<&Device::readPower>("Power", state).unit("W"),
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
                                 telemetry::field<&Device::readDemoGain, &Device::writeDemoGain>("Gain", state)
                                     .range(0, 10)
                                     .defaultValue(1.0f)),
                telemetry::field<&Device::readDemoConfig, &Device::writeDemoConfig>("Config", state),
                telemetry::command<&Device::resetDemo>("Reset", state)));
} // namespace emulator::basic
#endif
