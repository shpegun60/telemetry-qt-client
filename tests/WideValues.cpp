// A values file with an array of 600 elements and a struct, written by the
// SDK's own ValuesFile against its own descriptor. MIT.
// The SDK's headers before any of Qt's: Qt's `emit` keyword would rename the
// descriptor writer's own function of that name.
#include <integration/telemetry/v3/ValuesFile.hpp>
#include <telemetry/descriptor/Descriptor.hpp>

#include "WideValues.hpp"
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {
struct Point {
    float x;
    float y;
};

struct Wide {
    std::array<std::uint16_t, 600> counts{};
    Point point{1.5f, -2.25f};

    std::array<std::uint16_t, 600> readCounts() noexcept
    {
        return counts;
    }

    Point readPoint() noexcept
    {
        return point;
    }
} wide;

constexpr telemetry::FieldTable wideTable{telemetry::field<&Wide::readCounts>("Counts", wide),
                                          telemetry::field<&Wide::readPoint>("Point", wide)};
constexpr telemetry::FieldCatalogTable wideFields{telemetry::group("wide", wideTable)};
constexpr telemetry::CommandCatalogTable noCommands{};
constexpr telemetry::ServiceCatalogTable noServices{};
constexpr telemetry::Model wideModel{wideFields, noCommands, noServices};
constexpr telemetry::descriptor::Descriptor wideDescriptor{wideModel};
constexpr auto widePacked = telemetry::descriptor::packDescriptor<wideDescriptor>();
alignas(32) std::array<std::byte, wideModel.maxScratch() + 1> wideScratch{};
telemetry::Workspace wideWorkspace{wideScratch};
const resource::telemetry::v3::ValuesFile wideValues{wideDescriptor, wideWorkspace};

bool write(const QString& path, const char* data, qsizetype size)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(data, size) == size;
}
} // namespace

namespace checks {
QString writeWideValues(const QString& folder)
{
    for (std::size_t i = 0; i < wide.counts.size(); ++i)
        wide.counts[i] = static_cast<std::uint16_t>(i * 3);
    QByteArray values;
    std::vector<std::byte> piece(65535);
    resource::Cursor cursor = 0;
    for (int guard = 0; guard < 1000; ++guard) {
        const auto result = wideValues.read(cursor, piece);
        if (result.status != resource::Status::Ok)
            return {};
        values.append(reinterpret_cast<const char*>(piece.data()), static_cast<qsizetype>(result.written));
        cursor = result.next;
        if (result.eof)
            break;
    }
    const QDir device(QDir(folder).filePath(QStringLiteral("telemetry")));
    if (!QDir().mkpath(device.path()))
        return {};
    const auto valuesPath = device.filePath(QStringLiteral("values.bin"));
    if (!write(device.filePath(QStringLiteral("descriptor.bin")), reinterpret_cast<const char*>(widePacked.data()),
               static_cast<qsizetype>(widePacked.size())) ||
        !write(valuesPath, values.constData(), values.size()))
        return {};
    return valuesPath;
}
} // namespace checks
