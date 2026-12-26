// The tab "New program" over a stand-in for the script: what it is asked, when, and what becomes of
// the answer; the ticks; a script and a drive that do not answer (B10). MIT.
#include "FakeComputer.hpp"

#include "program/ProgramMaker.hpp"
#include "program/ProgramMemory.hpp"

#include <QtCore/QElapsedTimer>
#include <QtCore/QJsonObject>

using telemetry_client::ProgramAnswer;
using telemetry_client::ProgramFields;
using telemetry_client::ProgramMaker;
using telemetry_client::ProgramMemory;
using telemetry_client::ProgramNeeds;
using telemetry_client::ProgramScripts;
using telemetry_client::ProgramSource;
namespace program_checks {
namespace {
// The values after an option that takes many.
QStringList after(const QStringList& options, const QString& name)
{
    QStringList values;
    for (auto at = options.indexOf(name) + 1; at > 0 && at < options.size() && !options.at(at).startsWith(QStringLiteral("--")); ++at)
        values.append(options.at(at));
    return values;
}
QString value(const QStringList& options, const QString& name)
{
    for (const auto& option : options)
        if (option.startsWith(name + u'='))
            return option.mid(name.size() + 1);
    return {};
}

// Answers as create_project.py does, about a device where every value is a number in rpm but
// "motor/Mode", or an array where it is called array/...; what is called gone/... it does not have.
struct Script {
    QMutex lock;
    QList<QStringList> asked;
    QStringList descriptions; // the bytes' sizes, to see that the file is there when it is read
    QStringList missing; // and these it does not have either
    QVariantList problems;
    ProgramAnswer other; // instead of all this
    Gate* gate = nullptr;

    ProgramAnswer operator()(const QStringList& options)
    {
        Gate* holds = nullptr;
        {
            const QMutexLocker locked(&lock);
            asked.append(options);
            descriptions.append(QString::number(read(value(options, QStringLiteral("--description"))).size()));
            holds = gate;
        }
        if (holds)
            holds->pass();
        const QMutexLocker locked(&lock);
        if (!other.state.isEmpty())
            return other;
        QVariantList fields;
        const auto plots = after(options, QStringLiteral("--plot"));
        const bool said = options.contains(QStringLiteral("--plot"));
        for (const auto* option : {"--fields", "--list"})
            for (const auto& path : after(options, QString::fromLatin1(option))) {
                QVariantMap row{{"path", path}, {"becomes", option == QStringLiteral("--list") ? "line" : "number"}, {"unit", "rpm"}};
                if (path.startsWith(QStringLiteral("array/")))
                    row = {{"path", path}, {"becomes", "nothing"}, {"why", "array"}, {"count", 128}};
                else if (path.startsWith(QStringLiteral("gone/")) || missing.contains(path))
                    row = {{"path", path}, {"becomes", "nothing"}, {"why", "absent"}};
                else if (path == QStringLiteral("motor/Mode"))
                    row = {{"path", path}, {"becomes", "list"}, {"names", QStringList{"Off", "On"}}, {"plot", false}};
                else
                    row.insert("plot", said ? plots.contains(path) : true);
                fields.append(row);
            }
        if (!options.contains(QStringLiteral("--description=")) && value(options, QStringLiteral("--description")).isEmpty())
            fields = {QVariantMap{{"path", "room/Temperature"}, {"becomes", "number"}, {"unit", "°C"}, {"plot", true}},
                      QVariantMap{{"path", "room/Limit"}, {"becomes", "slider"}, {"unit", "°C"}, {"plot", true}}};
        const auto name = value(options, QStringLiteral("--name"));
        const bool plan = options.contains(QStringLiteral("--plan"));
        QVariantMap facts{{"name", name.isEmpty() ? QStringLiteral("MotorDrive") : name}, {"folder", value(options, QStringLiteral("--output"))},
                          {"fields", fields}, {"commands", 2}, {"services", 1}, {"inCpp", QVariantMap{{"signals", "signals_"}}},
                          {"files", QStringList{"CMakeLists.txt", "Main.qml"}},
                          {"command", QStringList{"create_project.py", "--target", "qt-device", "--description", value(options, "--description")}}};
        if (plan)
            facts.insert("problems", problems);
        return {plan ? QStringLiteral("ready") : QStringLiteral("created"), facts, QStringLiteral("words")};
    }
    int count()
    {
        const QMutexLocker locked(&lock);
        return int(asked.size());
    }
    QStringList last()
    {
        const QMutexLocker locked(&lock);
        return asked.value(asked.size() - 1);
    }
};

struct Bench {
    Fake computer;
    ProgramMemory memory{computer.at(QStringLiteral("own-programs.json"))};
    ProgramSource source;
    ProgramNeeds needs{&memory, nullptr, (computer.whole(), computer.computer())};
    std::shared_ptr<Script> script = std::make_shared<Script>();
    ProgramMaker maker{&source, &needs, &memory, nullptr, ask()};
    QString projects = computer.native(QStringLiteral("Projects"));

