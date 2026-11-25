// The Large model's extra values, for trying the program at scale: banks of
// 64 values that each move a little with time, and one 6 KiB array, larger
// than a Batch reply can carry. It knows nothing of telemetry;
// ScaleTelemetry.hpp publishes it. MIT.
#ifndef TELEMETRY_CLIENT_EMULATOR_RICH_BANK_HPP
#define TELEMETRY_CLIENT_EMULATOR_RICH_BANK_HPP
#pragma once
#include "../Clock.hpp"

#include <array>
#include <cmath>
#include <cstddef>

namespace emulator::scale {
class Banks {
public:
    static constexpr std::size_t banks = 11;
    static constexpr std::size_t perBank = 64;
    using Big = std::array<float, 1536>; // 6 KiB

    // bank·64 + index, swinging ±0.25 over 10 s, each value a little apart.
    float value(std::size_t bank, std::size_t index) const noexcept
    {
        const double position = double(bank * perBank + index);
        return float(position + 0.25 * std::sin(6.283185307179586 * (rich::seconds() / 10.0 + position / 64.0)));
    }

    Big big() const noexcept
    {
        Big out{};
        const double t = rich::seconds();
        for (std::size_t i = 0; i < out.size(); ++i)
            out[i] = float(std::sin(6.283185307179586 * (double(i) / 256.0 + t / 10.0)));
        return out;
    }
};
} // namespace emulator::scale
#endif
