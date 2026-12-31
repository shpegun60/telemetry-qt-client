// What a write to the device ends with, when it ends with a question: one
// question at a time, each about its own file, answered for that file alone,
// and never in silence when its connection or its project is gone. MIT.
#include "WriteQuestions.hpp"
#include "App.hpp"
#include "DemoDevice.hpp"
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
#include <QtQml/QQmlComponent>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <algorithm>
#include <cstdio>
#include <functional>
#include <memory>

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

// The dialogs of one WriteToDevice, as a user reads them.
class Questions {
public:
    explicit Questions(QObject* owner)
    {
        for (const char* name : {"writeToDeviceConflict", "writeToDevicePartial", "writeToDeviceNotWritten", "writeToDeviceQuestion"})
            if (auto* dialog = owner->findChild<QObject*>(QString::fromLatin1(name)))
                dialogs_ += dialog;
    }
    bool complete() const { return dialogs_.size() == 4; }
    int open() const
    {
        return int(std::count_if(dialogs_.cbegin(), dialogs_.cend(), [](auto* dialog) { return dialog->property("visible").toBool(); }));
    }
    // The title, the words and the buttons of the one on the screen, a button
    // that cannot be pressed in brackets; empty with none, "2 open" with two.
    QString shown() const
    {
        if (open() > 1)
            return QStringLiteral("%1 open").arg(open());
        for (auto* dialog : dialogs_) {
            if (!dialog->property("visible").toBool())
                continue;
            QStringList words{dialog->property("title").toString()};
            texts(dialog->property("contentItem").value<QQuickItem*>(), words);
            QStringList buttons;
            for (auto* button : buttonsOf(dialog))
                buttons += (button->isEnabled() ? QStringLiteral("%1") : QStringLiteral("(%1)")).arg(button->property("text").toString());
            return words.join(QStringLiteral(" / ")) + QStringLiteral(" > ") + buttons.join(QStringLiteral(", "));
        }
        return {};
    }
    bool press(const QString& text) const
    {
        for (auto* dialog : dialogs_)
            if (dialog->property("visible").toBool())
                for (auto* button : buttonsOf(dialog))
                    if (button->property("text").toString() == text && button->isEnabled())
                        return QMetaObject::invokeMethod(button, "click");
        return false;
    }

private:
    static void texts(QQuickItem* item, QStringList& out)
    {
        if (!item || !item->isVisible())
            return;
        if (const auto text = item->property("text").toString(); !text.isEmpty())
            out += text;
        for (auto* child : item->childItems())
            texts(child, out);
    }
    static QList<QQuickItem*> buttonsOf(QObject* dialog)
    {
        QList<QQuickItem*> found;
        const std::function<void(QQuickItem*)> scan = [&](QQuickItem* item) {
            if (!item || !item->isVisible())
                return;
            if (item->metaObject()->indexOfMethod("click()") >= 0)
                found += item;
            else
                for (auto* child : item->childItems())
                    scan(child);
        };
        scan(dialog->property("footer").value<QQuickItem*>());
        // Left to right, as they are read.
        std::sort(found.begin(), found.end(), [](auto* a, auto* b) { return a->x() < b->x(); });
        return found;
    }
    QList<QObject*> dialogs_;
};

const auto endedWords = QStringLiteral("The connection it was started on has ended, so nothing more is written from here. "
                                       "Once connected, write it to the device again from its tab.");
const auto lockedWords = QStringLiteral("Changes to the device are locked now, so nothing is written from here. "
                                        "Press Read-only in the header to allow them, then write it to the device again from its tab.");
