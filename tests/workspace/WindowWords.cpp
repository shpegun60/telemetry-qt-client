// The window's words are true: the Log names the filter it shows at every
// width; an & in a name stays in the menus; a command that is off says what it
// waits for, in the palette and in Files; every problem leads to a place; and a
// download whose connection ended while its place was chosen is said. MIT.
#include "WindowWords.hpp"
#include "App.hpp"
#include "DemoDevice.hpp"
#include "Device.hpp"
#include <Telemetry/UX/DeviceFileTransfers.hpp>
#include <Telemetry/UX/DeviceFilesModel.hpp>
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/EventLog.hpp>
#include <Telemetry/UX/FileContent.hpp>
#include <Telemetry/UX/UndoHistory.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <kddockwidgets/core/DockWidget.h>
#include <kddockwidgets/qtquick/views/DockWidget.h>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QDir>
#include <QtCore/QThread>
#include <QtCore/QUrl>
#include <QtGui/QAccessible>
#include <QtGui/QFontMetricsF>
#include <QtGui/QGuiApplication>
#include <QtGui/QMouseEvent>
#include <QtGui/QStyleHints>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <cstdio>
#include <functional>

namespace {
void settle(int milliseconds = 100)
{
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < milliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
}
bool await(const std::function<bool()>& done, int milliseconds = 15000)
{
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < milliseconds)
        settle(5);
    return done();
}
QQuickItem* find(QQuickItem* from, const QString& name)
{
    if (!from || !from->isVisible())
        return nullptr;
    if (from->objectName() == name)
        return from;
    for (auto* child : from->childItems())
        if (auto* found = find(child, name))
            return found;
    return nullptr;
}
// Shown, in any of the program's windows.
QQuickItem* shown(const QString& name)
{
    for (auto* window : QGuiApplication::allWindows())
        if (auto* quick = qobject_cast<QQuickWindow*>(window); quick && quick->isVisible())
            if (auto* found = find(quick->contentItem(), name))
                return found;
    return nullptr;
}
QVariant value(QObject* scope, const QString& text)
{
    QQmlExpression expression(qmlContext(scope), scope, text);
    return expression.evaluate();
}
// As a screen reader hears it: a menu's text without the marks of its keys.
QString spoken(QObject* object)
{
    auto* face = object ? QAccessible::queryAccessibleInterface(object) : nullptr;
    return face ? face->text(QAccessible::Name) : QString();
}
void hover(QQuickItem* item)
{
    if (!item)
        return;
    const auto at = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
    QMouseEvent move(QEvent::MouseMove, at, item->window()->mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QGuiApplication::sendEvent(item->window(), &move);
    settle();
}
} // namespace

// What is checked comes first: the words may tell what came of it.
#define CHECK(condition, words) [&] { const bool right = bool(condition); return check(right, words); }()

