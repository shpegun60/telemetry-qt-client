// The actions branch: Fields, Commands and Services side by side in one
// group. Reset takes no argument, SetSpeed takes two, and both say that a
// person is to be asked first, ask(), and why; Measure returns a
// struct, Sweep answers after 2.5 s (the device server holds its reply), and
// Calibrate always fails. Speed and Runs show what they did. MIT.
#ifndef TELEMETRY_CLIENT_EMULATOR_RICH_ACTIONS_TELEMETRY_HPP
#define TELEMETRY_CLIENT_EMULATOR_RICH_ACTIONS_TELEMETRY_HPP
#pragma once
#include "Actions.hpp"

#include <telemetry/Telemetry.hpp>

namespace emulator::actions::tlm {
namespace ts = telemetry;

inline Operations instance;

inline Speed speed() noexcept { return instance.speed; }
inline std::uint32_t runs() noexcept { return instance.runs; }

inline ts::CommandResult reset() noexcept
{
    instance.reset();
    return ts::CommandResult::Executed;
}

inline ts::CommandResult setSpeed(const SpeedRequest& request) noexcept
{
    return instance.setSpeed(request) ? ts::CommandResult::Executed : ts::CommandResult::InvalidValue;
}

inline ts::ServiceResult<Measurement> measure(const MeasureRequest& request) noexcept
{
    const auto result = instance.measure(request);
    return result ? ts::ServiceResult<Measurement>::success(*result)
                  : ts::ServiceResult<Measurement>::failure(ts::ServiceStatus::InvalidArgument);
}

inline ts::ServiceResult<SweepResult> sweep(const SweepRequest& request) noexcept
{
    const auto result = instance.sweep(request);
    return result ? ts::ServiceResult<SweepResult>::success(*result)
                  : ts::ServiceResult<SweepResult>::failure(ts::ServiceStatus::InvalidArgument);
}

inline ts::ServiceResult<Measurement> calibrate(const CalibrateRequest& request) noexcept
{
    (void)instance.calibrate(request);
    return ts::ServiceResult<Measurement>::failure(ts::ServiceStatus::Failed);
}

inline constexpr auto branch =
    ts::group("actions", ts::field<&speed>("Speed"), ts::field<&runs>("Runs"),
              ts::command<&reset>("Reset").ask("The speed goes back to Normal, and the runs to 0."),
              ts::command<&setSpeed>("SetSpeed").ask("The drive changes its speed at once."),
              ts::service<&measure>("Measure"), ts::service<&sweep>("Sweep"), ts::service<&calibrate>("Calibrate"));
} // namespace emulator::actions::tlm
#endif
