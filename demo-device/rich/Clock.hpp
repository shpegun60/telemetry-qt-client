// The time every computed signal of the Rich model is read at: seconds on the
// computer's monotonic clock since the emulator first read it. No telemetry
// here. MIT.
#ifndef TELEMETRY_CLIENT_EMULATOR_RICH_CLOCK_HPP
#define TELEMETRY_CLIENT_EMULATOR_RICH_CLOCK_HPP
#pragma once
#include <chrono>
#include <cmath>
#include <cstdint>

namespace emulator::rich {
inline double seconds() noexcept
{
    using clock = std::chrono::steady_clock;
    static const auto start = clock::now();
    return std::chrono::duration<double>(clock::now() - start).count();
}

// A small generator of Gaussian noise for the signals that carry it; each
// owner keeps its own, so one signal's reads never change another's.
class Noise {
public:
    explicit constexpr Noise(std::uint64_t seed) noexcept : state_(seed | 1u) {}

    // Uniform in (0, 1).
    double uniform() noexcept
    {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 7;
        state_ ^= state_ << 17;
        return (double(state_ >> 11) + 0.5) * (1.0 / 9007199254740992.0);
    }

    // Normal, mean 0, standard deviation 1 (Box-Muller).
    double gaussian() noexcept
    {
        constexpr double twoPi = 6.283185307179586;
        return std::sqrt(-2.0 * std::log(uniform())) * std::cos(twoPi * uniform());
    }

private:
    std::uint64_t state_;
};
} // namespace emulator::rich
#endif
