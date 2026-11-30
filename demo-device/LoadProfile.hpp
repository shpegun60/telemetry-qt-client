// A test-only device profile for the Watchlist at its limit (WL-6). MIT.
#pragma once
#include <cstdint>

namespace emulator::load {
// Installs the profile in place of the demo's (setProfileOverride): 8192 f32
// values in 128 groups of 64 (load00/V00 to load127/V63), 16 structs of 64
// bytes (structs/S00 to S15), 8 arrays of 256 bytes (arrays/A0 to A7) and one
// array of 6 KiB (arrays/Big), which a 4096-byte Batch reply cannot carry.
// Call before the device opens its listener.
void install() noexcept;
// Every value read since the start, by any read.
std::uint64_t reads() noexcept;
// The profile's model and Descriptor agree, and each kind of Field reads.
bool selfTest();
} // namespace emulator::load
