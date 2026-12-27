// The SDK's bench of serial ports with the emulated device behind them: while one
// exists its ports are the computer's, for the whole program. MIT.
#ifndef TELEMETRY_CLIENT_TESTS_SERIAL_EMULATED_BENCH_HPP
#define TELEMETRY_CLIENT_TESTS_SERIAL_EMULATED_BENCH_HPP
#pragma once

#include "Device.hpp"
#include "bench/SerialBench.hpp"

namespace telemetry_client::checks {
using PortEntry = telemetry::integration::qt::SerialPorts::Port;
using serial_bench::BenchPort;

// The emulated device as a board's firmware would serve it over its line.
inline std::function<serial_bench::Served()> emulated(emulator::Profile profile = emulator::Profile::Basic)
{
    return [profile] {
        emulator::setProfile(profile);
        const auto files = emulator::demoFiles();
        return serial_bench::Served{.model = emulator::model(),
                                    .workspace = &emulator::workspace(),
                                    .descriptor = emulator::descriptor(),
                                    .fingerprint = emulator::fingerprint(),
                                    .files = {emulator::valuesFile(), files[0], files[1], files[2], files[3]},
                                    .tick = [] { ++emulator::device().counter; }};
    };
}

class SerialBench final : public serial_bench::SerialBench {
public:
    SerialBench() : serial_bench::SerialBench(emulated()) {}
};
} // namespace telemetry_client::checks
#endif
