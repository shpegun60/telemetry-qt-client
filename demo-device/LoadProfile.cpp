// A test-only device profile for the Watchlist at its limit (WL-6). MIT.
// Only the standalone device links it (--watch-load); the client's own
// emulated device is unchanged.
#include "LoadProfile.hpp"
#include "Device.hpp"
#include <integration/telemetry/v3/ValuesFile.hpp>
#include <telemetry/Telemetry.hpp>
#include <telemetry/descriptor/Descriptor.hpp>
#include <array>
#include <utility>

namespace emulator::load {
namespace {
// 64 bytes: sixteen f32 values.
struct Block {
    std::array<float, 16> values{};
};
using Row = std::array<float, 64>;    // 256 bytes
using Large = std::array<float, 1536>; // 6 KiB

struct State {
    mutable std::uint64_t reads = 0;
    // Each value moves a little with every read, so a recording sees change.
    float step() const noexcept { return float(++reads % 1000) * 0.001f; }
    template<std::size_t Index>
    Block block() const noexcept
    {
        Block out;
        const auto moved = step();
        for (std::size_t i = 0; i < out.values.size(); ++i)
            out.values[i] = float(Index * 16 + i) + moved;
        return out;
    }
    template<std::size_t Index>
    Row row() const noexcept
    {
        Row out{};
        const auto moved = step();
        for (std::size_t i = 0; i < out.size(); ++i)
            out[i] = float(Index * 64 + i) + moved;
        return out;
    }
    Large large() const noexcept
    {
        Large out{};
        const auto moved = step();
        for (std::size_t i = 0; i < out.size(); ++i)
            out[i] = float(i) + moved;
        return out;
    }
};
constinit State state;
// A value of its place. All have one getter, so all Fields are of one type: with a getter's type for each of the 8192
// the compiler took 13 GB.
struct Value {
    std::uint32_t place = 0;
    float get() const noexcept { return float(place) + state.step(); }
};

template<std::size_t Width, std::size_t Count>
constexpr auto numbered(char first)
{
    // first, then the index in Width - 1 decimal digits: V00, S07, A3.
    std::array<std::array<char, Width + 1>, Count> names{};
    for (std::size_t i = 0; i < Count; ++i) {
        names[i][0] = first;
        auto n = i;
        for (std::size_t d = Width - 1; d > 0; --d, n /= 10)
            names[i][d] = char('0' + n % 10);
        names[i][Width] = '\0';
    }
    return names;
}
constexpr auto valueNames = numbered<3, 64>('V');
constexpr auto blockNames = numbered<3, 16>('S');
constexpr auto rowNames = numbered<2, 8>('A');
// Groups of 64 values: load00 to load99, then load100 to load127, so the
// first 16 keep the names they had when the Watchlist held 1024 (WL-7).
constexpr std::size_t groupCount = 128;
constexpr auto groupNames = [] {
    std::array<std::array<char, 8>, groupCount> names{};
    for (std::size_t g = 0; g < names.size(); ++g) {
        if (g < 100)
            names[g] = {'l', 'o', 'a', 'd', char('0' + g / 10), char('0' + g % 10), '\0', '\0'};
        else
            names[g] = {'l', 'o', 'a', 'd', char('0' + g / 100), char('0' + g / 10 % 10), char('0' + g % 10), '\0'};
    }
    return names;
}();
constinit const auto places = [] {
    std::array<Value, groupCount * 64> all{};
    for (std::size_t i = 0; i < all.size(); ++i)
        all[i].place = std::uint32_t(i);
    return all;
}();

// One group of the tree per 64 values, then structs and arrays: a group's
// number is its place, so loadNN's values are (NN << 16) | index.
template<std::size_t Group, std::size_t... Index>
constexpr auto makeGroup(std::index_sequence<Index...>)
{
    return telemetry::group(
        groupNames[Group].data(),
        telemetry::field<&Value::get>(valueNames[Index].data(), places[Group * 64 + Index])...);
}
template<std::size_t Group>
constexpr auto group = makeGroup<Group>(std::make_index_sequence<64>{});

template<std::size_t... Index>
constexpr auto makeBlocks(std::index_sequence<Index...>)
{
    return telemetry::group("structs",
                            telemetry::field<&State::template block<Index>>(blockNames[Index].data(), state)...);
}
constexpr auto blocks = makeBlocks(std::make_index_sequence<16>{});
template<std::size_t... Index>
constexpr auto makeRows(std::index_sequence<Index...>)
{
    return telemetry::group("arrays", telemetry::field<&State::template row<Index>>(rowNames[Index].data(), state)...,
                            telemetry::field<&State::large>("Big", state));
}
constexpr auto rows = makeRows(std::make_index_sequence<8>{});

// A Model points into itself, so it is made in place, never returned by
// value: a class's static member gives the group pack a home.
template<class Groups>
struct Tree;
template<std::size_t... Group>
struct Tree<std::index_sequence<Group...>> {
    static constexpr telemetry::Model model{group<Group>..., blocks, rows};
};
constexpr const auto& model = Tree<std::make_index_sequence<groupCount>>::model;
constexpr telemetry::descriptor::Descriptor descriptor{model};
constexpr auto descriptorBytes = telemetry::descriptor::packDescriptor<descriptor>();

alignas(std::max_align_t) std::array<std::byte, model.maxScratch()> scratch{};
telemetry::Workspace workspace{scratch};
const resource::telemetry::v3::ValuesFile values{descriptor, workspace};
const telemetry::ModelView view = model.view();
const ProfileOverride profile{&view,
                              &workspace,
                              descriptorBytes,
                              descriptor.fingerprint(),
                              resource::file("/telemetry/values.bin", values),
                              values.fieldCount(),
                              std::nullopt};
} // namespace

void install() noexcept
{
    setProfileOverride(&profile);
}

std::uint64_t reads() noexcept
{
    return state.reads;
}

bool selfTest()
{
    // Field ids are a group's place in the tree over an entry's: (group << 16) | entry.
    std::size_t found = 0;
    for (std::uint32_t g = 0; g < groupCount + 4; ++g)
        for (std::uint32_t e = 0; e < 70; ++e)
            found += view.fieldTypeId((g << 16) | e).has_value() ? 1 : 0;
    const auto before = state.reads;
    const bool readable = places.back().get() >= 8191.0f && state.block<15>().values[15] >= 255.0f &&
                          state.row<7>()[63] >= 511.0f && state.large()[1535] >= 1535.0f;
    return found == groupCount * 64 + 16 + 9 && readable && state.reads - before == 4 && !descriptorBytes.empty();
}
} // namespace emulator::load
