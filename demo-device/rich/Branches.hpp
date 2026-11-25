// Every branch the Rich and Large models mount after the Basic tree, in the
// order they are mounted: power, types, actions, edge and waves; scale only
// in the Large model. Each branch file comes before any descriptor, so every
// type name is known first. MIT.
#ifndef TELEMETRY_CLIENT_EMULATOR_RICH_BRANCHES_HPP
#define TELEMETRY_CLIENT_EMULATOR_RICH_BRANCHES_HPP
#pragma once
#include "actions/ActionsTelemetry.hpp"
#include "edge/EdgeTelemetry.hpp"
#include "power/PowerTelemetry.hpp"
#include "types/TypesTelemetry.hpp"
#include "waves/WavesTelemetry.hpp"
#endif
