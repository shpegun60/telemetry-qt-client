// Checks of the Serial method against ports inside this process: no port of the
// computer is opened. Without an argument every part runs. Its windows are
// drawn offscreen unless QT_QPA_PLATFORM or -platform says otherwise. MIT.
#include "Checks.hpp"
#include "App.hpp"
#include "NativeWarnings.hpp"

#include <QtCore/QCommandLineParser>
#include <QtCore/QDir>
#include <QtGui/QGuiApplication>
#include <cstdio>

int main(int argc, char** argv)
{
    using namespace telemetry_client;
    // Here and not in the runners, so that no way of starting it shows a window.
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
#ifdef Q_OS_WIN
    // The offscreen platform looks for fonts beside Qt, where a kit has none.
    if (!qEnvironmentVariableIsSet("QT_QPA_FONTDIR"))
        qputenv("QT_QPA_FONTDIR", qgetenv("SystemRoot") + "/Fonts");
#endif
    telemetry_client::prepareApplication();
    QGuiApplication application(argc, argv);
    checks::NativeWarnings warnings;
    std::printf("platform: %s\n", qPrintable(QGuiApplication::platformName()));
    QCommandLineParser arguments;
    arguments.addPositionalArgument(QStringLiteral("part"), QStringLiteral("method, link, form, session, pushes, slow or pty"));
    arguments.addOption({QStringLiteral("pictures"), QStringLiteral("Save pictures of the window here."), QStringLiteral("folder")});
    // The program started again by the session part.
    QCommandLineOption homeOption(QStringLiteral("home"), QStringLiteral("The folder an earlier session left."), QStringLiteral("folder"));
    homeOption.setFlags(QCommandLineOption::HiddenFromHelp);
    arguments.addOption(homeOption);
    arguments.addHelpOption();
    arguments.process(application);
    const auto parts = arguments.positionalArguments();
    const auto pictures = arguments.value(QStringLiteral("pictures"));
    if (!pictures.isEmpty())
        QDir().mkpath(pictures);
    const auto wanted = [&](const char* part) { return parts.isEmpty() || parts.contains(QString::fromLatin1(part)); };

    checks::Tally check;
    const auto part = [&](const char* name, const std::function<void()>& run) {
        if (!wanted(name))
            return;
        std::printf("--- %s\n", name);
        std::fflush(stdout);
        run();
    };
    part("method", [&] { checks::checkMethod(check); });
    part("link", [&] {
        checks::checkFramer(check);
        checks::checkLink(check);
    });
    part("form", [&] { checks::checkForm(check, pictures); });
    part("session", [&] { checks::checkSession(check, pictures, false); });
    part("pushes", [&] { checks::checkSession(check, pictures, true); });
    if (arguments.isSet(homeOption))
        part("reopen", [&] { checks::checkReopened(check, arguments.value(homeOption)); });
    part("slow", [&] { checks::checkSlowLink(check, pictures); });
#ifdef Q_OS_LINUX
    part("pty", [&] { checks::checkPseudoTerminal(check); });
#endif
    check(warnings.count() == 0).says(QStringLiteral("no warning of Qt or QML (%1)").arg(warnings.count()));
    std::printf("Serial checks: %u passed, %u failed\n", check.passed, check.failed);
    return check.failed == 0 && check.passed > 1 ? 0 : 1;
}
