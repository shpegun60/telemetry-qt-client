// The device's descriptor and Modbus map, kept with the project. MIT.
#ifndef TELEMETRY_CLIENT_DEVICE_MODEL_COPY_HPP
#define TELEMETRY_CLIENT_DEVICE_MODEL_COPY_HPP
#pragma once

#include <Telemetry/UX/ModbusMapFile.hpp>
#include <integration/qt/ConnectionSession.hpp>

#include <QtCore/QObject>
#include <QtCore/QString>

namespace telemetry_client {
// The project's copy of what a connection read about the device (MB-1c): its
// descriptor and its Modbus map, kept in the project's own folder as
// .telemetry/models/<device>/telemetry/descriptor.bin and modbus.bin, so
// Device > Export Modbus Map works without the device. Never in the device's
// folder under devices/: a file there is the user's copy, with its own state
// and marks. map is that copy read back, answering as the provider does for
// ModbusExportDialog.
class DeviceModelCopy final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QObject* map READ map CONSTANT)
public:
    explicit DeviceModelCopy(telemetry::integration::qt::ConnectionSession* connection, QObject* parent = nullptr);
    QObject* map() { return &map_; }
    telemetry::ux::ModbusMapFile& file() { return map_; }
    // Writes the connected device's descriptor under the project at
    // projectRoot, in the copy named deviceName, and its Modbus map when the
    // connection has read it (an old copy removed when the device publishes
    // none; left alone while the map is being read or cannot be). An old copy
    // that cannot be read is never removed. Empty when kept; otherwise why not.
    Q_INVOKABLE QString keep(const QString& projectRoot, const QString& deviceName);
    // Points map at the newest kept map under the project at projectRoot;
    // none, or no project, leaves it empty.
    Q_INVOKABLE void findLatest(const QString& projectRoot);
    // Where the copies are kept under a project.
    static QString modelsFolder(const QString& projectRoot);
private:
    telemetry::integration::qt::ConnectionSession* connection_;
    telemetry::ux::ModbusMapFile map_;
};
} // namespace telemetry_client
#endif
