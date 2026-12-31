// The Viewer's tabs, which are the library's (TelemetryFilesTabs), in the client's own window, and what a person does with files
// that no other check pressed. The numbers are those of the list this was walked by (doc/DEVICE_FILES.md, "What a person can
// do with files"). Drives the real window, a device in this process, and a project that the released 1.6.0 saved. MIT.
#include "ViewerTabs.hpp"
#include "../device/HeldLink.hpp"
#include "App.hpp"
#include "DemoDevice.hpp"
#include <Telemetry/UX/DeviceBytes.hpp>
#include <Telemetry/UX/DeviceFileTransfers.hpp>
#include <Telemetry/UX/DeviceFilesModel.hpp>
#include <Telemetry/UX/FileContent.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QThread>
#include <QtCore/QUrl>
#include <QtGui/QClipboard>
#include <QtGui/QDesktopServices>
#include <QtGui/QGuiApplication>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>

namespace {
namespace ux = telemetry::ux;

bool await(const std::function<bool()>& done, int limit = 15000)
{
    QElapsedTimer time;
    time.start();
    while (!done() && time.elapsed() < limit) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QThread::msleep(1);
    }
    return done();
}
void settle(int milliseconds = 150) { (void)await([] { return false; }, milliseconds); }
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
    return QDir().mkpath(QFileInfo(path).absolutePath()) && file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
}
bool copyFolder(const QString& from, const QString& to)
{
    bool all = QDir(from).exists();
    for (QDirIterator each(from, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories); each.hasNext();) {
        const auto file = each.next();
        all = write(to + QLatin1Char('/') + QDir(from).relativeFilePath(file), read(file)) && all;
    }
    return all;
}
// The shown items of that name, by their place on the screen.
QList<QQuickItem*> items(QQuickItem* from, const QString& name)
{
    QList<QQuickItem*> out;
    const std::function<void(QQuickItem*)> look = [&](QQuickItem* item) {
        if (!item->isVisible())
            return;
        if (item->objectName() == name)
            out << item;
        for (auto* child : item->childItems())
            look(child);
    };
    if (from)
        look(from);
    std::sort(out.begin(), out.end(), [](QQuickItem* one, QQuickItem* other) {
        const auto a = one->mapToScene({}), b = other->mapToScene({});
        return a.y() < b.y() || (a.y() == b.y() && a.x() < b.x());
    });
    return out;
}
QQuickItem* item(QQuickItem* from, const QString& name)
{
    const auto all = items(from, name);
    return all.isEmpty() ? nullptr : all.first();
}
bool press(QQuickItem* on, Qt::MouseButton button = Qt::LeftButton)
{
    if (!on || !on->window())
        return false;
    QTest::mouseClick(on->window(), button, {}, on->mapToScene(QPointF(std::min(on->width() / 2, 40.0), on->height() / 2)).toPoint());
    settle(60);
    return true;
}
bool visible(QObject* object) { return object && object->property("visible").toBool(); }

// What this program gives to the desktop.
class Desktop : public QObject {
    Q_OBJECT
public:
    Desktop() { QDesktopServices::setUrlHandler(QStringLiteral("file"), this, "open"); }
    ~Desktop() override { QDesktopServices::unsetUrlHandler(QStringLiteral("file")); }
    QString take() { return std::exchange(last_, {}); }
    const QString& last() const { return last_; }
    Q_SLOT void open(const QUrl& url) { last_ = url.toLocalFile(); }

private:
    QString last_;
};
} // namespace

bool runViewerTabsCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder, const QString& screenshot)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool right, const QString& what) {
        ++checks;
        failed += right ? 0 : 1;
        std::printf("viewer tabs %s: %s\n", right ? "PASS" : "FAIL", qPrintable(what));
        std::fflush(stdout);
        return right;
    };
