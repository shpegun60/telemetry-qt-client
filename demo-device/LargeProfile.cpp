// The Large model, for trying the program at scale: the Rich model with the
// scale branch after it, about 1,000 Fields and one of 6 KiB. The one file
// that composes it; every path the Rich model has keeps its ID here. MIT.
#include "BasicTree.hpp"
#include "Device.hpp"
#include "rich/Branches.hpp"
#include "rich/scale/ScaleTelemetry.hpp"

#include <integration/telemetry/v3/ValuesFile.hpp>
#include <telemetry/Telemetry.hpp>
#include <telemetry/descriptor/Descriptor.hpp>

#include <array>
#include <cstddef>

namespace emulator {
namespace {
namespace ts = telemetry;

constexpr ts::Model model{basic::measureGroup, basic::deviceGroup,  basic::signalsGroup, basic::controlGroup,
                          basic::demoGroup,    power::tlm::branch,  types::tlm::branch,  actions::tlm::branch,
                          edge::tlm::branch,   waves::tlm::branch,  scale::tlm::branch};
constexpr ts::descriptor::Descriptor treeDescriptor{model};
constexpr auto bytes = ts::descriptor::packDescriptor<treeDescriptor>();

static_assert(ts::idOf<model, "measure/Voltage">() == 0 && ts::idOf<model, "signals/Signal01">() == 131072 &&
              ts::idOf<model, "demo/adc/channel1/Gain">() == 393216);

constexpr auto sweep = ts::endpoint<model, "actions/Sweep">;
constexpr auto last = ts::endpoint<model, "scale/bank10/V63">;
constexpr auto big = ts::endpoint<model, "scale/Big">;
constexpr auto harmonic = ts::endpoint<model, "power/metrology/harmonics/phaseA/H50">;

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

const ProfileOverride& largeProfile() noexcept
{
    return served;
}

bool largeSelfTest()
{
    const auto value = last.read();
    const auto array = big.read();
    return value && *value > 702.0f && *value < 704.0f && array && array->size() == 1536 && harmonic.read() &&
           sweep.id == richProfile().slowService && values.fingerprint() == treeDescriptor.fingerprint() &&
           treeDescriptor.valid() && values.fieldCount() > richProfile().fields;
}
} // namespace emulator
