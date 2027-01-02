// What is asked before a device's file takes the place of one on this computer (FI-1), and what is not asked: Enter on several
// files, some with a changed copy, and a file with edits not saved read again, open the device's beside; Replace your copy; downloads into a folder that has them, into the folder
// of the project's copies, and over a file open in the Viewer. Drives the real window and a device in this process. MIT.
#include "FileQuestions.hpp"
#include "App.hpp"
#include "DemoDevice.hpp"
#include "../../third-party/telemetry-ux/tests/support/Capitals.hpp"
#include <Telemetry/UX/DeviceFileTransfers.hpp>
#include <Telemetry/UX/DeviceFilesModel.hpp>
#include <Telemetry/UX/EventLog.hpp>
#include <Telemetry/UX/FileContent.hpp>
#include <Telemetry/UX/UndoHistory.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QItemSelectionModel>
#include <QtCore/QThread>
#include <QtCore/QUrl>
#include <QtGui/QGuiApplication>
#include <QtGui/QStyleHints>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <algorithm>
#include <cstdio>
#include <functional>

namespace {
bool await(const std::function<bool()>& done, int limit = 15000)
{
    QElapsedTimer time;
    time.start();
    while (!done() && time.elapsed() < limit) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return done();
}
void settle(int milliseconds = 100) { (void)await([] { return false; }, milliseconds); }
// Past the half second after a question in which the next one takes no press. Its clock goes by the window's pictures, and where
// those come slowly it is behind this one's.
void settled(QObject* dialog)
{
    settle(700); // longer than a double click
    (void)await([&] {
        const auto inside = dialog ? dialog->children() : QObjectList();
        return std::none_of(inside.begin(), inside.end(), [](const QObject* each) { return each->inherits("QQmlTimer") && each->property("running").toBool(); });
    }, 5000);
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
bool write(const QString& path, const QByteArray& bytes)
{
    QFile file(path);
    return QDir().mkpath(QFileInfo(path).absolutePath()) && file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
           file.write(bytes) == bytes.size();
}
// The dialog's shown button of these words, or none.
QQuickItem* button(QObject* dialog, const QString& text)
{
    const std::function<QQuickItem*(QQuickItem*)> search = [&](QQuickItem* item) -> QQuickItem* {
        if (!item || !item->isVisible())
            return nullptr;
        if (item->metaObject()->indexOfMethod("click()") >= 0 && item->property("text").toString() == text)
            return item;
        for (auto* child : item->childItems())
            if (auto* found = search(child))
                return found;
        return nullptr;
    };
    return dialog ? search(dialog->property("footer").value<QQuickItem*>()) : nullptr;
}
bool visible(QObject* dialog) { return dialog && dialog->property("visible").toBool(); }
bool opened(QObject* dialog)
{
    return dialog && await([&] { return dialog->property("opened").toBool(); }, 3000);
}
bool press(QObject* dialog, const QString& text)
{
    auto* found = button(dialog, text);
    if (!found || !found->window())
        return false;
    QTest::mouseClick(found->window(), Qt::LeftButton, Qt::NoModifier,
                      found->mapToScene(QPointF(found->width() / 2, found->height() / 2)).toPoint());
    return true;
}
// Everything a dialog says between its title and its buttons.
QString words(QObject* dialog)
{
    QStringList out;
    const std::function<void(QQuickItem*)> scan = [&](QQuickItem* item) {
        if (!item || !item->isVisible())
            return;
        if (const auto text = item->property("text").toString(); !text.isEmpty())
            out << text;
        for (auto* child : item->childItems())
            scan(child);
    };
    if (dialog)
        scan(dialog->property("contentItem").value<QQuickItem*>());
    return out.join(QStringLiteral(" / "));
}
} // namespace

bool runFileQuestionsCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder,
                           const QString& screenshot)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool right, const QString& what) {
        ++checks;
        failed += right ? 0 : 1;
        std::printf("file questions %s: %s\n", right ? "PASS" : "FAIL", qPrintable(what));
        std::fflush(stdout);
        return right;
    };
