#ifndef TELEMETRY_CLIENT_OWN_PROGRAM_CLIENT_CHECK_HPP
#define TELEMETRY_CLIENT_OWN_PROGRAM_CLIENT_CHECK_HPP
#pragma once
#include <QtCore/QString>
#include <memory>

namespace telemetry_client { class App; struct Options; }
class QQuickWindow;

// "Your own Qt program" in the client's own window, over a computer and a script made for the check.
// It is made before the App, whose options it fills.
class OwnProgramClientCheck {
public:
    OwnProgramClientCheck();
    ~OwnProgramClientCheck();
    void prepare(telemetry_client::Options& options);
    bool run(telemetry_client::App& app, QQuickWindow& window, const QString& screenshot);
    // The client closed while the files of a program are made: it ends, and nothing of it stays open.
    bool runClose(telemetry_client::App& app, QQuickWindow& window);
private:
    struct Stage;
    std::unique_ptr<Stage> stage_;
};

// Once from end to end, with the real script and the training device of the installed libraries: a
// program is made, built, started and connected; the firmware changes and the program refuses it;
// updated and built again, it connects.
class OwnProgramBuildCheck {
public:
    OwnProgramBuildCheck(QString folder, QString libraries, QString python) : folder_(std::move(folder)), libraries_(std::move(libraries)), python_(std::move(python)) {}
    void prepare(telemetry_client::Options& options);
    bool run(telemetry_client::App& app, QQuickWindow& window, const QString& screenshot);
private:
    QString folder_, libraries_, python_;
};
#endif
