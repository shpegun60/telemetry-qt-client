// A write to the device in this window: the question before it and after one that did not end well, one at a time, each about its own file; what becomes of it
// when the connection ends, the changes are locked or another project is opened; and that nothing else begins a write. MIT.
#include "WriteQuestions.hpp"
#include "AskedWrite.hpp"
#include "App.hpp"
#include "DemoDevice.hpp"
#include "Device.hpp"
#include <Telemetry/UX/DeviceBytes.hpp>
#include <Telemetry/UX/DeviceFileTransfers.hpp>
#include <Telemetry/UX/DeviceFilesModel.hpp>
#include <Telemetry/UX/FileContent.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QThread>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <cstdio>
#include <functional>

namespace {
namespace ux = telemetry::ux;
using Outcome = ux::DeviceFileTransfers::Outcome;
using State = ux::DeviceFileTransfers::State;

bool await(const std::function<bool()>& ready, int limitMs = 20000)
{
    QElapsedTimer clock;
    clock.start();
    while (!ready() && clock.elapsed() < limitMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
    return ready();
}
void settle(int milliseconds = 100)
{
    (void)await([] { return false; }, milliseconds);
}
QVariant evaluate(QObject* object, const QString& text)
{
    QQmlExpression code(qmlContext(object), object, text);
    return code.evaluate();
}
QByteArray read(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

const auto lockedWords = QStringLiteral("Not to be written now: changes to the device are locked, press Read-only in the header to allow them.");
} // namespace

bool runWriteQuestionsCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool ok, const char* message, const QString& seen = {}) {
        std::printf("write questions %s %u: %s\n", ok ? "PASS" : "FAIL", ++checks, message);
        if (!ok) {
            ++failed;
            if (!seen.isEmpty())
                std::printf("    seen: %s\n", qPrintable(seen));
        }
        return ok;
    };
    const auto finish = [&] {
        std::printf("write questions checks=%u failed=%u\n", checks, failed);
        return failed == 0;
    };
    window.show();
    settle();

