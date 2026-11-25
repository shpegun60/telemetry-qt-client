// The values behind the edge branch, which exists for the shape of the tree
// rather than for its values: a Field at the deepest level a descriptor
// allows, one under a name one byte short of the name ceiling, one at the
// end of a chain of single-child groups, and a group mixing a subgroup, a
// Field, a Command and a Service. It knows nothing of telemetry;
// EdgeTelemetry.hpp publishes it. MIT.
#ifndef TELEMETRY_CLIENT_EMULATOR_RICH_EDGE_HPP
#define TELEMETRY_CLIENT_EMULATOR_RICH_EDGE_HPP
#pragma once
#include <cstdint>

namespace emulator::edge {
struct EchoRequest {
    std::uint32_t Token;
};

struct EchoReply {
    std::uint32_t Token;
    std::uint32_t Count;
};

class Corners {
public:
    // The level of the deepest group: 0 is edge itself.
    static constexpr std::uint8_t depth = 7;

    float level = 0.5f;
    std::uint16_t pings = 0;
    std::uint32_t echoes = 0;

    void ping() noexcept { ++pings; }

    EchoReply echo(const EchoRequest& request) noexcept { return {request.Token, ++echoes}; }

    bool setLevel(float value) noexcept
    {
        if (!(value >= 0.0f && value <= 1.0f))
            return false;
        level = value;
        return true;
    }
};
} // namespace emulator::edge
#endif
