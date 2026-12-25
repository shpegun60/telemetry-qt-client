// Checks of the Serial method against ports inside this process: no port of the
// computer is opened, except by the part "board" on the port given to it.
// Without an argument every other part runs. Its windows are drawn offscreen
// unless QT_QPA_PLATFORM or -platform says otherwise. MIT.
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
    // Before there is an application: this process is about the end of one.
    if (argc == 3 && qstrcmp(argv[1], "--end-while-looking") == 0)
        return checks::endWhileLooking(argc, argv, qstrcmp(argv[2], "answered") == 0);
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
    arguments.addPositionalArgument(QStringLiteral("part"), QStringLiteral("method, looking, link, form, offer, session, pushes, slow, pty or board"));
    arguments.addOption({QStringLiteral("pictures"), QStringLiteral("Save pictures of the window here."), QStringLiteral("folder")});
    arguments.addOption({QStringLiteral("port"), QStringLiteral("The part board: the port the board is on."), QStringLiteral("name")});
    arguments.addOption({QStringLiteral("baud"), QStringLiteral("The part board: its baud rate, 115200 unless said."), QStringLiteral("rate"), QStringLiteral("115200")});
    arguments.addOption({QStringLiteral("watch"), QStringLiteral("The part board: how long the Watchlist reads, 5 unless said."), QStringLiteral("seconds"), QStringLiteral("5")});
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
    part("looking", [&] { checks::checkLooking(check); });
    part("link", [&] {
        checks::checkFramer(check);
        checks::checkLink(check);
    });
    part("form", [&] { checks::checkForm(check, pictures); });
    part("offer", [&] { checks::checkOffer(check); });
    part("session", [&] { checks::checkSession(check, pictures, false); });
    part("pushes", [&] { checks::checkSession(check, pictures, true); });
    if (arguments.isSet(homeOption))
        part("reopen", [&] { checks::checkReopened(check, arguments.value(homeOption)); });
    part("slow", [&] { checks::checkSlowLink(check, pictures); });
    if (parts.contains(QStringLiteral("board")))
        part("board", [&] {
            checks::checkBoard(check, arguments.value(QStringLiteral("port")), arguments.value(QStringLiteral("baud")).toInt(),
                               arguments.value(QStringLiteral("watch")).toInt(), pictures);
        });
#ifdef Q_OS_LINUX
    part("pty", [&] { checks::checkPseudoTerminal(check); });
#endif
    check(warnings.count() == 0).says(QStringLiteral("no warning of Qt or QML (%1)").arg(warnings.count()));
    std::printf("Serial checks: %u passed, %u failed\n", check.passed, check.failed);
    return check.failed == 0 && check.passed > 1 ? 0 : 1;
}