    // With a device: both files changed on it, and only the one answered is written.
    auto* root = app.root();
    auto& connection = app.connection();
    auto& files = app.deviceFiles();
    auto& transfers = app.fileTransfers();
    demo::DemoDevice peer;
    demo::DemoDevice::Options options;
    options.paused = true;
    options.deviceId = QStringLiteral("WRITE-QUESTIONS");
    QVariant opened;
    QMetaObject::invokeMethod(root, "activateProject", Q_RETURN_ARG(QVariant, opened),
                              Q_ARG(QVariant, QDir(folder).filePath(QStringLiteral("Q/Q.tproj"))), Q_ARG(QVariant, true));
    if (!check(opened.toBool() && await([&] { return app.project().active() && !root->property("projectChanging").toBool(); }) &&
                   peer.start(options) && connection.connectTcpReference(QStringLiteral("127.0.0.1"), peer.port()) &&
                   await([&] {
                       return connection.ready() && !connection.busy() && files.available() && !files.loading() &&
                              connection.identityState() == telemetry::integration::qt::ConnectionSession::IdentityState::Known;
                   }),
               "a project and a device with files"))
        return finish();
    evaluate(root, QStringLiteral("workspaceActions.allowChangesAction.trigger()"));
    QVariant folderNow;
    QMetaObject::invokeMethod(root, "deviceFolder", Q_RETURN_ARG(QVariant, folderNow));
    const auto deviceFolder = folderNow.toString();
    struct Copy {
        QString path, local, label;
        QByteArray device, bytes;
    };
    // A copy one byte other than the device's, whose record says the device's
    // file was something else when it was read: it changed behind the copy.
    const auto prepare = [&](const QString& path, const QTime& readAt) {
        Copy copy{path, transfers.localPathFor(deviceFolder, path), {}, {}, {}};
        const auto listed = files.fileAt(files.indexOfPath(path));
        QMetaObject::invokeMethod(root, "openDeviceFile", Q_ARG(QVariant, QVariant(listed)));
        auto* content = await([&] {
            auto* made = app.openFiles().contentFor(copy.local);
            return made && made->loaded() && transfers.activeCount() == 0;
        }) ? app.openFiles().contentFor(copy.local) : nullptr;
        if (!content)
            return copy;
        copy.device = read(copy.local);
        content->setEditing(true);
        (void)content->overwrite(0, QByteArray("Z"));
        (void)content->save();
        copy.bytes = read(copy.local);
        auto other = copy.device;
        other[1] = char(other[1] ^ 0x20);
        (void)ux::DeviceBytes::keepBytes(deviceFolder, copy.local, path, other, QDateTime(QDate::currentDate(), readAt));
        content->refreshReference();
        copy.label = content->referenceLabel();
        return copy;
    };
    const auto capture = prepare(QStringLiteral("/data/capture.bin"), QTime(10, 0));
    const auto settings = prepare(QStringLiteral("/config/settings.csv"), QTime(11, 30));
    if (!check(!capture.device.isEmpty() && capture.bytes != capture.device && !settings.device.isEmpty() &&
                   settings.bytes != settings.device && capture.label != settings.label && !settings.label.isEmpty(),
               "two copies, each other than the device's file, which is other than their record", capture.label + settings.label))
        return finish();
    const AskedWrite asks(app, root);
    // Asked about first, each, in the order they were ordered.
    const auto orders = [&](const Copy& copy) { return app.files().write(copy.path, copy.local); };
    check(orders(capture) && orders(settings) && asks.comes() && asks.title().startsWith(QStringLiteral("Write your copy of capture.bin to ")), "two writes are ordered: the first is asked about", asks.shown());
    settle(300);
    check(transfers.activeCount() == 0 && asks.open() == 1, "nothing goes before an answer, and there is one question");
    check(asks.text("filesQuestionWords").contains(QStringLiteral("as it was read at 10:00")) && asks.text("filesQuestionWords").contains(QStringLiteral("as /data/capture.bin")), "by its own file, and its own reading", asks.shown());
    // The device has another one than it was read from: nothing was written, and that is asked.
    check(asks.press("filesQuestionWrite") && asks.comes() && asks.title().startsWith(QStringLiteral("Write your copy of settings.csv to ")) && asks.text("filesQuestionWords").contains(QStringLiteral("as it was read at 11:30")),
          "then the second, while the device's file is read for the first", asks.shown());
    check(asks.press("filesQuestionWrite") && asks.comes("changed"), "the device has another file by now: that is asked when the second has its answer", asks.shown());
    check(asks.shown().startsWith(QStringLiteral("The device's capture.bin has changed / It is another one than your copy was read from at 10:00")) && asks.shown().endsWith(QStringLiteral(" > Open the device's file, Write anyway, Cancel")), "of the first one first", asks.shown());
    const auto outcomeOf = [&](const Copy& copy) {
        for (int row = transfers.rowCount() - 1; row >= 0; --row)
            if (transfers.localFileAt(row) == copy.local && transfers.outcomeAt(row) != 0)
                return Outcome(transfers.outcomeAt(row));
        return Outcome::None;
    };
    check(asks.press("filesQuestionWrite") && await([&] { return outcomeOf(capture) == Outcome::Checked; }, 30000) && outcomeOf(settings) == Outcome::Changed, "Write anyway wrote it, and not the other");
    check(asks.comes("changed") && asks.shown().startsWith(QStringLiteral("The device's settings.csv has changed / It is another one than your copy was read from at 11:30")), "the second file's question follows", asks.shown());
    // What the device holds, read from it again.
    const auto held = [&](const Copy& copy) {
        const auto listed = files.fileAt(files.indexOfPath(copy.path));
        const auto to = QDir(folder).filePath(QStringLiteral("held.bin"));
        QFile::remove(to);
        const auto row = transfers.download(copy.path, listed.value(QStringLiteral("fileIndex")).toInt(),
                                            listed.value(QStringLiteral("size")).toULongLong(), to);
        (void)await([&] { return transfers.activeCount() == 0; });
        return row >= 0 ? read(to) : QByteArray{};
    };
    check(held(capture) == capture.bytes && held(settings) == settings.device,
          "the device holds the first copy and its own version of the second");
    // The device goes away with the question on the screen: it goes with it, for nothing can be answered any more; what there is to say stays among the problems.
    connection.disconnect();
    settle(300);
    auto& problems = app.problems();
    const auto said = [&] {
        QStringList out;
        for (int row = 0; row < problems.rowCount(); ++row)
            if (problems.index(row, 0).data(ux::ProblemsModel::KeyRole).toString().startsWith(QStringLiteral("transfer:")))
                out += problems.index(row, 0).data(ux::ProblemsModel::TextRole).toString();
        return out;
    };
    check(!asks.dialog() && app.files().question().isEmpty() && said().size() == 1 && said()[0].startsWith(QStringLiteral("settings.csv: Not written: the device's file changed after it was read at 11:30")),
          "the connection ended: no question is left, and the problem says what there is to know", said().join(QStringLiteral(" | ")));

