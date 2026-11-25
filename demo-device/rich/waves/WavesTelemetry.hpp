// The waves branch: the signals for the Plot and the Trend, in one file, and
// the Config that scales them. Type names are automatic: waves::Config,
// waves::State. MIT.
#ifndef TELEMETRY_CLIENT_EMULATOR_RICH_WAVES_TELEMETRY_HPP
#define TELEMETRY_CLIENT_EMULATOR_RICH_WAVES_TELEMETRY_HPP
#pragma once
#include "Waves.hpp"

#include <telemetry/Telemetry.hpp>

namespace emulator::waves::tlm {
namespace ts = telemetry;

inline Generator instance;

inline Config config() noexcept { return instance.config(); }
inline ts::WriteResult setConfig(const Config& value) noexcept
{
    return instance.setConfig(value) ? ts::WriteResult::Applied : ts::WriteResult::InvalidValue;
}

// Each wave reads the generator's method of the same role.
template<auto Method>
auto wave() noexcept
{
    return (instance.*Method)();
}

inline constexpr auto branch = ts::group(
    "waves", ts::field<&config, &setConfig>("Config"), ts::field<&wave<&Generator::sine>>("Sine"),
    ts::field<&wave<&Generator::sineSlow>>("SineSlow"), ts::field<&wave<&Generator::sineFast>>("SineFast"),
    ts::field<&wave<&Generator::sineAliased>>("SineAliased"), ts::field<&wave<&Generator::harmonic>>("Harmonic"),
    ts::field<&wave<&Generator::square>>("Square"), ts::field<&wave<&Generator::saw>>("Saw"),
    ts::field<&wave<&Generator::step>>("Step"), ts::field<&wave<&Generator::ramp>>("Ramp"),
    ts::field<&wave<&Generator::noise>>("Noise"), ts::field<&wave<&Generator::noisySine>>("NoisySine"),
    ts::field<&wave<&Generator::burst>>("Burst"), ts::field<&wave<&Generator::drift>>("Drift"),
    ts::field<&wave<&Generator::hold100ms>>("Hold100ms"), ts::field<&wave<&Generator::hold1s>>("Hold1s"),
    ts::field<&wave<&Generator::state>>("State"), ts::field<&wave<&Generator::pulse>>("Pulse"),
    ts::field<&wave<&Generator::counter>>("Counter"), ts::field<&wave<&Generator::big>>("Big"),
    ts::field<&wave<&Generator::tiny>>("Tiny"));
} // namespace emulator::waves::tlm
#endif
