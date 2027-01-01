// The device's descriptor and Modbus map, kept with the project. MIT.
#ifndef TELEMETRY_CLIENT_DEVICE_MODEL_COPY_HPP
#define TELEMETRY_CLIENT_DEVICE_MODEL_COPY_HPP
#pragma once

#include <Telemetry/UX/ModbusMapFile.hpp>
#include <integration/qt/ConnectionSession.hpp>

#include <QtCore/QDateTime>
#include <QtCore/QObject>
#include <QtCore/QString>

namespace telemetry_client {
class DeviceNaming;

// Whose map a kept copy is, where that was and when it was read: kept.json beside
// it (ID-3). An address never stands for a device: without an ID the copy is of
// what was there on that day, and of two such boards on one port the last one's is
// the one there is.
struct KeptMapNote {
    QString id, name; // as the device said them; no ID: it does not say which one it is
    QString place;    // "COM6", "192.168.1.10:5577"
    QDateTime when;
    bool keeps = false; // the name is its own (ConnectionSession::keepsName()), and no other counts
    // What it is called now, as everywhere: by the name that was given to it on this computer, where
    // it keeps none. The note has what the device said, for the project may be opened elsewhere.
    QString called() const;
    // What is said of a folder; of one that an earlier version wrote, which has no
    // note, by its name and the map's own time.
    static KeptMapNote of(const QString& folder);
    // "Pump 3, as it was on 27 December", "what was on COM6 on 27 December", and "at
    // 14:20" on the same day. Without `now` the day stands with its year. The sign stands
    // beside a name that does not tell which one it is (DeviceNaming::signOf).
    QString words(const QString& sign, const QDateTime& now = {}) const;
};

// "насос-3-modbus-2026-12-27.xlsx": a file's name of whose map it is, of which day. Letters and digits of every script
// stay; what a file system refuses, or an address would take for its own, and the spaces are a "-". The sign stands in it
// beside a name that does not tell which one it is, so two boards of one kind are two files.
QString modbusFileName(const QString& whose, const QString& sign, const QDate& day, const QString& format);

// The connected device's map, which is the library's in all but that name: its own rule leaves the Latin letters alone
// (telemetry-ux, modbus_export::fileName()). Goes with the next UX (ID-5 in doc/ROADMAP.md).
class ConnectedModbusMap final : public telemetry::ux::ModbusMap {
    Q_OBJECT
public:
    ConnectedModbusMap(telemetry::ux::ModbusMap* map, telemetry::integration::qt::ConnectionSession* connection, DeviceNaming* naming);
    QString state() const override { return map_->state(); }
    QString problem() const override { return map_->problem(); }
    QString summary() const override { return map_->summary(); }
    QString line(const QString& path) const override { return map_->line(path); }
    QStringList facts(const QString& path) const override { return map_->facts(path); }
    int values(const QString& scope) const override { return map_->values(scope); }
    QString exportName(const QString& format) const override;
    QVariantMap exportTo(const QString& scope, const QUrl& file, const QString& format) const override
    {
        return map_->exportTo(scope, file, format);
    }
private:
    telemetry::ux::ModbusMap* map_;
    telemetry::integration::qt::ConnectionSession* connection_;
    DeviceNaming* naming_;
};

// The newest kept map, answering as the provider's does for ModbusExportDialog. What
// it is a map of goes into the file that is saved, and the day into that one's name.
class KeptModbusMap final : public telemetry::ux::ModbusMap {
    Q_OBJECT
    // For Device > Export Modbus Map of …; "" while none is kept.
    Q_PROPERTY(QString words READ words NOTIFY changed)
    Q_PROPERTY(QString folder READ folder NOTIFY changed)
public:
    KeptModbusMap();
    // Who knows the signs of devices; and the words follow what it says anew.
    void setNaming(DeviceNaming* naming);
    // The copy's folder; empty for none.
    QString folder() const { return file_.folder(); }
    void setFolder(const QString& folder);
    void reload();
    QString words() const;
    QString state() const override { return file_.state(); }
    QString problem() const override { return file_.problem(); }
    QString summary() const override { return file_.summary(); }
    QString line(const QString& path) const override { return file_.line(path); }
    QStringList facts(const QString& path) const override { return file_.facts(path); }
    int values(const QString& scope) const override { return file_.values(scope); }
    QString exportName(const QString& format) const override;
    QVariantMap exportTo(const QString& scope, const QUrl& file, const QString& format) const override
    {
        return file_.exportTo(scope, file, format);
    }
private:
    void note();
    void name();
    QString sign() const;
    telemetry::ux::ModbusMapFile file_;
    KeptMapNote note_;
    DeviceNaming* naming_ = nullptr;
};

// The project's copy of what a connection read about the device (MB-1c): its
// descriptor and its Modbus map, kept in the project's own folder as
// .telemetry/models/<device>/telemetry/descriptor.bin and modbus.bin, so
// Device > Export Modbus Map works without the device. Never in the device's
// folder under devices/: a file there is the user's copy, with its own state
// and marks. map is that copy read back.
class DeviceModelCopy final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QObject* map READ map CONSTANT)
public:
    explicit DeviceModelCopy(telemetry::integration::qt::ConnectionSession* connection, QObject* parent = nullptr);
    QObject* map() { return &map_; }
    KeptModbusMap& kept() { return map_; }
    // Writes the connected device's descriptor under the project at
    // projectRoot, in the copy named deviceName, and its Modbus map when the
    // connection has read it (an old copy removed when the device publishes
    // none; left alone while the map is being read or cannot be). An old copy
    // that cannot be read is never removed. Of a map that was read now the note beside
    // it says whose it is, where that is and when (KeptMapNote). Empty when kept;
    // otherwise why not.
    Q_INVOKABLE QString keep(const QString& projectRoot, const QString& deviceName);
    // Points map at the newest kept map under the project at projectRoot, by its
    // note's time: a file's own changes when a project is copied. None, or no
    // project, leaves it empty.
    Q_INVOKABLE void findLatest(const QString& projectRoot);
    // Where the copies are kept under a project.
    static QString modelsFolder(const QString& projectRoot);
private:
    telemetry::integration::qt::ConnectionSession* connection_;
    KeptModbusMap map_;
};
} // namespace telemetry_client
#endif
