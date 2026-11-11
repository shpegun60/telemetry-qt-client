// Telemetry Client: a ready program over the Telemetry SDK and UX libraries. MIT.
// Test drivers live in the separate telemetry-qt-client-checks executable.
#include "App.hpp"

#include <QtCore/QCommandLineParser>
#include <QtCore/QTimer>
#include <QtGui/QGuiApplication>
#include <cstdio>

int main(int argc, char** argv)
{
    QGuiApplication application(argc, argv);
    application.setOrganizationName(QStringLiteral("Telemetry"));
    application.setApplicationName(QStringLiteral("Telemetry Client"));
    application.setApplicationVersion(QStringLiteral("1.0"));
    QCommandLineParser arguments;
    arguments.setApplicationDescription(QStringLiteral("Connect to a Telemetry device and watch, read and change its values"));
    arguments.addHelpOption();
    arguments.addVersionOption();
    const QCommandLineOption hostOption(QStringLiteral("host"), QStringLiteral("Device host"),
                                        QStringLiteral("host"), QStringLiteral("127.0.0.1"));
    const QCommandLineOption portOption(QStringLiteral("port"), QStringLiteral("Device TCP port"),
                                        QStringLiteral("port"), QStringLiteral("5577"));
    const QCommandLineOption connectOption(QStringLiteral("connect"), QStringLiteral("Connect at start"));
    const QCommandLineOption layoutOption(QStringLiteral("layout-file"),
        QStringLiteral("Keep the window layout in this file instead of the user's settings"), QStringLiteral("path"));
    arguments.addOptions({hostOption, portOption, connectOption, layoutOption});
    arguments.process(application);
    bool portOk = false;
    const auto port = arguments.value(portOption).toUInt(&portOk);
    if (!portOk || port == 0 || port > 65535) {
        std::fprintf(stderr, "Port must be between 1 and 65535\n");
        return 2;
    }

    telemetry_client::prepareApplication();
    telemetry_client::Options options;
    options.host = arguments.value(hostOption);
    options.port = static_cast<quint16>(port);
    options.layoutFile = arguments.value(layoutOption);
    telemetry_client::App app(options);
    if (!app.load()) {
        for (const auto& error : app.errors())
            std::fprintf(stderr, "%s\n", qPrintable(error));
        return 1;
    }
    if (arguments.isSet(connectOption))
        QTimer::singleShot(0, &app.connection(), [&] { app.connection().connectTcpReference(options.host, options.port); });
    return application.exec();
}
