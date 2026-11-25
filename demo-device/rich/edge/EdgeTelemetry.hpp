// The edge branch: the tree's shapes at their limits, in one file.
// - level1/.../level7/Depth: groups eight levels deep with edge, the most a
//   descriptor allows (maxGroupDepth 8, levels 0..7).
// - a Field whose name is 63 bytes, one short of maxNameBytes.
// - chain/only/child/Value: groups with one child each, which a tree may show
//   as one joined row.
// - mixed: a subgroup, a Field, a Command and a Service side by side.
// - empty: a group with nothing in it. MIT.
#ifndef TELEMETRY_CLIENT_EMULATOR_RICH_EDGE_TELEMETRY_HPP
#define TELEMETRY_CLIENT_EMULATOR_RICH_EDGE_TELEMETRY_HPP
#pragma once
#include "Edge.hpp"

#include <telemetry/Telemetry.hpp>

namespace emulator::edge::tlm {
namespace ts = telemetry;

inline Corners instance;

// 63 bytes, checked below: one byte short of the descriptor's name ceiling.
inline constexpr char longName[] = "ThisNameIsSixtyThreeBytesLongOneByteShortOfTheDescriptorCeiling";
static_assert(sizeof(longName) - 1 == 63);

inline std::uint8_t depth() noexcept { return Corners::depth; }
inline float longValue() noexcept { return 63.0f; }
inline std::uint16_t chained() noexcept { return 3; }
inline float level() noexcept { return instance.level; }
inline ts::WriteResult setLevel(const float& value) noexcept
{
    return instance.setLevel(value) ? ts::WriteResult::Applied : ts::WriteResult::InvalidValue;
}
inline std::uint16_t pings() noexcept { return instance.pings; }
inline ts::CommandResult ping() noexcept
{
    instance.ping();
    return ts::CommandResult::Executed;
}
inline EchoReply echo(const EchoRequest& request) noexcept { return instance.echo(request); }

// level1 to level7, built from the bottom up.
inline constexpr auto level7 = ts::group("level7", ts::field<&depth>("Depth"));
inline constexpr auto level6 = ts::group("level6", level7);
inline constexpr auto level5 = ts::group("level5", level6);
inline constexpr auto level4 = ts::group("level4", level5);
inline constexpr auto level3 = ts::group("level3", level4);
inline constexpr auto level2 = ts::group("level2", level3);
inline constexpr auto level1 = ts::group("level1", level2);

inline constexpr auto branch = ts::group(
    "edge", level1,
    ts::group("chain", ts::group("only", ts::group("child", ts::field<&chained>("Value")))),
    ts::group("mixed", ts::group("sub", ts::field<&pings>("Pings")), ts::field<&level, &setLevel>("Level"),
              ts::command<&ping>("Ping"), ts::service<&echo>("Echo")),
    ts::group("empty"), ts::field<&longValue>(longName));
} // namespace emulator::edge::tlm
#endif