    ProgramScripts::Ask ask()
    {
        return [script = script](const QString&, const QStringList& options) { return (*script)(options); };
    }
    // The answer for the choices as they are.
    bool rest()
    {
        return await([&] { return !maker.planning(); });
    }
    void open()
    {
        maker.setFolder(projects);
        maker.setActive(true);
        needs.lookAgain();
        CHECK(await([&] { return needs.complete() && !maker.planning(); }));
    }
    QVariantMap problem(int at = 0) const { return maker.problems().value(at).toMap(); }
    ProgramFields::Row field(const QString& path)
    {
        for (const auto& row : maker.fields()->rows())
            if (row.path == path)
                return row;
        return {};
    }
};
} // namespace

void makerChecks()
{
    {
        Bench bench;
        auto& maker = bench.maker;
        // --- Closed, it asks nothing, whatever the client does.
        bench.source.setConnected(true, drive140());
        bench.source.setLink({{"method", "serial"}, {"port", "COM6"}, {"baud", 115200}});
        maker.setWatched({"motor/Speed", "motor/Target", "motor/Mode"}, {});
        turn(ProgramMaker::restMs + 200);
        CHECK(bench.script->count() == 0 && !maker.canCreate());

        // --- Opened: a name from the device's first, then the plan for it.
        bench.open();
        CHECK(bench.script->asked.size() == 2 && value(bench.script->asked.first(), "--name").isEmpty() && value(bench.script->asked.first(), "--output").isEmpty());
        CHECK_SAID(maker.name() == "MotorDrive" && !maker.nameTyped() && maker.target() == bench.projects + QDir::separator() + "MotorDrive", maker.target());
        const auto options = bench.script->last();
        CHECK(options.contains("--plan") && value(options, "--name") == "MotorDrive" && value(options, "--output") == maker.target());
        CHECK(value(options, "--device-name") == "Motor drive" && value(options, "--serial-port") == "COM6" && value(options, "--baud") == "115200");
        CHECK(value(options, "--address").isEmpty() && after(options, "--connection") == QStringList({"network", "serial"}));
        CHECK(options.contains("--allow-writing") && !options.contains("--only-this-firmware") && !options.contains("--examples"));
        CHECK(after(options, "--fields") == QStringList({"motor/Speed", "motor/Target", "motor/Mode"}) && !options.contains("--list") && !options.contains("--plot"));
        CHECK(options.contains("--libraries") && bench.script->descriptions.last().toInt() == drive140().descriptor.size());
        CHECK(maker.canCreate() && maker.problems().isEmpty() && maker.commands() == 2 && maker.services() == 1 && maker.inCpp().size() == 1);
        CHECK(maker.fields()->count() == 3 && maker.watched() == 3 && maker.placedCount() == 3 && maker.plottedCount() == 2);
        CHECK_SAID(maker.writable() == 2, QString::number(maker.writable())); // Target and Mode
        CHECK(bench.field("motor/Target").curve == 1 && !bench.field("motor/Mode").plotable && bench.field("motor/Mode").names.size() == 2);
        // The window's own file is not what a person types.
        CHECK(maker.command().first() == bench.needs.createScript() && maker.command().last() == "descriptor.bin");

        // --- It is asked once the typing rests, and an answer to older words is dropped.
        const auto before = bench.script->count();
        maker.setName("P");
        maker.setName("Pu");
        maker.setName("Pump");
        CHECK(maker.planning() && !maker.canCreate() && maker.nameTyped());
        turn(ProgramMaker::restMs / 2);
        CHECK(bench.script->count() == before);
        CHECK(bench.rest() && bench.script->count() == before + 1 && value(bench.script->last(), "--name") == "Pump" && maker.canCreate());
        Gate gate;
        bench.script->gate = &gate;
        maker.setName("Older");
        CHECK(await([&] { return gate.count() == 1; }));
        maker.setName("Newer");
        gate.open.release(10);
        CHECK(bench.rest() && maker.target().endsWith("Newer") && value(bench.script->last(), "--name") == "Newer");
        bench.script->gate = nullptr;

        // --- A tick shows at once; what the script chose is the person's from then on.
        maker.setPlotted("motor/Speed", false);
        CHECK(!bench.field("motor/Speed").plot && bench.field("motor/Target").curve == 0);
        CHECK(bench.rest() && after(bench.script->last(), "--plot") == QStringList("motor/Target"));
        maker.setPlotted("motor/Target", false);
        CHECK(bench.rest() && bench.script->last().contains("--plot") && after(bench.script->last(), "--plot").isEmpty() && maker.plottedCount() == 0);
        maker.setPlotted("motor/Speed", true);
        maker.setPlotted("motor/Nothing", true);
        CHECK(bench.rest() && after(bench.script->last(), "--plot") == QStringList("motor/Speed"));

        // --- A name typed stays when the client goes to another device.
        bench.source.setConnected(true, pump());
        CHECK(bench.rest() && maker.name() == "Newer" && value(bench.script->last(), "--device-name") == "Pump 3");
        maker.useProposedName();
        CHECK(bench.rest() && maker.name() == "MotorDrive" && !maker.nameTyped());

        // --- What the device does not have is left out and asked again; its row says so.
        maker.setWatched({"motor/Speed", "gone/A", "motor/Target"}, {"motor/Target", "gone/A"});
        CHECK(bench.rest());
        CHECK_SAID(after(bench.script->last(), "--fields") == QStringList({"motor/Speed", "motor/Target"}), bench.script->last().join(u' '));
        CHECK(!bench.script->last().contains("gone/A"));
        CHECK(maker.fields()->count() == 3 && bench.field("gone/A").why == "absent" && maker.placedCount() == 2 && maker.canCreate());
        maker.setWatched({"motor/Speed", "motor/Target"}, {"motor/Target"});
        // The client's own Plot is what is ticked at first, once a tick of the person's is not there.
        CHECK(bench.rest() && maker.plottedCount() == 1);

        // --- The Watchlist not taken.
        maker.setTakeWatchlist(false);
        CHECK(bench.rest() && !bench.script->last().contains("--fields") && !bench.script->last().contains("--plot") && maker.canCreate());
        maker.setTakeWatchlist(true);
        CHECK(bench.rest());

        // --- The other choices, and what stands in the form itself.
        maker.setAllowWriting(false);
        maker.setOnlyThisFirmware(true);
        maker.setExamples(true);
        maker.setNetwork(false);
        CHECK(bench.rest());
        const auto now = bench.script->last();
        CHECK(!now.contains("--allow-writing") && now.contains("--only-this-firmware") && now.contains("--examples") && after(now, "--connection") == QStringList("serial"));
        maker.setSerialPort(false);
        CHECK(bench.rest() && maker.problems().size() == 1 && bench.problem().value("state") == "no-connection" && bench.problem().value("about") == "connection" && !maker.canCreate());
        maker.setNetwork(true);
        CHECK(bench.rest() && maker.canCreate() && value(bench.script->last(), "--serial-port").isEmpty());
        const QList<QPair<QString, const char*>> folders{{"", "empty"}, {"Projects", "relative"}, {"//server/share", "network"},
                                                         {bench.projects + "/what?", "characters"}, {bench.projects + "/end.", "reserved"}};
        for (const auto& [folder, why] : folders) {
            maker.setFolder(folder);
            CHECK(bench.rest() && maker.target().isEmpty() && !maker.canCreate());
            CHECK_SAID(bench.problem().value("state") == "folder-not-possible" && bench.problem().value("why") == QLatin1StringView(why), folder);
            CHECK(value(bench.script->last(), "--output").isEmpty() && maker.fields()->count() == 2);
        }
#ifdef Q_OS_WIN
        maker.setFolder("Q:\\Projects");
        CHECK(bench.rest() && bench.problem().value("why") == "drive" && bench.problem().value("part") == "Q:\\" && !maker.canCreate());
#endif
        maker.setFolder(bench.projects);
        CHECK(bench.rest() && maker.canCreate());

        // --- The script's problems go to their places, and its proposals into the form.
        bench.script->problems = {QVariantMap{{"state", "folder-there"}, {"count", 14}, {"program", true}, {"propose", "MotorDrive2"}, {"detail", "w"}},
                                  QVariantMap{{"state", "folder-letters"}, {"part", "Проєкти"}, {"propose", "C:/Projects"}},
                                  QVariantMap{{"state", "no-library"}, {"library", "Qt6"}}};
        maker.planAgain();
        CHECK(bench.rest() && maker.problems().size() == 3 && !maker.canCreate());
        CHECK(bench.problem(0).value("about") == "folder" && bench.problem(1).value("about") == "folder" && bench.problem(2).value("about") == "libraries");
        bench.script->problems.clear();
        maker.takeProposal(0);
        CHECK(maker.name() == "MotorDrive2");
        maker.takeProposal(1);
        CHECK_SAID(maker.folder() == QDir::toNativeSeparators("C:/Projects"), maker.folder());
        maker.setFolder(bench.projects);
        CHECK(bench.rest() && maker.canCreate());

        // --- A script that breaks off is said, and the form goes on.
        bench.script->other = {"no-answer", {{"reason", "Traceback"}}, "Traceback"};
        maker.planAgain();
        CHECK(bench.rest() && bench.problem().value("state") == "no-answer" && bench.problem().value("about") == "script" && !maker.canCreate());
        bench.script->other = {};
        maker.planAgain();
        CHECK(bench.rest() && maker.canCreate());

        // --- Made: once, without --plan; what went wrong first is said and gone with the next change.
        QStringList made;
        QObject::connect(&maker, &ProgramMaker::created, &maker, [&](const QString& folder, const QString& name, const QString& device, const QString& firmware) {
            made = {folder, name, device, firmware};
        });
        bench.script->other = {"disk-full", {{"disk", "C:"}, {"left", QStringList()}}, "words"};
        CHECK(maker.create() && maker.busy() && !maker.create());
        CHECK(await([&] { return !maker.busy(); }));
        CHECK(maker.state() == "disk-full" && maker.facts().contains("left") && made.isEmpty());
        bench.script->other = {};
        maker.setExamples(false);
        CHECK(maker.state().isEmpty() && maker.facts().isEmpty());
        CHECK(bench.rest() && maker.create());
        CHECK(await([&] { return !maker.busy(); }));
        CHECK_SAID(maker.state() == "created" && made == QStringList({maker.target(), "MotorDrive2", "Pump 3", "2.0"}), made.join(u'|'));
        CHECK(!bench.script->last().contains("--plan") && maker.facts().value("files").toStringList().size() == 2 && maker.facts().value("onlyThisFirmware").toBool());
        // The page stays, and nothing is asked behind it.
        const auto asked = bench.script->count();
        maker.setWatched({"motor/Speed"}, {});
        turn(ProgramMaker::restMs + 200);
        CHECK(maker.state() == "created" && !maker.canCreate() && bench.script->count() == asked);
        maker.again();
        CHECK(bench.rest() && maker.state().isEmpty() && maker.name() == "MotorDrive" && maker.canCreate());

        // --- What was chosen last is there at the next start; the name is not.
        ProgramMaker later(&bench.source, &bench.needs, &bench.memory, nullptr, bench.ask());
        later.setActive(true);
        CHECK(later.folder() == bench.projects && later.network() && !later.serialPort() && later.onlyThisFirmware() && !later.allowWriting() && !later.nameTyped());
    }
    {
        Bench bench;
        auto& maker = bench.maker;
        QStringList many;
        for (int at = 0; at < 65; ++at)
            many.append(QStringLiteral("motor/V%1").arg(at));
        bench.source.setConnected(true, drive140());
        bench.open();

        // --- An array takes nobody's place: the thirteenth has it, at first and after a tick.
        auto mixed = many.first(14);
        mixed.insert(3, QStringLiteral("array/Samples"));
        maker.setWatched(mixed, {});
        CHECK(bench.rest());
        auto placed = after(bench.script->last(), "--fields");
        CHECK_SAID(maker.placedCount() == 12 && placed.size() == 12 && !placed.contains("array/Samples") && placed.last() == "motor/V11" && bench.field("array/Samples").count == 128, QString::number(maker.placedCount()));
        maker.setPlaced("motor/V0", false);
        maker.setPlaced("motor/V13", true);
        CHECK(bench.rest() && maker.placedCount() == 12 && !bench.field("motor/V12").canPlace && !bench.field("array/Samples").canPlace);
        // --- Nor does one that another firmware does not have, though the person chose it; back again, it is chosen still.
        bench.script->missing = {QStringLiteral("motor/V5"), QStringLiteral("motor/V6")};
        bench.source.setConnected(true, drive130());
        CHECK(bench.rest() && bench.field("motor/V5").why == "absent");
        CHECK_SAID(maker.placedCount() == 10 && bench.field("motor/V12").canPlace, QString::number(maker.placedCount()));
        bench.script->missing.clear();
        bench.source.setConnected(true, drive140());
        CHECK(bench.rest() && maker.placedCount() == 12 && bench.field("motor/V5").placed);
        bench.script->missing = {QStringLiteral("motor/V5"), QStringLiteral("motor/V6")};
        bench.source.setConnected(true, drive130());
        CHECK(bench.rest());
        maker.setPlaced("motor/V12", true);
        maker.setPlaced("motor/V0", true);
        CHECK(bench.rest() && maker.placedCount() == 12 && after(bench.script->last(), "--fields").size() == 12);
        bench.script->missing.clear();
        bench.source.setConnected(true, drive140());
        // --- The same for the sixteen curves.
        maker.setWatched(many, many.first(16));
        CHECK(bench.rest() && maker.plottedCount() == 16);
        maker.setPlotted("motor/V3", false);
        maker.setPlotted("motor/V20", true);
        CHECK(bench.rest() && maker.plottedCount() == 16 && !bench.field("motor/V21").plotable);
        bench.script->missing = {QStringLiteral("motor/V5")};
        bench.source.setConnected(true, drive130());
        CHECK(bench.rest() && maker.plottedCount() == 15 && bench.field("motor/V21").plotable);
        maker.setPlotted("motor/V21", true);
        CHECK(bench.rest() && maker.plottedCount() == 16);
        bench.script->missing.clear();
    }
    {
        // --- While a chosen file is read nobody can say what the program would be for: none is made, neither of the source before it.
        Bench bench;
        auto& maker = bench.maker;
        bench.source.setConnected(true, drive140());
        bench.open();
        CHECK(maker.canCreate());
        write(bench.computer.at("pump/descriptor.bin"), pump().descriptor);
        bench.source.useFile(url(bench.computer.at("pump/descriptor.bin")));
        CHECK(bench.source.reading() && !maker.canCreate() && !maker.create());
        // Not that file after all: the device's again.
        bench.source.useDevice();
        CHECK(bench.rest() && maker.canCreate());
        bench.source.useFile(url(bench.computer.at("pump/descriptor.bin")));
        CHECK(await([&] { return !bench.source.reading(); }) && bench.rest() && maker.create());
        CHECK(await([&] { return maker.state() == "created"; }) && bench.script->descriptions.last() == QString::number(pump().descriptor.size()));
    }
    {
        // --- 65 values: twelve have a place, the others a line; a thirteenth finds none.
        Bench bench;
        auto& maker = bench.maker;
        QStringList many;
        for (int at = 0; at < 65; ++at)
            many.append(QStringLiteral("motor/V%1").arg(at));
        bench.source.setConnected(true, drive140());
        maker.setWatched(many, {});
        bench.open();
        CHECK(maker.placedCount() == 12 && after(bench.script->last(), "--fields") == many.first(12) && after(bench.script->last(), "--list") == many.mid(12));
        CHECK(!bench.field("motor/V12").canPlace && bench.field("motor/V11").canPlace);
        maker.setPlaced("motor/V12", true);
        CHECK(maker.placedCount() == 12);
        maker.setPlaced("motor/V0", false);
        CHECK(maker.placedCount() == 11 && bench.field("motor/V12").canPlace && maker.planning());
        maker.setPlaced("motor/V12", true);
        CHECK(bench.rest() && after(bench.script->last(), "--fields") == many.mid(1, 12) && after(bench.script->last(), "--list").first() == "motor/V0");

        // --- More than one command line takes: what fits is passed, the rest is counted.
        many.clear();
        for (int at = 0; at < 8000; ++at)
            many.append(QStringLiteral("a group with a longer name/Value %1").arg(at));
        QElapsedTimer clock;
        clock.start();
        maker.setWatched(many, {});
        const auto took = clock.elapsed();
        CHECK_SAID(took < 300, QString::number(took));
        CHECK(bench.rest());
#ifdef Q_OS_WIN
        qsizetype letters = 0;
        for (const auto& option : bench.script->last())
            letters += ProgramScripts::commandLine({option}).size() + 1;
        CHECK_SAID(maker.leftOut() > 6000 && letters < 32000 && maker.fields()->count() + maker.leftOut() == 8000, QString::number(maker.leftOut()));
#else
        CHECK(maker.leftOut() == 0);
#endif
        CHECK(maker.watched() == 8000 && maker.canCreate());
    }
    {
        // --- Without a device: the training thermostat, with the script's own rows and nothing to compare.
        Bench bench;
        bench.maker.setWatched({"motor/Speed"}, {});
        bench.open();
        CHECK(!bench.script->last().join(u' ').contains("--description") && !bench.script->last().contains("--fields"));
        CHECK(bench.maker.fields()->count() == 2 && bench.maker.fields()->rows().first().path == "room/Temperature" && bench.maker.canCreate());
        CHECK(bench.maker.fields()->rows().last().curve == 1 && bench.maker.writable() == -1);
        // Something that has no description, a file that is none: no program can be made of it.
        const auto asked = bench.script->count();
        bench.source.setConnected(true, {});
        turn(ProgramMaker::restMs + 200);
        CHECK(!bench.maker.canCreate() && bench.script->count() == asked && bench.maker.fields()->count() == 0);
    }
    {
        // --- Without Python nothing is asked, and the choices stay.
        Bench bench;
        bench.computer.pythons->clear();
        bench.source.setConnected(true, drive140());
        bench.maker.setWatched({"motor/Speed"}, {});
        bench.maker.setFolder(bench.projects);
        bench.maker.setName("Kept");
        bench.maker.setActive(true);
        bench.needs.lookAgain();
        CHECK(await([&] { return bench.needs.known(); }));
        turn(ProgramMaker::restMs + 200);
        CHECK(bench.script->count() == 0 && !bench.maker.canCreate() && !bench.maker.planning() && bench.maker.fields()->count() == 1);
        bench.computer.python("path", "3.12.1");
        bench.needs.lookAgain();
        CHECK(await([&] { return bench.maker.canCreate(); }));
        CHECK(bench.maker.name() == "Kept");
        // Without the libraries the table is there, and no program can be made.
        QDir(bench.computer.at("Telemetry")).rename(bench.computer.at("Telemetry"), bench.computer.at("Aside"));
        bench.needs.lookAgain();
        CHECK(await([&] { return bench.needs.missingCount() == 1 && !bench.needs.looking() && !bench.maker.planning(); }));
        CHECK(!bench.maker.canCreate() && !bench.maker.create() && !bench.script->last().contains("--libraries"));
        CHECK(bench.maker.fields()->rows().first().becomes == "number" && bench.maker.name() == "Kept");
        QDir(bench.computer.at("Aside")).rename(bench.computer.at("Aside"), bench.computer.at("Telemetry"));
        bench.needs.lookAgain();
        CHECK(await([&] { return bench.maker.canCreate(); }));
    }
    {
        // --- A script held up by a share: the window's thread goes on, and it is said after a while.
        Bench bench;
        Gate gate;
        bench.source.setConnected(true, drive140());
        bench.maker.setWatched({"motor/Speed"}, {});
        bench.open();
        bench.script->gate = &gate;
        QElapsedTimer clock;
        bench.maker.setName("Away");
        CHECK(await([&] { return gate.count() == 1; }));
        clock.start();
        bench.maker.setName("Away2");
        bench.maker.setAllowWriting(false);
        CHECK(clock.elapsed() < 100);
        CHECK(await([&] { return bench.maker.slow(); }, 3000));
        CHECK(bench.maker.planning() && gate.count() == 1); // not a second beside it
        gate.open.release(10);
        CHECK(bench.rest() && !bench.maker.slow() && value(bench.script->last(), "--name") == "Away2");
    }
}
} // namespace program_checks
