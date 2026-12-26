// Telemetry Client: a ready program over the Telemetry SDK and UX libraries. MIT.
// Test drivers live in the separate telemetry-qt-client-checks executable.
#include "App.hpp"

#include <QtCore/QCommandLineParser>
#include <QtCore/QStandardPaths>
#include <QtGui/QGuiApplication>
#ifdef TELEMETRY_CLIENT_SERIAL
#include <integration/qt/SerialTransport.hpp>
#endif
#include <cstdio>

int main(int argc, char** argv)
{
    QGuiApplication application(argc, argv);
    application.setOrganizationName(QStringLiteral("Telemetry"));
    application.setApplicationName(QStringLiteral("Telemetry Client"));
    application.setApplicationVersion(QStringLiteral(TELEMETRY_CLIENT_VERSION));
    QCommandLineParser arguments;
    arguments.setApplicationDescription(QStringLiteral("Connect to a Telemetry device and watch, read and change its values"));
    arguments.addHelpOption();
    arguments.addVersionOption();
    const QCommandLineOption hostOption(QStringLiteral("host"), QStringLiteral("Select a TCP device at this host"),
                                        QStringLiteral("host"));
    const QCommandLineOption portOption(QStringLiteral("port"), QStringLiteral("Its TCP port (default 5577)"),
                                        QStringLiteral("port"), QStringLiteral("5577"));
    const QCommandLineOption connectOption(QStringLiteral("connect"),
                                           QStringLiteral("Connect at start to the selected device"));
    const QCommandLineOption layoutOption(QStringLiteral("layout-file"),
        QStringLiteral("Use this layout file when no project is selected"), QStringLiteral("path"));
    const QCommandLineOption projectOption(QStringLiteral("project"),
        QStringLiteral("Open this project: its .tproj file, or the folder that holds it"), QStringLiteral("project"));
    arguments.addOptions({hostOption, portOption, connectOption, layoutOption, projectOption});
#ifdef TELEMETRY_CLIENT_SERIAL
    const QCommandLineOption serialOption(QStringLiteral("serial"), QStringLiteral("Select a device on this serial port"),
                                          QStringLiteral("name"));
    const QCommandLineOption baudOption(QStringLiteral("baud"), QStringLiteral("Its baud rate (default 115200)"),
                                        QStringLiteral("rate"), QStringLiteral("115200"));
    arguments.addOptions({serialOption, baudOption});
#endif
    // A double-clicked .tproj arrives as the one argument: a window per project.
    arguments.addPositionalArgument(QStringLiteral("project"),
        QStringLiteral("Open this project: its .tproj file, or the folder that holds it"), QStringLiteral("[project]"));
    arguments.process(application);
    const auto positional = arguments.positionalArguments();
    if (positional.size() > 1 || (!positional.isEmpty() && arguments.isSet(projectOption))) {
        std::fprintf(stderr, "Give one project: as the argument or with --project\n");
        return 2;
    }
    bool portOk = false;
    const auto port = arguments.value(portOption).toUInt(&portOk);
    if (!portOk || port == 0 || port > 65535) {
        std::fprintf(stderr, "Port must be between 1 and 65535\n");
        return 2;
    }
#ifdef TELEMETRY_CLIENT_SERIAL
    using Serial = telemetry::integration::qt::SerialTransport;
    bool baudOk = false;
    const auto baud = arguments.value(baudOption).toUInt(&baudOk);
    if (!baudOk || baud < Serial::minBaudRate() || baud > Serial::maxBaudRate()) {
        std::fprintf(stderr, "Baud rate must be between %u and %u\n", unsigned(Serial::minBaudRate()),
                     unsigned(Serial::maxBaudRate()));
        return 2;
    }
    if (arguments.isSet(hostOption) && arguments.isSet(serialOption)) {
        std::fprintf(stderr, "Give one device: --host or --serial\n");
        return 2;
    }
#endif

    telemetry_client::prepareApplication();
    telemetry_client::Options options;
    // Without a device here the window selects the first method, and a project
    // selects the connection last made with it.
    if (arguments.isSet(hostOption)) {
        options.startMethod = QStringLiteral("tcp");
        options.startSettings = {{QStringLiteral("host"), arguments.value(hostOption).trimmed()},
                                 {QStringLiteral("port"), int(port)}};
    }
#ifdef TELEMETRY_CLIENT_SERIAL
    if (arguments.isSet(serialOption)) {
        options.startMethod = QStringLiteral("serial");
        options.startSettings = {{QStringLiteral("port"), arguments.value(serialOption).trimmed()},
                                 {QStringLiteral("baud"), int(baud)}};
    }
#endif
    options.connectAtStart = arguments.isSet(connectOption);
    options.layoutFile = arguments.value(layoutOption);
    options.project = positional.isEmpty() ? arguments.value(projectOption) : positional.first();
    // Kept outside a project: the recent ones, paths and times only, and the Qt programs made
    // here, with the choices made last.
    const auto kept = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    options.recentProjectsFile = kept + QStringLiteral("/recent-projects.ini");
    options.ownProgramsFile = kept + QStringLiteral("/own-programs.json");
    telemetry_client::App app(options);
    if (!app.load()) {
        for (const auto& error : app.errors())
            std::fprintf(stderr, "%s\n", qPrintable(error));
        // A project already open in another window, or not there: said in a
        // window of its own until it is closed, and no empty main window.
        if (app.showStartProblem())
            application.exec();
        return 1;
    }
    return application.exec();
}
