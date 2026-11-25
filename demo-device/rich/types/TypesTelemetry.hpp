// The types branch: one Field of every kind, in one file. scalars holds each
// scalar type writable beside its read-only twin at the type's extreme;
// enums, structs and arrays hold the composite shapes; Limited refuses a
// write outside 0..100. Type names are automatic: types::Mode, types::Level,
// types::Outer, types::Middle, types::Inner, types::Point, types::Calibration. MIT.
#ifndef TELEMETRY_CLIENT_EMULATOR_RICH_TYPES_TELEMETRY_HPP
#define TELEMETRY_CLIENT_EMULATOR_RICH_TYPES_TELEMETRY_HPP
#pragma once
#include "Samples.hpp"

#include <telemetry/Telemetry.hpp>

namespace emulator::types::tlm {
namespace ts = telemetry;

inline Samples instance;

template<class>
struct MemberOf;
template<class Owner, class T>
struct MemberOf<T Owner::*> {
    using type = T;
};
template<auto Member>
using Value = typename MemberOf<decltype(Member)>::type;

// A writable scalar takes any value of its type.
template<auto Member>
Value<Member> scalar() noexcept { return instance.scalars.*Member; }
template<auto Member>
ts::WriteResult setScalar(const Value<Member>& value) noexcept
{
    instance.scalars.*Member = value;
    return ts::WriteResult::Applied;
}
template<auto Member>
Value<Member> extreme() noexcept { return Samples::extreme<Value<Member>>(); }

inline ts::WriteResult applied(bool accepted) noexcept
{
    return accepted ? ts::WriteResult::Applied : ts::WriteResult::InvalidValue;
}

inline Mode mode() noexcept { return instance.mode; }
inline ts::WriteResult setMode(const Mode& value) noexcept { return applied(instance.setMode(value)); }
inline Level level() noexcept { return instance.level; }
inline ts::WriteResult setLevel(const Level& value) noexcept { return applied(instance.setLevel(value)); }
inline Mode unnamed() noexcept { return Samples::unnamedMode(); }

inline Outer nested() noexcept { return instance.nested; }
inline ts::WriteResult setNested(const Outer& value) noexcept
{
    instance.nested = value;
    return ts::WriteResult::Applied;
}
inline Points points() noexcept { return instance.points; }
inline ts::WriteResult setPoints(const Points& value) noexcept
{
    instance.points = value;
    return ts::WriteResult::Applied;
}
inline Calibration calibration() noexcept { return instance.calibration; }
inline ts::WriteResult setCalibration(const Calibration& value) noexcept
{
    return applied(instance.setCalibration(value));
}

inline std::array<std::uint8_t, 16> bytes() noexcept { return instance.bytes; }
inline ts::WriteResult setBytes(const std::array<std::uint8_t, 16>& value) noexcept
{
    instance.bytes = value;
    return ts::WriteResult::Applied;
}
inline std::array<std::int16_t, 32> wave() noexcept { return instance.wave(); }
inline std::array<bool, 8> flags() noexcept { return instance.flags; }
inline ts::WriteResult setFlags(const std::array<bool, 8>& value) noexcept
{
    instance.flags = value;
    return ts::WriteResult::Applied;
}

inline float limited() noexcept { return instance.limited; }
inline ts::WriteResult setLimited(const float& value) noexcept { return applied(instance.setLimited(value)); }

// One writable scalar and its read-only twin, side by side.
#define EMULATOR_SCALAR_PAIR(name, twin)                                                                     \
    ts::field<&scalar<&Scalars::name>, &setScalar<&Scalars::name>>(#name),                                 \
        ts::field<&extreme<&Scalars::name>>(#twin)

inline constexpr auto branch = ts::group(
    "types",
    ts::group("scalars", EMULATOR_SCALAR_PAIR(U8, U8Max), EMULATOR_SCALAR_PAIR(U16, U16Max),
              EMULATOR_SCALAR_PAIR(U32, U32Max), EMULATOR_SCALAR_PAIR(U64, U64Max),
              EMULATOR_SCALAR_PAIR(I8, I8Min), EMULATOR_SCALAR_PAIR(I16, I16Min),
              EMULATOR_SCALAR_PAIR(I32, I32Min), EMULATOR_SCALAR_PAIR(I64, I64Min),
              EMULATOR_SCALAR_PAIR(F32, F32Max), EMULATOR_SCALAR_PAIR(F64, F64Min),
              EMULATOR_SCALAR_PAIR(Bool, BoolTrue)),
    ts::group("enums", ts::field<&mode, &setMode>("Mode"), ts::field<&level, &setLevel>("Level"),
              ts::field<&unnamed>("Unnamed")),
    ts::group("structs", ts::field<&nested, &setNested>("Nested"), ts::field<&points, &setPoints>("Points"),
              ts::field<&calibration, &setCalibration>("Calibration")),
    ts::group("arrays", ts::field<&bytes, &setBytes>("Bytes"), ts::field<&wave>("Wave"),
              ts::field<&flags, &setFlags>("Flags")),
    ts::field<&limited, &setLimited>("Limited"));
#undef EMULATOR_SCALAR_PAIR
} // namespace emulator::types::tlm
#endif
