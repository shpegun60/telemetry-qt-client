// The Telemetry Client program: one connection, the reusable UX panels in docks. MIT.
#ifndef TELEMETRY_CLIENT_APP_HPP
#define TELEMETRY_CLIENT_APP_HPP
#pragma once

#include <Telemetry/UX/QtConnectionBinding.hpp>
#include <Telemetry/UX/TrendHistory.hpp>
#include <integration/qt/ConnectionSession.hpp>

#include "methods/Methods.hpp"

#include <QtCore/QSettings>
#include <QtCore/QStringList>
#include <QtCore/QTemporaryDir>
#include <QtCore/QVariantList>
#include <QtCore/QVariantMap>
#include <QtQml/QQmlApplicationEngine>
#include <QtQuick/QQuickWindow>
#include <memory>
#include <vector>

namespace telemetry_client {
// Successful connections, kept in the program's settings. `recent`: up to 8
// entries {method, settings, label, time}, newest first, one per method and
// settings; an entry whose method this build lacks is kept, not dropped.
// `last`: the last successful connection {method, settings}, whatever its
// method, which the window selects at start. Nothing here ever connects.
class ConnectionHistory final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList recent READ recent NOTIFY changed)
    Q_PROPERTY(QVariantMap last READ last NOTIFY changed)
public:
    static constexpr int limit = 8;
    // Empty file: the program's own settings.
    explicit ConnectionHistory(const QString& settingsFile = {}, QObject* parent = nullptr);
    ~ConnectionHistory() override;
    QVariantList recent() const { return recent_; }
    QVariantMap last() const { return last_; }
    // A connection succeeded; `listed`: whether it goes into `recent` as well.
    Q_INVOKABLE void remember(const QString& method, const QVariantMap& settings, const QString& label, bool listed);
Q_SIGNALS:
    void changed();
private:
    std::unique_ptr<QSettings> store_;
    QVariantList recent_;
    QVariantMap last_;
};

struct Options {
    // A connection to select at start instead of the last one: a method id and
    // its settings. Selecting never connects; connectAtStart does.
    QString startMethod;
    QVariantMap startSettings;
    bool connectAtStart = false;
    // Empty: the user's own layout in the application configuration directory.
    QString layoutFile;
    // The program saves its layout when the window closes; checks may not.
    bool saveLayoutOnClose = true;
    // Empty: the program's own settings; checks keep theirs apart.
    QString settingsFile;
};

// Owns everything the window shows. Members are declared so that the QML engine
// is destroyed first, before the providers and the connection it refers to.
class App final {
public:
    explicit App(const Options& options);
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    // Loads Main.qml; false (with errors()) when the window could not be created.
    bool load();
    QQuickWindow* window() const;
    QObject* root() const;

    telemetry::integration::qt::ConnectionSession& connection() { return connection_; }
    telemetry::ux::QtConnectionBinding& binding() { return binding_; }
    telemetry::ux::DynamicConfiguratorProvider& device() { return *device_; }
    ConnectionHistory& history() { return history_; }
    // The method with this id, or null when the build has none.
    ConnectionMethod* method(const QString& id) const;
    unsigned warnings() const { return warnings_; }
    const QStringList& errors() const { return errors_; }

private:
    Options options_;
    QTemporaryDir temporary_;
    telemetry::integration::qt::ConnectionSession connection_;
    telemetry::ux::QtConnectionBinding binding_;
    telemetry::ux::DynamicConfiguratorProvider* device_ = nullptr;
    telemetry::ux::DynamicConfiguratorProvider* compare_ = nullptr;
    telemetry::ux::TrendHistory trend_;
    ConnectionHistory history_;
    // The ways of reaching a device; they refer to the connection above.
    std::vector<std::unique_ptr<ConnectionMethod>> methods_;
    unsigned warnings_ = 0;
    QStringList errors_;
    std::unique_ptr<QObject> closeFilter_;
    QQmlApplicationEngine engine_;
};

// Process-wide setup before the first window: style, palette, docking frontend.
void prepareApplication();
} // namespace telemetry_client
#endif
