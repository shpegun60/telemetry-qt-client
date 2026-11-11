// Optional application-owned host configuration store. SPDX-License-Identifier: MIT
#ifndef TELEMETRY_EMULATOR_CONFIG_STORE_HPP
#define TELEMETRY_EMULATOR_CONFIG_STORE_HPP
#include "Device.hpp"
#include <QtCore/QString>
#include <utility>

namespace emulator {
class ConfigStore {
public:
    explicit ConfigStore(QString path) : path_(std::move(path)) {}
    // A missing file means defaults; an existing invalid file is never replaced.
    bool load(Config& out, QString& error) const;
    bool save(const Config& value, QString& error) const;
private:
    QString path_;
};
}
#endif
