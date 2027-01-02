// The emulated three-phase meter: per-phase voltage, current, power and THD,
// the energy of all three, fifty harmonic orders per phase, and a 64-bin spectrum. Every value is
// computed from the computer's monotonic time when it is read. It knows
// nothing of telemetry; PowerTelemetry.hpp publishes it. MIT.
#ifndef TELEMETRY_CLIENT_EMULATOR_RICH_METROLOGY_HPP
#define TELEMETRY_CLIENT_EMULATOR_RICH_METROLOGY_HPP
#pragma once
#include "../Clock.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace emulator::power {
// The window the spectrum is taken through: it shapes the skirts beside each line.
enum class Window : std::uint8_t { Rect, Hann, Flattop };

// The range a bin is reported in: a bin outside it reads as the limit.
struct Limits {
    float Min;
    float Max;
};

// Members are named as their types; qualified, the type names stay unambiguous.
struct Spectrum {
    std::array<float, 64> Bins;
    power::Window Window;
    power::Limits Limits;
};

class Metrology {
public:
    static constexpr std::size_t phases = 3;
    static constexpr unsigned orders = 50;

    // 230.0, 229.4 and 230.8 V, each swinging 0.4 % over 37 s, with 0.05 V of noise.
    float voltage(std::size_t phase) const noexcept
    {
        const double t = rich::seconds();
        return float(nominal[phase] * (1.0 + 0.004 * std::sin(twoPi * (t / 37.0 + double(phase) / 3.0))) +
                     0.05 * noise_.gaussian());
    }

    // 12 A, and 18 A for 15 s of every minute: phase B 20 s after A, C 40 s.
    float current(std::size_t phase) const noexcept
    {
        return float(12.0 + 6.0 * loaded(phase) + 0.03 * noise_.gaussian());
    }

    // Active power at a power factor of 0.92, so it moves with voltage and current.
    float power(std::size_t phase) const noexcept
    {
        return voltage(phase) * current(phase) * 0.92f;
    }

    // What the three phases have taken, in kWh: 1284.5 when the emulator begins, and about a hundredth more every 4 s. Of
    // the nominal voltages and without noise, so it only grows, as a meter's does.
    double energy() const noexcept
    {
        const double t = rich::seconds();
        double wattSeconds = 0;
        for (std::size_t phase = 0; phase < phases; ++phase)
            wattSeconds += nominal[phase] * 0.92 * (12.0 * t + 6.0 * (loadedSince(phase, t) - loadedSince(phase, 0)));
        return 1284.5 + wattSeconds / 3.6e6;
    }

    // Between 3 and 6 %, higher while the phase carries its extra load.
    float thd(std::size_t phase) const noexcept
    {
        const double t = rich::seconds();
        return float(3.5 + 2.0 * loaded(phase) + 0.5 * std::sin(twoPi * (t / 23.0 + double(phase) / 3.0)));
    }

    // An order's amplitude in % of the fundamental: odd orders 30/n up to the
    // 13th and 8/n above it, even ones 0.3 %, each swinging 10 % at 1/7 Hz.
    float harmonic(std::size_t phase, unsigned order) const noexcept
    {
        if (order <= 1)
            return 100.0f;
        const double base = order % 2 == 0 ? 0.3 : order <= 13 ? 30.0 / order : 8.0 / order;
        const double t = rich::seconds();
        return float(base * (1.0 + 0.1 * std::sin(twoPi * (t / 7.0 + 0.11 * order + double(phase) / 3.0))));
    }

    // The bins of a waveform with lines at 1, 3, 5 and 7 (1, 0.3, 0.15 and
    // 0.08), taken through the chosen window. The fundamental sits 1-3 % off
    // its bin and moves slowly, so the skirts each window leaves show.
    Spectrum spectrum() const noexcept
    {
        constexpr std::size_t n = 128;
        static const auto turn = [] {
            std::array<double, n> cosine{}, sine{};
            for (std::size_t i = 0; i < n; ++i) {
                cosine[i] = std::cos(twoPi * double(i) / n);
                sine[i] = std::sin(twoPi * double(i) / n);
            }
            return std::pair{cosine, sine};
        }();
        const double cycles = 1.02 + 0.01 * std::sin(twoPi * rich::seconds() / 11.0);
        static constexpr double lines[4][2] = {{1, 1.0}, {3, 0.3}, {5, 0.15}, {7, 0.08}};
        std::array<double, n> samples{};
        double gain = 0;
        for (std::size_t i = 0; i < n; ++i) {
            const double weight = weightAt(i, n);
            double value = 0.001 * noise_.gaussian();
            for (const auto& line : lines)
                value += line[1] * std::sin(twoPi * line[0] * cycles * double(i) / n);
            samples[i] = weight * value;
            gain += weight;
        }
        gain /= n;
        Spectrum out{};
        for (std::size_t k = 0; k < out.Bins.size(); ++k) {
            double re = 0, im = 0;
            for (std::size_t i = 0; i < n; ++i) {
                const auto at = (k * i) % n;
                re += samples[i] * turn.first[at];
                im -= samples[i] * turn.second[at];
            }
            const double magnitude = std::hypot(re, im) * (k == 0 ? 1.0 : 2.0) / (double(n) * gain);
            out.Bins[k] = std::fmin(std::fmax(float(magnitude), limits_.Min), limits_.Max);
        }
        out.Window = window_;
        out.Limits = limits_;
        return out;
    }

    // Window and Limits are kept; Bins are measured, so a written Bins is not.
    // Refused: an unknown window, limits not finite or Min not below Max.
    bool setSpectrum(const Spectrum& value) noexcept
    {
        if (static_cast<unsigned>(value.Window) > 2 || !std::isfinite(value.Limits.Min) ||
            !std::isfinite(value.Limits.Max) || !(value.Limits.Min < value.Limits.Max))
            return false;
        window_ = value.Window;
        limits_ = value.Limits;
        return true;
    }

private:
    static constexpr double twoPi = 6.283185307179586;
    static constexpr double nominal[phases] = {230.0, 229.4, 230.8};

    static double loaded(std::size_t phase) noexcept
    {
        return std::fmod(rich::seconds() + 6000.0 - 20.0 * double(phase), 60.0) < 15.0 ? 1.0 : 0.0;
    }

    // For how many seconds the phase has carried its extra load by t, from a minute long before the beginning.
    static double loadedSince(std::size_t phase, double t) noexcept
    {
        const double at = t + 6000.0 - 20.0 * double(phase), minutes = std::floor(at / 60.0);
        return 15.0 * minutes + std::fmin(at - 60.0 * minutes, 15.0);
    }

    double weightAt(std::size_t i, std::size_t n) const noexcept
    {
        const double x = twoPi * double(i) / double(n);
        switch (window_) {
        case Window::Hann:
            return 0.5 - 0.5 * std::cos(x);
        case Window::Flattop:
            return 0.21557895 - 0.41663158 * std::cos(x) + 0.277263158 * std::cos(2 * x) -
                   0.083578947 * std::cos(3 * x) + 0.006947368 * std::cos(4 * x);
        case Window::Rect:
            break;
        }
        return 1.0;
    }

    mutable rich::Noise noise_{0x9e3779b97f4a7c15u};
    Window window_ = Window::Rect;
    Limits limits_{0.0f, 1.2f};
};
} // namespace emulator::power
#endif
