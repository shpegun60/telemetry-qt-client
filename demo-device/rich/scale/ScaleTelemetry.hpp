// The scale branch, only in the Large model: bank00..bank10 with V00..V63
// each, and Big, a 6 KiB array. MIT.
#ifndef TELEMETRY_CLIENT_EMULATOR_RICH_SCALE_TELEMETRY_HPP
#define TELEMETRY_CLIENT_EMULATOR_RICH_SCALE_TELEMETRY_HPP
#pragma once
#include "Bank.hpp"

#include <telemetry/Telemetry.hpp>

#include <array>
#include <cstddef>
#include <utility>

namespace emulator::scale::tlm {
namespace ts = telemetry;

inline Banks instance;

template<std::size_t Bank, std::size_t Index>
float value() noexcept { return instance.value(Bank, Index); }
inline Banks::Big big() noexcept { return instance.big(); }

// "V00" to "V63", "bank00" to "bank10".
inline constexpr auto valueNames = [] {
    std::array<std::array<char, 4>, Banks::perBank> names{};
    for (std::size_t i = 0; i < names.size(); ++i)
        names[i] = {'V', char('0' + i / 10), char('0' + i % 10), '\0'};
    return names;
}();
inline constexpr auto bankNames = [] {
    std::array<std::array<char, 7>, Banks::banks> names{};
    for (std::size_t i = 0; i < names.size(); ++i)
        names[i] = {'b', 'a', 'n', 'k', char('0' + i / 10), char('0' + i % 10), '\0'};
    return names;
}();

template<std::size_t Bank, std::size_t... Index>
constexpr auto bank(std::index_sequence<Index...>)
{
    return ts::group(bankNames[Bank].data(), ts::field<&value<Bank, Index>>(valueNames[Index].data())...);
}

template<std::size_t... Bank>
constexpr auto banks(std::index_sequence<Bank...>)
{
    return ts::group("scale", bank<Bank>(std::make_index_sequence<Banks::perBank>{})...,
                     ts::field<&big>("Big"));
}

inline constexpr auto branch = banks(std::make_index_sequence<Banks::banks>{});
} // namespace emulator::scale::tlm
#endif