    // Read-only, whatever way a write came: only what is being written already at that moment reaches the device.
    const auto lock = [&](bool on) { app.device().setAllowMutations(!on); };
    const auto role = [&](int row, int which) { return transfers.data(transfers.index(row), which); };
    const auto step = [&](int row) { return ux::DeviceFileTransfers::Step(role(row, ux::DeviceFileTransfers::StepRole).toInt()); };
    const auto words = [&](int row) { return role(row, ux::DeviceFileTransfers::ResultRole).toString(); };
    const auto lockedRow = QStringLiteral("Not written: changes to the device were locked");
    int row = -1;
    // An earlier row of the same file gives way to the one that has ended: that one is where it is then.
    const auto idle = [&] {
        const auto its = transfers.idAt(row);
        const bool is = await([&] { return transfers.activeCount() == 0; }, 30000);
        settle(30);
        row = transfers.rowOfId(its);
        return is;
    };
    const auto connects = [&] {
        return connection.connectTcpReference(QStringLiteral("127.0.0.1"), peer.port()) &&
               await([&] { return connection.ready() && !connection.busy() && files.available() && !files.loading() &&
                                  connection.identityState() == telemetry::integration::qt::ConnectionSession::IdentityState::Known; });
    };
    // The copy with its first byte so, and a record of what the device has now: nothing but the lock is in the way.
    const auto edit = [&](Copy& copy, char first) {
        auto* content = app.openFiles().contentFor(copy.local);
        const auto device = held(copy);
        (void)ux::DeviceBytes::keepBytes(deviceFolder, copy.local, copy.path, device, QDateTime::currentDateTime());
        content->setEditing(true);
        (void)content->overwrite(0, QByteArray(1, first));
        (void)content->save();
        content->refreshReference();
        copy.bytes = read(copy.local);
        copy.device = device;
        return copy.bytes != copy.device && content->referenceDiffers() == 1;
    };
    auto big = capture, small = settings;
    check(connects() && edit(big, 'B') && edit(small, 'S'), "the device again, and two copies that differ from it");
    // Ordered and answered at once: nothing is processed in between.
    const auto begins = [&](const Copy& copy) {
        auto& library = app.files();
        const bool went = library.write(copy.path, copy.local) && library.question().value(QStringLiteral("what")) == QStringLiteral("write") &&
                          library.answer(library.question().value(QStringLiteral("number")).toInt(), ux::TelemetryFiles::Write);
        if (!went)
            std::printf("    not begun: %s\n", qPrintable(library.problem()));
        return transfers.rowCount() - 1;
    };
    lock(false);
    const auto listed = files.fileAt(files.indexOfPath(big.path));
    (void)transfers.download(big.path, listed.value(QStringLiteral("fileIndex")).toInt(), listed.value(QStringLiteral("size")).toULongLong(), QDir(folder).filePath(QStringLiteral("aside.bin")));
    row = begins(small);
    check(transfers.stateAt(row) == int(State::Waiting), "a write waits behind a download");
    lock(true);
    (void)idle();
    check(transfers.stateAt(row) == int(State::Cancelled) && words(row) == lockedRow, "locked: it is not written, and its row says why", QStringLiteral("state %1, %2").arg(transfers.stateAt(row)).arg(words(row)));
    check(held(small) == small.device, "the device has what it had");
    settle();
    check(asks.shown().isEmpty(), "no question comes after it", asks.shown());

