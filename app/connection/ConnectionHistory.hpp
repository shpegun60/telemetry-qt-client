// The connections that succeeded, for the panel's Recent and the next start. MIT.
#ifndef TELEMETRY_CLIENT_CONNECTION_HISTORY_HPP
#define TELEMETRY_CLIENT_CONNECTION_HISTORY_HPP
#pragma once

#include <QtCore/QObject>
#include <QtCore/QSettings>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QVariantList>
#include <QtCore/QVariantMap>
#include <memory>

namespace telemetry_client {
// Successful connections since the program started: it gives no file to keep
// them in (the checks do), and a project keeps the connection last made with it.
// `recent`: up to 8 entries {method, settings, label, device, name, keeps, time} this build can use,
// newest first, one per method and label, name the one the device there last said it has, keeps whether it keeps that
// itself (it is not there in an entry of an earlier version), time when it was there last; entries of methods this build lacks
// are kept besides. `last`: the last successful connection {method, settings},
// whatever its method. Nothing here ever connects.
class ConnectionHistory final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList recent READ recent NOTIFY changed)
    Q_PROPERTY(QVariantMap last READ last NOTIFY changed)
public:
    static constexpr int limit = 8;
    // Empty file: memory only, until the user opens a project.
    explicit ConnectionHistory(const QString& settingsFile = {}, QObject* parent = nullptr);
    ~ConnectionHistory() override;
    QVariantList recent() const { return recent_; }
    QVariantMap last() const { return last_; }
    // The methods this build has: only their entries count towards `limit`.
    void setKnownMethods(const QStringList& methods);
    Q_INVOKABLE void setStorage(const QString& settingsFile);
    // A connection succeeded; `listed`: whether it goes into `recent` as well.
    // An entry with the same method and label (any case) is replaced.
    Q_INVOKABLE void remember(const QString& method, const QVariantMap& settings, const QString& label, bool listed);
    // Which device is behind that entry, its ID and what it calls itself; "" for one that does not say. One
    // that does has one entry of a method, where it was last.
    Q_INVOKABLE void setDevice(const QString& method, const QString& label, const QString& id, const QString& name, const QVariant& keeps = {});
    // It went, just now.
    Q_INVOKABLE void left(const QString& method, const QString& label);
Q_SIGNALS:
    void changed();
private:
    void trim();
    void store();
    std::unique_ptr<QSettings> store_;
    QStringList known_;
    QVariantList recent_;
    QVariantMap last_;
};
} // namespace telemetry_client
#endif
