// The Basic tree without signals and demo, served by the emulated device in
// place of its own. MIT.
// The SDK's headers before any of Qt's: Qt's `emit` keyword would rename the
// descriptor writer's own function of that name.
#include <integration/telemetry/v3/ValuesFile.hpp>
#include <telemetry/Telemetry.hpp>
#include <telemetry/descriptor/Descriptor.hpp>

#include "ChangedDescriptor.hpp"
#include "BasicTree.hpp"
#include "Device.hpp"

#include <array>
#include <cstddef>
#include <optional>

namespace checks {
namespace {
namespace basic = emulator::basic;

constexpr telemetry::Model model{basic::measureGroup, basic::deviceGroup, basic::controlGroup};
constexpr telemetry::descriptor::Descriptor descriptor{model};
constexpr auto bytes = telemetry::descriptor::packDescriptor<descriptor>();
static_assert(telemetry::idOf<model, "measure/Voltage">() == 0 && telemetry::idOf<model, "device/Config">() == 65536 &&
              telemetry::idOf<model, "control/Reset">() == 131072);

alignas(std::max_align_t) std::array<std::byte, model.maxScratch()> scratch{};
telemetry::Workspace workspace{scratch};
const resource::telemetry::v3::ValuesFile values{descriptor, workspace};
const telemetry::ModelView view = model.view();
const emulator::ProfileOverride profile{&view,
                                        &workspace,
                                        bytes,
                                        descriptor.fingerprint(),
                                        resource::file("/telemetry/values.bin", values),
                                        values.fieldCount(),
                                        std::nullopt};
} // namespace

const emulator::ProfileOverride& changedDescriptor()
{
    return profile;
}
} // namespace checks
