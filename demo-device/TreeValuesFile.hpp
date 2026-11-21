// /telemetry/values.bin for a group-tree Model. SPDX-License-Identifier: MIT
//
// The SDK's resource::telemetry::v3::ValuesFile (3cd9ce8) counts its Fields
// through the flat Model's `Fields::RootTypes`, which a group-tree Model's
// Field tables do not name, so it does not compile for one. This is the same
// file with the count given: it lays out the same tokens from the same
// descriptor index and reads through the SDK's own readValues, so the bytes
// are the SDK's. Remove it once the SDK's ValuesFile takes a group tree.
#ifndef TELEMETRY_LOCAL_EMULATOR_TREE_VALUES_FILE_HPP
#define TELEMETRY_LOCAL_EMULATOR_TREE_VALUES_FILE_HPP
#pragma once
#include <telemetry/descriptor/Descriptor.hpp>
#include <integration/telemetry/v3/ValuesFormat.hpp>
#include <integration/telemetry/v3/detail/Values.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
namespace emulator {
namespace values = resource::telemetry::v3;
template<std::size_t Count>
class TreeValuesFile {
public:
    template<class Fields, class Commands, class Services, class Profile>
    constexpr TreeValuesFile(const telemetry::descriptor::Descriptor<Fields, Commands, Services, Profile>& descriptor,
                             telemetry::Workspace& workspace) noexcept
        : view_{descriptor.fieldIndex(), &workspace, descriptor.fingerprint(), static_cast<std::uint32_t>(Count), 0, 0}
    {
        if (!descriptor.valid())
            return;
        std::uint64_t next = values::valuesHeaderBytes;
        std::size_t position = 0;
        for (std::uint32_t group = 0; group < view_.fields.count(); ++group) {
            const auto& catalog = view_.fields.catalogs()[group];
            for (std::uint32_t entry = 0; entry < catalog.count; ++entry) {
                const auto& field = catalog.entries[entry];
                if (position >= Count) {
                    view_.fingerprint = 0;
                    return;
                }
                tokens_[position++] = {static_cast<std::uint32_t>(next), (group << 16) | entry};
                const auto token = std::uint64_t{1} + field.wireBytes;
                next += token;
                if (next > UINT32_MAX) {
                    view_.fingerprint = 0;
                    return;
                }
                if (token > maxToken_)
                    maxToken_ = static_cast<std::uint32_t>(token);
                if (field.readScratchBytes > view_.maxScratch)
                    view_.maxScratch = field.readScratchBytes;
            }
        }
        if (position != Count) {
            view_.fingerprint = 0;
            return;
        }
        tokens_[Count] = {static_cast<std::uint32_t>(next), 0};
        view_.totalBytes = static_cast<resource::FileSize>(next);
    }
    [[nodiscard]] constexpr resource::FileSize size() const noexcept { return view_.totalBytes; }
    [[nodiscard]] constexpr std::uint64_t fingerprint() const noexcept { return view_.fingerprint; }
    [[nodiscard]] constexpr std::uint32_t fieldCount() const noexcept { return static_cast<std::uint32_t>(Count); }
    [[nodiscard]] resource::ReadResult read(resource::Cursor cursor, resource::Output output) const noexcept
    {
        return values::detail::readValues(view_, tokens_.data(), cursor, output, values::detail::CurrentValuesAbiTag{});
    }
private:
    values::detail::ValuesView view_;
    std::array<values::detail::ValueToken, Count + 1> tokens_{};
    std::uint32_t maxToken_ = 0;
};
} // namespace emulator
#endif