bool runWindowWordsCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder, const QString& screenshot)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool right, const QString& what) {
        ++checks;
        failed += right ? 0 : 1;
        std::printf("window words %s: %s\n", right ? "PASS" : "FAIL", qPrintable(what));
        std::fflush(stdout);
        return right;
    };
    auto* root = app.root();
    const auto evaluate = [&](const QString& text) { return value(root, text); };
    const auto show = [&](const char* panel) {
        QVariant done;
        QMetaObject::invokeMethod(root, "showPanelByName", Q_RETURN_ARG(QVariant, done), Q_ARG(QVariant, QString::fromLatin1(panel)));
        settle();
        return done.toBool();
    };
    const auto dock = [&](const char* name) -> QObject* {
        for (auto* object : root->findChildren<QObject*>())
            if (object->property("uniqueName").toString() == QLatin1StringView(name) && object->property("isOpen").isValid())
                return object;
        return nullptr;
    };
    const auto shot = [&](QQuickWindow* target, const char* suffix) {
        if (screenshot.isEmpty() || !target)
            return;
        const QFileInfo file(screenshot);
        settle(250);
        target->grabWindow().save(file.dir().filePath(file.completeBaseName() + QString::fromLatin1(suffix)));
    };
    QAccessible::setActive(true);
    // The offscreen platform has no hover of its own.
    QGuiApplication::styleHints()->setUseHoverEffects(true);
    window.resize(1280, 720);
    window.requestActivate();
    (void)QTest::qWaitForWindowActive(&window);

    // The Log's filter, chosen with the keys, through two changes of its width.
    app.eventLog().append(telemetry::ux::Severity::Info, QStringLiteral("Test"), QStringLiteral("An event"));
    app.eventLog().append(telemetry::ux::Severity::Error, QStringLiteral("Test"), QStringLiteral("An error"));
    show("log");
    auto* severity = shown(QStringLiteral("logSeverity"));
    auto* logDock = dock("telemetry.log");
    if (!CHECK(severity && logDock, QStringLiteral("the Log is shown with its filter")))
        return false;
    const auto words = [&] { return severity->property("displayText").toString(); };
    const auto rows = [&] { auto* list = shown(QStringLiteral("logView")); return list ? list->property("count").toInt() : -1; };
    const auto wide = [&](bool on) {
        logDock->setProperty("isFloating", true);
        settle(150);
        if (severity->window() && severity->window() != &window)
            severity->window()->resize(on ? 700 : 320, 240);
        settle(150);
        auto* panel = shown(QStringLiteral("logPanel"));
        return panel && (panel->width() < 360) == !on;
    };
    const auto fits = [&] {
        auto* text = severity->property("contentItem").value<QQuickItem*>();
        return text && text->width() + 1 >= QFontMetricsF(severity->property("font").value<QFont>()).horizontalAdvance(words());
    };
    CHECK(wide(true) && words() == QStringLiteral("All events") && fits(), QStringLiteral("wide: \"%1\"").arg(words()));
    severity->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(severity->window(), Qt::Key_Down);
    QTest::keyClick(severity->window(), Qt::Key_Down);
    settle();
    const int errors = app.eventLog().property("errorCount").toInt();
    CHECK(words() == QStringLiteral("Errors only") && rows() == errors, QStringLiteral("errors chosen: \"%1\", %2 of %3 events")
                                                                          .arg(words()).arg(rows()).arg(app.eventLog().count()));
    CHECK(wide(false) && words() == QStringLiteral("Errors") && rows() == errors && fits(),
          QStringLiteral("narrow, the same filter by the same name: \"%1\", %2 events").arg(words()).arg(rows()));
    shot(severity->window(), "-log-narrow.png");
    CHECK(wide(true) && words() == QStringLiteral("Errors only") && fits(), QStringLiteral("wide again: \"%1\"").arg(words()));
    QTest::keyClick(severity->window(), Qt::Key_Up);
    QTest::keyClick(severity->window(), Qt::Key_Up);
    settle();
    CHECK(words() == QStringLiteral("All events") && rows() == app.eventLog().count(),
          QStringLiteral("and every event can be chosen again: \"%1\", %2").arg(words()).arg(rows()));
    logDock->setProperty("isFloating", false);
    settle(150);
    window.requestActivate();

    // An & in the project's name, and in a step to undo.
    const auto bench = QDir(folder).filePath(QStringLiteral("R&D bench/R&D bench.tproj"));
    QVariant opened;
    QMetaObject::invokeMethod(root, "activateProject", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, bench), Q_ARG(QVariant, true));
    if (!CHECK(await([&] { return app.project().active() && !root->property("projectChanging").toBool(); }), QStringLiteral("the project R&D bench is open")))
        return false;
    settle(200);
    auto* recent = root->findChild<QObject*>(QStringLiteral("menuRecentProject_0"));
    CHECK(spoken(recent).startsWith(QStringLiteral("R&D bench — ")), QStringLiteral("File > Recent projects names it whole: \"%1\"").arg(spoken(recent)));
    telemetry::ux::UndoHistory::declareKind(QStringLiteral("check.words"));
    telemetry::ux::UndoFunctions target([](const QString&, const QVariantMap&, const QStringList&) { return telemetry::ux::UndoOutcome{}; },
                                        [] { return QString(); });
    app.workspaceHistory().record(QStringLiteral("Add R&D to the Watchlist"),
                                  {telemetry::ux::UndoPart{&target, QStringLiteral("check.words"), {{QStringLiteral("k"), 0}}, {{QStringLiteral("k"), 1}}}});
    settle();
    auto* undo = root->findChild<QObject*>(QStringLiteral("menuUndo"));
    CHECK(spoken(undo).startsWith(QStringLiteral("Undo: Add R&D to the Watchlist")), QStringLiteral("Edit > Undo too: \"%1\"").arg(spoken(undo)));
    const auto entry = [&](const QString& key, const QString& what) {
        return evaluate(QStringLiteral("workspaceActions.entries.find(entry => entry.key === '%1').%2").arg(key, what));
    };
    CHECK(evaluate(QStringLiteral("commandPalette.labelFor(workspaceActions.entries.find(entry => entry.key === 'undo'))")).toString() ==
              QStringLiteral("Undo: Add R&D to the Watchlist"),
          QStringLiteral("and the palette"));
    app.workspaceHistory().clear();

    // Commands that are off while the Watchlist is polled.
    const auto off = [&](const QString& key, const QString& reason) {
        const bool enabled = entry(key, QStringLiteral("action.enabled")).toBool();
        const auto said = entry(key, QStringLiteral("reason")).toString();
        CHECK(!enabled && said == reason, QStringLiteral("%1 is off: \"%2\"").arg(key, said));
    };
    auto* controller = root->findChild<QObject*>(QStringLiteral("connectionController"));
    QVariant done;
    QMetaObject::invokeMethod(controller, "select", Q_RETURN_ARG(QVariant, done), Q_ARG(QVariant, QStringLiteral("emulated")), Q_ARG(QVariant, QVariantMap{}));
    QMetaObject::invokeMethod(controller, "connectSelected", Q_RETURN_ARG(QVariant, done));
    if (!CHECK(await([&] { return app.connection().ready() && !app.connection().busy() && !app.deviceFiles().loading(); }),
               QStringLiteral("the emulated device is connected")))
        return false;
    evaluate(QStringLiteral("device.watch.addPaths(['measure/Voltage'])"));
    app.device().setWatchIntervalMs(200);
    show("files");
    auto* settings = shown(QStringLiteral("projectFilesSettings"));
    CHECK(settings && settings->isEnabled() && settings->property("disabledReason").isValid(), QStringLiteral("Project settings is there in Files"));
    evaluate(QStringLiteral("workspaceActions.pollWatchAction.trigger()"));
    if (!CHECK(await([&] { return app.device().watchActive(); }), QStringLiteral("the Watchlist is polled")))
        return false;
    const auto stop = QStringLiteral("Stop polling and wait for file transfers to finish.");
    off(QStringLiteral("saveProject"), stop);
    off(QStringLiteral("saveProjectAs"), stop);
    off(QStringLiteral("projectSettings"), stop);
    off(QStringLiteral("readWatch"), QStringLiteral("Stop polling first."));
    CHECK(settings && !settings->isEnabled() &&
              spoken(settings) == QStringLiteral("Project settings…") &&
              settings->property("disabledReason").toString() == QStringLiteral("stop polling and wait for file transfers first"),
          QStringLiteral("and its button in Files says why it is off: \"%1\"").arg(settings ? settings->property("disabledReason").toString() : QString()));

    // The palette's foot: why the entry under the pointer is off, whichever row
    // the pointer came from.
    evaluate(QStringLiteral("commandPalette.show()"));
    if (CHECK(await([&] { return shown(QStringLiteral("commandPaletteRow_saveProject")) != nullptr; }), QStringLiteral("the palette is open"))) {
        const auto foot = [&] { auto* item = shown(QStringLiteral("commandPaletteFooter")); return item ? item->property("text").toString() : QString(); };
        const auto at = [&](const char* row, const QString& reason) {
            hover(shown(QStringLiteral("commandPaletteRow_") + QString::fromLatin1(row)));
            CHECK(foot() == reason, QStringLiteral("the pointer on %1: \"%2\"").arg(QString::fromLatin1(row), foot()));
        };
        const auto nothing = entry(QStringLiteral("redo"), QStringLiteral("reason")).toString();
        CHECK(!nothing.isEmpty(), QStringLiteral("Redo is off for a reason of its own: \"%1\"").arg(nothing));
        at("saveProject", stop);
        at("redo", nothing);
        at("newProject", stop);
        at("saveProject", stop); // the same words from one row to the next
        shot(&window, "-palette.png");
        const auto keys = QStringLiteral("↑↓ Navigate   Enter Run   Esc Close");
        at("find", keys);
        evaluate(QStringLiteral("commandPalette.dismiss()"));
        settle();
    }
    evaluate(QStringLiteral("workspaceActions.pollWatchAction.trigger()"));
    CHECK(await([&] { return !app.device().watchActive() && !app.watchRecording().busy(); }), QStringLiteral("polling stopped"));

    // Every problem leads to a place: Enter on its row shows that panel in front.
    const struct {
        const char* key;
        const char* panel;
    } places[]{{"project.watch", "telemetry.watch"},       {"project.documents", "telemetry.files"},
               {"recording.storage", "telemetry.trend"},   {"workspace.defaults", "telemetry.log"},
               {"session.unsolicited", "telemetry.log"},   {"workspace.layout", "telemetry.log"},
               {"project.alone", "telemetry.files"},       {"device.of.tomorrow", "telemetry.log"}};
    for (const auto& place : places) {
        const auto key = QString::fromLatin1(place.key);
        auto* there = dock(place.panel);
        app.problems().raise(key, telemetry::ux::Severity::Error, QStringLiteral("Test"), QStringLiteral("Words of ") + key);
        if (there)
            QMetaObject::invokeMethod(there, "close");
        settle();
        QMetaObject::invokeMethod(root, "showProblems");
        settle(150);
        auto* list = shown(QStringLiteral("problemsList"));
        if (list) {
            list->setProperty("currentIndex", app.problems().keys().indexOf(key));
            list->forceActiveFocus(Qt::TabFocusReason);
            QTest::keyClick(list->window(), Qt::Key_Return);
        }
        settle(150);
        const auto* view = there ? there->property("dockWidget").value<KDDockWidgets::QtQuick::DockWidget*>() : nullptr;
        CHECK(list && view && there->property("isOpen").toBool() && view->dockWidget()->isCurrentTab(),
              QStringLiteral("Go to of %1 shows %2").arg(key, QString::fromLatin1(place.panel)));
        app.problems().resolve(key);
    }

    // A download whose place was chosen after the connection had ended.
    const int first = evaluate(QStringLiteral("files.connectionNumber")).toInt();
    const auto file = app.deviceFiles().fileAt(app.deviceFiles().indexOfPath(QStringLiteral("/readme.txt")));
    app.connection().disconnect();
    CHECK(!file.isEmpty() && await([&] { return !app.connection().ready(); }), QStringLiteral("disconnected, a file's place still to choose"));
    // The files are of that connection.
    const auto choose = [&](const char* dialog, const QVariant& pending, const char* property, int connection) {
        const int before = app.eventLog().count();
        if (auto* box = evaluate(QString::fromLatin1(dialog)).value<QObject*>()) {
            box->setProperty("pending", pending);
            box->setProperty("connectionNumber", connection);
            box->setProperty(property, QUrl::fromLocalFile(QDir(folder).filePath(QStringLiteral("readme.txt"))));
            QMetaObject::invokeMethod(box, "accepted");
        }
        settle();
        return app.eventLog().count() > before ? app.eventLog().text({0}) : QString();
    };
    const auto one = choose("saveFileDialog", file, "selectedFile", first);
    CHECK(one.contains(QStringLiteral("readme.txt not downloaded: the connection has ended. Connect and choose again.")), QStringLiteral("one file: \"%1\"").arg(one));
    const auto two = choose("saveFolderDialog", QVariantList{file, file}, "selectedFolder", first);
    CHECK(two.contains(QStringLiteral("2 device files not downloaded: the connection has ended. Connect and choose again.")), QStringLiteral("two files: \"%1\"").arg(two));

    // The device back, with another list of files: a place that was chosen for a
    // file of the first is not used, for this may be another device. A file that is
    // opened is found by its path, never another that has its old place in the list.
    demo::DemoDevice peer;
    demo::DemoDevice::Options options;
    options.paused = true;
    options.readMany = false; // two files fewer before the others
    options.profile = emulator::Profile::Basic;
    CHECK(peer.start(options) && app.connection().connectTcpReference(QStringLiteral("127.0.0.1"), peer.port()) &&
              await([&] { return app.connection().ready() && app.deviceFiles().available() && !app.deviceFiles().loading(); }),
          QStringLiteral("a device with fewer files is connected"));
    const auto now = app.deviceFiles().fileAt(app.deviceFiles().indexOfPath(QStringLiteral("/readme.txt")));
    CHECK(!now.isEmpty() && now.value(QStringLiteral("fileIndex")) != file.value(QStringLiteral("fileIndex")),
          QStringLiteral("its /readme.txt has another place in the list: %1, not %2")
              .arg(now.value(QStringLiteral("fileIndex")).toInt()).arg(file.value(QStringLiteral("fileIndex")).toInt()));
    auto& transfers = app.fileTransfers();
    const auto place = QDir(folder).filePath(QStringLiteral("readme.txt"));
    const auto read = [](const QString& path) {
        QFile in(path);
        return in.open(QIODevice::ReadOnly) ? in.readAll() : QByteArray();
    };
    const auto ended = [&] { return await([&] { return transfers.activeCount() == 0; }); };
    (void)choose("saveFileDialog", now, "selectedFile", evaluate(QStringLiteral("files.connectionNumber")).toInt());
    const auto whole = ended() ? read(place) : QByteArray();
    CHECK(!whole.isEmpty() && QFile::remove(place), QStringLiteral("it is saved: %1 bytes").arg(whole.size()));
    const auto late = choose("saveFileDialog", file, "selectedFile", first);
    CHECK(ended() && !QFileInfo::exists(place) && late.contains(QStringLiteral("readme.txt not downloaded: the connection is another one now. Choose again.")),
          QStringLiteral("a place chosen for a file of the first connection is not used on the next: \"%1\"").arg(late));
    const int tabs = app.openFiles().count();
    QMetaObject::invokeMethod(root, "openDeviceFile", Q_ARG(QVariant, QVariant(file)));
    CHECK(ended() && app.openFiles().count() == tabs + 1 && read(app.openFiles().data(app.openFiles().index(tabs), telemetry::ux::OpenFiles::LocalFileRole).toString()) == whole,
          QStringLiteral("so does one that is opened"));
    app.connection().disconnect();
    std::printf("window words: %u checks, %u failed\n", checks, failed);
    return failed == 0;
}
#undef CHECK