#define CHECK(right, what) check(bool(right), what)
    const auto finish = [&] {
        std::printf("file questions: %u checks, %u failed\n", checks, failed);
        return failed == 0;
    };
    const auto shot = [&](const char* suffix) {
        if (screenshot.isEmpty())
            return;
        const QFileInfo file(screenshot);
        settle(200);
        window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QLatin1String(suffix)));
    };
    auto* root = app.root();
    auto& files = app.deviceFiles();
    auto& open = app.openFiles();
    auto& transfers = app.fileTransfers();
    window.resize(1280, 800);
    window.requestActivate();

    demo::DemoDevice peer;
    demo::DemoDevice::Options options;
    options.paused = true;
    options.deviceId = QStringLiteral("FILE-QUESTIONS");
    const auto connects = [&](const demo::DemoDevice& to) {
        return app.connection().connectTcpReference(QStringLiteral("127.0.0.1"), to.port()) && await([&] {
                   return app.connection().ready() && !app.connection().busy() && files.available() && !files.loading() &&
                          app.connection().identityState() == telemetry::integration::qt::ConnectionSession::IdentityState::Known;
               });
    };
    const auto connected = [&] { return connects(peer); };
    if (!CHECK(peer.start(options) && connected(), QStringLiteral("a device with files is connected")))
        return finish();

    const QStringList three{QStringLiteral("/config/settings.csv"), QStringLiteral("/logs/events.csv"), QStringLiteral("/readme.txt")};
    // As a person does: the files selected in the device's list, then a key.
    const auto enterOn = [&](const QStringList& paths) {
        QMetaObject::invokeMethod(root, "showPanelByName", Q_ARG(QVariant, QStringLiteral("files")));
        if (auto* section = root->findChild<QObject*>(QStringLiteral("deviceFilesSection")))
            section->setProperty("expanded", true);
        settle(200);
        auto* tree = root->findChild<QQuickItem*>(QStringLiteral("deviceFilesTree"));
        auto* current = tree ? qvariant_cast<QItemSelectionModel*>(tree->property("selectionModel")) : nullptr;
        if (!current || !tree->window())
            return false;
        files.clearSelection();
        for (const auto& path : paths)
            files.toggleSelected(files.indexOfPath(path));
        current->setCurrentIndex(files.indexOfPath(paths.front()), QItemSelectionModel::NoUpdate);
        tree->forceActiveFocus(Qt::TabFocusReason);
        settle(50);
        QTest::keyClick(tree->window(), Qt::Key_Return);
        return files.selectedCount() == paths.size();
    };
    const auto copyOf = [&](const QString& path) {
        return telemetry::ux::DeviceFileTransfers::localPathFor(evaluate(root, QStringLiteral("deviceFolder()")).toString(), path);
    };
    const auto shows = [&](const QString& path) {
        auto* content = open.contentFor(copyOf(path));
        return content && content->loaded();
    };
    const auto idle = [&] { return await([&] { return transfers.activeCount() == 0; }); };

    // Without a project: it is asked for once, and every file asked for opens then.
    auto* required = root->findChild<QObject*>(QStringLiteral("projectRequiredDialog"));
    CHECK(enterOn(three) && opened(required), QStringLiteral("Enter on three files without a project asks for one"));
    if (required)
        QMetaObject::invokeMethod(required, "close");
    evaluate(root, QStringLiteral("activateProject('%1', true)").arg(folder + QStringLiteral("/Questions/Questions.tproj")));
    if (!CHECK(await([&] { return app.project().active() && !root->property("projectChanging").toBool(); }), QStringLiteral("a project is open")))
        return finish();
    const auto count = [&](const QStringList& paths) { return std::count_if(paths.begin(), paths.end(), shows); };
    (void)await([&] { return count(three) == 3; }, 5000);
    CHECK(count(three) == 3, QStringLiteral("and all three open once there is one: %1 of 3").arg(count(three)));

    // Two of three have a copy changed here. Each is asked about, in its turn; none is left without a word.
    QHash<QString, QByteArray> device;
    for (const auto& path : three) {
        evaluate(root, QStringLiteral("openDeviceFile(deviceFiles.fileAt(deviceFiles.indexOfPath('%1')))").arg(path));
        (void)await([&] { return shows(path); });
        device.insert(path, read(copyOf(path)));
    }
    const auto changed = [](QByteArray bytes) {
        if (!bytes.isEmpty())
            bytes[0] = bytes[0] == '#' ? '%' : '#';
        return bytes;
    };
    const auto settings = three.at(0), events = three.at(1), readme = three.at(2);
    const auto change = [&](const QStringList& paths) {
        settle(); // a table that goes in the moment it is laid out leaves warnings of Qt's behind
        evaluate(root, QStringLiteral("closeAllViewerTabs()"));
        bool all = idle() && await([&] { return open.count() == 0; });
        for (const auto& path : paths)
            all = write(copyOf(path), changed(device.value(path))) && all;
        return all;
    };
    auto* replace = root->findChild<QObject*>(QStringLiteral("replaceCopyDialog"));
    auto* unsaved = root->findChild<QObject*>(QStringLiteral("unsavedChangesDialog"));
    const auto title = [](QObject* dialog) { return dialog ? dialog->property("title").toString() : QString(); };
    const auto cancel = QStringLiteral("Cancel"), over = QStringLiteral("Replace");
    // As the line over the device's file does it, for each.
    const auto replaceOn = [&](const QStringList& paths) {
        for (const auto& path : paths)
            evaluate(root, QStringLiteral("files.replaceCopy('%1')").arg(path));
        return true;
    };
    const auto latestOf = [&](const QString& path) {
        return telemetry::ux::DeviceFileTransfers::localPathFor(evaluate(root, QStringLiteral("deviceFolder()")).toString() + QStringLiteral("/device versions/latest"), path);
    };
    CHECK(change({settings, events}) && !device.value(settings).isEmpty(), QStringLiteral("the copies of settings.csv and events.csv are changed here"));
    CHECK(enterOn(three) && idle() && await([&] { return open.count() == 3; }, 3000) && !visible(replace), QStringLiteral("Enter on the three opens them all, and asks nothing: %1 open").arg(open.count()));
    CHECK(read(copyOf(settings)) == changed(device.value(settings)) && read(copyOf(events)) == changed(device.value(events)) && read(latestOf(settings)) == device.value(settings) &&
              read(latestOf(events)) == device.value(events) && shows(readme),
          QStringLiteral("the device's beside each copy that was changed, and both copies as they were"));
    evaluate(root, QStringLiteral("closeAllViewerTabs()"));
    CHECK(replaceOn({settings, events}) && opened(replace), QStringLiteral("two copies are to be replaced: that is asked"));
    QStringList asked;
    for (int i = 0; i < 4 && visible(replace); ++i) {
        settled(replace);
        asked << title(replace);
        press(replace, cancel);
        settle(300);
    }
    asked.sort();
    CHECK(asked == QStringList({QStringLiteral("Replace your copy of events.csv?"), QStringLiteral("Replace your copy of settings.csv?")}),
          QStringLiteral("about each changed copy, once: %1").arg(asked.join(QStringLiteral(" "))));
    CHECK(idle() && open.count() == 0, QStringLiteral("Cancel opens nothing: %1 open").arg(open.count()));
    CHECK(read(copyOf(settings)) == changed(device.value(settings)) && read(copyOf(events)) == changed(device.value(events)),
          QStringLiteral("Cancel at each keeps both copies as they were changed"));

    // The next question stands where the last one stood: a double click answers one of them.
    CHECK(change({settings, events}) && replaceOn({settings, events}) && opened(replace), QStringLiteral("asked again"));
    const auto first = title(replace);
    settled(replace);
    press(replace, over);
    const bool next = await([&] { return visible(replace) && title(replace) != first; }, 3000);
    press(replace, over);
    settle(200);
    const auto kept = [&] { return int(read(copyOf(settings)) != device.value(settings)) + int(read(copyOf(events)) != device.value(events)); };
    CHECK(next && visible(replace) && idle() && kept() == 1, QStringLiteral("the second press of a double click does not answer the next question: %1 copy kept").arg(kept()));
    settled(replace);
    press(replace, over);
    CHECK(await([&] { return !visible(replace) && kept() == 0; }, 3000) && shows(settings) && shows(events), QStringLiteral("a press of its own does"));

    CHECK(change({settings, events}) && replaceOn({settings, events}) && opened(replace), QStringLiteral("asked again, for Cancel"));
    const auto one1 = title(replace);
    settled(replace);
    press(replace, cancel);
    (void)await([&] { return visible(replace) && title(replace) != one1; }, 3000);
    press(replace, cancel);
    settle(200);
    CHECK(visible(replace) && title(replace) != one1, QStringLiteral("nor does the second press of one on Cancel: \"%1\" is still asked").arg(visible(replace) ? title(replace) : QString()));
    settled(replace);
    if (visible(replace))
        press(replace, cancel);
    CHECK(await([&] { return !visible(replace); }, 2000) && kept() == 2, QStringLiteral("both are answered, both copies kept"));

    // The device goes while a question waits for its turn: that is said.
    CHECK(change({settings, events}) && replaceOn({settings, events}) && opened(replace), QStringLiteral("and once more"));
    app.connection().disconnect();
    (void)await([&] { return !app.connection().ready(); });
    settled(replace);
    press(replace, cancel);
    settle(300);
    CHECK(app.eventLog().text().contains(QStringLiteral("was not opened: the connection ended.")) && !visible(replace),
          QStringLiteral("the connection ends meanwhile: the file that waited is named in the Log"));
    CHECK(connected(), QStringLiteral("the device is back"));

    // Another device of the kind is there by the time the question is answered: its copy is not the one that was asked about.
    demo::DemoDevice second;
    auto other = options;
    other.deviceId = QStringLiteral("FILE-QUESTIONS-2");
    const auto leaves = [&] {
        app.connection().disconnect();
        return await([&] { return !app.connection().ready(); });
    };
    CHECK(change({settings}) && leaves() && second.start(other) && connects(second) && change({settings}), QStringLiteral("two devices, the copy of settings.csv changed of each"));
    const auto ofTwin = copyOf(settings);
    CHECK(leaves() && connected() && copyOf(settings) != ofTwin && replaceOn({settings}) && opened(replace), QStringLiteral("the first one's is asked about"));
    const auto ofFirst = copyOf(settings);
    CHECK(leaves() && connects(second), QStringLiteral("and the second is there meanwhile"));
    settled(replace);
    press(replace, over);
    settle(300);
    CHECK(idle() && read(ofTwin) == changed(device.value(settings)) && read(ofFirst) == changed(device.value(settings)),
          QStringLiteral("Replace takes the place of neither: %1 of the second's, %2 of the first's")
              .arg(read(ofTwin) == changed(device.value(settings)) ? QStringLiteral("nothing") : QStringLiteral("the copy"),
                   read(ofFirst) == changed(device.value(settings)) ? QStringLiteral("nothing") : QStringLiteral("the copy")));
    if (visible(replace))
        press(replace, cancel);
    CHECK(leaves() && connected(), QStringLiteral("the first device again"));

    // Read again over edits not saved: the device's comes beside them, and nothing is asked.
    CHECK(change({}) && !evaluate(root, QStringLiteral("openLocalFile('%1')").arg(copyOf(readme))).isNull() && await([&] { return shows(readme); }),
          QStringLiteral("readme.txt is open from the project"));
    const auto edit = [&] {
        auto* content = open.contentFor(copyOf(readme));
        if (!content)
            return false;
        content->setEditing(true);
        return content->overwrite(0, QByteArray(1, device.value(readme).startsWith('#') ? '%' : '#')) && content->modified();
    };
    auto* again = root->findChild<QObject*>(QStringLiteral("menuReload"));
    // "Save the changes?", the window's or the viewer's own, while it is up.
    const auto anyUnsaved = [&]() -> QObject* {
        auto* viewer = evaluate(root, QStringLiteral("currentViewer()")).value<QObject*>();
        auto* own = viewer ? viewer->findChild<QObject*>(QStringLiteral("unsavedChangesDialog")) : nullptr;
        return visible(own) ? own : visible(unsaved) ? unsaved : nullptr;
    };
    CHECK(edit() && again && QMetaObject::invokeMethod(again, "triggered"), QStringLiteral("a byte is edited and not saved, then File > Read again from the device"));
    CHECK(!await([&] { return anyUnsaved() || visible(replace); }, 800), QStringLiteral("nothing is asked"));
    auto* edited = open.contentFor(copyOf(readme));
    CHECK(idle() && open.count() == 2 && edited && edited->modified(), QStringLiteral("the device's opens beside them, and the edits stay: %1 tabs").arg(open.count()));
    evaluate(root, QStringLiteral("showViewerTab(openFiles.rowOf('%1'))").arg(copyOf(readme)));
    settle(200);
    CHECK(replaceOn({readme}) && opened(replace) && words(replace).contains(QStringLiteral("not saved")), QStringLiteral("to be replaced, it says that edits are not saved: %1 / %2").arg(title(replace), words(replace)));
    shot("-edits-not-saved.png");
    CHECK(press(replace, over) && await([&] { return !edited->modified() && edited->loaded(); }, 3000) &&
              read(copyOf(readme)) == device.value(readme) && !anyUnsaved(),
          QStringLiteral("Replace drops them, and nothing more is asked"));

    // The same from the Viewer's own buttons, over a file that cannot be decoded for one.
    CHECK(edit() && edited->modified(), QStringLiteral("a byte is edited again and not saved"));
    if (auto* viewer = evaluate(root, QStringLiteral("currentViewer()")).value<QObject*>())
        if (auto* own = viewer->findChild<QObject*>(QStringLiteral("fileViewerReload")))
            QMetaObject::invokeMethod(own, "triggered");
    settle(300);
    CHECK(!visible(replace) && !anyUnsaved() && idle() && edited->modified(), QStringLiteral("the Viewer's own Read again asks nothing either, and leaves the edits"));

    // The question is over the main window. A Viewer in a window of its own is not under it, and what is edited or
    // saved there meanwhile was not asked about.
    const auto floating = [&](const char* dock, bool on) {
        if (auto* object = evaluate(root, QString::fromLatin1(dock)).value<QObject*>())
            object->setProperty("isFloating", on);
        settle(400);
    };
    edited->discard();
    CHECK(change({readme}) && !evaluate(root, QStringLiteral("openLocalFile('%1')").arg(copyOf(readme))).isNull() && await([&] { return shows(readme); }),
          QStringLiteral("a changed readme.txt is open"));
    floating("viewerDock", true);
    const auto askFor = [&](const QString& path) {
        return replaceOn({path}) && opened(replace);
    };
    auto* copy = open.contentFor(copyOf(readme));
    CHECK(copy && askFor(readme) && !words(replace).contains(QStringLiteral("not saved")), QStringLiteral("asked about: %1").arg(words(replace)));
    copy->setEditing(true);
    (void)copy->overwrite(1, QByteArray("ABC"));
    settled(replace);
    press(replace, over);
    settle(700);
    CHECK(copy->modified() && visible(replace) && words(replace).contains(QStringLiteral("not saved")),
          QStringLiteral("edited while the question is up: Replace asks again, and says of the edits: %1").arg(visible(replace) ? words(replace) : QStringLiteral("not asked")));
    // Taken back, and another byte edited: as many as before, and not the same.
    (void)copy->history()->undo();
    (void)copy->overwrite(5, QByteArray("XYZ"));
    settle(50);
    press(replace, over);
    settle(700);
    CHECK(copy->editedBytes() == 3 && copy->modified() && visible(replace), QStringLiteral("other edits, as many as before: asked again, and they are there: %1").arg(copy->editedBytes()));
    if (!visible(replace)) {
        (void)askFor(readme);
        copy->setEditing(true);
        (void)copy->overwrite(5, QByteArray("XYZ"));
        settle(700);
    }
    const auto typed = copy->save();
    const auto saved = read(copyOf(readme));
    settle(50);
    press(replace, over);
    settle(700);
    CHECK(typed.isEmpty() && read(copyOf(readme)) == saved && saved != device.value(readme) && visible(replace),
          QStringLiteral("saved while it is up: asked again too, and what was saved is there"));
    if (visible(replace))
        press(replace, over);
    CHECK(await([&] { return !visible(replace) && read(copyOf(readme)) == device.value(readme); }, 3000), QStringLiteral("the answer to what is so reads the device's file"));
    floating("viewerDock", false);

    // Another device under the question: the answer was not about its copy.
    demo::DemoDevice twin;
    auto twins = options;
    twins.deviceId = QStringLiteral("FILE-QUESTIONS-TWIN");
    const auto join = [&](demo::DemoDevice& to) {
        app.connection().disconnect();
        return await([&] { return !app.connection().ready() && !app.connection().busy(); }) &&
               app.connection().connectTcpReference(QStringLiteral("127.0.0.1"), to.port()) && await([&] {
                   return app.connection().ready() && !app.connection().busy() && files.available() && !files.loading() &&
                          app.connection().identityState() == telemetry::integration::qt::ConnectionSession::IdentityState::Known;
               });
    };
    CHECK(change({settings}) && twin.start(twins) && join(twin), QStringLiteral("another device is connected"));
    evaluate(root, QStringLiteral("openDeviceFile(deviceFiles.fileAt(deviceFiles.indexOfPath('%1')))").arg(settings));
    CHECK(await([&] { return shows(settings); }) && idle(), QStringLiteral("its settings.csv is read"));
    settle();
    const auto itsCopy = copyOf(settings);
    evaluate(root, QStringLiteral("closeAllViewerTabs()"));
    const auto itsBytes = changed(read(itsCopy));
    CHECK(write(itsCopy, itsBytes) && join(peer) && copyOf(settings) != itsCopy && askFor(settings), QStringLiteral("the first device's changed copy is asked about"));
    CHECK(join(twin), QStringLiteral("the other device takes its place under the question"));
    settled(replace);
    if (visible(replace))
        press(replace, over);
    settle(500);
    CHECK(idle() && read(itsCopy) == itsBytes && !visible(replace), QStringLiteral("the question has gone with its device, and the other's changed copy is not replaced"));
    CHECK(QFile::remove(itsCopy) && join(peer) && askFor(settings) && join(twin), QStringLiteral("once more, and the other has no copy"));
    settle(700);
    CHECK(idle() && !QFileInfo::exists(itsCopy) && !visible(replace) && app.eventLog().text().contains(QStringLiteral("settings.csv was not opened: the connection ended.")),
          QStringLiteral("nor is its file read in the place of the one asked for: that is said"));
    CHECK(join(peer) && change({}), QStringLiteral("the first device is back"));

    // Where a download is offered to go, and where it may not.
    const auto copies = evaluate(root, QStringLiteral("deviceFolder()")).toString();
    const auto offered = evaluate(root, QStringLiteral("fileTransfers.localFileOf(downloadFolder())")).toString();
    CHECK(offered == app.project().documentsRoot(), QStringLiteral("a download is offered the project's files folder: %1").arg(app.project().relativePath(offered)));
    const auto pending = [&](const QStringList& paths) {
        QVariantList list;
        for (const auto& path : paths)
            list << files.fileAt(files.indexOfPath(path));
        return list;
    };
    // Download, as the list asks for it, and a place chosen in the dialog, which offscreen is Qt's own.
    const auto choose = [&](const QStringList& paths, const char* dialog, const char* property, const QString& place) {
        auto* box = evaluate(root, QString::fromLatin1(dialog)).value<QObject*>();
        QMetaObject::invokeMethod(root, "downloadFiles", Q_ARG(QVariant, QVariant(pending(paths))));
        const bool shown = box && await([&] { return visible(box); }, 3000);
        if (!shown || !box->setProperty(property, QUrl::fromLocalFile(place)))
            return false;
        settle(50);
        const bool there = box->property(property).toUrl() == QUrl::fromLocalFile(place);
        // Its own question about one file that is there is taken as answered.
        QMetaObject::invokeMethod(box, "accepted");
        QMetaObject::invokeMethod(box, "reject");
        settle(200);
        return there;
    };
    const auto one = [&](const QString& path, const QString& place) { return choose({path}, "saveFileDialog", "selectedFile", place); };
    const auto several = [&](const QStringList& paths, const QString& place) { return choose(paths, "saveFolderDialog", "selectedFolder", place); };
    auto* refusal = root->findChild<QObject*>(QStringLiteral("copiesFolderDialog"));
    CHECK(change({settings, events}), QStringLiteral("the copies of settings.csv and events.csv are changed here"));
    CHECK(one(settings, copyOf(settings)) && idle(), QStringLiteral("settings.csv is downloaded into the folder of the copies"));
    CHECK(read(copyOf(settings)) == changed(device.value(settings)), QStringLiteral("a file downloaded onto its own changed copy does not take its place"));
    CHECK(opened(refusal) && words(refusal).contains(QStringLiteral("copies")), QStringLiteral("and why is said: %1").arg(words(refusal)));
    shot("-copies-folder.png");
    press(refusal, cancel);
    CHECK(await([&] { return !visible(refusal); }, 2000), QStringLiteral("Cancel leaves it at that"));
    CHECK(several(three, copies) && idle(), QStringLiteral("then three files are"));
    CHECK(kept() == 2 && opened(refusal), QStringLiteral("nor do several downloaded into that folder: %1 of 2 kept").arg(kept()));
    press(refusal, QStringLiteral("Choose another folder…"));
    auto* chooser = evaluate(root, QStringLiteral("saveFolderDialog")).value<QObject*>();
    CHECK(chooser && await([&] { return visible(chooser); }, 3000), QStringLiteral("another folder can be chosen from there"));
    if (chooser)
        QMetaObject::invokeMethod(chooser, "reject");
    settle(300);

    // Several into a folder that has some of them.
    auto* taken = root->findChild<QObject*>(QStringLiteral("replaceFilesDialog"));
    const auto place = folder + QStringLiteral("/bench");
    const auto at = [&](const QString& path) { return place + path; };
    const QByteArray mine("written by hand\n");
    const int tabs = open.count();
    CHECK(write(at(settings), mine) && write(at(events), mine), QStringLiteral("a folder has a settings.csv and an events.csv of its own"));
    CHECK(several(three, place) && idle(), QStringLiteral("three files are downloaded into it"));
    CHECK(read(at(settings)) == mine && read(at(events)) == mine, QStringLiteral("and take the place of neither unasked"));
    CHECK(opened(taken) && words(taken).contains(QStringLiteral("config/settings.csv")) && words(taken).contains(QStringLiteral("logs/events.csv")) &&
              !words(taken).contains(QStringLiteral("readme.txt")),
          QStringLiteral("one question names those that are there: %1").arg(words(taken)));
    window.requestActivate();
    settle();
    const auto* keys = window.activeFocusItem();
    CHECK(button(taken, cancel) && button(taken, cancel)->hasActiveFocus(),
          QStringLiteral("Cancel has the keyboard: %1").arg(keys ? QString::fromLatin1(keys->metaObject()->className()) + keys->objectName() : QString()));
    shot("-files-there.png");
    press(taken, cancel);
    CHECK(await([&] { return !visible(taken); }, 2000) && idle() && !QFileInfo::exists(at(readme)), QStringLiteral("Cancel downloads nothing"));
    CHECK(several(three, place) && opened(taken) && press(taken, QStringLiteral("Skip those")) && await([&] { return read(at(readme)) == device.value(readme); }, 5000) && idle() &&
              read(at(settings)) == mine && read(at(events)) == mine,
          QStringLiteral("Skip those downloads the third alone"));
    CHECK(several(three, place) && opened(taken) && !button(taken, QStringLiteral("Skip those")), QStringLiteral("with all of them there, there is nothing to skip to: %1").arg(words(taken)));
    CHECK(press(taken, QStringLiteral("Replace")) && await([&] { return read(at(settings)) == device.value(settings) && read(at(events)) == device.value(events); }, 5000),
          QStringLiteral("Replace downloads them all"));
    (void)idle();
    CHECK(QDir().mkpath(folder + QStringLiteral("/empty")) && several(three, folder + QStringLiteral("/empty")) && !visible(taken) && await([&] { return read(folder + QStringLiteral("/empty") + readme) == device.value(readme); }, 5000), QStringLiteral("a folder with none of them is not asked about"));
    CHECK(idle() && open.count() == tabs, QStringLiteral("a download opens no tab"));

    // A second download while the first one's question is up, as from a Files panel in a window of its own: it waits.
    const auto a = folder + QStringLiteral("/a"), c = folder + QStringLiteral("/c");
    CHECK(write(a + settings, mine) && QDir().mkpath(c) && several({settings, events}, a) && opened(taken), QStringLiteral("a folder with one of two files is asked about"));
    const auto question = title(taken) + words(taken);
    CHECK(several({events, readme}, c) && visible(taken) && title(taken) + words(taken) == question,
          QStringLiteral("a second download leaves the question as it is: %1 / %2").arg(title(taken), words(taken)));
    settled(taken);
    press(taken, QStringLiteral("Skip those"));
    CHECK(await([&] { return read(a + events) == device.value(events) && read(c + readme) == device.value(readme); }, 5000) && idle() && read(a + settings) == mine,
          QStringLiteral("answered, the first does what was said, and the second follows"));
    // Both have files there: the second question is on the screen once the first is answered, whatever the answer was.
    for (const auto& answer : {cancel, QStringLiteral("Skip those")}) {
        for (const auto& path : {settings, events, readme}) {
            QFile::remove(a + path);
            QFile::remove(c + path);
        }
        CHECK(write(a + settings, mine) && write(c + readme, mine) && several({settings, events}, a) && opened(taken) && several({events, readme}, c), QStringLiteral("two folders with a file each"));
        settled(taken);
        press(taken, answer);
        CHECK(await([&] { return visible(taken) && words(taken).contains(QStringLiteral("readme.txt")); }, 2000), QStringLiteral("after %1 the second is asked about: %2").arg(answer, words(taken)));
        settled(taken);
        press(taken, cancel);
        CHECK(await([&] { return !visible(taken); }, 2000) && idle() && read(a + settings) == mine && read(c + readme) == mine, QStringLiteral("and both files are there"));
    }
    CHECK(write(a + settings, mine), QStringLiteral("the folder as it was"));
    if (visible(taken))
        press(taken, cancel);
    // A file that came into the folder since is not among those that were named.
    CHECK(QFile::remove(a + events) && several({settings, events}, a) && opened(taken) && write(a + events, mine), QStringLiteral("events.csv comes into the folder while it is asked about settings.csv"));
    settled(taken);
    press(taken, QStringLiteral("Skip those"));
    settle(500);
    CHECK(idle() && read(a + events) == mine && visible(taken) && words(taken).contains(QStringLiteral("logs/events.csv")), QStringLiteral("it is asked about too"));
    settled(taken);
    if (visible(taken))
        press(taken, cancel);
    (void)await([&] { return !visible(taken); }, 2000);

    // A named one is saved while it is asked about: what was agreed to lose is not that. Only it is asked about again.
    const QByteArray later("saved while it was asked about\n");
    CHECK(write(a + settings, mine) && write(a + events, mine) && several({settings, events, readme}, a) && opened(taken) && write(a + settings, later),
          QStringLiteral("two of three are there, and settings.csv is saved while they are asked about"));
    settled(taken);
    press(taken, QStringLiteral("Replace"));
    settle(500);
    CHECK(idle() && read(a + settings) == later && visible(taken) && words(taken).contains(QStringLiteral("config/settings.csv")) && !words(taken).contains(QStringLiteral("logs/events.csv")),
          QStringLiteral("Replace asks again, about that one alone: %1").arg(words(taken)));
    shot("-files-changed.png");
    settled(taken);
    press(taken, QStringLiteral("Skip those"));
    CHECK(await([&] { return read(a + events) == device.value(events) && read(a + readme) == device.value(readme); }, 5000) && idle() && read(a + settings) == later,
          QStringLiteral("skipped, it stays as it was saved, and the others are downloaded"));
    // One file has its place by name, and nothing to ask: it does not wait behind a question about others.
    const auto named = folder + QStringLiteral("/a/later.txt");
    CHECK(several({settings, events}, a) && opened(taken) && one(readme, named) && idle() && read(named) == device.value(readme) && visible(taken), QStringLiteral("a file with a place of its own is downloaded while others are asked about"));
    settled(taken);
    press(taken, cancel);
    CHECK(await([&] { return !visible(taken); }, 2000) && idle(), QStringLiteral("and the question is answered after it"));
    // The place is chosen on one device and answered when another of the same kind is there: its file is not the one.
    for (const bool other : {true, false}) {
        auto* box = evaluate(root, QStringLiteral("saveFileDialog")).value<QObject*>();
        const auto late = folder + QStringLiteral("/a/late.txt");
        QMetaObject::invokeMethod(root, "downloadFiles", Q_ARG(QVariant, QVariant(pending({readme}))));
        const bool shown = box && await([&] { return visible(box); }, 3000);
        CHECK(shown && (other ? join(twin) : leaves()), other ? QStringLiteral("another device is there by the time the place is chosen") : QStringLiteral("or none is"));
        box->setProperty("selectedFile", QUrl::fromLocalFile(late));
        QMetaObject::invokeMethod(box, "accepted");
        QMetaObject::invokeMethod(box, "reject");
        settle(300);
        CHECK(idle() && !QFileInfo::exists(late) && app.eventLog().text().contains(other ? QStringLiteral("readme.txt not downloaded: the connection is another one now. Choose again.")
                                                                                         : QStringLiteral("readme.txt not downloaded: the connection has ended. Connect and choose again.")),
              QStringLiteral("nothing is saved, and it is said"));
        CHECK(join(peer), QStringLiteral("the first device is back"));
    }

    // What comes to its place once a download was handed over, while it waits its turn or is read, is kept (UX 1.9.0). It
    // is said where a failed transfer is said, and Retry, in Problems too, is the word to replace it.
    const auto capture = QStringLiteral("/data/capture.bin");
    const auto large = folder + QStringLiteral("/late/capture.bin"), small = folder + QStringLiteral("/late/readme.txt");
    // As the desktop's dialog hands a place over, and at once: a megabyte is read in a tenth of a second here.
    const auto handed = [&](const QString& path, const QString& place) {
        evaluate(root, QStringLiteral("files.download('%1', '%2')").arg(path, place));
        return transfers.activeCount();
    };
    CHECK(QDir().mkpath(folder + QStringLiteral("/late")) && write(small, mine) && handed(capture, large) == 1 && handed(readme, small) == 2 && write(large, mine) && write(small, later),
          QStringLiteral("two downloads are under way when a file comes to the place of one, and the one at the other's place is saved"));
    CHECK(idle() && read(large) == mine && read(small) == later, QStringLiteral("both are kept"));
    const auto rowOf = [&](const QString& place) {
        for (int row = transfers.rowCount() - 1; row >= 0; --row)
            if (transfers.localFileAt(row) == place)
                return row;
        return -1;
    };
    const auto saidOf = [&](const QString& place) { return transfers.data(transfers.index(rowOf(place)), telemetry::ux::DeviceFileTransfers::ResultRole).toString(); };
    const auto keyOf = [&](const QString& place) { return QStringLiteral("transfer:") + transfers.idAt(rowOf(place)); };
    const auto problemOf = [&](const QString& place) {
        return evaluate(root, QStringLiteral("problemsModel.has('%1') ? problemsModel.text([problemsModel.keys().indexOf('%1')]) + ' [' + problemFix('%1') + ']' : ''").arg(keyOf(place))).toString();
    };
    std::printf("  Transfers: %s | %s\n  Problems: %s | %s\n", qPrintable(saidOf(large)), qPrintable(saidOf(small)), qPrintable(problemOf(large)), qPrintable(problemOf(small)));
    CHECK(saidOf(large).contains(QStringLiteral("a file came there meanwhile and was kept. Try again replaces it.")) && saidOf(small).contains(QStringLiteral("was changed meanwhile and was kept. Try again replaces it.")),
          QStringLiteral("Transfers says of each what happened and what Try again does"));
    CHECK(problemOf(large).contains(saidOf(large)) && problemOf(large).endsWith(QStringLiteral("[Try again]")) && problemOf(small).contains(saidOf(small)), QStringLiteral("so does Problems, with the same"));
    evaluate(root, QStringLiteral("showProblems()"));
    shot("-kept.png");
    evaluate(root, QStringLiteral("fixProblem('%1')").arg(keyOf(small)));
    CHECK(await([&] { return read(small) == device.value(readme); }, 5000) && idle() && read(large) == mine && problemOf(small).isEmpty() && !problemOf(large).isEmpty(),
          QStringLiteral("Try again in Problems replaces that one, and its problem goes"));
    // A copy of the project's that is written while the device's file is read over it.
    evaluate(root, QStringLiteral("closeAllViewerTabs()"));
    QFile::remove(copyOf(capture));
    evaluate(root, QStringLiteral("openDeviceFile(deviceFiles.fileAt(deviceFiles.indexOfPath('%1')))").arg(capture));
    CHECK(write(copyOf(capture), mine) && idle() && read(copyOf(capture)) == mine, QStringLiteral("a copy that is written while it is read is kept too"));
    settle(300);
    auto* unread = evaluate(root, QStringLiteral("currentViewer()")).value<QObject*>();
    std::printf("  the tab: %s\n", unread ? qPrintable(unread->property("problem").toString()) : "none");
    shot("-kept-tab.png");
    CHECK(unread && unread->property("problem").toString().contains(QStringLiteral("was kept")), QStringLiteral("and its tab says so"));
    if (unread)
        QMetaObject::invokeMethod(unread, "askReload");
    settle(300);
    CHECK(!visible(replace) && idle() && await([&] { return read(latestOf(capture)).size() > 1000; }, 5000) && read(copyOf(capture)) == mine, QStringLiteral("Read again there brings the device's beside it"));
    CHECK(replaceOn({capture}) && opened(replace) && words(replace).contains(QStringLiteral("not known")), QStringLiteral("to be replaced, it is asked about: %1").arg(words(replace)));
    settled(replace);
    press(replace, over);
    CHECK(await([&] { return shows(capture) && read(copyOf(capture)).size() > 1000; }, 5000), QStringLiteral("and replaced by the word of the person, it is shown"));
    evaluate(root, QStringLiteral("closeAllViewerTabs()"));

    // A folder in the place of a file is no file that could be lost: it stays, and Transfers says why nothing was written.
    const auto blocked = folder + QStringLiteral("/blocked");
    CHECK(QDir().mkpath(blocked + settings) && several({settings, readme}, blocked), QStringLiteral("a folder stands where settings.csv would be"));
    settle(300);
    CHECK(!visible(taken) && idle() && QFileInfo(blocked + settings).isDir() && read(blocked + readme) == device.value(readme), QStringLiteral("it is not asked about as a file: %1").arg(words(taken)));
    if (visible(taken))
        press(taken, cancel);
    (void)await([&] { return !visible(taken); }, 2000);

    // Over a file that is open in the Viewer: its tab shows what is there now.
    const auto noted = app.project().documentsRoot() + QStringLiteral("/readme.txt");
    CHECK(write(noted, mine) && !evaluate(root, QStringLiteral("openLocalFile('%1')").arg(noted)).isNull() &&
              await([&] { return open.contentFor(noted) && open.contentFor(noted)->loaded(); }),
          QStringLiteral("a readme.txt of the project is open in the Viewer"));
    CHECK(one(readme, noted) && idle(), QStringLiteral("and the device's is downloaded in its place"));
    settle(200);
    const auto* tab = open.contentFor(noted);
    CHECK(read(noted) == device.value(readme) && tab && tab->text().toUtf8() == QString::fromUtf8(device.value(readme)).toUtf8(),
          QStringLiteral("its tab shows the new bytes: \"%1\"").arg(tab ? tab->text().left(24).simplified() : QString()));
    const auto textOf = [&](const QString& path) {
        const auto* content = open.contentFor(path);
        return content ? content->text().toUtf8() : QByteArray{};
    };
    const auto fresh = QString::fromUtf8(device.value(readme)).toUtf8();
    evaluate(root, QStringLiteral("closeAllViewerTabs()"));
