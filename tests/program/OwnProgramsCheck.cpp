// "Your programs": each against the device there is, and the one file of it that a button changes
// (B2, B3); a program on a share that does not answer (B10); the list in two windows. MIT.
#include "FakeComputer.hpp"

#include "program/OwnPrograms.hpp"
#include "program/ProgramMemory.hpp"

#include <QtCore/QElapsedTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>

using telemetry_client::OwnPrograms;
using telemetry_client::ProgramAnswer;
using telemetry_client::ProgramMemory;
using telemetry_client::ProgramNeeds;
using telemetry_client::ProgramScripts;
using telemetry_client::ProgramSource;
namespace program_checks {
namespace {
struct Bench {
    Fake computer;
    ProgramMemory memory{computer.at(QStringLiteral("own-programs.json"))};
    ProgramSource source;
    ProgramNeeds needs{&memory, nullptr, (computer.whole(), computer.computer())};
    std::shared_ptr<QList<QStringList>> asked = std::make_shared<QList<QStringList>>();
    std::shared_ptr<ProgramAnswer> answers = std::make_shared<ProgramAnswer>(ProgramAnswer{"created", {}, {}});
    std::unique_ptr<OwnPrograms> programs = window();

    // Another window of the client over the same file, or the next start.
    std::unique_ptr<OwnPrograms> window()
    {
        return std::make_unique<OwnPrograms>(&source, &needs, &memory, nullptr, [asked = asked, answers = answers](const QString&, const QStringList& options) {
            asked->append(options);
            if (answers->state == "created")
                write(options.first().mid(int(qstrlen("--here="))) + "/CMakeUserPresets.json", "{}");
            return *answers;
        });
    }
    QString at(const QString& path) const { return computer.at(path); }
    QVariant role(const char* name, int row = 0) const { return programs->get(row).value(QString::fromLatin1(name)); }
    QString state(int row = 0) const { return role("state", row).toString(); }
    bool idle() const
    {
        for (int row = 0; row < programs->count(); ++row)
            if (role("busy", row).toBool() || state(row) == "checking")
                return false;
        return !programs->asking();
    }
    bool rest() const { return await([this] { return idle(); }); }
    bool becomes(const char* wanted, int row = 0) const { return await([&] { return idle() && state(row) == QLatin1StringView(wanted); }); }
    void add(const QString& folder)
    {
        programs->add(url(at(folder)));
        CHECK(rest());
    }
};

// What is otherwise in a folder than in the tree before: names of files, with + and - for new and gone.
QStringList otherwise(const QMap<QString, QPair<QByteArray, qint64>>& before, const QString& folder)
{
    const auto now = treeOf(folder);
    QStringList names;
    for (auto at = now.begin(); at != now.end(); ++at)
        if (!before.contains(at.key()))
            names.append('+' + at.key());
        else if (before.value(at.key()) != at.value())
            names.append(at.key());
    for (auto at = before.begin(); at != before.end(); ++at)
        if (!now.contains(at.key()))
            names.append('-' + at.key());
    return names;
}
} // namespace

void programsChecks()
{
    {
        // --- Every state, and looking alone writes nothing.
        Bench bench;
        CHECK(bench.programs->count() == 0);
        makeProgram(bench.at("P/Service"), drive130().descriptor);
        makeProgram(bench.at("P/Same"), drive140().descriptor);
        makeProgram(bench.at("P/Remote"));
        makeProgram(bench.at("P/Stand"), pump().descriptor);
        makeProgram(bench.at("P/Broken"), "no description");
        makeProgram(bench.at("P/Two"));
        write(bench.at("P/Two/device/hall/descriptor.bin"), pump().descriptor);
        write(bench.at("P/Two/device/kitchen/descriptor.bin"), drive130().descriptor);
        write(bench.at("P/Plain/CMakeLists.txt"), "project(Plain)\nadd_executable(plain main.cpp) # telemetry\n");
        makeProgram(bench.at("P/Old"), drive130().descriptor);
        const auto before = treeOf(bench.at("P"));
        bench.programs->setActive(true);
        for (const auto* name : {"Plain", "Two", "Broken", "Stand", "Remote", "Same", "Old", "Service"})
            bench.add(QStringLiteral("P/") + name);
        CHECK(bench.programs->count() == 8 && bench.programs->answer().value("state") == "added" && bench.programs->answer().value("row") == 0);
        for (int row = 0; row < 5; ++row)
            CHECK_SAID(bench.state(row) == (row == 3 ? "any" : "not-connected"), bench.state(row));
        CHECK(bench.state(5) == "unreadable" && bench.state(7) == "no-telemetry");
        bench.source.setConnected(true, drive140());
        CHECK(bench.becomes("changed"));
        QDir(bench.at("P/Old")).rename(bench.at("P/Old"), bench.at("P/Elsewhere"));
        bench.programs->check();
        CHECK(bench.becomes("gone", 1));
        CHECK(bench.rest());
        CHECK(bench.state(2) == "agrees" && bench.state(3) == "any" && bench.state(4) == "other" && bench.state(5) == "unreadable" && bench.state(6) == "changed" && bench.state(7) == "no-telemetry");
        CHECK(bench.programs->changedCount() == 2);

        // --- What the rows say: the table's rows, how much of another device is here, which file of two.
        const auto changes = bench.role("changes").toList();
        CHECK_SAID(changes.size() == bench.role("changeCount").toInt() && changes.first().toMap().value("path") == "motor/Current" && changes.first().toMap().value("what") == "gone",
                   QString::number(changes.size()));
        bool order = false;
        for (const auto& change : changes)
            order = order || (change.toMap().value("what") == "order" && change.toMap().value("was") == "Ki 2nd, Kd 3rd" && change.toMap().value("is") == "Ki 3rd, Kd 2nd" && change.toMap().value("weight") == "misleads");
        CHECK(order);
        CHECK(bench.role("name").toString() == "MotorService" && bench.role("folder").toString() == QDir::toNativeSeparators(bench.at("P/Service")));
        CHECK(bench.role("firmware").toString().isEmpty() && bench.role("only").toBool() && bench.role("canChange").toBool() && !bench.role("needsLine").toBool());
        CHECK_SAID(bench.role("common", 4).toInt() == 0 && bench.role("total", 4).toInt() == 4, bench.role("total", 4).toString());
        CHECK(bench.role("description", 6).toString() == QDir::toNativeSeparators("device/kitchen/descriptor.bin") && !bench.role("canChange", 6).toBool());
        // Whose it is, is known of the device that is seen with it.
        CHECK(bench.role("firmware", 2).toString() == "1.4.0" && bench.role("device", 2).toString() == "Motor drive");
        CHECK(bench.role("needsLine", 7).toBool() == false && bench.role("cmakeTarget").toString() == "motorservice");
        QDir(bench.at("P/Elsewhere")).rename(bench.at("P/Elsewhere"), bench.at("P/Old"));
        CHECK_SAID(otherwise(before, bench.at("P")).isEmpty(), otherwise(before, bench.at("P")).join(u' '));
    }
    {
        // --- Update, and its Undo, also after the client was closed: one file, and the very bytes.
        Bench bench;
        makeProgram(bench.at("P"), drive130().descriptor);
        write(bench.at("P/device/notes.txt"), "mine");
        const auto before = treeOf(bench.at("P"));
        const QStringList one{"device/descriptor.bin"};
        bench.source.setConnected(true, drive130());
        bench.programs->setActive(true);
        bench.add("P");
        CHECK(bench.state() == "agrees");
        bench.programs->update(0); // nothing to update
        bench.source.setConnected(true, drive140());
        CHECK(bench.becomes("changed") && bench.role("firmware").toString() == "1.3.0" && otherwise(before, bench.at("P")).isEmpty());
        bench.programs->update(0);
        CHECK(bench.role("busy").toBool());
        CHECK(bench.becomes("agrees") && bench.role("said").toString() == "updated" && bench.role("failed").toMap().isEmpty());
        CHECK_SAID(otherwise(before, bench.at("P")) == one && read(bench.at("P/device/descriptor.bin")) == drive140().descriptor, otherwise(before, bench.at("P")).join(u' '));
        CHECK(bench.role("firmware").toString() == "1.4.0" && bench.role("undoes").toString() == "update" && !bench.role("undoBlocked").toBool());
        // The next start: the list, who it is for and Undo are there; what was said is not.
        bench.programs = bench.window();
        CHECK(bench.programs->count() == 0);
        bench.programs->setActive(true);
        CHECK(bench.rest() && bench.programs->count() == 1 && bench.role("undoes").toString() == "update" && bench.role("said").toString().isEmpty() && bench.role("firmware").toString() == "1.4.0");
        bench.programs->undo(0);
        CHECK(bench.becomes("changed") && bench.role("said").toString() == "undone" && bench.role("firmware").toString() == "1.3.0" && bench.role("undoes").toString().isEmpty());
        CHECK(read(bench.at("P/device/descriptor.bin")) == drive130().descriptor && otherwise(before, bench.at("P")) == one);

        // --- Somebody else changed it since: Undo is refused and touches nothing.
        bench.programs->update(0);
        CHECK(bench.becomes("agrees"));
        write(bench.at("P/device/descriptor.bin"), pump().descriptor);
        const auto theirs = treeOf(bench.at("P"));
        bench.programs->undo(0); // before the window has seen it
        CHECK(bench.becomes("other") && bench.role("failed").toMap().value("state") == "changed-since" && bench.role("failed").toMap().value("what") == "undo");
        CHECK(bench.role("undoBlocked").toBool() && otherwise(theirs, bench.at("P")).isEmpty());

        // --- It cannot be written: said, and nothing is changed.
        write(bench.at("P/device/descriptor.bin"), drive130().descriptor);
        bench.programs->check();
        CHECK(bench.becomes("changed"));
        QFile file(bench.at("P/device/descriptor.bin"));
        CHECK(file.setPermissions(QFileDevice::ReadOwner | QFileDevice::ReadUser));
        const auto held = treeOf(bench.at("P"));
        bench.programs->update(0);
        CHECK(bench.rest() && bench.state() == "changed");
        CHECK_SAID(bench.role("failed").toMap().value("state") == "read-only" && bench.role("said").toString().isEmpty(), bench.role("failed").toMap().value("state").toString());
        CHECK(otherwise(held, bench.at("P")).isEmpty());
        CHECK(file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadUser | QFileDevice::WriteUser));
        bench.programs->update(0);
        CHECK(bench.becomes("agrees") && bench.role("failed").toMap().isEmpty());
    }
    {
        // --- Works with: to any and back, to only one and back.
        Bench bench;
        makeProgram(bench.at("P"), drive130().descriptor);
        const auto before = treeOf(bench.at("P"));
        bench.programs->setActive(true);
        bench.add("P");
        bench.programs->changeFirmware(0, true); // as it is
        CHECK(!bench.role("busy").toBool());
        bench.programs->changeFirmware(0, false);
        CHECK(bench.becomes("any") && bench.role("said").toString() == "works-with-any" && bench.role("undoes").toString() == "any");
        CHECK(otherwise(before, bench.at("P")) == QStringList("-device/descriptor.bin"));
        // To only one it needs a device.
        CHECK(!bench.role("canChange").toBool());
        bench.programs->undo(0);
        CHECK(bench.becomes("not-connected") && read(bench.at("P/device/descriptor.bin")) == drive130().descriptor && bench.role("only").toBool());

        makeProgram(bench.at("Q"));
        const auto without = treeOf(bench.at("Q"));
        bench.source.setConnected(true, drive140());
        bench.add("Q");
        CHECK(bench.state() == "any" && bench.role("canChange").toBool());
        bench.programs->changeFirmware(0, true);
        CHECK(bench.becomes("agrees") && bench.role("said").toString() == "works-with-only" && otherwise(without, bench.at("Q")) == QStringList("+device/descriptor.bin"));
        bench.programs->undo(0);
        CHECK(bench.becomes("any") && otherwise(without, bench.at("Q")).isEmpty() && !QFileInfo::exists(bench.at("Q/device")));
    }
    // --- A change that was refused leaves the Undo of the one before it, with a file for its bytes and without one.
    for (const bool kept : {true, false}) {
        Bench bench;
        if (!kept)
            bench.memory = ProgramMemory();
        makeProgram(bench.at("P"), drive130().descriptor);
        const auto file = bench.at("P/device/descriptor.bin");
        const auto writable = [&](bool on) {
            const QFileDevice::Permissions may = on ? QFileDevice::WriteOwner | QFileDevice::WriteUser : QFileDevice::Permissions();
            return QFile(file).setPermissions(QFileDevice::ReadOwner | QFileDevice::ReadUser | may);
        };
        const auto backups = [&] { return QDir(bench.memory.folder()).entryList({"*.bin"}, QDir::Files); };
        bench.source.setConnected(true, drive140());
        bench.programs->setActive(true);
        bench.add("P");
        CHECK(bench.becomes("changed"));
        bench.programs->update(0);
        CHECK(bench.becomes("agrees") && bench.role("undoes").toString() == "update");
        bench.source.setConnected(true, drive130());
        CHECK(bench.becomes("changed") && writable(false));
        bench.programs->update(0);
        CHECK(bench.rest() && bench.role("failed").toMap().value("state") == "read-only" && bench.role("undoes").toString() == "update" && !bench.role("undoBlocked").toBool());
        bench.programs->changeFirmware(0, false);
        CHECK(bench.rest() && bench.role("failed").toMap().value("state") == "read-only" && bench.role("undoes").toString() == "update");
        CHECK(writable(true));
        if (kept) {
            CHECK_SAID(backups().size() == 1, backups().join(u' '));
            // At the next start too.
            bench.programs = bench.window();
            bench.programs->setActive(true);
            CHECK(bench.rest());
        }
        bench.programs->undo(0);
        CHECK_SAID(bench.rest() && bench.role("said").toString() == "undone" && read(file) == drive130().descriptor, bench.role("failed").toMap().value("state").toString());
        // Nothing is kept that nobody needs: after Undo, and after the program was taken off.
        bench.source.setConnected(true, drive140());
        CHECK(!kept || (bench.becomes("changed") && backups().isEmpty()));
        bench.programs->update(0);
        CHECK(bench.becomes("agrees") && (!kept || backups().size() == 1));
        bench.programs->remove(0);
        CHECK(!kept || backups().isEmpty());
    }
    {
        // --- Update pressed before the list has looked at the device that is there now.
        Bench bench;
        makeProgram(bench.at("P"), drive130().descriptor);
        const auto before = treeOf(bench.at("P"));
        bench.source.setConnected(true, drive140());
        bench.programs->setActive(true);
        bench.add("P");
        CHECK(bench.becomes("changed"));
        bench.source.setConnected(true, pump());
        CHECK(bench.state() == "changed");
        bench.programs->update(0);
        CHECK(bench.becomes("other") && bench.role("said").toString().isEmpty() && otherwise(before, bench.at("P")).isEmpty());
        CHECK_SAID(bench.role("failed").toMap().value("state") == "other-device" && bench.role("failed").toMap().value("what") == "update", bench.role("failed").toMap().value("state").toString());
        CHECK(bench.role("undoes").toString().isEmpty());
        // The firmware it was made for is back: there is nothing to do, and nothing is done or said.
        bench.source.setConnected(true, drive140());
        CHECK(bench.becomes("changed") && bench.role("failed").toMap().isEmpty());
        bench.source.setConnected(true, drive130());
        bench.programs->update(0);
        CHECK(bench.becomes("agrees") && bench.role("said").toString().isEmpty() && bench.role("failed").toMap().isEmpty() && bench.role("undoes").toString().isEmpty() && otherwise(before, bench.at("P")).isEmpty());
        // Somebody took its description away meanwhile: it is for any firmware now, and stays so.
        bench.source.setConnected(true, drive140());
        CHECK(bench.becomes("changed") && QFile::remove(bench.at("P/device/descriptor.bin")));
        bench.programs->update(0);
        CHECK(bench.becomes("any") && bench.role("failed").toMap().value("state") == "changed-since" && !QFileInfo::exists(bench.at("P/device/descriptor.bin")));
    }
    {
        // --- Change it looks as well: what somebody has done since the row was drawn is not undone by the way.
        Bench bench;
        makeProgram(bench.at("P"));
        bench.source.setConnected(true, drive140());
        bench.programs->setActive(true);
        bench.add("P");
        CHECK(bench.state() == "any" && bench.role("canChange").toBool());
        write(bench.at("P/device/descriptor.bin"), pump().descriptor);
        const auto theirs = treeOf(bench.at("P"));
        bench.programs->changeFirmware(0, true);
        CHECK(bench.rest() && otherwise(theirs, bench.at("P")).isEmpty() && bench.role("undoes").toString().isEmpty());
        CHECK_SAID(bench.role("failed").toMap().value("state") == "changed-since" && bench.role("failed").toMap().value("what") == "change", bench.role("said").toString());
        CHECK(bench.state() == "other" && bench.role("only").toBool());
        // It has two devices by now: which one it is for is no longer to be said here.
        write(bench.at("P/device/pump/descriptor.bin"), pump().descriptor);
        const auto two = treeOf(bench.at("P"));
        bench.programs->changeFirmware(0, false);
        CHECK(bench.rest() && otherwise(two, bench.at("P")).isEmpty() && bench.role("failed").toMap().value("state") == "changed-since" && !bench.role("canChange").toBool());
        // Its descriptions are gone meanwhile: it works with any firmware already.
        CHECK(QDir(bench.at("P/device/pump")).removeRecursively());
        bench.programs->check();
        CHECK(await([&] { return bench.role("canChange").toBool(); }) && QFile::remove(bench.at("P/device/descriptor.bin")));
        bench.programs->changeFirmware(0, false);
        CHECK(bench.becomes("any") && bench.role("failed").toMap().value("state") == "changed-since" && bench.role("undoes").toString().isEmpty());
    }
    {
        // --- Found elsewhere while a change has not answered: the row is free for the new place, and what answers later is of the old one.
        Bench bench;
        makeProgram(bench.at("P"), drive130().descriptor);
        makeProgram(bench.at("Moved"), drive130().descriptor);
        QFile::remove(bench.at("P/CMakeUserPresets.json"));
        auto gate = std::make_shared<Gate>();
        bench.programs = std::make_unique<OwnPrograms>(&bench.source, &bench.needs, &bench.memory, nullptr, [gate](const QString&, const QStringList&) {
            gate->pass();
            return ProgramAnswer{"refused", {}, {}};
        });
        bench.needs.lookAgain();
        CHECK(await([&] { return bench.needs.complete(); }));
        bench.source.setConnected(true, drive140());
        bench.programs->setActive(true);
        bench.add("P");
        bench.programs->createPresets(0);
        CHECK(await([&] { return gate->count() == 1; }) && bench.role("busy").toBool());
        bench.programs->find(0, url(bench.at("Moved")));
        CHECK(await([&] { return bench.role("folder").toString() == QDir::toNativeSeparators(bench.at("Moved")) && bench.state() == "changed"; }) && !bench.role("busy").toBool());
        bench.programs->update(0);
        CHECK(bench.becomes("agrees") && read(bench.at("Moved/device/descriptor.bin")) == drive140().descriptor && bench.role("said").toString() == "updated");
        gate->open.release(1);
        turn(300);
        CHECK(bench.state() == "agrees" && !bench.role("busy").toBool() && bench.role("said").toString() == "updated" && bench.role("failed").toMap().isEmpty() && bench.role("undoes").toString() == "update");
    }
    {
        // --- Another window has found the program elsewhere while a look at the old place had not answered: the look asked
        // for then is at the new one, and does not wait until this window comes to the front.
        Bench bench;
        makeProgram(bench.at("P"), drive130().descriptor);
        bench.source.setConnected(true, drive140());
        bench.programs->setActive(true);
        bench.add("P");
        CHECK(QDir().rename(bench.at("P"), bench.at("Moved")));
        bench.programs->check();
        CHECK(bench.becomes("gone"));
        bench.programs->check(); // this look has not answered
        bench.memory.change([&](QJsonObject& all) {
            auto list = all.value("programs").toArray();
            auto one = list.at(0).toObject();
            one.insert("folder", bench.at("Moved"));
            list[0] = one;
            all.insert("programs", list);
        });
        bench.programs->check(); // so this one waits for it
        CHECK_SAID(bench.role("folder").toString() == QDir::toNativeSeparators(bench.at("Moved")) && await([&] { return bench.state() == "changed"; }), bench.state());
    }
    {
        // --- To any firmware and back where the folder device has gone meanwhile, as with git; not where the program has.
        Bench bench;
        makeProgram(bench.at("P"), drive130().descriptor);
        const auto before = treeOf(bench.at("P"));
        bench.programs->setActive(true);
        bench.add("P");
        bench.programs->changeFirmware(0, false);
        CHECK(bench.becomes("any") && QDir().rmdir(bench.at("P/device")));
        bench.programs->undo(0);
        CHECK_SAID(bench.becomes("not-connected") && bench.role("said").toString() == "undone" && otherwise(before, bench.at("P")).size() <= 1, bench.role("failed").toMap().value("state").toString());
        CHECK(read(bench.at("P/device/descriptor.bin")) == drive130().descriptor);
        bench.programs->changeFirmware(0, false);
        CHECK(bench.becomes("any"));
        CHECK(QDir(bench.at("P")).removeRecursively());
        bench.programs->undo(0);
        CHECK(bench.becomes("gone") && bench.role("failed").toMap().value("state") == "gone" && !QFileInfo::exists(bench.at("P")) && bench.role("undoes").toString() == "any");
    }
    {
        // --- One from git: the folders of this computer, through the script.
        Bench bench;
        makeProgram(bench.at("P"), drive130().descriptor);
        QFile::remove(bench.at("P/CMakeUserPresets.json"));
        const auto before = treeOf(bench.at("P"));
        bench.programs->setActive(true);
        bench.add("P");
        CHECK(bench.role("needsPresets").toBool());
        bench.programs->createPresets(0); // before it is known where Qt is
        CHECK(!bench.role("busy").toBool());
        bench.needs.lookAgain();
        CHECK(await([&] { return bench.needs.complete(); }));
        *bench.answers = {"already-there", {{"folder", "x"}}, "words"};
        bench.programs->createPresets(0);
        CHECK(bench.rest() && bench.role("failed").toMap().value("state") == "already-there" && bench.role("failed").toMap().value("what") == "presets");
        *bench.answers = {"created", {}, {}};
        bench.programs->createPresets(0);
        CHECK(bench.rest() && bench.role("said").toString() == "presets-created" && !bench.role("needsPresets").toBool() && bench.role("failed").toMap().isEmpty());
        CHECK_SAID(bench.asked->last() == QStringList({"--here=" + QDir::toNativeSeparators(bench.at("P"))}) + bench.needs.libraryOptions(), bench.asked->last().join(u' '));
        CHECK(otherwise(before, bench.at("P")) == QStringList("+CMakeUserPresets.json"));
        // One that says itself where they are needs none; one without a line about the device is told.
        makeProgram(bench.at("R"));
        QFile::remove(bench.at("R/CMakeUserPresets.json"));
        write(bench.at("R/CMakeLists.txt"), "project(Rig)\nlist(APPEND CMAKE_PREFIX_PATH \"C:/Telemetry/sdk\")\nfind_package(TelemetryUX 1.8)\nqt_add_executable(rig main.cpp)\n");
        bench.add("R");
        CHECK(!bench.role("needsPresets").toBool() && bench.role("needsLine").toBool() && bench.role("cmakeTarget").toString() == "rig" && bench.role("name").toString() == "Rig");
    }
    {
        // --- The list: added twice, none, gone; found again with its Undo; taken off; two windows.
        Bench bench;
        makeProgram(bench.at("P"), drive130().descriptor);
        write(bench.at("Notes/a.txt"), "x");
        bench.source.setConnected(true, drive140());
        bench.programs->setActive(true);
        bench.add("P");
        CHECK(bench.programs->answer().value("state") == "added");
        bench.add("P");
        CHECK(bench.programs->answer().value("state") == "there-already" && bench.programs->answer().value("row") == 0 && bench.programs->count() == 1);
        bench.add("Notes");
        CHECK(bench.programs->answer().value("state") == "not-a-program" && bench.programs->answer().value("folder") == QDir::toNativeSeparators(bench.at("Notes")));
        bench.add("Nothing");
        CHECK(bench.programs->answer().value("state") == "gone" && bench.programs->count() == 1);
        bench.programs->update(0);
        CHECK(bench.becomes("agrees"));
        CHECK(QDir().rename(bench.at("P"), bench.at("Moved")));
        bench.programs->check();
        CHECK(bench.becomes("gone") && bench.role("name").toString() == "MotorService");
        bench.programs->find(0, url(bench.at("Notes")));
        CHECK(bench.rest() && bench.programs->answer().value("state") == "not-a-program" && bench.state() == "gone");
        bench.programs->find(0, url(bench.at("Moved")));
        CHECK(bench.becomes("agrees") && bench.programs->answer().value("state") == "moved" && bench.role("undoes").toString() == "update");
        bench.programs->undo(0);
        CHECK(bench.becomes("changed") && read(bench.at("Moved/device/descriptor.bin")) == drive130().descriptor);

        auto other = bench.window();
        makeProgram(bench.at("Second"));
        other->setActive(true);
        other->addCreated(bench.at("Second"), "Second", {}, {});
        CHECK(other->count() == 2 && other->get(0).value("name").toString() == "Second");
        bench.programs->check();
        CHECK(bench.rest() && bench.programs->count() == 2 && bench.programs->rowOf(QDir::toNativeSeparators(bench.at("Second"))) == 0);
        bench.programs->remove(1);
        CHECK(QFileInfo::exists(bench.at("Moved/CMakeLists.txt")) && bench.programs->count() == 1);
        other->check();
        CHECK(other->count() == 1);
        turn(100);

        // --- A program just made, for one firmware: whose it is, is known at once.
        makeProgram(bench.at("Made"), drive140().descriptor);
        bench.programs->addCreated(QDir::toNativeSeparators(bench.at("Made")), "Made", "Motor drive", "1.4.0");
        CHECK(bench.rest() && bench.state() == "agrees" && bench.role("firmware").toString() == "1.4.0" && bench.programs->count() == 2);
        bench.source.setConnected(false, {});
        CHECK(bench.becomes("not-connected") && bench.role("firmware").toString() == "1.4.0" && bench.role("device").toString() == "Motor drive");
    }
#ifdef Q_OS_WIN
    {
        // --- A computer that does not answer: the window's thread is not held, the others are looked at.
        Bench bench;
        makeProgram(bench.at("P"), drive130().descriptor);
        bench.programs->setActive(true);
        bench.add("P");
        // An address that is nobody's (RFC 5737): Windows looks for it for many seconds.
        QElapsedTimer clock;
        clock.start();
        bench.programs->addCreated("\\\\192.0.2.1\\share\\Pump", "Pump", {}, {});
        bench.programs->check();
        CHECK_SAID(clock.elapsed() < 200, QString::number(clock.elapsed()));
        CHECK(bench.role("name").toString() == "Pump" && bench.state() == "checking" && bench.state(1) == "not-connected");
        const bool slow = await([&] { return bench.role("slow").toBool() || bench.state() != "checking"; }, 5000);
        CHECK(slow);
        bench.source.setConnected(true, drive140());
        CHECK(await([&] { return bench.state(1) == "changed"; }, 3000));
        bench.programs->update(1);
        CHECK(await([&] { return bench.state(1) == "agrees"; }, 3000));
        clock.restart();
        bench.programs->remove(0);
        CHECK(clock.elapsed() < 200 && bench.programs->count() == 1);
    }
#endif
}
} // namespace program_checks