    lock(false);
    row = begins(big);
    check(transfers.stateAt(row) == int(State::Writing) && step(row) == ux::DeviceFileTransfers::Step::Check, "another still reads the device's file to compare");
    lock(true);
    (void)idle();
    check(transfers.stateAt(row) == int(State::Cancelled) && words(row) == lockedRow && held(big) == big.device, "locked: nothing of it is written", words(row));

    lock(false);
    row = begins(big);
    check(await([&] { return step(row) == ux::DeviceFileTransfers::Step::Write && role(row, ux::DeviceFileTransfers::ReceivedRole).toULongLong() > 0; }), "one is being written");
    lock(true);
    (void)idle();
    check(transfers.stateAt(row) == int(State::Written) && transfers.outcomeAt(row) == int(Outcome::Checked) && held(big) == big.bytes,
          "locked: it is written to its end, not left part old, part new", words(row));

    // Asked for while it is locked: by the window, by a call, and past both.
    const int rows = transfers.rowCount();
    const auto inFront = [&](const Copy& copy) {
        evaluate(root, QStringLiteral("viewerDock.showFile('%1')").arg(copy.local));
        return await([&] { return evaluate(root, QStringLiteral("frontViewer ? frontViewer.content.localFile : ''")).toString() == copy.local; });
    };
    const auto why = [&] { return evaluate(root, QStringLiteral("whyNotWrite(frontViewer)")).toString(); };
    check(inFront(small) && why() == QStringLiteral("Read-only: press Read-only in the header to allow changes"), "the window's own button is grey while changes are locked, and says the way", why());
    evaluate(root, QStringLiteral("writeToDevice()"));
    settle();
    check(!app.files().write(small.path, small.local) && app.files().problem() == QStringLiteral("settings.csv was not written: changes to the device are locked, press Read-only in the header to allow them."),
          "and so does the library to whoever asks it", app.files().problem());
    check(transfers.rowCount() == rows && app.files().question().isEmpty(), "nothing is asked and nothing goes");
    // Locked while it is asked: the button is grey and the way is said; unlocked, it is there again.
    lock(false);
    evaluate(root, QStringLiteral("writeToDevice()"));
    check(asks.comes() && asks.shown().endsWith(QStringLiteral(" > Write to the device, Cancel")), "the window's button asks", asks.shown());
    lock(true);
    settle();
    check(asks.text("filesQuestionOver") == lockedWords && asks.shown().endsWith(QStringLiteral(" > (Write to the device), Cancel")), "locked while it is asked: nothing can be pressed but Cancel", asks.shown());
    (void)app.files().answer(app.files().question().value(QStringLiteral("number")).toInt(), ux::TelemetryFiles::Write);
    settle();
    check(transfers.rowCount() == rows && held(small) == small.device, "answered past the window all the same, nothing goes");
    lock(false);
    evaluate(root, QStringLiteral("writeToDevice()"));
    check(asks.comes() && asks.press("filesQuestionCancel") && transfers.rowCount() > rows - 1 && !asks.dialog(), "allowed again, it is asked again, and Cancel is no answer");
    lock(true);
    const auto item = files.fileAt(files.indexOfPath(small.path));
    row = transfers.upload(small.path, item.value(QStringLiteral("fileIndex")).toInt(), small.local, deviceFolder, true);
    (void)idle();
    check(words(row) == lockedRow && !transfers.retry(row, true) && held(small) == small.device, "neither past the window's own question", words(row));

