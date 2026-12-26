// The real create_project.py, as the client carries it (own-program beside the program): its states
// against the client's list, and the form over it: a plan, a program made, one for this computer. No
// Qt and no library is needed for that; it is not built here. MIT.
#include "FakeComputer.hpp"

#include "program/OwnPrograms.hpp"
#include "program/ProgramMaker.hpp"
#include "program/ProgramMemory.hpp"

#include <QtCore/QFileInfo>
#include <QtCore/QProcess>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>

using namespace telemetry_client;
namespace program_checks {
void scriptChecks()
{
    const QDir scripts(ProgramScripts::folder());
    // --- Everything goes along that the script and the .bat need.
    for (const auto* file : {"tools/create_project.py", "tools/device_program.py", "tools/telemetry_codegen/schema.py", "tools/telemetry_codegen/generators/session.py",
                             "tools/pyserial/pyserial-3.5-py2.py3-none-any.whl", "tools/create_client_code/main.py", "CreateClientCode.bat", "examples/qt_device/.gitignore",
                             "examples/qt_device/Main.qml", "examples/training_device/descriptor.bin"})
        CHECK_SAID(QFileInfo(scripts.filePath(file)).isFile(), QString::fromLatin1(file));

    // --- Each state of the script's is known to the client, and none that the script does not have.
    const auto source = QString::fromUtf8(read(scripts.filePath("tools/create_project.py")));
    const auto list = QRegularExpression(R"(\nSTATES = \(([^)]*)\))").match(source).captured(1);
    QSet<QString> theirs;
    for (auto found = QRegularExpression("'([a-z-]+)'").globalMatch(list); found.hasNext();)
        theirs.insert(found.next().captured(1));
    auto known = ProgramScripts::states();
    CHECK(theirs.size() > 10 && known.removeAll("no-answer") == 1);
    CHECK_SAID(QSet<QString>(known.begin(), known.end()) == theirs, QStringList(theirs.values()).join(u' '));

    CHECK(ProgramScripts::commandLine({"python", "a b", "motor/Speed"}).contains("motor/Speed"));
#ifdef Q_OS_WIN
    CHECK(ProgramScripts::commandLine({"C:\\My folder\\", "say \"it\"", "100%"}) == "\"C:\\My folder\\\\\" \"say \\\"it\\\"\" \"100%\"");
#endif
    if (python.isEmpty()) {
        std::printf("scripts: without --python the script itself is not asked\n");
        return;
    }

    // --- The form over the script itself.
    Fake computer;
    computer.whole();
    computer.gone("pythons");
    auto real = computer.computer();
    const auto where = QFileInfo(python).absolutePath();
    real.places = [places = real.places(), where] {
        auto with = places;
        with.pythons = {where};
        return with;
    };
    real.run = &ProgramComputer::runHere;
    ProgramMemory memory(computer.at("own-programs.json"));
    ProgramSource device;
    ProgramNeeds needs(&memory, nullptr, real);
    ProgramMaker maker(&device, &needs, &memory);
    device.setLink({{"method", "tcp"}, {"host", "127.0.0.1"}, {"port", 5577}});
    device.setConnected(true, drive140());
    maker.setWatched({"motor/Speed", "motor/Target", "motor/Mode", "motor/Enabled", "motor/Current", "motor/Gains.Kp", "signals/Samples[3]"}, {});
    QDir().mkpath(computer.at("My projects"));
    maker.setFolder(computer.native("My projects"));
    maker.setOnlyThisFirmware(true);
    maker.setActive(true);
    needs.lookAgain();
    CHECK(await([&] { return needs.known(); }));
    CHECK_SAID(needs.complete(), needs.rows().value(0).toMap().value("state").toString());
    CHECK(await([&] { return !maker.planning(); }, 60000));
    QStringList problems;
    for (const auto& each : maker.problems())
        problems.append(each.toMap().value("state").toString() + ": " + each.toMap().value("detail").toString() + each.toMap().value("reason").toString());
    CHECK_SAID(maker.canCreate(), problems.join(u'\n'));
    CHECK(maker.name() == "MotorDrive" && maker.commands() == 2 && maker.inCpp().value("signals") == "signals_");
    QStringList becomes;
    for (const auto& row : maker.fields()->rows())
        becomes.append(row.becomes + (row.plot ? "~" : "") + row.why);
    CHECK_SAID(becomes == QStringList({"number~", "slider~", "list", "check", "nothingabsent", "entry", "number"}), becomes.join(u' '));
    const auto target = maker.fields()->get(1);
    CHECK(target.value("low") == 0 && target.value("high") == 3000 && target.value("step") == 10 && target.value("unit") == "rpm");
    CHECK(maker.writable() == 4 && !QFileInfo::exists(maker.target()));
    CHECK(maker.command().contains("descriptor.bin") && maker.command().contains("--only-this-firmware"));

    // --- A tick, writing off: the same Fields are read.
    maker.setPlotted("motor/Target", false);
    maker.setAllowWriting(false);
    CHECK(await([&] { return !maker.planning(); }, 60000));
    CHECK(maker.fields()->rows().value(1).becomes == "number" && maker.plottedCount() == 1 && maker.writable() == 4);
    maker.setAllowWriting(true);
    CHECK(await([&] { return maker.canCreate(); }, 60000));

    // --- Made, listed, and there the second time.
    OwnPrograms programs(&device, &needs, &memory);
    QObject::connect(&maker, &ProgramMaker::created, &programs, &OwnPrograms::addCreated);
    programs.setActive(true);
    const auto folder = maker.target();
    CHECK(maker.create());
    CHECK(await([&] { return !maker.busy(); }, 60000));
    CHECK_SAID(maker.state() == "created" && maker.facts().value("files").toStringList().size() == 8, maker.state() + maker.facts().value("detail").toString());
    CHECK(read(folder + "/device/descriptor.bin") == drive140().descriptor && treeOf(folder).size() == 8);
    CHECK(await([&] { return programs.count() == 1 && programs.get(0).value("state") == "agrees"; }));
    const auto made = programs.get(0);
    CHECK_SAID(made.value("name") == "MotorDrive" && made.value("firmware") == "1.4.0" && !made.value("needsPresets").toBool() && !made.value("needsLine").toBool() &&
                   made.value("cmakeTarget") == "motordrive", made.value("name").toString() + made.value("cmakeTarget").toString());
    maker.again();
    CHECK(await([&] { return !maker.planning(); }, 60000));
    const auto there = maker.problems().value(0).toMap();
    CHECK_SAID(there.value("state") == "folder-there" && there.value("program").toBool() && there.value("count") == 8 && there.value("propose") == "MotorDrive2",
               there.value("detail").toString());
    maker.takeProposal(0);
    CHECK(await([&] { return maker.canCreate(); }, 60000));
    CHECK(maker.name() == "MotorDrive2");

    // --- The same program on another computer, from git: the script writes the one file.
    QFile::remove(folder + "/CMakeUserPresets.json");
    const auto before = treeOf(folder);
    programs.check();
    CHECK(await([&] { return programs.get(0).value("needsPresets").toBool(); }));
    programs.createPresets(0);
    CHECK(await([&] { return !programs.get(0).value("busy").toBool(); }, 60000));
    CHECK_SAID(programs.get(0).value("said") == "presets-created", programs.get(0).value("failed").toMap().value("detail").toString());
    auto now = treeOf(folder);
    CHECK(now.remove("CMakeUserPresets.json") == 1 && now == before);

    // --- A name CMake has, a folder of other letters: by name, each with what to do.
    maker.setName("Test");
    CHECK(await([&] { return !maker.planning(); }, 60000));
    CHECK(maker.problems().value(0).toMap().value("state") == "name-taken" && maker.problems().value(0).toMap().value("by") == "cmake");
    maker.takeProposal(0);
    CHECK(maker.name() == "TestPanel");
#ifdef Q_OS_WIN
    maker.setFolder(computer.native("Проєкти"));
    CHECK(await([&] { return !maker.planning(); }, 60000));
    CHECK(maker.problems().value(0).toMap().value("state") == "folder-letters" && maker.problems().value(0).toMap().value("part") == "Проєкти");
#endif

    // --- Nothing connected: the training thermostat.
    maker.setFolder(computer.native("My projects"));
    maker.useProposedName();
    device.setConnected(false, {});
    CHECK(await([&] { return maker.canCreate(); }, 60000));
    CHECK_SAID(maker.name() == "Thermostat" && maker.fields()->count() == 2 && maker.fields()->rows().value(0).path == "room/Temperature", maker.name());

    // --- A Python that is none, and a script that is not asked at all: said, not hung.
    CHECK(ProgramScripts::ask(computer.at("nothing/python"), {"--plan"}).state == "no-answer");
}
} // namespace program_checks
