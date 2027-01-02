// The power branch: everything telemetry knows about the emulated meter, in
// one file. power/metrology holds a group per phase (Voltage, Current, Power,
// THD), harmonics/phaseA..C with H1..H50, the Spectrum and the Energy. What a
// person reads off says how many digits after the point are enough, decimals():
// 230.1 V. The harmonics say nothing, so they stand with every digit. The small
// functions adapt the plain Metrology class to the signatures an endpoint
// takes. Type names are automatic: power::Spectrum, power::Window,
// power::Limits. MIT.
#ifndef TELEMETRY_CLIENT_EMULATOR_RICH_POWER_TELEMETRY_HPP
#define TELEMETRY_CLIENT_EMULATOR_RICH_POWER_TELEMETRY_HPP
#pragma once
#include "Metrology.hpp"

#include <telemetry/Telemetry.hpp>

#include <array>
#include <cstddef>
#include <utility>

namespace emulator::power::tlm {
namespace ts = telemetry;

inline Metrology instance;

template<std::size_t Phase>
float voltage() noexcept { return instance.voltage(Phase); }
template<std::size_t Phase>
float current() noexcept { return instance.current(Phase); }
template<std::size_t Phase>
float power() noexcept { return instance.power(Phase); }
template<std::size_t Phase>
float thd() noexcept { return instance.thd(Phase); }
template<std::size_t Phase, unsigned Order>
float harmonic() noexcept { return instance.harmonic(Phase, Order); }

inline double energy() noexcept { return instance.energy(); }
inline Spectrum spectrum() noexcept { return instance.spectrum(); }
inline ts::WriteResult setSpectrum(const Spectrum& value) noexcept
{
    return instance.setSpectrum(value) ? ts::WriteResult::Applied : ts::WriteResult::InvalidValue;
}

inline constexpr std::array<const char*, Metrology::phases> phaseNames{"phaseA", "phaseB", "phaseC"};
// "H1" to "H50".
inline constexpr auto orderNames = [] {
    std::array<std::array<char, 4>, Metrology::orders> names{};
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto order = i + 1;
        names[i] = order < 10 ? std::array<char, 4>{'H', char('0' + order), '\0', '\0'}
                              : std::array<char, 4>{'H', char('0' + order / 10), char('0' + order % 10), '\0'};
    }
    return names;
}();

template<std::size_t Phase>
constexpr auto phase()
{
    return ts::group(phaseNames[Phase], ts::field<&voltage<Phase>>("Voltage").unit("V").decimals(1),
                     ts::field<&current<Phase>>("Current").unit("A").decimals(2),
                     ts::field<&power<Phase>>("Power").unit("W").decimals(0), ts::field<&thd<Phase>>("THD").unit("%").decimals(1));
}

template<std::size_t Phase, std::size_t... Index>
constexpr auto harmonicsOf(std::index_sequence<Index...>)
{
    return ts::group(phaseNames[Phase], ts::field<&harmonic<Phase, unsigned(Index + 1)>>(orderNames[Index].data())...);
}

inline constexpr auto branch = ts::group(
    "power",
    ts::group("metrology", phase<0>(), phase<1>(), phase<2>(),
              ts::group("harmonics", harmonicsOf<0>(std::make_index_sequence<Metrology::orders>{}),
                        harmonicsOf<1>(std::make_index_sequence<Metrology::orders>{}),
                        harmonicsOf<2>(std::make_index_sequence<Metrology::orders>{})),
              ts::field<&spectrum, &setSpectrum>("Spectrum"), ts::field<&energy>("Energy").unit("kWh").decimals(2)));
} // namespace emulator::power::tlm
#endif