    // The name is a file of the device too.
    lock(false);
    evaluate(root, QStringLiteral("renameDevice.open()"));
    auto* rename = root->findChild<QObject*>(QStringLiteral("renameDeviceDialog"));
    if (auto* name = root->findChild<QObject*>(QStringLiteral("renameDeviceName")))
        name->setProperty("text", QStringLiteral("Another name"));
    settle();
    const bool could = rename && rename->property("canRename").toBool();
    lock(true);
    settle();
    check(could && !rename->property("canRename").toBool() && rename->property("problem").toString() == QStringLiteral("changes to the device are locked"),
          "nor is it renamed", rename ? rename->property("problem").toString() : QString());
    if (rename)
        QMetaObject::invokeMethod(rename, "close");
    settle();

    // Allowed again, it is written from its tab.
    lock(false);
    row = begins(small);
    (void)idle();
    check(transfers.stateAt(row) == int(State::Written) && held(small) == small.bytes, "allowed again, it is written", words(row));

    // A device that has no room for it, and one that does not take it just now: each in its own words, with the way on that every write has.
    const auto startsAgain = [&](emulator::FileAnswer answer) {
        connection.disconnect();
        (void)await([&] { return !connection.ready(); });
        peer.stop();
        options.files = answer;
        return peer.start(options) && connects();
    };
    const auto waysOn = [&](const Copy& copy) {
        QStringList out;
        for (const auto& way : app.files().troubleOf(copy.local).value(QStringLiteral("ways")).toList())
            out << way.toMap().value(QStringLiteral("text")).toString();
        return out.join(QStringLiteral(", "));
    };
    // To its end. Its row comes once what the device had is on the disk, and that may still be busy with the large one.
    const auto writes = [&](const Copy& copy) {
        const auto last = [&] { return transfers.rowCount() > 0 ? transfers.idAt(transfers.rowCount() - 1) : QString(); };
        const auto before = last();
        (void)begins(copy);
        (void)await([&] { return last() != before; });
        row = transfers.rowCount() - 1;
        (void)idle();
    };
    check(startsAgain(emulator::FileAnswer::NoRoom) && edit(big, 'N') && edit(small, 'N'), "a device with room for 16 KiB, and two copies");
    lock(false);
    writes(big);
    check(transfers.stateAt(row) == int(State::Failed) && words(row).startsWith(QStringLiteral("Writing stopped at ")) &&
              words(row).contains(QStringLiteral(": there is no room on the device for the rest. The device's capture.bin may now be part old, part new")) &&
              waysOn(big).startsWith(QStringLiteral("Write again")),
          "the large one stops where the room ends", words(row) + QStringLiteral(" > ") + waysOn(big));
    check(asks.comes("partial") && asks.shown().contains(QStringLiteral("there is no room on the device")) && asks.press("filesQuestionCancel"), "and it is asked what is to be done, with the reason", asks.shown());
    writes(small);
    check(transfers.stateAt(row) == int(State::Written) && held(small) == small.bytes, "the small one fits", words(row));
    check(startsAgain(emulator::FileAnswer::Busy) && edit(small, 'Y'), "a device that writes its file itself just then");
    lock(false);
    writes(small);
    check(transfers.stateAt(row) == int(State::Failed) && words(row) == QStringLiteral("Not written: the device cannot do it just now, try again in a moment") &&
              waysOn(small).startsWith(QStringLiteral("Write again")) && held(small) == small.device,
          "not now, and that it can be tried again", words(row) + QStringLiteral(" > ") + waysOn(small));
    settle(5200);
    writes(small);
    check(transfers.stateAt(row) == int(State::Written) && held(small) == small.bytes, "a moment later the same is taken", words(row));
    check(startsAgain(emulator::FileAnswer::Takes) && edit(big, 'M'), "the device as it was");
    lock(false);
    writes(big);
    check(transfers.stateAt(row) == int(State::Written) && held(big) == big.bytes && said().isEmpty(), "and nothing is left to be said", words(row) + QStringLiteral(" | ") + said().join(QStringLiteral(" | ")));