#ifdef Q_OS_WIN
    // One file, however its letters are written.
    const auto lettered = app.project().documentsRoot() + QStringLiteral("/ReadMe.txt");
    CHECK(QFile::remove(noted) && write(lettered, mine) && !evaluate(root, QStringLiteral("openLocalFile('%1')").arg(lettered)).isNull() &&
              await([&] { return textOf(lettered) == mine; }) && one(readme, noted) && idle(),
          QStringLiteral("the device's readme.txt is downloaded over a ReadMe.txt that is open"));
    CHECK(await([&] { return textOf(lettered) == fresh; }, 1000), QStringLiteral("its tab shows the new bytes: \"%1\"").arg(QString::fromUtf8(textOf(lettered).left(24)).simplified()));
    evaluate(root, QStringLiteral("closeAllViewerTabs()"));
    CHECK(QFile::remove(lettered), QStringLiteral("it is taken away"));
    // But in a folder that keeps capitals apart, where they are two.
    if (const auto apart = app.project().documentsRoot() + QStringLiteral("/capitals apart"); capitals::makeApart(apart)) {
        const auto edited = apart + QStringLiteral("/ReadMe.txt"), other = apart + QStringLiteral("/readme.txt");
        CHECK(write(edited, mine) && !evaluate(root, QStringLiteral("openLocalFile('%1')").arg(edited)).isNull() && await([&] { return textOf(edited) == mine; }),
              QStringLiteral("a ReadMe.txt is open in a folder that keeps capitals apart"));
        if (auto* content = open.contentFor(edited)) {
            content->setEditing(true);
            (void)content->overwrite(0, QByteArray("W"));
        }
        CHECK(one(readme, other) && idle() && read(other) == device.value(readme) && read(edited) == mine, QStringLiteral("the device's readme.txt is downloaded beside it"));
        settle(200);
        CHECK(!visible(root->findChild<QObject*>(QStringLiteral("downloadedOverDialog"))) && open.contentFor(edited) && open.contentFor(edited)->modified(),
              QStringLiteral("and nothing is asked about the edits in the other"));
        evaluate(root, QStringLiteral("openFiles.discardAll(); closeAllViewerTabs()"));
    } else {
        std::printf("file questions: no folder here keeps capitals apart, so that is not checked\n");
    }
