// A device whose Descriptor changed since a project was saved: the emulated
// device's Basic tree without signals and demo. What the project check
// reconnects to, in place of the flat legacy profile that is gone. MIT.
#pragma once

namespace emulator {
struct ProfileOverride;
}

namespace checks {
// Served in place of the Basic tree once given to
// emulator::setProfileOverride, before the device listens: measure, device
// and control, so control is the third group and holds the number
// signals had (0x20000).
const emulator::ProfileOverride& changedDescriptor();
} // namespace checks
