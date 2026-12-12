// Telemetry Client: a ready program over the Telemetry SDK and UX libraries. MIT.
// Test drivers live in the separate telemetry-qt-client-checks executable.
#include "App.hpp"

#include <QtCore/QCommandLineParser>
#include <QtCore/QStandardPaths>
#include <QtGui/QGuiApplication>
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

    telemetry_client::prepareApplication();
    telemetry_client::Options options;
    // Without --host the window selects the last successful connection.
    if (arguments.isSet(hostOption)) {
        options.startMethod = QStringLiteral("tcp");
        options.startSettings = {{QStringLiteral("host"), arguments.value(hostOption).trimmed()},
                                 {QStringLiteral("port"), int(port)}};
    }
    options.connectAtStart = arguments.isSet(connectOption);
    options.layoutFile = arguments.value(layoutOption);
    options.project = positional.isEmpty() ? arguments.value(projectOption) : positional.first();
    // Recent projects: the one setting kept outside a project, paths and times only.
    options.recentProjectsFile = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) +
                                 QStringLiteral("/recent-projects.ini");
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
