// One value of every kind a Field can carry, for trying how each is shown,
// edited and refused: every scalar type with a read-only twin at the type's
// extreme, named enums (one with negative codes), structs nested three deep,
// an array of structs, a struct holding an array, plain arrays, and a value
// that refuses writes outside its range. It knows nothing of telemetry;
// TypesTelemetry.hpp publishes it. MIT.
#ifndef TELEMETRY_CLIENT_EMULATOR_RICH_SAMPLES_HPP
#define TELEMETRY_CLIENT_EMULATOR_RICH_SAMPLES_HPP
#pragma once
#include "../Clock.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

namespace emulator::types {
enum class Mode : std::uint8_t { Off, Low, High };
// Codes below zero: a fault and a warning under the normal states.
enum class Level : std::int8_t { Fault = -2, Warning = -1, Normal = 0, Boost = 1 };

// Three levels of structs: Outer holds Middle, which holds Inner.
struct Inner {
    std::int16_t X;
    std::int16_t Y;
    bool Valid;
};
struct Middle {
    types::Inner Inner;
    float Scale;
    types::Level Level;
};
struct Outer {
    types::Middle Middle;
    std::uint32_t Id;
};

struct Point {
    float X;
    float Y;
};
using Points = std::array<Point, 4>;

// A struct holding an array.
struct Calibration {
    std::array<float, 8> Coefficients;
    std::uint8_t Order;
};

// The scalars, writable, each at an ordinary value.
struct Scalars {
    std::uint8_t U8 = 200;
    std::uint16_t U16 = 50000;
    std::uint32_t U32 = 3000000000u;
    std::uint64_t U64 = 12345678901234567890u;
    std::int8_t I8 = -100;
    std::int16_t I16 = -30000;
    std::int32_t I32 = -2000000000;
    std::int64_t I64 = -9000000000000000000;
    float F32 = 3.14159274f;
    double F64 = 2.718281828459045;
    bool Bool = true;
};

class Samples {
public:
    Scalars scalars;
    Mode mode = Mode::Low;
    Level level = Level::Warning;
    Outer nested{{{-12, 34, true}, 1.5f, Level::Normal}, 4242u};
    Points points{{{0.0f, 0.0f}, {1.0f, 0.5f}, {2.0f, -0.5f}, {3.0f, 0.25f}}};
    Calibration calibration{{1.0f, 0.5f, 0.25f, 0.125f, 0.0625f, 0.03125f, 0.015625f, 0.0078125f}, 3};
    std::array<std::uint8_t, 16> bytes{0x54, 0x4c, 0x4d, 0x31, 0x00, 0x01, 0x7f, 0x80,
                                       0xfe, 0xff, 0x10, 0x20, 0x30, 0x40, 0x50, 0x60};
    std::array<bool, 8> flags{true, false, true, true, false, false, true, false};
    float limited = 42.0f;

    // The read-only twins: unsigned at their largest, signed at their most
    // negative, F32 at its largest finite value, F64 at its lowest.
    template<class T>
    static constexpr T extreme() noexcept
    {
        if constexpr (std::is_same_v<T, bool>)
            return true;
        else if constexpr (std::is_unsigned_v<T> || std::is_same_v<T, float>)
            return std::numeric_limits<T>::max();
        else
            return std::numeric_limits<T>::lowest();
    }

    // A code the Mode enum does not name: how an unnamed code reads.
    static constexpr Mode unnamedMode() noexcept { return static_cast<Mode>(9); }

    // 32 samples of a sine that moves with time, read-only.
    std::array<std::int16_t, 32> wave() const noexcept
    {
        std::array<std::int16_t, 32> out{};
        const double t = rich::seconds();
        for (std::size_t i = 0; i < out.size(); ++i)
            out[i] = std::int16_t(std::lround(12000.0 * std::sin(6.283185307179586 * (double(i) / 32.0 + t / 4.0))));
        return out;
    }

    // 0 to 100: a write outside is refused and the value stays.
    bool setLimited(float value) noexcept
    {
        if (!std::isfinite(value) || value < 0.0f || value > 100.0f)
            return false;
        limited = value;
        return true;
    }

    bool setMode(Mode value) noexcept
    {
        if (static_cast<unsigned>(value) > 2)
            return false;
        mode = value;
        return true;
    }

    bool setLevel(Level value) noexcept
    {
        if (static_cast<int>(value) < -2 || static_cast<int>(value) > 1)
            return false;
        level = value;
        return true;
    }

    // Calibration: Order counts the coefficients in use, 0 to 8.
    bool setCalibration(const Calibration& value) noexcept
    {
        if (value.Order > value.Coefficients.size())
            return false;
        for (const auto coefficient : value.Coefficients)
            if (!std::isfinite(coefficient))
                return false;
        calibration = value;
        return true;
    }
};
} // namespace emulator::types
#endif