    // Stopped part way, and then another project is opened: the copy stays in its own, and what the device had can go back from there.
    check(connects() && edit(big, 'D'), "the large file once more, and a copy that differs from it");
    lock(false);
    const auto before = big.device;
    row = begins(big);
    {
        QObject context;
        bool dropped = false;
        QObject::connect(&connection, &telemetry::integration::qt::ConnectionSession::progressed, &context, [&] {
            if (dropped || step(row) != ux::DeviceFileTransfers::Step::Write || role(row, ux::DeviceFileTransfers::ReceivedRole).toULongLong() == 0)
                return;
            dropped = true;
            QMetaObject::invokeMethod(&connection, [&] { connection.disconnect(); }, Qt::QueuedConnection);
        });
        check(await([&] { return dropped && transfers.activeCount() == 0; }), "the connection ends in the middle of it");
    }
    settle();
    check(!asks.dialog() && said().size() == 1 && said()[0].startsWith(QStringLiteral("capture.bin: Writing stopped at ")), "that stays among the problems", said().join(QStringLiteral(" | ")));
    const auto key = QStringLiteral("transfer:") + transfers.idAt(row);
    const auto id = transfers.idAt(row);
    // A way on that is pressed ends in a question, in something that begins, or in a sentence where a person looks: at the foot of the window, and in the Log.
    const auto foot = [&] {
        auto* passing = root->findChild<QQuickItem*>(QStringLiteral("statusPassing"));
        return passing && passing->isVisible() ? passing->property("text").toString() : QString();
    };
    // At the foot in a few words, where the reason is too long for it.
    const auto refused = [&](const char* state, const QString& reason, const QString& few = {}) {
        for (const auto* link : {"its link in Problems", "its second one", "the link of its row in Transfers"}) {
            const bool second = QLatin1String(link) == QLatin1String("its second one"), its = QLatin1String(link).startsWith(QLatin1String("the link"));
            // Nobody puts it away here.
            QString also;
            for (int at = 0; at < problems.rowCount(); ++at)
                if (problems.index(at, 0).data(ux::ProblemsModel::KeyRole).toString() == key)
                    also = problems.index(at, 0).data(ux::ProblemsModel::AlsoRole).toString();
            if (second && (also.isEmpty() || also == QStringLiteral("Put away")))
                continue;
            evaluate(root, QStringLiteral("statusBar.say('')"));
            app.eventLog().clear();
            if (its)
                (void)transfers.retry(transfers.rowOfId(id), true);
            else if (second)
                problems.also(key);
            else
                evaluate(root, QStringLiteral("fixProblem('%1')").arg(key));
            settle();
            const auto seen = foot();
            check(app.files().question().isEmpty() && transfers.activeCount() == 0 && (few.isEmpty() ? seen.contains(reason) : seen == few) && app.eventLog().text().contains(reason),
                  qPrintable(QStringLiteral("%1, %2: it does nothing, and says why at the foot and in the Log").arg(QLatin1String(state), QLatin1String(link))), seen + QStringLiteral(" | ") + app.eventLog().text());
        }
    };
    refused("without a connection", QStringLiteral("capture.bin was not written: the connection ended."));
    {
        demo::DemoDevice another;
        auto one = options;
        one.deviceId = QStringLiteral("ANOTHER-ONE");
        check(another.start(one) && connection.connectTcpReference(QStringLiteral("127.0.0.1"), another.port()) &&
                  await([&] { return connection.ready() && !connection.busy() && files.available() && !files.loading() &&
                                     connection.identityState() == telemetry::integration::qt::ConnectionSession::IdentityState::Known; }),
              "another device of the same make is connected");
        lock(false);
        refused("another device", QStringLiteral("capture.bin was not written: it was ordered for "));
        connection.disconnect();
        settle();
    }
    QMetaObject::invokeMethod(root, "activateProject", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, QDir(folder).filePath(QStringLiteral("Q2/Q2.tproj"))), Q_ARG(QVariant, true));
    check(opened.toBool() && await([&] { return app.project().active() && !root->property("projectChanging").toBool() && app.files().folder().contains(QStringLiteral("Q2")); }) && connects(), "another project is open, and the device is there again");
    // Nothing is polled here: by itself the file is read again, and the words say what the device has. Each connection begins Read-only: the way on is there, and says what is in its way.
    check(await([&] { return said().value(0).startsWith(QStringLiteral("capture.bin is as it was before: nothing of your copy is there.")); }, 10000), "the device's file was read again, and it is said what it has", said().join(QStringLiteral(" | ")));
    check(transfers.activeCount() == 0 && app.files().question().isEmpty() && app.problems().fixOf(key) == QStringLiteral("Write again\u2026"), "nothing is asked for it, and nothing went", app.problems().fixOf(key));
    refused("Read-only", QStringLiteral("capture.bin was not written: changes to the device are locked, press Read-only in the header to allow them."));
    evaluate(root, QStringLiteral("fixProblem('%1')").arg(key));
    settle();
    check(app.files().question().isEmpty() && evaluate(root, QStringLiteral("files.problem")).toString() == QStringLiteral("capture.bin was not written: changes to the device are locked, press Read-only in the header to allow them."),
          "pressed while the changes are locked it says so", app.files().problem());
    lock(false);
    refused("another project", QStringLiteral("capture.bin was not written: your copy is in "), QStringLiteral("capture.bin is of the project Q: open that first"));
    // Pressed again and again it is one line of the Log, which counts.
    app.eventLog().clear();
    for (int press = 0; press < 10; ++press)
        evaluate(root, QStringLiteral("fixProblem('%1')").arg(key));
    settle();
    check(app.eventLog().count() == 1 && app.eventLog().text().contains(QStringLiteral(" 10 times, last at ")), "ten presses are one line of the Log, which counts them", app.eventLog().text());
    evaluate(root, QStringLiteral("fixProblem('%1')").arg(key));
    settle();
    check(!asks.dialog() && app.files().problem().contains(QStringLiteral("your copy is in ")) && app.files().problem().contains(QStringLiteral("and this program keeps the files of its devices in ")) && transfers.activeCount() == 0 && held(big) == before,
          "the copy is of another project and does not go, and it is said", app.files().problem());
    app.problems().also(key);
    check(await([&] { return said().isEmpty(); }), "and it is put away", said().join(QStringLiteral(" | ")));
    // A recording that waits for its device has the foot: what was just said goes before it and is gone in a while. A question stays.
    const auto waits = QStringLiteral("The recording goes on once you connect to the device again.");
    const auto recordingSays = [&] {
        auto* line = root->findChild<QQuickItem*>(QStringLiteral("statusRecordingText"));
        return line && line->isVisible() ? line->property("text").toString() : QString();
    };
    evaluate(root, QStringLiteral("statusBar.say('')"));
    evaluate(root, QStringLiteral("statusBar.recording = ({ awaiting: '%1', asks: false })").arg(waits));
    settle();
    const bool had = recordingSays() == waits && foot().isEmpty();
    evaluate(root, QStringLiteral("statusBar.say('It was not written.')"));
    settle();
    check(had && foot() == QStringLiteral("It was not written.") && recordingSays().isEmpty(), "while a recording waits for its device the foot says why a press came to nothing", foot() + QStringLiteral(" | ") + recordingSays());
    evaluate(root, QStringLiteral("statusBar.said = ''"));
    settle();
    check(recordingSays() == waits && foot().isEmpty(), "and the recording's words are back after it", foot() + QStringLiteral(" | ") + recordingSays());
    evaluate(root, QStringLiteral("statusBar.recording = ({ awaiting: 'Is it the same device?', asks: true })"));
    evaluate(root, QStringLiteral("statusBar.say('It was not written.')"));
    settle();
    check(recordingSays() == QStringLiteral("Is it the same device?") && foot().isEmpty(), "but its question stays", foot() + QStringLiteral(" | ") + recordingSays());
    connection.disconnect();
    settle();
    return finish();
}