#endif
    // Over a file that is open with edits not saved, made before or while it is read: the edits stay, and the person says
    // which of the two is wanted. A Save would else put the file from before in the place of the download, unasked.
    auto* overEdits = root->findChild<QObject*>(QStringLiteral("downloadedOverDialog"));
    const auto keep = QStringLiteral("Keep the edits"), show = QStringLiteral("Show the downloaded file");
    const auto over2 = [&] {
        evaluate(root, QStringLiteral("openFiles.discardAll(); closeAllViewerTabs()"));
        const bool made = write(noted, mine) && !evaluate(root, QStringLiteral("openLocalFile('%1')").arg(noted)).isNull() && await([&] { return textOf(noted) == mine; });
        auto* content = open.contentFor(noted);
        if (!made || !content)
            return static_cast<telemetry::ux::FileContent*>(nullptr);
        content->setEditing(true);
        (void)content->overwrite(0, QByteArray("W"));
        return one(readme, noted) && idle() && read(noted) == device.value(readme) ? content : nullptr;
    };
    auto* under = over2();
    CHECK(under && under->modified() && opened(overEdits), QStringLiteral("the device's readme.txt is downloaded over one with edits not saved, and that is asked about: %1 / %2")
                                                               .arg(title(overEdits), words(overEdits)));
    shot("-downloaded-over.png");
    settled(overEdits);
    press(overEdits, keep);
    CHECK(await([&] { return !visible(overEdits); }, 2000) && under && under->modified() && read(noted) == device.value(readme), QStringLiteral("the edits are kept, the download too"));
    // Undone, they can be done again. Till then the tab has the file from before, and says that it is not the one on the disk.
    const auto was = under ? under->editedBytes() : 0;
    CHECK(under && under->history()->undo() && !under->modified(), QStringLiteral("they are taken back with Undo"));
    settle(200);
    auto* discardItem = root->findChild<QObject*>(QStringLiteral("fileTabMenuAsItIs"));
    const auto frontTab = [&]() -> QObject* {
        const std::function<QQuickItem*(QQuickItem*)> look = [&](QQuickItem* item) -> QQuickItem* {
            if (item->objectName() == QLatin1String("fileTab") && item->property("front").toBool())
                return item;
            for (auto* child : item->childItems())
                if (auto* found = look(child))
                    return found;
            return nullptr;
        };
        auto* tabs = evaluate(root, QStringLiteral("viewerDock.tabs")).value<QQuickItem*>();
        return tabs ? look(tabs) : nullptr;
    };
    auto* tabItem = frontTab();
    const auto tabSays = tabItem ? tabItem->property("text").toString() : QString();
    const auto tabMenu = [&] {
        QKeyEvent key(QEvent::KeyPress, Qt::Key_F10, Qt::ShiftModifier);
        if (auto* item = frontTab())
            QCoreApplication::sendEvent(item, &key);
        settle(200);
    };
    tabMenu();
    const auto offered2 = discardItem && discardItem->property("visible").toBool() ? discardItem->property("text").toString() : QString();
    if (auto* menu = root->findChild<QObject*>(QStringLiteral("fileTabMenu")))
        QMetaObject::invokeMethod(menu, "close");
    CHECK(tabSays.contains(QStringLiteral("●")) && offered2 == QStringLiteral("S&how the downloaded file"), QStringLiteral("the tab is marked still, and its menu offers the other: \"%1\", \"%2\"").arg(tabSays, offered2));
    CHECK(under && under->history()->redo() && under->editedBytes() == was && under->modified(), QStringLiteral("and brought back with Redo: %1 of %2").arg(under ? under->editedBytes() : 0).arg(was));
    if (under)
        under->discard();
    CHECK(await([&] { return textOf(noted) == fresh; }, 1000), QStringLiteral("discarded later, they leave the downloaded file: \"%1\"").arg(QString::fromUtf8(textOf(noted).left(24)).simplified()));
    under = over2();
    CHECK(under && opened(overEdits), QStringLiteral("once more"));
    settled(overEdits);
    press(overEdits, show);
    CHECK(await([&] { return !visible(overEdits) && textOf(noted) == fresh; }, 2000) && under && !under->modified(), QStringLiteral("the downloaded file is shown, the edits dropped as was said"));
    // Undone, and the downloaded file taken from the menu.
    under = over2();
    CHECK(under && opened(overEdits), QStringLiteral("again"));
    settled(overEdits);
    press(overEdits, keep);
    settle(300);
    if (under)
        (void)under->history()->undo();
    settle(100);
    if (discardItem) {
        tabMenu();
        QMetaObject::invokeMethod(discardItem, "triggered");
    }
    CHECK(await([&] { return textOf(noted) == fresh; }, 1000), QStringLiteral("with no edits left, the menu shows the downloaded file"));
    if (auto* menu = root->findChild<QObject*>(QStringLiteral("fileTabMenu")))
        QMetaObject::invokeMethod(menu, "close");
    // Taken back in a floating Viewer while it is asked, they can be brought back: it is asked still.
    under = over2();
    CHECK(under && opened(overEdits) && under->history()->undo() && !under->modified(), QStringLiteral("the edits are taken back while it is asked"));
    settle(400);
    const auto withNone = words(overEdits);
    CHECK(visible(overEdits) && !withNone.contains(QStringLiteral("not saved")), QStringLiteral("the question stands, and its words are true: %1").arg(withNone));
    CHECK(under && under->history()->redo() && under->modified(), QStringLiteral("Redo brings them back"));
    settle(300);
    CHECK(visible(overEdits) && words(overEdits).contains(QStringLiteral("not saved")), QStringLiteral("and they are asked about: %1").arg(words(overEdits)));
    if (visible(overEdits))
        QMetaObject::invokeMethod(overEdits, "reject");
    settle(300);
    // Saved there while it is asked, over the download, which is another question: there is nothing to choose between any more.
    under = over2();
    CHECK(under && opened(overEdits) && !under->save().isEmpty() && read(noted) == device.value(readme) && under->saveOver().isEmpty(), QStringLiteral("the edits are saved while it is asked"));
    CHECK(await([&] { return !visible(overEdits); }, 1000) && read(noted) == QByteArray("Written by hand\n") && textOf(noted) == read(noted), QStringLiteral("the question goes by itself, and what was saved is there"));
    if (visible(overEdits))
        QMetaObject::invokeMethod(overEdits, "reject");
    settle(300);
    under = over2();
    CHECK(under && opened(overEdits), QStringLiteral("and again, to save them"));
    settled(overEdits);
    press(overEdits, keep);
    (void)await([&] { return !visible(overEdits); }, 2000);
    const auto refused = under ? under->save() : QString(), wrote = under ? under->saveOver() : QStringLiteral("not there");
    settle(200);
    CHECK(!refused.isEmpty() && wrote.isEmpty() && read(noted) == QByteArray("Written by hand\n") && textOf(noted) == read(noted), QStringLiteral("a Save puts them in its place, asked for by then"));
    CHECK(app.warnings() == 0, QStringLiteral("no QML warnings"));
    app.connection().disconnect();
    return finish();
#undef CHECK
}
