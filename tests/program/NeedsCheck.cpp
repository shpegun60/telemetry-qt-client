// What a program needs on this computer (B5), over folders made for it: nothing there, each alone,
// too old, not whole; a drive that does not answer (B10). Nothing of the real computer is looked at. MIT.
#include "FakeComputer.hpp"

#include "program/ProgramMemory.hpp"

#include <QtCore/QElapsedTimer>

using telemetry_client::ProgramMemory;
using telemetry_client::ProgramNeeds;
using telemetry_client::ProgramPlaces;
namespace program_checks {
namespace {
QVariantMap row(const ProgramNeeds& needs, int at) { return needs.rows().value(at).toMap(); }
QString state(const ProgramNeeds& needs, int at) { return row(needs, at).value(QStringLiteral("state")).toString(); }
QStringList lacks(const ProgramNeeds& needs, int at) { return row(needs, at).value(QStringLiteral("lacks")).toStringList(); }
void look(ProgramNeeds& needs)
{
    needs.lookAgain();
    CHECK(await([&] { return !needs.looking(); }));
}
} // namespace

void needsChecks()
{
    // --- Nothing is there, and nothing was looked for before it was asked.
    Fake fake;
    ProgramMemory memory(fake.at(QStringLiteral("own-programs.json")));
    ProgramNeeds needs(&memory, nullptr, fake.computer());
    turn(50);
    CHECK(!needs.known() && needs.missingCount() == 0 && !needs.complete() && needs.rows().size() == 3 && state(needs, 0).isEmpty());
    look(needs);
    CHECK(needs.known() && needs.missingCount() == 3 && !needs.complete());
    for (int at = 0; at < 3; ++at)
        CHECK(state(needs, at) == "missing");
    // What is enough is what the program that is made asks for.
    CHECK_SAID(row(needs, 0).value("needed") == "3.10" && row(needs, 1).value("needed") == "6.12" && row(needs, 2).value("needed") == "1.11",
               row(needs, 1).value("needed").toString() + u' ' + row(needs, 2).value("needed").toString());
    CHECK(needs.libraryOptions().isEmpty() && needs.python().isEmpty() && needs.serial() && needs.creator().isEmpty());

    // --- Python: an old one is said; a new one beside it counts; one that only opens the Store is none.
    fake.python(QStringLiteral("path"), QStringLiteral("3.8.10"));
    look(needs);
    CHECK(state(needs, 0) == "old" && row(needs, 0).value("version") == "3.8.10" && needs.python().isEmpty());
    fake.python(QStringLiteral("pythons/new"), QStringLiteral("3.13.1"));
    look(needs);
    CHECK(state(needs, 0) == "there" && row(needs, 0).value("version") == "3.13.1");
    CHECK(needs.python() == fake.at(QStringLiteral("pythons/new/python") + suffix) && needs.missingCount() == 2);
    fake.pythons->clear();
    look(needs);
    CHECK(state(needs, 0) == "missing");
    fake.python(QStringLiteral("pythons/new"), QStringLiteral("3.10.0"));

    // --- Qt: an older one, one without its tools, whole, without an add-on.
    fake.qt(QStringLiteral("Qt"), QStringLiteral("6.10.1"));
    look(needs);
    CHECK(state(needs, 1) == "old" && row(needs, 1).value("version") == "6.10.1");
    fake.qt(QStringLiteral("Qt"), QStringLiteral("6.12.0"));
    look(needs);
    CHECK_SAID(state(needs, 1) == "parts" && row(needs, 1).value("version") == "6.12.0" && lacks(needs, 1) == QStringList({"cmake", "ninja", "compiler"}),
               lacks(needs, 1).join(u','));
    fake.tools(QStringLiteral("Qt"));
    look(needs);
    CHECK_SAID(state(needs, 1) == "there" && row(needs, 1).value("kit") == kitWord, state(needs, 1) + lacks(needs, 1).join(u','));
    CHECK(row(needs, 1).value("folder") == fake.native(QStringLiteral("Qt")));
    CHECK(needs.qtFolder() == fake.native(QStringLiteral("Qt/6.12.0/") + kitName));
#ifdef Q_OS_WIN
    CHECK(needs.compilerFolder() == fake.native(QStringLiteral("Qt/Tools/mingw1510_64/bin")));
#endif
    CHECK(needs.ninjaFolder() == fake.native(QStringLiteral("Qt/Tools/Ninja")) && needs.cmakeFolder() == fake.native(QStringLiteral("Qt/Tools/CMake_64/bin")));
    CHECK(needs.creator() == fake.native(QStringLiteral("Qt/Tools/QtCreator/bin/qtcreator") + suffix));
    const auto cmakeOf = [&](const QString& part) { return QStringLiteral("Qt/6.12.0/") + kitName + QStringLiteral("/lib/cmake/") + part; };
    fake.gone(cmakeOf(QStringLiteral("Qt6CanvasPainter")));
    look(needs);
    CHECK(state(needs, 1) == "parts" && lacks(needs, 1) == QStringList("Qt6CanvasPainter"));

    // --- The libraries: older, half there, whole. Built without Qt Canvas Painter they need none.
    fake.libraries(QStringLiteral("Telemetry"), QStringLiteral("1.3.0"), QStringLiteral("1.4.0"), QStringLiteral("Qt/6.12.0/") + kitName);
    look(needs);
    CHECK(state(needs, 2) == "old" && row(needs, 2).value("version") == "1.4.0" && needs.libraryOptions().isEmpty());
    fake.gone(QStringLiteral("Telemetry"));
    fake.libraries(QStringLiteral("Telemetry"), QStringLiteral("1.4.0"), QStringLiteral("1.11.0"), QStringLiteral("Qt/6.12.0/") + kitName, true, false);
    fake.gone(QStringLiteral("Telemetry/sdk"));
    look(needs);
    CHECK(state(needs, 2) == "parts" && lacks(needs, 2) == QStringList("sdk"));
    fake.libraries(QStringLiteral("Telemetry"), QStringLiteral("1.4.0"), QStringLiteral("1.11.0"), QStringLiteral("Qt/6.12.0/") + kitName, true, false);
    look(needs);
    CHECK_SAID(needs.complete() && needs.missingCount() == 0 && needs.uxVersion() == "1.11.0" && needs.sdkVersion() == "1.4.0", state(needs, 1) + state(needs, 2));
    CHECK(needs.libraryOptions() == QStringList({"--libraries", fake.native(QStringLiteral("Telemetry"))}));
    CHECK(needs.uxFolder() == fake.native(QStringLiteral("Telemetry/ux")) && row(needs, 2).value("folder") == fake.native(QStringLiteral("Telemetry")));
    // Without the serial port the kit needs none either.
    CHECK(needs.serial());
    fake.gone(QStringLiteral("Telemetry/ux/lib/cmake/TelemetryUX/TelemetryUXQmlSerialTargets.cmake"));
    fake.gone(cmakeOf(QStringLiteral("Qt6SerialPort")));
    look(needs);
    CHECK(needs.complete() && !needs.serial());

    // --- The kit the libraries were built with goes before a newer one, and is not passed over.
    fake.qt(QStringLiteral("Qt"), QStringLiteral("6.12.3"));
    look(needs);
    CHECK(needs.qtVersion() == "6.12.0" && needs.libraryOptions().size() == 2);
    // Gone, the newest is taken, and the script is told which.
    fake.gone(QStringLiteral("Qt/6.12.0"));
    look(needs);
    CHECK(needs.qtVersion() == "6.12.3" && needs.libraryOptions().value(2) == "--qt-prefix" && needs.libraryOptions().value(3) == needs.qtFolder());

    // --- "Its folder…": the folder above or below is meant as well, is kept, and a wrong one is said.
    fake.libraries(QStringLiteral("elsewhere/libs"), QStringLiteral("1.4.0"), QStringLiteral("1.12.0"), QStringLiteral("Qt/6.12.3/") + kitName);
    needs.choose(QStringLiteral("ux"), url(fake.at(QStringLiteral("elsewhere/libs/ux"))));
    CHECK(await([&] { return !needs.looking(); }));
    CHECK(needs.uxVersion() == "1.12.0" && needs.librariesFolder() == fake.native(QStringLiteral("elsewhere/libs")) && !row(needs, 2).contains("chosen"));
    {
        ProgramNeeds later(&memory, nullptr, fake.computer());
        look(later);
        CHECK(later.uxVersion() == "1.12.0");
    }
    needs.choose(QStringLiteral("ux"), url(fake.at(QStringLiteral("path"))));
    CHECK(await([&] { return !needs.looking(); }));
    CHECK(row(needs, 2).value("chosen") == fake.native(QStringLiteral("path")) && needs.uxVersion() == "1.11.0");
    fake.qt(QStringLiteral("D"), QStringLiteral("6.13.0"));
    fake.tools(QStringLiteral("D"));
    for (const auto* chosen : {"D", "D/6.13.0"}) {
        needs.choose(QStringLiteral("qt"), url(fake.at(QString::fromLatin1(chosen))));
        CHECK(await([&] { return !needs.looking(); }));
        CHECK_SAID(needs.qtVersion() == "6.13.0" && needs.complete(), QString::fromLatin1(chosen) + needs.qtVersion());
    }

    // --- "Set it up…" is the SDK's own window; what it did is seen when it ends.
#ifdef Q_OS_WIN
    fake.pythons->clear();
    fake.gone(QStringLiteral("pythons"));
    look(needs);
    CHECK(!needs.complete() && needs.setUpPython() && needs.settingUp() && !needs.setUpPython());
    CHECK(await([&] { return fake.window->count() == 1; }));
    CHECK_SAID(fake.started->last().endsWith(QStringLiteral("own-program\\CreateClientCode.bat|--python-only")), fake.started->last());
    fake.python(QStringLiteral("pythons/new"), QStringLiteral("3.13.1"));
    fake.window->open.release();
    CHECK(await([&] { return !needs.settingUp() && !needs.looking(); }));
    CHECK(needs.complete());
#endif

    // --- Qt Creator and the file window, through the stand-in.
    QStringList opened;
    QObject::connect(&needs, &ProgramNeeds::opened, &needs, [&](const QString& what, const QString&, bool done) {
        opened.append(what + (done ? u'+' : u'-'));
    });
    makeProgram(fake.at(QStringLiteral("Mine")));
    needs.openInCreator(fake.native(QStringLiteral("Mine")));
    CHECK(await([&] { return opened.size() == 1; }));
    CHECK_SAID(fake.started->last() == needs.creator() + u'|' + fake.native(QStringLiteral("Mine/CMakeLists.txt")), fake.started->last());
    needs.showFolder(fake.native(QStringLiteral("Mine")));
    CHECK(await([&] { return opened.size() == 2; }));
    CHECK(fake.started->last().endsWith(fake.native(QStringLiteral("Mine"))));
    const auto before = fake.started->size();
    needs.showFolder(fake.native(QStringLiteral("NotThere")));
    needs.openInCreator(fake.native(QStringLiteral("NotThere")));
    CHECK(await([&] { return opened.size() == 4; }));
    opened.sort();
    CHECK(fake.started->size() == before && opened == QStringList({"creator+", "creator-", "folder+", "folder-"}));

    // --- What Install.bat noted for this person is looked at first (here in the checks' own settings).
    const auto notedNow = [] { return ProgramPlaces::here().libraries.value(0); };
    CHECK(ProgramPlaces::noteFile().endsWith("/Telemetry/libraries.json"));
    QFile::remove(ProgramPlaces::noteFile());
    const auto without = notedNow();
    write(ProgramPlaces::noteFile(), "{ \"format\": 1, \"libraries\": \"" + fake.at("elsewhere/libs").toUtf8() + "\" }\n");
    CHECK_SAID(notedNow() == fake.at("elsewhere/libs") && without != notedNow(), notedNow());
    for (const auto* broken : {"", "{", "[]", "{ \"libraries\": 3 }", "{ \"libraries\": \"Telemetry\" }"}) {
        write(ProgramPlaces::noteFile(), broken);
        CHECK_SAID(notedNow() == without, QString::fromLatin1(broken));
    }
    QFile::remove(ProgramPlaces::noteFile());

    // --- A drive that does not answer: the window's thread goes on, says so, and Python is known.
    Fake away;
    away.gate = std::make_shared<Gate>();
    away.python(QStringLiteral("path"), QStringLiteral("3.12.0"));
    ProgramNeeds waiting(nullptr, nullptr, away.computer());
    QElapsedTimer clock;
    clock.start();
    waiting.lookAgain();
    CHECK(clock.elapsed() < 200);
    CHECK(await([&] { return state(waiting, 0) == "there"; }));
    CHECK(waiting.looking() && !waiting.slow() && !waiting.known());
    CHECK(await([&] { return waiting.slow(); }, 3000));
    // Asked again it does not pile up, and another folder named is not held up by the first.
    waiting.lookAgain();
    waiting.lookAgain();
    CHECK(away.gate->count() == 1);
    away.gate->open.release(20);
    CHECK(await([&] { return waiting.known() && !waiting.looking(); }));
    CHECK(!waiting.slow() && state(waiting, 1) == "missing" && away.gate->count() == 2);
}
} // namespace program_checks