const auto projectWords = QStringLiteral("Its project is no longer open, so nothing more is written from here.");
QString conflictWords(const char* name, const char* readAt)
{
    return QStringLiteral("The device's %1 has changed / /cfg/%1 is different now from the bytes read at %2. "
                          "Writing replaces the device's version with this copy.")
        .arg(QString::fromLatin1(name), QString::fromLatin1(readAt));
}
QString partialWords(const char* name, const char* said)
{
    return QStringLiteral("Writing %1 stopped part way / %2").arg(QString::fromLatin1(name), QString::fromLatin1(said));
}
const auto conflictButtons = QStringLiteral(" > Open the device's version, Write anyway, Cancel");
const auto conflictLocked = QStringLiteral(" > Open the device's version, (Write anyway), Close");
const auto conflictClosed = QStringLiteral(" > (Open the device's version), (Write anyway), Close");
const auto partialButtons = QStringLiteral(" > Write again, Close");
const auto partialClosed = QStringLiteral(" > (Write again), Close");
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

    // Over stand-ins: ends in every order, at the moment the check chooses.
    QQmlComponent component(&app.engine(), QUrl(QStringLiteral("qrc:/WriteToDeviceFixture.qml")));
    const std::unique_ptr<QObject> scene(component.create());
    auto* sceneItem = qobject_cast<QQuickItem*>(scene.get());
    if (!check(sceneItem, "the stand-ins load", component.errorString()))
        return finish();
    sceneItem->setParentItem(window.contentItem());
    auto* writer = scene->property("writer").value<QObject*>();
    const Questions questions(scene.get());
    if (!check(writer && questions.complete(), "every question of a write is there"))
        return finish();
    writer->setProperty("projectFolder", QStringLiteral("C:/bench/one"));
    const auto run = [&](const QString& script) { evaluate(scene.get(), script); };
    const auto asked = [&] {
        const auto text = evaluate(scene.get(), QStringLiteral("asked.splice(0).join(', ')")).toString();
        return text;
    };
    // The one on the screen once everything that follows has happened.
    const auto shown = [&] {
        settle(60);
        return questions.shown();
    };
    const auto says = [&](const QString& wanted, const char* message) {
        const auto seen = shown();
        check(seen == wanted, message, seen.isEmpty() ? QStringLiteral("nothing") : seen);
    };
    const auto changed = int(Outcome::Changed), notKnown = int(Outcome::NotKnown), partial = int(Outcome::Partial),
               failedOutcome = int(Outcome::Failed);
    const auto end = [&](const char* name, int outcome, const char* words, State state = State::Failed) {
        run(QStringLiteral("end('%1', %2, %3, '%4')").arg(QLatin1String(name)).arg(outcome).arg(int(state)).arg(QLatin1String(words)));
    };

    // The device's file changed under both copies: two questions, one by one.
    run(QStringLiteral("open('a.bin', 'the bytes read at 10:00'); open('b.bin', 'the bytes read at 11:30');"
                       "write('a.bin'); write('b.bin')"));
    check(asked() == QStringLiteral("write a.bin, write b.bin"), "two files are being written");
    end("a.bin", changed, "Not written: changed");
    says(conflictWords("a.bin", "10:00") + conflictButtons, "the first that ends with a question asks it");
    end("b.bin", changed, "Not written: changed");
    says(conflictWords("a.bin", "10:00") + conflictButtons,
         "the second end leaves the question on the screen as it is: its file, its path, its words");
    check(questions.press(QStringLiteral("Write anyway")) && asked() == QStringLiteral("again a.bin"),
          "Write anyway writes the file the question named, and no other");
    says(conflictWords("b.bin", "11:30") + conflictButtons, "then the second question, with its own file and words");
    end("a.bin", int(Outcome::Checked), "Written", State::Written);
    says(conflictWords("b.bin", "11:30") + conflictButtons, "a write that ends well asks nothing and changes nothing");
    check(questions.press(QStringLiteral("Cancel")) && shown().isEmpty() && asked().isEmpty(), "Cancel writes nothing, and none is left");

    // Of a device that does not say which one it is, nobody knows whether it is the one of before.
    run(QStringLiteral("names(''); write('a.bin')"));
    (void)asked();
    end("a.bin", changed, "Not written: changed");
    says(QStringLiteral("The device's a.bin is not the one that was read / /cfg/a.bin is different now from the bytes read at 10:00. Writing replaces the device's version with this copy. / "
                        "It was changed there, or this is another device: it does not say which one it is.") + conflictButtons,
         "a device without an id: changed there, or another one");
    check(questions.press(QStringLiteral("Cancel")) && shown().isEmpty() && asked().isEmpty(), "and Cancel writes nothing");
    run(QStringLiteral("names('BENCH-1')"));

    // Stopped part way, twice, and one that was not written at all.
    run(QStringLiteral("open('c.bin', ''); write('a.bin'); write('b.bin'); write('c.bin')"));
    (void)asked();
    end("a.bin", partial, "Writing stopped at 4 of 9 KiB.");
    end("b.bin", partial, "Writing stopped at 1 of 2 KiB.");
    end("c.bin", failedOutcome, "Not written: the device is busy");
    says(partialWords("a.bin", "Writing stopped at 4 of 9 KiB.") + partialButtons, "stopped part way: the first one's file and words");
    (void)asked();
    check(questions.press(QStringLiteral("Write again")) && asked() == QStringLiteral("again a.bin"), "Write again writes that file");
    says(partialWords("b.bin", "Writing stopped at 1 of 2 KiB.") + partialButtons, "then the second one's");
    check(questions.press(QStringLiteral("Close")), "it closes");
    says(QStringLiteral("c.bin was not written / The device is busy. The device's c.bin is unchanged. > Close"),
         "and the one that was not written has its turn too");
    check(questions.press(QStringLiteral("Close")) && shown().isEmpty() && asked().isEmpty(), "none is left, and nothing was written unasked");
    end("a.bin", int(Outcome::Checked), "Written", State::Written);

    // The words are of the moment the question is shown: a tab closed while it waited.
    run(QStringLiteral("write('a.bin'); write('b.bin'); write('c.bin')"));
    end("a.bin", changed, "Not written: changed");
    end("b.bin", changed, "Not written: changed");
    end("c.bin", notKnown, "Not written: nothing to compare with");
    settle(60);
    run(QStringLiteral("closeTab('b.bin')"));
    (void)questions.press(QStringLiteral("Cancel"));
    says(QStringLiteral("The device's b.bin has changed / /cfg/b.bin has changed on the device since it was read. "
                        "Writing replaces the device's version with this copy.") + conflictButtons,
         "a file whose tab was closed meanwhile is still said to have changed");
    (void)questions.press(QStringLiteral("Cancel"));
    says(QStringLiteral("The device's c.bin is not known / What /cfg/c.bin was is not known, so it "
                        "cannot be compared. Writing replaces the device's version with this copy.") + conflictButtons,
         "one the project knows nothing of says that");
    (void)questions.press(QStringLiteral("Cancel"));
    check(shown().isEmpty(), "none is left");
    (void)asked();

    // The connection ends with one question on the screen and two waiting.
    run(QStringLiteral("open('b.bin', 'the bytes read at 11:30'); write('a.bin'); write('b.bin'); write('c.bin')"));
    (void)asked();
    end("a.bin", changed, "Not written: changed");
    end("b.bin", partial, "Writing stopped at 1 of 2 KiB.");
    end("c.bin", changed, "Not written: changed");
    settle(60);
    run(QStringLiteral("disconnect()"));
    const auto lost = QStringLiteral("The device's a.bin has changed / /cfg/a.bin was different from the bytes read at 10:00, so nothing was "
                                     "written. / ") + endedWords + conflictClosed;
    says(lost, "the connection ended: the question says so, and offers nothing it cannot do");
    run(QStringLiteral("connectAgain()"));
    says(lost, "connected again, perhaps to another device: still nothing to press");
    check(questions.press(QStringLiteral("Close")), "it closes");
    says(partialWords("b.bin", "Writing stopped at 1 of 2 KiB.") + QStringLiteral(" / ") + endedWords + partialClosed,
         "a waiting one is not dropped: it says what happened and why it cannot go on");
    check(questions.press(QStringLiteral("Close")), "it closes");
    says(QStringLiteral("The device's c.bin has changed / /cfg/c.bin had changed on the device since it was read, so nothing was "
                        "written. / ") + endedWords + conflictClosed, "and so does the last");
    check(questions.press(QStringLiteral("Close")) && shown().isEmpty() && asked().isEmpty(),
          "nothing was written to the device connected now");

    // Changes were locked while the writes ran: the questions that follow begin none again.
    run(QStringLiteral("write('a.bin'); write('b.bin')"));
    (void)asked();
    run(QStringLiteral("lock(true)"));
    end("a.bin", changed, "Not written: changed");
    end("b.bin", partial, "Writing stopped at 1 of 2 KiB.");
    says(QStringLiteral("The device's a.bin has changed / /cfg/a.bin was different from the bytes read at 10:00, so nothing was written. / ") +
             lockedWords + conflictLocked, "changes are locked: the question says so, and only reading the device's version is left");
    run(QStringLiteral("answerAnyway('a.bin')"));
    check(asked().isEmpty(), "asked all the same, nothing is written");
    check(questions.press(QStringLiteral("Close")), "it closes");
    says(partialWords("b.bin", "Writing stopped at 1 of 2 KiB.") + QStringLiteral(" / ") + lockedWords + partialClosed,
         "one that stopped part way says the same");
    run(QStringLiteral("lock(false)"));
    says(partialWords("b.bin", "Writing stopped at 1 of 2 KiB.") + partialButtons, "allowed again, it is offered again");
    check(questions.press(QStringLiteral("Close")), "it closes");
    says(QStringLiteral("a.bin was not written / It could not be started again. Write it to the device from its tab. > Close"), "and what was asked in vain says so");
    check(questions.press(QStringLiteral("Close")) && shown().isEmpty() && asked().isEmpty(), "none is left, and nothing was written");

    // Locked, or another connection, while the question before the write is on the screen: its button writes nothing.
    const auto wants = QStringLiteral("Write a.bin to the device? / 3 bytes differ from the bytes read at 10:00. The whole file, 9, is sent to the device's /cfg/a.bin.");
    const auto wantsButtons = QStringLiteral(" > Write to the device, Cancel"), wantsNot = QStringLiteral(" > (Write to the device), Cancel");
    run(QStringLiteral("ask('a.bin')"));
    says(wants + wantsButtons, "the question before a write");
    run(QStringLiteral("lock(true)"));
    says(wants + QStringLiteral(" / ") + lockedWords + wantsNot, "changes are locked: it says so, and its button is grey");
    run(QStringLiteral("acceptAnyway()"));
    says(QStringLiteral("a.bin was not written / ") + lockedWords + QStringLiteral(" > Close"), "pressed all the same it says why nothing was written");
    check(questions.press(QStringLiteral("Close")) && shown().isEmpty() && asked().isEmpty(), "and nothing was");
    run(QStringLiteral("write('a.bin')"));
    says(QStringLiteral("a.bin was not written / Read-only: press Read-only in the header to allow changes. > Close"), "a write begun without a question says why it is not");
    check(questions.press(QStringLiteral("Close")) && shown().isEmpty() && asked().isEmpty(), "and nothing is written");
    run(QStringLiteral("lock(false); ask('a.bin')"));
    settle(60);
    run(QStringLiteral("disconnect(); connectAgain()"));
    says(wants + QStringLiteral(" / ") + endedWords + wantsNot, "connected again, with changes allowed: it was asked of the connection before");
    run(QStringLiteral("acceptAnyway()"));
    says(QStringLiteral("a.bin was not written / ") + endedWords + QStringLiteral(" > Close"), "pressed all the same it says so");
    check(questions.press(QStringLiteral("Close")) && shown().isEmpty() && asked().isEmpty(), "and nothing was written to the device connected now");

    // Another project is opened with a question on the screen and one waiting.
    run(QStringLiteral("write('a.bin'); write('b.bin')"));
    (void)asked();
    end("a.bin", partial, "Writing stopped at 4 of 9 KiB.");
    end("b.bin", changed, "Not written: changed");
    settle(60);
    writer->setProperty("projectFolder", QStringLiteral("C:/bench/two"));
    run(QStringLiteral("closeTab('a.bin'); closeTab('b.bin')"));
    says(partialWords("a.bin", "Writing stopped at 4 of 9 KiB.") + QStringLiteral(" / ") + projectWords + partialClosed,
         "another project is open: the question says so, and offers nothing it cannot do");
    check(questions.press(QStringLiteral("Close")), "it closes");
    says(QStringLiteral("The device's b.bin has changed / /cfg/b.bin had changed on the device since it was read, so nothing was "
                        "written. / ") + projectWords + conflictClosed, "and so does the waiting one");
    check(questions.press(QStringLiteral("Close")) && shown().isEmpty() && asked().isEmpty(),
          "nothing of the other project was written");

    // Tried again from its row in Transfers while its question waited.
    run(QStringLiteral("open('a.bin', 'the bytes read at 10:00'); open('b.bin', 'the bytes read at 11:30'); write('a.bin'); write('b.bin')"));
    end("a.bin", changed, "Not written: changed");
    end("b.bin", changed, "Not written: changed");
    settle(60);
    run(QStringLiteral("retryRow('b.bin')"));
    (void)asked();
    check(questions.press(QStringLiteral("Cancel")) && shown().isEmpty() && asked().isEmpty(),
          "a question already answered from its row in Transfers is not asked");
    end("b.bin", int(Outcome::Checked), "Written", State::Written);

    // Its row cleared under the question, as a Transfers window beside it can.
    run(QStringLiteral("write('a.bin')"));
    end("a.bin", changed, "Not written: changed");
    settle(60);
    run(QStringLiteral("clearRows()"));
    (void)asked();
    (void)questions.press(QStringLiteral("Write anyway"));
    says(QStringLiteral("a.bin was not written / It could not be started again. Write it to the device from its tab. > Close"),
         "a write that cannot be started again says so");
    check(questions.press(QStringLiteral("Close")) && shown().isEmpty() && asked().isEmpty(), "and nothing was written");
    sceneItem->setParentItem(nullptr);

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
    const auto start = [&](const Copy& copy) {
        evaluate(root, QStringLiteral("deviceWriter.start(viewerDock.tabs.viewerOf('%1'))").arg(copy.local));
        return transfers.uploading(copy.local);
    };
    const Questions asks(root);
    // Nothing is processed between the two, so both run before either ends.
    const bool both = start(capture) && start(settings);
    check(both && await([&] { return transfers.activeCount() == 0; }) && await([&] { return asks.open() > 0; }), "both were tried");
    settle();
    const auto firstWords = QStringLiteral("The device's capture.bin has changed / /data/capture.bin is different now from %1. Writing "
                                           "replaces the device's version with this copy.").arg(capture.label) + conflictButtons;
    check(asks.shown() == firstWords, "the first file's question is on the screen", asks.shown());
    const auto outcomeOf = [&](const Copy& copy) {
        for (int row = transfers.rowCount() - 1; row >= 0; --row)
            if (transfers.localFileAt(row) == copy.local && transfers.outcomeAt(row) != 0)
                return Outcome(transfers.outcomeAt(row));
        return Outcome::None;
    };
    check(asks.press(QStringLiteral("Write anyway")) && await([&] { return outcomeOf(capture) == Outcome::Checked; }, 30000) &&
              outcomeOf(settings) == Outcome::Changed, "Write anyway wrote it, and not the other");
    settle();
    const auto secondWords = QStringLiteral("The device's settings.csv has changed / /config/settings.csv is different now from %1. Writing "
                                            "replaces the device's version with this copy.").arg(settings.label) + conflictButtons;
    check(asks.shown() == secondWords, "the second file's question follows", asks.shown());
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
    // The device goes away with the question on the screen.
    connection.disconnect();
    settle();
    check(asks.shown() == QStringLiteral("The device's settings.csv has changed / /config/settings.csv was different from %1, so nothing "
                                         "was written. / ").arg(settings.label) + endedWords + conflictClosed,
          "the connection ended: the question says so", asks.shown());
    check(asks.press(QStringLiteral("Close")), "it closes");
    settle();
    check(asks.shown().isEmpty(), "none is left", asks.shown());

    // Read-only, whatever way a write came: only what is being written already at that moment reaches the device.
    const auto lock = [&](bool on) { app.device().setAllowMutations(!on); };
    const auto viewer = [&](const Copy& copy) { return QStringLiteral("viewerDock.tabs.viewerOf('%1')").arg(copy.local); };
    const auto role = [&](int row, int which) { return transfers.data(transfers.index(row), which); };
    const auto step = [&](int row) { return ux::DeviceFileTransfers::Step(role(row, ux::DeviceFileTransfers::StepRole).toInt()); };
    const auto words = [&](int row) { return role(row, ux::DeviceFileTransfers::ResultRole).toString(); };
    const auto lockedRow = QStringLiteral("Not written: changes to the device were locked");
    const auto idle = [&] { return await([&] { return transfers.activeCount() == 0; }, 30000); };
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
    const auto begins = [&](const Copy& copy) {
        evaluate(root, QStringLiteral("deviceWriter.start(%1)").arg(viewer(copy)));
        return transfers.rowCount() - 1;
    };
    lock(false);
    const auto listed = files.fileAt(files.indexOfPath(big.path));
    (void)transfers.download(big.path, listed.value(QStringLiteral("fileIndex")).toInt(), listed.value(QStringLiteral("size")).toULongLong(), QDir(folder).filePath(QStringLiteral("aside.bin")));
    int row = begins(small);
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

    // Asked for while it is locked: by the window, and past it.
    const int rows = transfers.rowCount();
    (void)begins(small);
    settle();
    check(transfers.rowCount() == rows && asks.shown() == QStringLiteral("settings.csv was not written / Read-only: press Read-only in the header to allow changes. > Close"),
          "a write asked for while changes are locked", asks.shown());
    (void)asks.press(QStringLiteral("Close"));
    settle();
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
    connection.disconnect();
    settle();
    return finish();
}
