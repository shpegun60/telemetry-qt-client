// The Telemetry Client program: one connection, the reusable UX panels in docks. MIT.
#ifndef TELEMETRY_CLIENT_APP_HPP
#define TELEMETRY_CLIENT_APP_HPP
#pragma once

#include <Telemetry/UX/QtConnectionBinding.hpp>
#include <Telemetry/UX/TrendHistory.hpp>
#include <integration/qt/ConnectionSession.hpp>

#include <QtCore/QStringList>
#include <QtCore/QTemporaryDir>
#include <QtQml/QQmlApplicationEngine>
#include <QtQuick/QQuickWindow>
#include <memory>

#ifdef TELEMETRY_CLIENT_EMULATED_DEVICE
#include <DemoDevice.hpp>
#endif

namespace telemetry_client {
// Recent device addresses ("host:port"), newest first, kept in the program's
// settings. Remembered only after a connection succeeds.
class ConnectionHistory final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList recent READ recent NOTIFY recentChanged)
public:
    explicit ConnectionHistory(QObject* parent = nullptr);
    QStringList recent() const { return recent_; }
    Q_INVOKABLE void remember(const QString& address);
Q_SIGNALS:
    void recentChanged();
private:
    QStringList recent_;
};

struct Options {
    QString host = QStringLiteral("127.0.0.1");
    quint16 port = 5577;
    // Empty: the user's own layout in the application configuration directory.
    QString layoutFile;
    // The program saves its layout when the window closes; checks may not.
    bool saveLayoutOnClose = true;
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
#ifdef TELEMETRY_CLIENT_EMULATED_DEVICE
    // The emulated device in the device list: started on Connect, closed on
    // Disconnect and when the program closes.
    demo::DemoDevice demo_;
#endif
    unsigned warnings_ = 0;
    QStringList errors_;
    std::unique_ptr<QObject> closeFilter_;
    QQmlApplicationEngine engine_;
};

// Process-wide setup before the first window: style, palette, docking frontend.
void prepareApplication();
} // namespace telemetry_client
#endif
