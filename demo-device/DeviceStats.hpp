// The device's own record of what it produced and when, read from any thread.
// The device writes it (relaxed atomics, no lock); a check reads it without
// touching anything else the device owns. Times are the device's steady clock.
// SPDX-License-Identifier: MIT
#ifndef TELEMETRY_LOCAL_EMULATOR_DEVICE_STATS_HPP
#define TELEMETRY_LOCAL_EMULATOR_DEVICE_STATS_HPP
#pragma once
#include <atomic>
#include <cstdint>

namespace demo {
struct DeviceStats {
    std::atomic<std::uint64_t> pushes{0};        // push frames the device sent
    std::atomic<std::uint64_t> pushGapMaxNs{0};  // longest time between two pushes since reset()
    std::atomic<std::uint64_t> lastPushNs{0};
    std::atomic<std::uint64_t> ticks{0};         // steps of the simulated Counter
    std::atomic<std::uint64_t> tickGapMaxNs{0};  // longest time between two steps since reset()
    std::atomic<std::uint64_t> lastTickNs{0};

    void reset() noexcept
    {
        pushes = 0;
        pushGapMaxNs = 0;
        lastPushNs = 0;
        ticks = 0;
        tickGapMaxNs = 0;
        lastTickNs = 0;
    }
    static void note(std::atomic<std::uint64_t>& last, std::atomic<std::uint64_t>& gapMax, std::uint64_t now) noexcept
    {
        const auto before = last.exchange(now, std::memory_order_relaxed);
        if (before != 0 && now - before > gapMax.load(std::memory_order_relaxed))
            gapMax.store(now - before, std::memory_order_relaxed);
    }
    void pushed(std::uint64_t now) noexcept
    {
        note(lastPushNs, pushGapMaxNs, now);
        pushes.fetch_add(1, std::memory_order_relaxed);
    }
    void ticked(std::uint64_t now) noexcept
    {
        note(lastTickNs, tickGapMaxNs, now);
        ticks.fetch_add(1, std::memory_order_relaxed);
    }
};
} // namespace demo
#endif