// Looked at before its words are made of what is there.
#define CHECK(right, what) ([&] { const bool holds = bool(right); return check(holds, what); }())
    const auto finish = [&] {
        std::printf("viewer tabs: %u checks, %u failed\n", checks, failed);
        return failed == 0;
    };
    const auto shot = [&](const char* suffix) {
        if (screenshot.isEmpty())
            return;
        const QFileInfo file(screenshot);
        settle(200);
        window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QLatin1String(suffix)));
        for (auto* other : QGuiApplication::topLevelWindows())
            if (auto* quick = qobject_cast<QQuickWindow*>(other); quick && quick != &window && quick->isVisible())
                quick->grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-over") + QLatin1String(suffix)));
    };
    Desktop desktop;
    auto* root = app.root();
    auto& files = app.deviceFiles();
    auto& open = app.openFiles();
    auto& transfers = app.fileTransfers();
    auto& connection = app.connection();
    window.resize(1280, 800);
    window.requestActivate();

    demo::DemoDevice peer;
    demo::DemoDevice::Options options;
    options.paused = true;
    options.deviceId = QStringLiteral("VIEWER-TABS");
    HeldLink link;
    const auto connects = [&] {
        return connection.connectTcpReference(QStringLiteral("127.0.0.1"), link.port()) && await([&] {
                   return connection.ready() && !connection.busy() && files.available() && !files.loading() &&
                          connection.identityState() == telemetry::integration::qt::ConnectionSession::IdentityState::Known;
               });
    };
    if (!CHECK(peer.start(options) && link.listen(peer.port()) && connects(), QStringLiteral("a device with files is connected")))
        return finish();

    auto* panel = evaluate(root, QStringLiteral("viewerDock.tabs")).value<QQuickItem*>();
    const auto tabs = [&] { return items(panel, QStringLiteral("fileTab")); };
    const auto named = [&] {
        QStringList out;
        for (auto* tab : tabs())
            out << (tab->property("text").toString() + QLatin1Char(' ') + tab->property("suffix").toString()).trimmed();
        return out;
    };
    const auto front = [&] {
        QString out;
        int marks = 0;
        for (auto* tab : tabs())
            if (tab->property("front").toBool() && ++marks)
                out = tab->property("name").toString();
        auto* viewer = evaluate(root, QStringLiteral("currentViewer()")).value<QObject*>();
        const auto shown = viewer ? viewer->property("fileName").toString() : QString();
        return marks == (shown.isEmpty() ? 0 : 1) && out == shown ? out : QStringLiteral("the tab %1 and the file %2").arg(out, shown);
    };
    const auto here = [&](const QString& name) { return await([&] { return front() == name; }, 1500); };
    // The keys, from where a person has them.
    const auto keysIn = [](const QQuickItem* in) {
        for (auto* at = in && in->window() ? in->window()->activeFocusItem() : nullptr; at; at = at->parentItem())
            if (at == in)
                return true;
        return false;
    };
    // Off the screen a window does not get the keys back by itself when a dialog or a menu has gone.
    const auto awake = [&](QWindow* to) {
        if (QGuiApplication::focusWindow() != to) {
            to->requestActivate();
            (void)await([&] { return QGuiApplication::focusWindow() == to; }, 1000);
            settle(50);
        }
        return to;
    };
    QWindow* at = &window;
    const auto key = [&](Qt::Key which, Qt::KeyboardModifiers with = {}) {
        QTest::keyClick(awake(at), which, with);
        settle(80);
    };
    auto* tree = root->findChild<QQuickItem*>(QStringLiteral("deviceFilesTree"));
    const auto elsewhere = [&] {
        evaluate(root, QStringLiteral("showPanelByName('files')"));
        if (auto* section = root->findChild<QObject*>(QStringLiteral("deviceFilesSection")))
            section->setProperty("expanded", true);
        (void)awake(&window);
        settle(100);
        tree = root->findChild<QQuickItem*>(QStringLiteral("deviceFilesTree"));
        if (tree)
            tree->forceActiveFocus(Qt::TabFocusReason);
        settle(50);
        return keysIn(tree);
    };
    const auto idle = [&] { return await([&] { return transfers.activeCount() == 0; }); };
    const auto device = [&](const QString& path) {
        evaluate(root, QStringLiteral("openDeviceFile({ path: '%1' })").arg(path));
        const auto done = idle();
        (void)awake(&window);
        settle(60);
        return done;
    };
    const auto copyOf = [&](const QString& path) { return ux::DeviceFileTransfers::localPathFor(evaluate(root, QStringLiteral("deviceFolder()")).toString(), path); };
    const auto local = [&](const QString& path) { return evaluate(root, QStringLiteral("openLocalFile('%1')").arg(path)).toInt() >= 0; };
    const auto find = [&](const char* name) { return panel->findChild<QObject*>(QLatin1String(name)); };
    const auto part = [&](const char* name) { return root->findChild<QObject*>(QLatin1String(name)); };
    const auto settings = QStringLiteral("/config/settings.csv"), events = QStringLiteral("/logs/events.csv"), readme = QStringLiteral("/readme.txt"),
               capture = QStringLiteral("/data/capture.bin"), descriptor = QStringLiteral("/telemetry/descriptor.bin");

    // 34. Nothing was downloaded: the item says so.
    const auto showDownloads = [&] {
        auto* entry = part("showDownloadsItem");
        auto* menu = entry ? entry->property("menu").value<QObject*>() : nullptr;
        if (!menu)
            return QStringLiteral("no such item");
        QMetaObject::invokeMethod(menu, "open");
        settle(200);
        const auto said = entry->property("text").toString();
        const bool enabled = entry->property("enabled").toBool();
        QMetaObject::invokeMethod(menu, "close");
        settle(100);
        if (enabled)
            QMetaObject::invokeMethod(entry, "triggered");
        settle(50);
        return enabled ? QStringLiteral("opens ") + desktop.take() : said;
    };
    CHECK(showDownloads() == QStringLiteral("Show &downloaded files (nothing downloaded yet)"), QStringLiteral("34 with nothing downloaded, Show downloaded files says so"));

    const auto opens = [&](const QString& file, bool creating) {
        evaluate(root, QStringLiteral("activateProject('%1', %2)").arg(file, creating ? QStringLiteral("true") : QStringLiteral("false")));
        const bool done = await([&] { return app.project().active() && !root->property("projectChanging").toBool() && QFileInfo(app.project().file()) == QFileInfo(file); });
        settle(400);
        return done;
    };
    const auto modes = [&] {
        QStringList out;
        for (const auto& each : evaluate(root, QStringLiteral("viewerDock.tabs.viewers().map(each => each.fileName + ' ' + each.shownMode)")).toList())
            out << each.toString();
        return out.join(QStringLiteral(" | "));
    };
    // 33. A project whose Viewer is shut, and was not open in this program yet: its files are looked at as they were once it is.
    const auto kept = QStringLiteral(CLIENT_SAVED_1_6_0);
    const auto ofOld = QStringLiteral("settings.csv text | events.csv hex | descriptor.bin hex | settings.csv table | notes.txt hex | notes.txt text");
    CHECK(copyFolder(kept, folder + QStringLiteral("/Shut")) && QFile::remove(folder + QStringLiteral("/Shut/.telemetry/layout.json")) && opens(folder + QStringLiteral("/Shut/project.tproj"), false) &&
              await([&] { return open.count() == 6; }, 3000) && !evaluate(root, QStringLiteral("viewerDock.isOpen")).toBool(),
          QStringLiteral("33 a project with six files, and the Viewer shut"));
    evaluate(root, QStringLiteral("showPanelByName('viewer')"));
    CHECK(await([&] { return tabs().size() == 6 && modes() == ofOld; }, 3000), QStringLiteral("33 the Viewer opened, each is as it was looked at: %1").arg(modes()));
    evaluate(root, QStringLiteral("closeProject(true)"));
    CHECK(await([&] { return !app.project().active() && open.count() == 0; }, 3000), QStringLiteral("and closed again"));

    // 13. A file opened past the window's own lists, by the session's files: a project is asked for first, and it opens then.
    auto* required = part("projectRequiredDialog");
    evaluate(root, QStringLiteral("files.open('%1')").arg(readme));
    CHECK(await([&] { return visible(required); }, 3000) && open.count() == 0, QStringLiteral("13 a file opened without a project asks for one first"));
    // Given up: the next project, whenever that is, does not open it.
    if (required)
        QMetaObject::invokeMethod(required, "reject");
    settle(100);
    CHECK(opens(folder + QStringLiteral("/First/First.tproj"), true) && !await([&] { return open.count() > 0; }, 600), QStringLiteral("13 given up, it is not opened by a later project"));
    evaluate(root, QStringLiteral("closeProject(true)"));
    CHECK(await([&] { return !app.project().active(); }, 3000), QStringLiteral("without a project again"));
    evaluate(root, QStringLiteral("files.open('%1')").arg(readme));
    CHECK(await([&] { return visible(required); }, 3000), QStringLiteral("13 asked once more"));
    if (required)
        QMetaObject::invokeMethod(required, "close");
    const auto project = folder + QStringLiteral("/Tabs/Tabs.tproj");
    if (!CHECK(opens(project, true) && idle() && await([&] { return front() == QStringLiteral("readme.txt"); }, 5000), QStringLiteral("13 and opens once there is one: %1").arg(front())))
        return finish();

    // 14, 15, and 8 of the specification: one number for the tab and the file, no tab "Files", each key once.
    CHECK(device(settings) && device(events) && here(QStringLiteral("events.csv")) && keysIn(panel), QStringLiteral("14 what is opened is in front, and has the keys: %1").arg(named().join(QStringLiteral(" | "))));
    CHECK(named() == QStringList({QStringLiteral("readme.txt"), QStringLiteral("settings.csv"), QStringLiteral("events.csv")}), QStringLiteral("14 a tab for each, in the order they were opened"));
    shot("-three.png");
    const auto noFiles = [&] { return item(panel, QStringLiteral("tabFiles")) == nullptr && item(panel, QStringLiteral("filesList")) == nullptr; };
    const bool beside = noFiles();
    evaluate(root, QStringLiteral("filesDock.close()"));
    settle(200);
    const bool alone = noFiles();
    window.resize(620, 800);
    settle(200);
    const bool narrow = noFiles();
    window.resize(1280, 800);
    CHECK(beside && alone && narrow && evaluate(root, QStringLiteral("filesDock.isOpen")).toBool() == false, QStringLiteral("8 never a tab \"Files\": beside the Files dock, with that closed, and in a narrow window"));
    evaluate(root, QStringLiteral("viewerDock.showFile('%1')").arg(copyOf(events)));
    settle(100);
    const bool inside = keysIn(panel);
    key(Qt::Key_Tab, Qt::ControlModifier);
    const auto first = front();
    key(Qt::Key_Tab, Qt::ControlModifier);
    const auto second = front();
    key(Qt::Key_Tab, Qt::ControlModifier | Qt::ShiftModifier);
    CHECK(inside && first == QStringLiteral("readme.txt") && second == QStringLiteral("settings.csv") && front() == QStringLiteral("readme.txt") && keysIn(panel),
          QStringLiteral("15 Ctrl+Tab with the keys in the file goes on by one, once: %1, %2, back %3").arg(first, second, front()));
    const bool outside = elsewhere();
    key(Qt::Key_Tab, Qt::ControlModifier);
    const auto third = front();
    const bool stayed = keysIn(tree);
    key(Qt::Key_Tab, Qt::ControlModifier | Qt::ShiftModifier);
    CHECK(outside && stayed && third == QStringLiteral("settings.csv") && front() == QStringLiteral("readme.txt"), QStringLiteral("15 and from the list of files, whose keys stay there: %1, back %2").arg(third, front()));
    // A table and a tree have Tab for themselves, and let this one go.
    CHECK(device(descriptor) && here(QStringLiteral("descriptor.bin")), QStringLiteral("15 the descriptor beside them"));
    if (auto* view = item(panel, QStringLiteral("descriptorTree")))
        view->forceActiveFocus(Qt::TabFocusReason);
    key(Qt::Key_Tab, Qt::ControlModifier | Qt::ShiftModifier);
    const auto ofTree = front();
    key(Qt::Key_Tab, Qt::ControlModifier | Qt::ShiftModifier);
    CHECK(ofTree == QStringLiteral("events.csv") && front() == QStringLiteral("settings.csv"), QStringLiteral("15 out of a tree and out of a table as well: %1, %2").arg(ofTree, front()));
    // The arrows on the tabs: the file follows.
    if (auto* tab = tabs().value(1))
        tab->forceActiveFocus(Qt::TabFocusReason);
    key(Qt::Key_Right);
    CHECK(front() == QStringLiteral("events.csv") && keysIn(tabs().value(2)), QStringLiteral("15 the arrows on the tabs change the file: %1").arg(front()));

    // 15. Every way to close.
    const auto left = [&] { return named().join(QStringLiteral(" | ")); };
    key(Qt::Key_W, Qt::ControlModifier);
    CHECK(tabs().size() == 3 && front() == QStringLiteral("descriptor.bin"), QStringLiteral("15 Ctrl+W in the Viewer closes the one in front, and no other: %1").arg(left()));
    (void)elsewhere();
    key(Qt::Key_W, Qt::ControlModifier);
    CHECK(tabs().size() == 2 && keysIn(tree), QStringLiteral("15 so it does from the list of files: %1").arg(left()));
    (void)device(events);
    (void)device(capture);
    press(tabs().value(0), Qt::MiddleButton);
    CHECK(named() == QStringList({QStringLiteral("settings.csv"), QStringLiteral("events.csv"), QStringLiteral("capture.bin")}) && front() == QStringLiteral("capture.bin"), QStringLiteral("15 the middle button closes the tab under it: %1").arg(left()));
    press(item(tabs().value(0), QStringLiteral("fileTabClose")));
    CHECK(named() == QStringList({QStringLiteral("events.csv"), QStringLiteral("capture.bin")}), QStringLiteral("15 its cross too: %1").arg(left()));
    const auto menuOn = [&](QQuickItem* tab) {
        auto* menu = find("fileTabMenu");
        press(tab, Qt::RightButton);
        (void)await([&] { return visible(menu); }, 1500);
        QStringList out;
        for (int at = 0; menu && at < menu->property("count").toInt(); ++at) {
            QQuickItem* each = nullptr;
            QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem*, each), Q_ARG(int, at));
            if (each && each->isVisible() && each->height() > 0 && !each->property("text").toString().isEmpty())
                out << each->property("text").toString().remove(QLatin1Char('&')).section(QLatin1Char('\t'), 0, 0) + (each->property("enabled").toBool() ? QString() : QStringLiteral(" [off]"));
        }
        return out;
    };
    const auto pick = [&](const char* name) {
        auto* menu = find("fileTabMenu");
        auto* entry = find(name);
        const bool can = entry && entry->property("enabled").toBool();
        if (menu)
            QMetaObject::invokeMethod(menu, "close");
        if (can)
            QMetaObject::invokeMethod(entry, "triggered");
        settle(120);
        return can;
    };
    (void)device(settings);
    (void)device(readme);
    (void)menuOn(tabs().value(1));
    CHECK(pick("fileTabMenuCloseRight") && named() == QStringList({QStringLiteral("events.csv"), QStringLiteral("capture.bin")}), QStringLiteral("15 Close tabs to the right: %1").arg(left()));
    (void)menuOn(tabs().value(1));
    CHECK(pick("fileTabMenuCloseOthers") && named() == QStringList{QStringLiteral("capture.bin")}, QStringLiteral("15 Close others: %1").arg(left()));
    const auto ofOne = menuOn(tabs().value(0));
    QMetaObject::invokeMethod(find("fileTabMenu"), "close");
    settle(100);
    CHECK(ofOne.mid(1, 2) == QStringList({QStringLiteral("Close others (only one tab) [off]"), QStringLiteral("Close tabs to the right (none to the right) [off]")}), QStringLiteral("15 with one tab the two say why not: %1").arg(ofOne.mid(1, 2).join(QStringLiteral(" | "))));
    (void)device(readme);
    key(Qt::Key_W, Qt::ControlModifier | Qt::ShiftModifier);
    CHECK(tabs().isEmpty() && item(panel, QStringLiteral("fileTabsEmpty")), QStringLiteral("15 Ctrl+Shift+W closes all, and the empty Viewer says how to open one"));
    shot("-empty.png");

    // 14. Files of one name, from either tree.
    const auto documents = app.project().documentsRoot();
    const auto one = documents + QStringLiteral("/a/readme.txt"), other = documents + QStringLiteral("/b/readme.txt");
    CHECK(write(one, "one\n") && write(other, "two\n") && device(readme) && local(one) && local(other) && await([&] { return tabs().size() == 3; }) &&
              named() == QStringList({QStringLiteral("readme.txt device"), QStringLiteral("readme.txt a"), QStringLiteral("readme.txt b")}),
          QStringLiteral("14 three files of one name say whose they are: %1").arg(left()));
    shot("-one-name.png");
    CHECK(local(copyOf(readme)) && tabs().size() == 3 && front() == QStringLiteral("readme.txt") && evaluate(root, QStringLiteral("currentViewer().content.localFile")).toString() == copyOf(readme),
          QStringLiteral("14 the device's file opened from the project's tree is the same tab"));

    // 22. The menu of a tab, whole; and what it does. 19, 20: the edits.
    evaluate(root, QStringLiteral("viewerDock.showFile('%1')").arg(one));
    settle(100);
    auto offered = menuOn(tabs().value(1));
    CHECK(offered == QStringList({QStringLiteral("Close"), QStringLiteral("Close others"), QStringLiteral("Close tabs to the right"), QStringLiteral("Close all"), QStringLiteral("Save a copy as…"),
                                  QStringLiteral("Copy path"), QStringLiteral("Copy local path"), QStringLiteral("Show in folder"), QStringLiteral("Open in another program")}),
          QStringLiteral("22 of a file that is the project's alone nothing is read again or written: %1").arg(offered.join(QStringLiteral(" | "))));
    CHECK(pick("fileTabMenuShow") && desktop.take() == QFileInfo(one).absolutePath(), QStringLiteral("22 Show in folder opens its folder"));
    evaluate(root, QStringLiteral("closeAllViewerTabs()"));
    app.device().setAllowMutations(true);
    (void)device(settings);
    const auto original = read(copyOf(settings));
    auto* content = open.contentFor(copyOf(settings));
    if (!CHECK(content && content->loaded() && !original.isEmpty(), QStringLiteral("a file to edit is open")))
        return finish();
    content->setEditing(true);
    (void)content->overwrite(0, QByteArray("Z"));
    CHECK(content->save().isEmpty() && content->overwrite(1, QByteArray("Y")) && content->modified() && await([&] { return named() == QStringList{QStringLiteral("settings.csv ●")}; }, 1500),
          QStringLiteral("14 edits not saved: %1").arg(left()));
    offered = menuOn(tabs().value(0));
    shot("-menu.png");
    CHECK(offered == QStringList({QStringLiteral("Close"), QStringLiteral("Close others (only one tab) [off]"), QStringLiteral("Close tabs to the right (none to the right) [off]"), QStringLiteral("Close all"),
                                  QStringLiteral("Read again from the device"), QStringLiteral("Write to the device…"), QStringLiteral("Restore the device's version…"), QStringLiteral("Discard the changes…"),
                                  QStringLiteral("Save a copy as…"), QStringLiteral("Copy path"), QStringLiteral("Copy local path"), QStringLiteral("Show in folder"), QStringLiteral("Open in another program")}),
          QStringLiteral("22 the thirteen of a device's file that was edited: %1").arg(offered.join(QStringLiteral(" | "))));
    const auto clipboard = [] { return QGuiApplication::clipboard()->text(); };
    CHECK(pick("fileTabMenuCopyPath") && clipboard() == settings, QStringLiteral("22 Copy path: %1").arg(clipboard()));
    (void)menuOn(tabs().value(0));
    CHECK(pick("fileTabMenuCopyLocal") && clipboard() == QDir::toNativeSeparators(copyOf(settings)), QStringLiteral("22 Copy local path"));
    (void)menuOn(tabs().value(0));
    CHECK(pick("fileTabMenuShow") && desktop.take() == QFileInfo(copyOf(settings)).absolutePath(), QStringLiteral("22 Show in folder"));
    (void)menuOn(tabs().value(0));
    CHECK(pick("fileTabMenuOutside") && desktop.take() == copyOf(settings), QStringLiteral("22 Open in another program"));
    // The questions of a file are its viewer's.
    const auto dialogOf = [&](const char* name) {
        auto* viewer = evaluate(root, QStringLiteral("currentViewer()")).value<QObject*>();
        return viewer ? viewer->findChild<QObject*>(QLatin1String(name)) : nullptr;
    };
    (void)menuOn(tabs().value(0));
    CHECK(pick("fileTabMenuRestore") && await([&] { return visible(dialogOf("restoreDeviceDialog")); }, 1500), QStringLiteral("20 Restore the device's version asks"));
    QMetaObject::invokeMethod(dialogOf("restoreDeviceDialog"), "reject");
    settle(100);
    (void)menuOn(tabs().value(0));
    CHECK(pick("fileTabMenuDiscard") && await([&] { return visible(dialogOf("hexDiscardDialog")); }, 1500) && content->modified(), QStringLiteral("20 Discard the changes asks"));
    QMetaObject::invokeMethod(dialogOf("hexDiscardDialog"), "reject");
    settle(100);
    // The same by the keys, while the Viewer has them.
    evaluate(root, QStringLiteral("viewerDock.showFile('%1')").arg(copyOf(settings)));
    settle(100);
    key(Qt::Key_C, Qt::AltModifier | Qt::ShiftModifier);
    const auto byKey = clipboard();
    key(Qt::Key_R, Qt::AltModifier | Qt::ShiftModifier);
    CHECK(byKey == settings && desktop.take() == QFileInfo(copyOf(settings)).absolutePath(), QStringLiteral("22 Alt+Shift+C and Alt+Shift+R do it too"));
    auto* replace = part("replaceCopyDialog");
    key(Qt::Key_R, Qt::ControlModifier);
    CHECK(idle() && await([&] { return tabs().size() == 2; }, 2000) && !visible(replace) && content->modified(), QStringLiteral("22, 28 Ctrl+R over a changed copy: the device's beside it, and nothing asked: %1").arg(left()));
    shot("-beside.png");
    // Whose is whose, wherever it is written from.
    const auto fileMenu = [&](const char* name) {
        auto* entry = part(name);
        auto* menu = entry ? entry->property("menu").value<QObject*>() : nullptr;
        if (menu)
            QMetaObject::invokeMethod(menu, "open");
        settle(150);
        const auto out = !entry || !entry->property("visible").toBool() ? QStringLiteral("not there") : entry->property("text").toString();
        if (menu)
            QMetaObject::invokeMethod(menu, "close");
        settle(80);
        return out;
    };
    const auto why = [&] { return evaluate(root, QStringLiteral("deviceWriter.blocked(frontViewer)")).toString(); };
    CHECK(menuOn(tabs().value(1)).filter(QStringLiteral("Write")).isEmpty() && (QMetaObject::invokeMethod(find("fileTabMenu"), "close"), settle(80), true) && fileMenu("menuWriteToDevice") == QStringLiteral("not there") &&
              why() == QStringLiteral("This is the device's file: open your copy to write it"),
          QStringLiteral("24 from the device's own file nothing is written, by its tab, by the menu File or by the toolbar: %1").arg(why()));
    CHECK(menuOn(tabs().value(0)).contains(QStringLiteral("Write your copy to the device…")) && (QMetaObject::invokeMethod(find("fileTabMenu"), "close"), settle(80), true) &&
              fileMenu("menuWriteToDevice") == QStringLiteral("&Write your copy to the device…"),
          QStringLiteral("24 the other one says that it is your copy"));
    evaluate(root, QStringLiteral("deviceWriter.ask(frontViewer)"));
    CHECK(await([&] { return visible(part("writeToDeviceQuestion")); }, 1500) && part("writeToDeviceQuestion")->property("title").toString().startsWith(QStringLiteral("Write your copy of settings.csv to ")),
          QStringLiteral("24 and so does the question: %1").arg(part("writeToDeviceQuestion")->property("title").toString()));
    QMetaObject::invokeMethod(part("writeToDeviceQuestion"), "reject");
    settle(100);
    // Another program is given the copy.
    evaluate(root, QStringLiteral("openDeviceFileAs({ path: '%1' }, 'external')").arg(settings));
    CHECK(idle() && await([&] { return !desktop.last().isEmpty(); }, 2000) && desktop.take() == copyOf(settings), QStringLiteral("22 Open with another program gives it your copy, not the device's file"));
    // Replace asks, by the window alone.
    evaluate(root, QStringLiteral("files.replaceCopy('%1')").arg(settings));
    CHECK(await([&] { return visible(replace); }, 2000) && find("filesQuestion") && !visible(find("filesQuestion")), QStringLiteral("28 Replace your copy asks, and the window alone: the library's own question stays away"));
    if (replace)
        QMetaObject::invokeMethod(replace, "reject");
    settle(200);
    CHECK(!visible(replace) && content->modified(), QStringLiteral("28 Cancel leaves the edits"));
    evaluate(root, QStringLiteral("closeViewerTab(1)"));
    evaluate(root, QStringLiteral("viewerDock.showFile('%1')").arg(copyOf(settings)));
    settle(150);
    key(Qt::Key_S, Qt::ControlModifier);
    CHECK(await([&] { return !content->modified(); }, 1500) && read(copyOf(settings)).startsWith("ZY"), QStringLiteral("19 Ctrl+S saves the copy"));

    // 21. Another program changed the copy: the tab shows what is there when the window gets the keys back.
    QQuickWindow aside;
    aside.resize(200, 100);
    aside.show();
    const auto away = [&](const std::function<void()>& meanwhile) {
        aside.requestActivate();
        (void)await([&] { return QGuiApplication::focusWindow() == &aside; }, 2000);
        meanwhile();
        window.requestActivate();
        (void)await([&] { return QGuiApplication::focusWindow() == &window; }, 2000);
        settle(200);
    };
    content->setEditing(false);
    auto outsideBytes = read(copyOf(settings));
    outsideBytes[0] = 'Q';
    away([&] { (void)write(copyOf(settings), outsideBytes); });
    content = open.contentFor(copyOf(settings));
    CHECK(content && content->bytes() == outsideBytes, QStringLiteral("21 a copy that another program changed is shown as it is"));

    // 19. Over what another program wrote meanwhile Save asks, wherever it is pressed; a write to the device, which saves first, says why not.
    content->setEditing(true);
    (void)content->overwrite(1, QByteArray("mine"));
    auto theirs = outsideBytes;
    theirs[1] = '#';
    (void)write(copyOf(settings), theirs);
    key(Qt::Key_S, Qt::ControlModifier);
    CHECK(await([&] { return visible(dialogOf("saveOverDialog")); }, 1500) && read(copyOf(settings)) == theirs && content->modified(), QStringLiteral("19 Ctrl+S asks before it goes over what another program wrote"));
    if (visible(dialogOf("saveOverDialog")))
        QMetaObject::invokeMethod(dialogOf("saveOverDialog"), "reject");
    settle(100);
    evaluate(root, QStringLiteral("deviceWriter.start(viewerDock.tabs.viewerOf('%1'))").arg(copyOf(settings)));
    CHECK(await([&] { return visible(part("writeToDeviceQuestion")); }, 1500) && !visible(dialogOf("saveOverDialog")) && read(copyOf(settings)) == theirs &&
              part("writeToDeviceQuestion")->property("problem").toString().startsWith(QStringLiteral("Not written: the copy could not be saved: settings.csv was written here by another program")),
          QStringLiteral("24 with edits over such a copy nothing is written: %1").arg(part("writeToDeviceQuestion")->property("problem").toString()));
    if (visible(part("writeToDeviceQuestion")))
        QMetaObject::invokeMethod(part("writeToDeviceQuestion"), "reject");
    settle(100);
    key(Qt::Key_S, Qt::ControlModifier);
    if (await([&] { return visible(dialogOf("saveOverDialog")); }, 1500))
        QMetaObject::invokeMethod(dialogOf("saveOverDialog"), "accept");
    CHECK(await([&] { return !content->modified(); }, 1500) && read(copyOf(settings)) == content->bytes() && read(copyOf(settings)).mid(1, 4) == "mine", QStringLiteral("19 and Replace saves mine"));
    outsideBytes = read(copyOf(settings));

    // 29. Before another project, a copy of this one, its end and the window's all edits are asked about, by name. While that is asked the Viewer may be a
    // window of its own: what is typed there meanwhile, in another file, is not what Discard is about.
    auto* all = evaluate(root, QStringLiteral("unsavedChanges")).value<QObject*>();
    for (const auto& [what, how] : {std::pair{"another project", "activateProject('%1/Other/Other.tproj', true)"}, std::pair{"a copy of the project", "saveProjectAs()"},
                                    std::pair{"the project's end", "closeProject()"}, std::pair{"the window's end", "window.close()"}}) {
        CHECK(local(copyOf(settings)) && device(readme) && await([&] { auto* other = open.contentFor(copyOf(readme)); return other && other->loaded(); }), QStringLiteral("29 two files, before %1").arg(QLatin1String(what)));
        QPointer<ux::FileContent> first(open.contentFor(copyOf(settings))), other(open.contentFor(copyOf(readme)));
        const auto place = copyOf(readme);
        first->setEditing(true);
        (void)first->overwrite(0, QByteArray("D"));
        evaluate(root, QString::fromLatin1(how).replace(QStringLiteral("%1"), folder));
        const bool asked = await([&] { return visible(all); }, 1500) && all->property("names").toStringList() == QStringList{QStringLiteral("settings.csv")};
        other->setEditing(true);
        (void)other->overwrite(0, QByteArray("K"));
        QMetaObject::invokeMethod(all, "discarded");
        settle(300);
        const bool again = visible(all) && all->property("names").toStringList() == QStringList{QStringLiteral("readme.txt")};
        if (!CHECK(asked && again && other && other->modified() && other->bytes().startsWith('K') && first && !first->modified() && app.project().active() && window.isVisible(),
                   QStringLiteral("29 before %1: Discard is about the file it named, and the other is asked about").arg(QLatin1String(what))))
            return finish();
        QMetaObject::invokeMethod(all, "reject");
        settle(200);
        CHECK(!visible(all) && other && other->modified() && app.project().active() && open.contentFor(place) && !root->property("quitting").toBool(), QStringLiteral("29 and Cancel leaves everything"));
        other->discard();
    }
    evaluate(root, QStringLiteral("closeAllViewerTabs()"));

    // 29. Closing with edits: Save, Discard, Cancel.
    const auto unsaved = [&] { return find("fileTabsUnsaved"); };
    const auto edits = [&](char to) {
        (void)local(copyOf(settings));
        settle(100);
        content = open.contentFor(copyOf(settings));
        if (!content)
            return false;
        content->setEditing(true);
        (void)content->overwrite(0, QByteArray(1, to));
        key(Qt::Key_W, Qt::ControlModifier);
        return await([&] { return visible(unsaved()); }, 1500) && tabs().size() == 1;
    };
    CHECK(edits('A'), QStringLiteral("29 a tab with edits not saved asks before it closes"));
    shot("-unsaved.png");
    QMetaObject::invokeMethod(unsaved(), "reject");
    settle(150);
    CHECK(tabs().size() == 1 && content->modified(), QStringLiteral("29 Cancel leaves it as it was"));
    CHECK(edits('B'), QStringLiteral("29 again"));
    QMetaObject::invokeMethod(unsaved(), "discarded");
    settle(150);
    CHECK(tabs().isEmpty() && read(copyOf(settings)) == outsideBytes, QStringLiteral("29 Discard closes it, and the copy is as it was saved"));
    CHECK(edits('C'), QStringLiteral("29 and once more"));
    QMetaObject::invokeMethod(unsaved(), "accept");
    settle(150);
    CHECK(tabs().isEmpty() && read(copyOf(settings)).startsWith('C'), QStringLiteral("29 Save saves it and closes it"));

    // 14, 24. Being written: the tab says so, and nothing else is offered of it meanwhile. The words of what is asked are --write-questions-check's.
    (void)local(copyOf(settings));
    settle(100);
    offered = menuOn(tabs().value(0));
    CHECK(offered.contains(QStringLiteral("Write to the device…")) && pick("fileTabMenuWrite") && await([&] { return visible(part("writeToDeviceQuestion")); }, 1500), QStringLiteral("24 Write to the device, from the tab, asks"));
    link.hold();
    QMetaObject::invokeMethod(part("writeToDeviceQuestion"), "accept");
    CHECK(await([&] { return named() == QStringList{QStringLiteral("settings.csv ↑")}; }, 3000), QStringLiteral("14 a file on its way to the device: %1").arg(left()));
    offered = menuOn(tabs().value(0));
    QMetaObject::invokeMethod(find("fileTabMenu"), "close");
    CHECK(offered.filter(QStringLiteral("[off]")) == QStringList({QStringLiteral("Close others (only one tab) [off]"), QStringLiteral("Close tabs to the right (none to the right) [off]"), QStringLiteral("Read again from the device [off]"),
                                                                  QStringLiteral("Write to the device… [off]"), QStringLiteral("Restore the device's version… [off]")}),
          QStringLiteral("24 meanwhile it is not read, written or restored: %1").arg(offered.filter(QStringLiteral("[off]")).join(QStringLiteral(" | "))));
    link.letGo();
    CHECK(idle() && await([&] { return named() == QStringList{QStringLiteral("settings.csv")}; }, 3000), QStringLiteral("24 and written"));
    app.device().setAllowMutations(false);
    offered = menuOn(tabs().value(0));
    QMetaObject::invokeMethod(find("fileTabMenu"), "close");
    CHECK(offered.contains(QStringLiteral("Write to the device… [off]")), QStringLiteral("24 not while the window is Read-only"));
    app.device().setAllowMutations(true);

    // 26. Write anyway, pressed in Transfers, after the device's file was another one than the copy was read from.
    const auto deviceFolder = evaluate(root, QStringLiteral("deviceFolder()")).toString();
    const auto held = [&](const QString& path) {
        const auto to = folder + QStringLiteral("/held.bin");
        QFile::remove(to);
        evaluate(root, QStringLiteral("files.download('%1', '%2')").arg(path, to));
        (void)idle();
        return read(to);
    };
    content = open.contentFor(copyOf(settings));
    auto record = held(settings);
    CHECK(content && record == read(copyOf(settings)), QStringLiteral("24 the device has the copy's bytes"));
    record[1] = char(record[1] ^ 0x20);
    (void)ux::DeviceBytes::keepBytes(deviceFolder, copyOf(settings), settings, record, QDateTime::currentDateTime().addSecs(-60));
    content->refreshReference();
    content->setEditing(true);
    (void)content->overwrite(0, QByteArray("W"));
    (void)content->save();
    evaluate(root, QStringLiteral("deviceWriter.start(viewerDock.tabs.viewerOf('%1'))").arg(copyOf(settings)));
    CHECK(idle() && await([&] { return visible(part("writeToDeviceConflict")); }, 3000), QStringLiteral("25 the device's file is another by now, and that is asked about"));
    QMetaObject::invokeMethod(part("writeToDeviceConflict"), "reject");
    evaluate(root, QStringLiteral("showPanelByName('transfers')"));
    settle(300);
    const auto anyway = [&] { return item(window.contentItem(), QStringLiteral("deviceFileTransferWriteAnyway")); };
    CHECK(anyway() && press(anyway()) && idle() && held(settings).startsWith('W'), QStringLiteral("26 Write anyway in Transfers writes it"));

    // What must never happen, in the words of the person who uses this. A colleague has changed the file on the device since it was
    // read here: a copy is not written over that without a word, and to look at the device's file does not make it so.
    evaluate(root, QStringLiteral("showPanelByName('viewer')"));
    evaluate(root, QStringLiteral("closeAllViewerTabs()"));
    CHECK(device(settings) && await([&] { return open.contentFor(copyOf(settings)) && open.contentFor(copyOf(settings))->loaded(); }), QStringLiteral("settings.csv is read as the device has it"));
    const auto onDevice = read(copyOf(settings));
    auto colleagues = onDevice;
    colleagues[2] = char(colleagues[2] ^ 0x01);
    content = open.contentFor(copyOf(settings));
    content->setEditing(true);
    (void)content->overwrite(0, QByteArray("M"));
    (void)content->save();
    const auto mineNow = read(copyOf(settings));
    // As it was read this morning: the device had this then, and has another one now.
    (void)ux::DeviceBytes::keepBytes(deviceFolder, copyOf(settings), settings, colleagues, QDateTime::currentDateTime().addSecs(-3600));
    content->refreshReference();
    CHECK(device(settings) && tabs().size() == 2, QStringLiteral("the device's file is looked at beside the copy"));
    evaluate(root, QStringLiteral("deviceWriter.start(viewerDock.tabs.viewerOf('%1'))").arg(copyOf(settings)));
    CHECK(idle() && await([&] { return visible(part("writeToDeviceConflict")); }, 3000), QStringLiteral("24 my copy is not written over what a colleague has changed there: that is said, and asked"));
    QMetaObject::invokeMethod(part("writeToDeviceConflict"), "reject");
    settle(200);
    CHECK(held(settings) == onDevice && read(copyOf(settings)) == mineNow, QStringLiteral("24 the device has what it had, and I have mine"));
    // Another board: the copy of the first is not written to it.
    demo::DemoDevice other2;
    auto boardB = options;
    boardB.deviceId = QStringLiteral("VIEWER-TABS-B");
    const auto ofA = copyOf(settings);
    connection.disconnect();
    CHECK(await([&] { return !connection.ready(); }) && other2.start(boardB) && connection.connectTcpReference(QStringLiteral("127.0.0.1"), other2.port()) && await([&] {
              return connection.ready() && !connection.busy() && files.available() && !files.loading() && connection.identityState() == telemetry::integration::qt::ConnectionSession::IdentityState::Known;
          }) && copyOf(settings) != ofA,
          QStringLiteral("another board is connected"));
    evaluate(root, QStringLiteral("viewerDock.showFile('%1')").arg(ofA));
    settle(150);
    const auto heldByB = held(settings);
    CHECK(why() == QStringLiteral("This copy is another device's: connect to it to write"), QStringLiteral("24 a copy of board A is not written to board B: %1").arg(why()));
    const auto listed = files.fileAt(files.indexOfPath(settings)).value(QStringLiteral("fileIndex")).toInt();
    CHECK(transfers.upload(settings, listed, ofA, evaluate(root, QStringLiteral("deviceFolder()")).toString(), true) < 0 && held(settings) == heldByB, QStringLiteral("24 nor by any other way"));
    connection.disconnect();
    // Two boards that do not say which one they are, on one port: they have one folder, and it is said of each step that it may be the other.
    demo::DemoDevice silent, silentToo;
    auto unnamed = options;
    unnamed.withoutId = true;
    const auto joins = [&](demo::DemoDevice& to) {
        connection.disconnect();
        return await([&] { return !connection.ready() && !connection.busy(); }) && connection.connectTcpReference(QStringLiteral("127.0.0.1"), to.port()) && await([&] {
                   return connection.ready() && !connection.busy() && files.available() && !files.loading() &&
                          connection.identityState() == telemetry::integration::qt::ConnectionSession::IdentityState::Absent;
               }) && (app.device().setAllowMutations(true), true);
    };
    evaluate(root, QStringLiteral("closeAllViewerTabs()"));
    evaluate(root, QStringLiteral("connectionController.activeFolderName = 'Serial COM6'"));
    CHECK(silent.start(unnamed) && silentToo.start(unnamed) && joins(silent) && device(settings) && copyOf(settings).contains(QStringLiteral("/Serial COM6/")), QStringLiteral("24 a board without an id: its copies are under its port"));
    content = open.contentFor(copyOf(settings));
    if (!CHECK(content && await([&] { return content->loaded(); }), QStringLiteral("24 and it is read")))
        return finish();
    content->setEditing(true);
    (void)content->overwrite(0, QByteArray("N"));
    (void)content->save();
    const auto said = [&](const char* dialog, const char* name) {
        auto* label = part(dialog) ? part(dialog)->findChild<QObject*>(QLatin1String(name)) : nullptr;
        return label && label->property("visible").toBool() ? label->property("text").toString() : QString();
    };
    const auto doubt = QStringLiteral("This device does not say which one it is: your copy was read at ");
    evaluate(root, QStringLiteral("deviceWriter.ask(viewerDock.tabs.viewerOf('%1'))").arg(copyOf(settings)));
    CHECK(await([&] { return visible(part("writeToDeviceQuestion")); }, 1500) && said("writeToDeviceQuestion", "writeToDeviceUnsure").startsWith(doubt) &&
              said("writeToDeviceQuestion", "writeToDeviceUnsure").endsWith(QStringLiteral(" from what was on Serial COM6 then.")),
          QStringLiteral("24 the question before a write says so: %1").arg(said("writeToDeviceQuestion", "writeToDeviceUnsure")));
    CHECK(part("writeToDeviceQuestion")->property("title").toString() == QStringLiteral("Write settings.csv to the device on Serial COM6?"), QStringLiteral("24 and its title names a place, no device: %1").arg(part("writeToDeviceQuestion")->property("title").toString()));
    shot("-unsaid.png");
    QMetaObject::invokeMethod(part("writeToDeviceQuestion"), "reject");
    settle(100);
    // The other one takes its place, with another file: as the record stands, what the first had was not this.
    CHECK(joins(silentToo), QStringLiteral("24 the other one, on the same port"));
    (void)ux::DeviceBytes::keepBytes(evaluate(root, QStringLiteral("deviceFolder()")).toString(), copyOf(settings), settings, colleagues, QDateTime::currentDateTime().addSecs(-3600));
    content->refreshReference();
    CHECK(device(settings) && tabs().size() == 2 && evaluate(root, QStringLiteral("files.factsOf('%1').unsure").arg(evaluate(root, QStringLiteral("frontViewer.content.localFile")).toString())).toString().startsWith(doubt),
          QStringLiteral("24 beside the copy it is said too"));
    shot("-unsaid-beside.png");
    evaluate(root, QStringLiteral("files.replaceCopy('%1')").arg(settings));
    CHECK(await([&] { return visible(replace); }, 1500) && said("replaceCopyDialog", "replaceCopyUnsure").startsWith(doubt), QStringLiteral("28 before my copy goes for it too: %1").arg(said("replaceCopyDialog", "replaceCopyUnsure")));
    QMetaObject::invokeMethod(replace, "reject");
    settle(100);
    evaluate(root, QStringLiteral("deviceWriter.start(viewerDock.tabs.viewerOf('%1'))").arg(copyOf(settings)));
    CHECK(idle() && await([&] { return visible(part("writeToDeviceConflict")); }, 3000) &&
              part("writeToDeviceConflict")->property("title").toString() == QStringLiteral("The device's settings.csv is not the one that was read") &&
              said("writeToDeviceConflict", "writeToDeviceEither") == QStringLiteral("It was changed there, or this is another device: it does not say which one it is."),
          QStringLiteral("24 nothing is written there, and the reason names both: %1").arg(said("writeToDeviceConflict", "writeToDeviceEither")));
    shot("-unsaid-conflict.png");
    QMetaObject::invokeMethod(part("writeToDeviceConflict"), "reject");
    settle(100);
    CHECK(held(settings) == onDevice && read(copyOf(settings)).startsWith('N'), QStringLiteral("24 it has its own, and I have mine"));
    evaluate(root, QStringLiteral("closeAllViewerTabs()"));
    connection.disconnect();
    evaluate(root, QStringLiteral("connectionController.activeFolderName = ''"));
    CHECK(await([&] { return !connection.ready(); }) && connects(), QStringLiteral("the first board again"));
    app.device().setAllowMutations(true);
    CHECK(device(settings), QStringLiteral("and its settings.csv"));
    evaluate(root, QStringLiteral("deviceWriter.ask(viewerDock.tabs.viewerOf('%1'))").arg(copyOf(settings)));
    settle(200);
    CHECK(said("writeToDeviceQuestion", "writeToDeviceUnsure").isEmpty(), QStringLiteral("24 of a board that says which one it is there is no doubt"));
    if (visible(part("writeToDeviceQuestion")))
        QMetaObject::invokeMethod(part("writeToDeviceQuestion"), "reject");
    evaluate(root, QStringLiteral("closeAllViewerTabs()"));

    // 26, 27. One runs and the others wait: the status bar says it and leads there; Cancel all.
    evaluate(root, QStringLiteral("showPanelByName('log')"));
    link.hold();
    const auto bench = folder + QStringLiteral("/bench");
    for (const auto& path : {capture, events, readme})
        evaluate(root, QStringLiteral("files.download('%1', '%2')").arg(path, bench + path));
    settle(200);
    auto* status = item(window.contentItem(), QStringLiteral("statusTransfers"));
    CHECK(status && status->property("text").toString().contains(QStringLiteral("capture.bin")), QStringLiteral("27 the status bar names the one that runs: %1").arg(status ? status->property("text").toString() : QString()));
    const bool hidden = item(window.contentItem(), QStringLiteral("deviceFilesCancelAll")) == nullptr;
    press(status);
    settle(200);
    auto* cancelAll = item(window.contentItem(), QStringLiteral("deviceFilesCancelAll"));
    CHECK(hidden && cancelAll, QStringLiteral("27 a press on it shows Transfers"));
    shot("-running.png");
    press(cancelAll);
    link.letGo();
    CHECK(idle() && !QFileInfo::exists(bench + capture) && !QFileInfo::exists(bench + events) && !QFileInfo::exists(bench + readme) && !item(window.contentItem(), QStringLiteral("statusTransfers")),
          QStringLiteral("26 Cancel all ends them, and leaves no file"));

    // 34. Where they are.
    const auto place = showDownloads();
    CHECK(place == QStringLiteral("opens ") + deviceFolder, QStringLiteral("34 Show downloaded files opens the device's folder"));

    // 15 in a window of its own: its keys go with it.
    evaluate(root, QStringLiteral("closeAllViewerTabs()"));
    (void)device(events);
    (void)device(readme);
    evaluate(root, QStringLiteral("viewerDock.isFloating = true"));
    settle(400);
    auto* its = panel->window();
    if (its)
        at = awake(its);
    evaluate(root, QStringLiteral("viewerDock.tabs.show('%1')").arg(copyOf(readme)));
    settle(100);
    key(Qt::Key_Tab, Qt::ControlModifier);
    const auto floated = front();
    key(Qt::Key_W, Qt::ControlModifier);
    CHECK(its && its != &window && floated == QStringLiteral("events.csv") && named() == QStringList{QStringLiteral("readme.txt")}, QStringLiteral("15 in a window of its own Ctrl+Tab and Ctrl+W work: %1, then %2").arg(floated, left()));
    evaluate(root, QStringLiteral("viewerDock.isFloating = false"));
    settle(300);
    at = awake(&window);

    // 9. How the two sections share the height is kept with the project. 33: so are the tabs and how each was looked at, the Viewer shut too.
    (void)elsewhere();
    auto* sections = root->findChild<QQuickItem*>(QStringLiteral("filesExplorerSections"));
    auto* upper = root->findChild<QQuickItem*>(QStringLiteral("projectFilesSection"));
    if (upper)
        upper->setProperty("expanded", true);
    settle(200);
    const auto share = [&] { return upper && sections ? upper->height() / sections->height() : 0.0; };
    const auto before = share();
    if (sections && upper) {
        const QPointF edge = upper->mapToScene(QPointF(upper->width() / 2, upper->height() + 2));
        QTest::mousePress(&window, Qt::LeftButton, {}, edge.toPoint());
        for (int step = 1; step <= 6; ++step)
            QTest::mouseMove(&window, (edge + QPointF(0, -20.0 * step)).toPoint());
        QTest::mouseRelease(&window, Qt::LeftButton, {}, (edge + QPointF(0, -120)).toPoint());
        settle(200);
    }
    const auto moved = share();
    (void)device(events);
    (void)local(copyOf(settings));
    settle(100);
    evaluate(root, QStringLiteral("viewerDock.tabs.viewerOf('%1').mode = 'hex'").arg(copyOf(events)));
    evaluate(root, QStringLiteral("viewerDock.tabs.viewerOf('%1').mode = 'text'").arg(copyOf(settings)));
    evaluate(root, QStringLiteral("viewerDock.close()"));
    settle(200);
    const auto were = modes();
    CHECK(evaluate(root, QStringLiteral("saveProject()")).toBool() && opens(folder + QStringLiteral("/Second/Second.tproj"), true) && open.count() == 0 && opens(project, false) && await([&] { return open.count() == 3; }, 3000),
          QStringLiteral("33 another project, and this one again"));
    CHECK(were == QStringLiteral("readme.txt text | events.csv hex | settings.csv text") && await([&] { return modes() == were; }, 3000), QStringLiteral("33 its tabs come back, each as it was looked at, though the Viewer was shut: %1").arg(modes()));
    (void)elsewhere();
    settle(200);
    CHECK(std::abs(moved - before) > 0.05 && std::abs(share() - moved) < 0.02, QStringLiteral("9 the two sections share the height as they were left: %1, moved to %2, now %3").arg(before, 0, 'f', 2).arg(moved, 0, 'f', 2).arg(share(), 0, 'f', 2));
    CHECK(connection.ready(), QStringLiteral("connected still"));

    // 33. A project of 1.6.0, as that program saved it, with nothing connected.
    connection.disconnect();
    settle(300);
    const auto old = folder + QStringLiteral("/Old");
    if (!CHECK(copyFolder(kept, old), QStringLiteral("33 the project that 1.6.0 saved is there")))
        return finish();
    const auto oldFile = QDir(old).entryList({QStringLiteral("*.tproj")}, QDir::Files).value(0);
    CHECK(opens(old + QLatin1Char('/') + oldFile, false) && await([&] { return open.count() == 6 && tabs().size() == 6; }, 5000), QStringLiteral("33 it opens with its six files: %1").arg(left()));
    settle(300);
    CHECK(modes() == ofOld, QStringLiteral("33 each as it was looked at: %1").arg(modes()));
    CHECK(named().mid(4) == QStringList({QStringLiteral("notes.txt a"), QStringLiteral("notes.txt b")}) && named().value(0) == QStringLiteral("settings.csv your copy") && named().value(3).startsWith(QStringLiteral("settings.csv device")),
          QStringLiteral("33 the two of one file are told apart: %1").arg(left()));
    CHECK(front() == QStringLiteral("settings.csv") && tabs().value(0)->property("front").toBool(), QStringLiteral("33 the first is in front, as in 1.6.0"));
    shot("-of-1.6.0.png");
    evaluate(root, QStringLiteral("closeAllViewerTabs()"));

    CHECK(app.warnings() == 0, QStringLiteral("no QML warnings"));
#undef CHECK
    return finish();
}

#include "ViewerTabs.moc"
