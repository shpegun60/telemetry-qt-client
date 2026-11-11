// This is a desktop example, not an MCU Flash persistence implementation. MIT.
#include "ConfigStore.hpp"
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSaveFile>
#include <bit>
#include <cmath>
#include <limits>

namespace emulator {
bool ConfigStore::load(Config& out, QString& error) const
{
    const QFileInfo info(path_);
    if (!info.absoluteDir().exists()) {
        error = QStringLiteral("The directory %1 does not exist").arg(info.absolutePath());
        return false;
    }
    if (!info.exists() && !info.isSymLink())
        return true;
    QFile file(path_);
    if (!file.open(QIODevice::ReadOnly)) {
        error = file.errorString();
        return false;
    }
    // Bound the optional example's input before parsing, including trailing bytes.
    if (file.size() < 0 || file.size() > 4096) {
        error = QStringLiteral("Configuration file exceeds 4096 bytes");
        return false;
    }
    const auto bytes = file.read(4097);
    if (file.error() != QFileDevice::NoError) {
        error = file.errorString();
        return false;
    }
    if (bytes.size() > 4096) {
        error = QStringLiteral("Configuration file exceeds 4096 bytes");
        return false;
    }
    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        error = QStringLiteral("Invalid configuration JSON");
        return false;
    }
    const auto object = document.object();
    const auto version = object.value(QStringLiteral("version"));
    const auto enabled = object.value(QStringLiteral("enabled"));
    const auto period = object.value(QStringLiteral("samplePeriodMs"));
    if (object.size() != 4 || !version.isDouble() ||
        (version.toDouble() != 1.0 && version.toDouble() != 2.0) ||
        !enabled.isBool() || !period.isDouble()) {
        error = QStringLiteral("Unsupported or invalid configuration schema");
        return false;
    }
    // Version 1 used a JSON number; Qt's JSON parser and serializer normalize
    // negative zero. Version 2 stores the IEEE F32 bits exactly as an integer.
    static_assert(sizeof(float) == sizeof(std::uint32_t) && std::numeric_limits<float>::is_iec559);
    float gainValue = 0;
    if (version.toDouble() == 1.0) {
        const auto gain = object.value(QStringLiteral("gain"));
        if (!gain.isDouble() || !std::isfinite(gain.toDouble()) ||
            gain.toDouble() < 0 || gain.toDouble() > 10) {
            error = QStringLiteral("Invalid version 1 gain");
            return false;
        }
        gainValue = static_cast<float>(gain.toDouble());
    } else {
        const auto bits = object.value(QStringLiteral("gainBits"));
        const auto number = bits.toDouble(-1);
        if (!bits.isDouble() || !std::isfinite(number) || number < 0 ||
            number > 4294967295.0 || std::floor(number) != number) {
            error = QStringLiteral("Invalid version 2 gainBits");
            return false;
        }
        gainValue = std::bit_cast<float>(static_cast<std::uint32_t>(number));
    }
    const double periodValue = period.toDouble();
    if (!std::isfinite(periodValue) || periodValue < 1 || periodValue > 60000 ||
        std::floor(periodValue) != periodValue) {
        error = QStringLiteral("Configuration value is outside its valid range");
        return false;
    }
    const Config candidate{gainValue, enabled.toBool(),
                           static_cast<std::uint32_t>(periodValue)};
    if (!validConfig(candidate)) {
        error = QStringLiteral("Invalid configuration value");
        return false;
    }
    out = candidate;
    return true;
}

bool ConfigStore::save(const Config& value, QString& error) const
{
    if (!validConfig(value)) {
        error = QStringLiteral("Cannot save invalid configuration");
        return false;
    }
    const QJsonObject object{{QStringLiteral("version"), 2},
                             {QStringLiteral("gainBits"), static_cast<double>(std::bit_cast<std::uint32_t>(value.Gain))},
                             {QStringLiteral("enabled"), value.Enabled},
                             {QStringLiteral("samplePeriodMs"), static_cast<int>(value.SamplePeriodMs)}};
    const auto bytes = QJsonDocument(object).toJson(QJsonDocument::Compact);
    QSaveFile file(path_);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) {
        error = file.errorString();
        return false;
    }
    if (file.write(bytes) != bytes.size()) {
        error = file.errorString();
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
}
}
