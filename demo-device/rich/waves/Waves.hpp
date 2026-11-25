// Signals made for the Plot, the Trend and the Watchlist: each one a case a
// graph must show right. Every value is computed from the computer's
// monotonic time when it is read. Config's Amplitude and Offset scale the
// analogue waves and FrequencyHz sets the fundamental f0 (1 Hz by default),
// so a write changes the graphs live; the names say the role, not the hertz,
// so a write never makes a name wrong. Times of steps, bursts and states are
// in seconds and do not follow f0. It knows nothing of telemetry;
// WavesTelemetry.hpp publishes it. MIT.
#ifndef TELEMETRY_CLIENT_EMULATOR_RICH_WAVES_HPP
#define TELEMETRY_CLIENT_EMULATOR_RICH_WAVES_HPP
#pragma once
#include "../Clock.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace emulator::waves {
struct Config {
    float Amplitude = 1.0f;
    float Offset = 0.0f;
    float FrequencyHz = 1.0f;
};

// A categorical signal with a negative code.
enum class State : std::int8_t { Fault = -1, Idle = 0, Run = 1 };

class Generator {
public:
    Config config() const noexcept { return config_; }

    // Refused: FrequencyHz outside 0.01..20, Amplitude or Offset not finite
    // or past ±1e6.
    bool setConfig(const Config& value) noexcept
    {
        const auto bounded = [](float x) { return std::isfinite(x) && std::fabs(x) <= 1e6f; };
        if (!(value.FrequencyHz >= 0.01f && value.FrequencyHz <= 20.0f) || !bounded(value.Amplitude) ||
            !bounded(value.Offset))
            return false;
        advance();
        config_ = value;
        return true;
    }

    // The reference, and one five times slower and one five times faster.
    float sine() const noexcept { return analogue(std::sin(twoPi * cycles())); }
    float sineSlow() const noexcept { return analogue(std::sin(twoPi * cycles() / 5.0)); }
    float sineFast() const noexcept { return analogue(std::sin(twoPi * cycles() * 5.0)); }
    // 50·f0: faster than any poll, so what a graph shows is its alias.
    float sineAliased() const noexcept { return analogue(std::sin(twoPi * cycles() * 50.0)); }
    // f0 with its 3rd, 5th and 7th harmonics (0.3, 0.15, 0.08): a flat top.
    float harmonic() const noexcept
    {
        const double p = twoPi * cycles();
        return analogue(std::sin(p) + 0.3 * std::sin(3 * p) + 0.15 * std::sin(5 * p) + 0.08 * std::sin(7 * p));
    }
    // A square at f0/2 and a rising saw at f0/4: steps drawn as steps.
    float square() const noexcept { return analogue(std::sin(twoPi * cycles() / 2.0) >= 0 ? 1.0 : -1.0); }
    float saw() const noexcept
    {
        const double p = cycles() / 4.0;
        return analogue(2.0 * (p - std::floor(p)) - 1.0);
    }
    // An edge every 10 s, between Offset and Offset + Amplitude.
    float step() const noexcept { return analogue(std::fmod(rich::seconds(), 20.0) < 10.0 ? 0.0 : 1.0); }
    // Up by Amplitude every 10 s, back to Offset every 60 s.
    double ramp() const noexcept
    {
        return config_.Offset + double(config_.Amplitude) * std::fmod(rich::seconds(), 60.0) / 10.0;
    }
    // Gaussian noise, sigma 0.1·Amplitude; a sine with sigma 0.2·Amplitude.
    float noise() const noexcept { return analogue(0.1 * random_.gaussian()); }
    float noisySine() const noexcept { return analogue(std::sin(twoPi * cycles()) + 0.2 * random_.gaussian()); }
    // One second of 10·f0 every 5 s, quiet between.
    float burst() const noexcept
    {
        return analogue(std::fmod(rich::seconds(), 5.0) < 1.0 ? std::sin(twoPi * cycles() * 10.0) : 0.0);
    }
    // A bounded random walk over about 100 s: mean-reverting, within ±Amplitude.
    float drift() const noexcept
    {
        const double now = rich::seconds();
        const double dt = std::max(0.0, now - driftAt_);
        driftAt_ = now;
        const double keep = std::exp(-dt / 100.0);
        drift_ = std::clamp(drift_ * keep + 0.5 * std::sqrt(1.0 - keep * keep) * random_.gaussian(), -1.0, 1.0);
        return analogue(drift_);
    }
    // The sine as a device sampling it every 100 ms or every second shows it:
    // a stair, the value held between samples.
    float hold100ms() const noexcept { return held(0.1); }
    float hold1s() const noexcept { return held(1.0); }
    // Idle for 3 s, Run for 5 s, Fault for 1 s, again and again.
    State state() const noexcept
    {
        const double at = std::fmod(rich::seconds(), 9.0);
        return at < 3.0 ? State::Idle : at < 8.0 ? State::Run : State::Fault;
    }
    // High for 0.5 s of every 2 s.
    bool pulse() const noexcept { return std::fmod(rich::seconds(), 2.0) < 0.5; }
    // Up 100 a second, wrapping at 65536.
    std::uint16_t counter() const noexcept
    {
        return static_cast<std::uint16_t>(static_cast<std::uint64_t>(rich::seconds() * 100.0) % 65536u);
    }
    // A sine on 1e9, and one a millionth of the reference: tick labels at both ends.
    double big() const noexcept { return 1e9 + double(sine()); }
    float tiny() const noexcept { return 1e-6f * sine(); }

private:
    static constexpr double twoPi = 6.283185307179586;

    // f0's cycles since the start, carried across a change of FrequencyHz so
    // that a written frequency never makes a wave jump.
    double cycles() const noexcept
    {
        advance();
        return cycles_;
    }

    void advance() const noexcept
    {
        const double now = rich::seconds();
        cycles_ += double(config_.FrequencyHz) * (now - cyclesAt_);
        cyclesAt_ = now;
    }

    float analogue(double unit) const noexcept { return float(config_.Offset + config_.Amplitude * unit); }

    float held(double period) const noexcept
    {
        const double now = rich::seconds();
        const double since = std::fmod(now, period);
        return analogue(std::sin(twoPi * (cycles() - double(config_.FrequencyHz) * since)));
    }

    Config config_;
    mutable double cycles_ = 0, cyclesAt_ = 0, drift_ = 0, driftAt_ = 0;
    mutable rich::Noise random_{0xd1b54a32d192ed03u};
};
} // namespace emulator::waves
#endif
