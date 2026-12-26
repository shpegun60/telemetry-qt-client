// The devices of the checks, as firmware describes them: no server and no connection. MIT.
// Before Qt, whose word emit is a function's name in them.
#include <telemetry/Telemetry.hpp>
#include <telemetry/descriptor/Descriptor.hpp>

#include "ProgramChecks.hpp"

#include <array>
#include <cstdint>
#include <span>

namespace {
enum class Mode : std::uint8_t { Off, Speed, Torque };
struct Gains { float Kp = 1, Ki = 0.1F, Kd = 0; };
struct Changed { float Kp = 1, Kd = 0, Ki = 0.1F; };
inline float speed = 0, target = 0, current = 0, temperature = 0;
inline Mode mode = Mode::Off;
inline bool enabled = false;
inline Gains gains{};
inline Changed changed{};
inline std::array<float, 128> samples{};
inline telemetry::CommandResult start() noexcept { return telemetry::CommandResult::Executed; }
inline telemetry::CommandResult stop() noexcept { return telemetry::CommandResult::Executed; }
} // namespace

template<>
struct telemetry::reflection::TypeReflection<Mode> {
    static constexpr auto name = telemetry::reflection::typeName("Mode");
};
template<>
struct telemetry::reflection::TypeReflection<Gains> {
    static constexpr auto name = telemetry::reflection::typeName("Gains");
};
template<>
struct telemetry::reflection::TypeReflection<Changed> {
    static constexpr auto name = telemetry::reflection::typeName("Gains");
};

namespace {
using namespace telemetry;
constexpr Model first{
    group("motor", field("Speed", std::cref(speed)).unit("rpm").range(0, 3000).step(1), field("Target", target).unit("rpm").range(0, 2500).step(10),
          field("Mode", mode), field("Enabled", enabled), field("Current", std::cref(current)).unit("A"),
          field("Temperature", std::cref(temperature)).unit("K").range(0, 400), field("Gains", gains), command<&start>("Start"),
          command<&stop>("Stop")),
    group("signals", field("Samples", std::cref(samples)))};
constexpr Model second{
    group("motor", field("Speed", std::cref(speed)).unit("rpm").range(0, 3000).step(1), field("Target", target).unit("rpm").range(0, 3000).step(10),
          field("Mode", mode), field("Enabled", enabled), field("Temperature", std::cref(temperature)).unit("\u00b0C").range(-40, 125),
          field("Gains", changed), command<&start>("Start"), command<&stop>("Stop")),
    group("signals", field("Samples", std::cref(samples)))};
constexpr Model third{group("water", field("Level", std::cref(speed)).unit("m"), field("Flow", std::cref(current)).unit("l/s"),
                            field("Limit", target).unit("m").range(0, 5), command<&stop>("Drain"))};

template <const auto& model>
QByteArray described()
{
    static constexpr telemetry::descriptor::Descriptor description{model};
    static constexpr auto packed = telemetry::descriptor::packDescriptor<description>();
    const std::span<const std::byte> bytes(packed);
    return {reinterpret_cast<const char*>(bytes.data()), qsizetype(bytes.size())};
}
} // namespace

namespace program_checks {
telemetry_client::DescribedDevice drive130() { return {described<first>(), QStringLiteral("Motor drive"), QStringLiteral("1.3.0")}; }
telemetry_client::DescribedDevice drive140() { return {described<second>(), QStringLiteral("Motor drive"), QStringLiteral("1.4.0")}; }
telemetry_client::DescribedDevice pump() { return {described<third>(), QStringLiteral("Pump 3"), QStringLiteral("2.0")}; }
} // namespace program_checks
