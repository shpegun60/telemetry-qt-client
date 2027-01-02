// The Rich model, the emulated device's default: the one file that composes
// it. The Basic tree's groups come first, so every path and ID they have
// stays; power, types, actions, edge and waves follow. The named handles
// below check their paths here, once. MIT.
#include "BasicTree.hpp"
#include "Device.hpp"
#include "rich/Branches.hpp"

#include <integration/telemetry/v3/ValuesFile.hpp>
#include <telemetry/Telemetry.hpp>
#include <telemetry/descriptor/Descriptor.hpp>

#include <array>
#include <cmath>
#include <cstddef>

namespace emulator {
namespace {
namespace ts = telemetry;

constexpr ts::Model model{basic::measureGroup, basic::deviceGroup,   basic::signalsGroup,  basic::controlGroup,
                          basic::demoGroup,    power::tlm::branch,   types::tlm::branch,   actions::tlm::branch,
                          edge::tlm::branch,   waves::tlm::branch};
// Descriptor v3.1 with the group tree and the type names.
constexpr ts::descriptor::Descriptor treeDescriptor{model};
constexpr auto bytes = ts::descriptor::packDescriptor<treeDescriptor>();

// The Basic tree's IDs, as its README lists them, are the same here.
static_assert(ts::idOf<model, "measure/Voltage">() == 0 && ts::idOf<model, "device/Config">() == 65536 &&
              ts::idOf<model, "signals/Signal01">() == 131072 && ts::idOf<model, "control/Reset">() == 196608 &&
              ts::idOf<model, "control/Scale">() == 196608 && ts::idOf<model, "demo/adc/Config">() == 327680 &&
              ts::idOf<model, "demo/adc/channel1/Gain">() == 393216);

// Named handles: each path is checked here, once.
constexpr auto voltage = ts::endpoint<model, "measure/Voltage">;
constexpr auto phaseBVoltage = ts::endpoint<model, "power/metrology/phaseB/Voltage">;
constexpr auto energy = ts::endpoint<model, "power/metrology/Energy">;
constexpr auto h3 = ts::endpoint<model, "power/metrology/harmonics/phaseC/H3">;
constexpr auto spectrum = ts::endpoint<model, "power/metrology/Spectrum">;
constexpr auto window = ts::endpoint<model, "power/metrology/Spectrum.Window">;
constexpr auto innerX = ts::endpoint<model, "types/structs/Nested.Middle.Inner.X">;
constexpr auto u64Max = ts::endpoint<model, "types/scalars/U64Max">;
constexpr auto limited = ts::endpoint<model, "types/Limited">;
constexpr auto measure = ts::endpoint<model, "actions/Measure">;
constexpr auto sweep = ts::endpoint<model, "actions/Sweep">;
constexpr auto calibrate = ts::endpoint<model, "actions/Calibrate">;
constexpr auto deepest = ts::endpoint<model, "edge/level1/level2/level3/level4/level5/level6/level7/Depth">;
constexpr auto echo = ts::endpoint<model, "edge/mixed/Echo">;
constexpr auto frequency = ts::endpoint<model, "waves/Config.FrequencyHz">;
constexpr auto waveState = ts::endpoint<model, "waves/State">;

alignas(std::max_align_t) std::array<std::byte, model.maxScratch()> scratch{};
ts::Workspace workspace{scratch};
const resource::telemetry::v3::ValuesFile values{treeDescriptor, workspace};
const ts::ModelView view = model.view();
const ProfileOverride served{&view,
                              &workspace,
                              bytes,
                              treeDescriptor.fingerprint(),
                              resource::file("/telemetry/values.bin", values),
                              values.fieldCount(),
                              sweep.id};
} // namespace

const ProfileOverride& richProfile() noexcept
{
    return served;
}

bool richSelfTest()
{
    auto& types = types::tlm::instance;
    const auto keptLimited = types.limited;
    const auto keptRuns = actions::tlm::instance.runs;
    const auto keptSpectrum = power::tlm::instance.spectrum();
    const auto order3 = h3.read();
    const auto phaseB = phaseBVoltage.read();
    const auto taken = energy.read(), takenSince = energy.read();
    const bool reads = voltage.read() == basic::state.voltage && phaseB && std::fabs(*phaseB - 229.4f) < 2.0f &&
                       order3 && *order3 > 8.9f && *order3 < 11.1f && innerX.read() == -12 &&
                       u64Max.read() == 18446744073709551615u && deepest.read() == 7 && frequency.read() == 1.0f &&
                       waveState.read().has_value() && taken && takenSince && *taken >= 1284.5 && *takenSince >= *taken;
    // A write outside 0..100 is refused and leaves the value.
    const bool refusal = limited.write(150.0f) == ts::WriteResult::InvalidValue && limited.read() == keptLimited &&
                         limited.write(50.0f) == ts::WriteResult::Applied && limited.read() == 50.0f;
    // A written Window shows; Min not below Max is refused.
    auto written = keptSpectrum;
    written.Window = power::Window::Hann;
    auto backwards = keptSpectrum;
    backwards.Limits = {1.0f, 0.0f};
    const bool spectrumWrites = spectrum.write(written) == ts::WriteResult::Applied &&
                                window.read() == power::Window::Hann &&
                                spectrum.write(backwards) == ts::WriteResult::InvalidValue;
    const auto measured = measure.call(actions::MeasureRequest{1, 64});
    const auto refused = measure.call(actions::MeasureRequest{9, 64});
    const auto swept = sweep.call(actions::SweepRequest{10.0f, 1000.0f, 100});
    const bool services = measured.status() == ts::ServiceStatus::Ok && measured.value().Count == 64 &&
                          refused.status() == ts::ServiceStatus::InvalidArgument &&
                          swept.status() == ts::ServiceStatus::Ok &&
                          calibrate.call(actions::CalibrateRequest{1.0f}).status() == ts::ServiceStatus::Failed &&
                          echo.call(edge::EchoRequest{77}).value().Token == 77;
    types.limited = keptLimited;
    (void)power::tlm::instance.setSpectrum(keptSpectrum);
    actions::tlm::instance.runs = keptRuns;
    // values.bin pairs with the Descriptor; every Field reads.
    const bool paired = values.fingerprint() == treeDescriptor.fingerprint() && treeDescriptor.valid() &&
                        values.fieldCount() > fieldCount(Profile::Basic);
    return reads && refusal && spectrumWrites && services && paired;
}
} // namespace emulator
