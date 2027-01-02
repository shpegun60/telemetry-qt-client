// The name a person gives to the connected device on this computer, and the sign beside it. MIT.
#ifndef TELEMETRY_CLIENT_DEVICE_NAMING_HPP
#define TELEMETRY_CLIENT_DEVICE_NAMING_HPP
#pragma once

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QVariantList>

namespace telemetry::integration::qt { class ConnectionSession; }
namespace telemetry::ux { struct DeviceSaid; }

namespace telemetry_client {
class ConnectionHistory;

// For Rename the device… and the header, over the library's list of names (telemetry::ux::DeviceNames), which all
// programs of a person share. A device that keeps its name has it written into itself (ConnectionSession::rename())
// and is never asked about here; one that keeps none, or forgets it at a restart, is called so on this computer. One
// without an ID has no name.
class DeviceNaming final : public QObject {
    Q_OBJECT
    // The connected device says an ID and keeps no name: a name for it is given here.
    Q_PROPERTY(bool here READ here NOTIFY changed)
    // The name given here to the connected device; "" for none.
    Q_PROPERTY(QString given READ given NOTIFY changed)
    // The ID for the eye, "1D003F0012…3333", where its name does not tell which one it is: it is the firmware's, or
    // another device that is known here has the same, by the list or by Recent. "" else.
    Q_PROPERTY(QString sign READ sign NOTIFY changed)
    // Why no name can be given now, as a clause: the list is broken, or a newer version's; "" when it can.
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    // Another number each time a name or a sign may be another one: for a binding that asks told() or calledAll().
    Q_PROPERTY(int turn READ turn NOTIFY changed)
public:
    DeviceNaming(telemetry::integration::qt::ConnectionSession* connection, ConnectionHistory* history, QObject* parent = nullptr);
    bool here() const;
    QString given() const;
    QString sign() const;
    // The same of any device, also of one that is away.
    QString signOf(const telemetry::ux::DeviceSaid& device) const;
    QString problem() const;
    int turn() const { return turn_; }
    // Another program may have given a name since.
    Q_INVOKABLE void look();
    // The connected device is called so from now on, and with "" by its own name again. "" when that is
    // written; otherwise why not, as a clause.
    Q_INVOKABLE QString give(const QString& name);
    // Why a name cannot be given here, as a clause; "" when it can.
    Q_INVOKABLE QString problemOf(const QString& name) const;
    // What a device is called now that said this ID and this name: one that is away may be called otherwise since.
    Q_INVOKABLE QString called(const QString& id, const QString& own, bool keeps) const;
    // The same with the sign beside it where the name does not tell which one it is; "" without a name.
    Q_INVOKABLE QString told(const QString& id, const QString& own, bool keeps) const;
    // The two together, as every line has them.
    Q_INVOKABLE QString withSign(const QString& name, const QString& sign) const;
    // And of each entry of Recent, {device, name, keeps}: two of a list with one name have their signs.
    Q_INVOKABLE QStringList calledAll(const QVariantList& recent) const;
    // Those of Recent as the library asks for them, {id, name, keeps}.
    QVariantList met() const;
Q_SIGNALS:
    void changed();
private:
    telemetry::integration::qt::ConnectionSession* connection_;
    ConnectionHistory* history_;
    int turn_ = 0;
};
} // namespace telemetry_client
#endif
