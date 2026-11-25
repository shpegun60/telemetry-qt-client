// The emulated device's operations: a reset, a speed change with arguments,
// a measurement that returns a struct, a sweep that takes seconds, and a
// calibration that always fails. It knows nothing of telemetry or of time on
// the wire: the sweep answers at once here, and the device server holds its
// reply back (DeviceServer.cpp). ActionsTelemetry.hpp publishes it. MIT.
#ifndef TELEMETRY_CLIENT_EMULATOR_RICH_ACTIONS_HPP
#define TELEMETRY_CLIENT_EMULATOR_RICH_ACTIONS_HPP
#pragma once
#include "../Clock.hpp"

#include <cmath>
#include <cstdint>
#include <optional>

namespace emulator::actions {
enum class Speed : std::uint8_t { Slow, Normal, Fast };

struct SpeedRequest {
    actions::Speed Speed;
    std::uint16_t RampMs;
};

struct MeasureRequest {
    std::uint8_t Channel;
    std::uint16_t Samples;
};

struct Measurement {
    float Mean;
    float Min;
    float Max;
    std::uint32_t Count;
};

struct SweepRequest {
    float FromHz;
    float ToHz;
    std::uint16_t Steps;
};

struct SweepResult {
    float PeakHz;
    float PeakLevel;
    std::uint16_t Steps;
};

struct CalibrateRequest {
    float ReferenceVolts;
};

class Operations {
public:
    // How long the sweep's answer takes; the device server waits this long.
    static constexpr int sweepMs = 2500;

    Speed speed = Speed::Normal;
    std::uint32_t runs = 0;

    void reset() noexcept
    {
        speed = Speed::Normal;
        runs = 0;
    }

    // Refused: an unknown speed, or a ramp longer than 10 s.
    bool setSpeed(const SpeedRequest& request) noexcept
    {
        if (static_cast<unsigned>(request.Speed) > 2 || request.RampMs > 10000)
            return false;
        speed = request.Speed;
        ++runs;
        return true;
    }

    // Channels 0..3, 1..4096 samples of a 230 V sine with a little noise.
    std::optional<Measurement> measure(const MeasureRequest& request) noexcept
    {
        if (request.Channel > 3 || request.Samples == 0 || request.Samples > 4096)
            return std::nullopt;
        ++runs;
        const double t = rich::seconds();
        double sum = 0, low = 1e9, high = -1e9;
        for (unsigned i = 0; i < request.Samples; ++i) {
            const double value =
                325.0 * std::sin(6.283185307179586 * (double(i) / 64.0 + t + 0.25 * request.Channel)) +
                0.2 * noise_.gaussian();
            sum += value;
            low = std::fmin(low, value);
            high = std::fmax(high, value);
        }
        return Measurement{float(sum / request.Samples), float(low), float(high), request.Samples};
    }

    // A response peak between FromHz and ToHz (both 1..100000, From below To,
    // 2..1000 steps): the step nearest a third of the way up.
    std::optional<SweepResult> sweep(const SweepRequest& request) noexcept
    {
        if (!(request.FromHz >= 1.0f) || !(request.ToHz <= 100000.0f) || !(request.FromHz < request.ToHz) ||
            request.Steps < 2 || request.Steps > 1000)
            return std::nullopt;
        ++runs;
        const float step = (request.ToHz - request.FromHz) / float(request.Steps - 1);
        const float peak = request.FromHz + step * std::round(float(request.Steps - 1) / 3.0f);
        return SweepResult{peak, float(0.9 + 0.05 * noise_.gaussian()), request.Steps};
    }

    // No reference is connected: it always fails.
    bool calibrate(const CalibrateRequest&) noexcept
    {
        ++runs;
        return false;
    }

private:
    rich::Noise noise_{0x2545f4914f6cdd1du};
};
} // namespace emulator::actions
#endif
