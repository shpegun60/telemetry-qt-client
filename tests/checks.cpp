// Check drivers for the Telemetry Client program, kept out of the program itself.
// They run the real program window (App + Main.qml) against disposable emulators. MIT.
#include "App.hpp"
#include <Telemetry/TelemetryLog.hpp>
#include "connection/SmokeTest.hpp"
#include "device/Batch.hpp"
#include "device/CloseDuringCall.hpp"
#include "device/QuestionAndDecimals.hpp"
#include "device/CloseTogether.hpp"
#include "connection/Lifecycle.hpp"
#include "connection/EmulatedInputs.hpp"
#include "connection/LookAgain.hpp"
#include "connection/OneKind.hpp"
#include "project/KeptMapCheck.hpp"
#include "device/DeviceNamesCheck.hpp"
#include "device/DevicePlacesCheck.hpp"
#include "connection/StartKeys.hpp"
#ifdef TELEMETRY_CLIENT_SERIAL
#include <integration/qt/SerialPort.hpp>
#endif
#include "program/ClientCheck.hpp"
#include "watch/ArraysTab.hpp"
#include "watch/PlotDrops.hpp"
#include "watch/Watchlist.hpp"
#include "files/AskedWrite.hpp"
#include "files/EndpointRequests.hpp"
#include "files/WideValues.hpp"
#include "files/FileLifecycle.hpp"
#include "files/FileMenus.hpp"
#include "files/FileQuestions.hpp"
#include "files/ViewerTabs.hpp"
#include "files/FilesOnly.hpp"
#include "files/WriteQuestions.hpp"
#include "workspace/LogAndProblems.hpp"
#include "workspace/LogLines.hpp"
#include "workspace/Perspectives.hpp"
#include "workspace/RetiredPanels.hpp"
#include "workspace/CommandPalette.hpp"
#include "workspace/KeyboardWalk.hpp"
#include "workspace/KindWords.hpp"
#include "workspace/RowMenus.hpp"
#include "workspace/WindowWords.hpp"
#include "device/ValueLimitsCheck.hpp"
#include "device/EndpointSelectionUi.hpp"
#include "device/EndpointSelectionCheck.hpp"
#include "project/ProjectWorkflow.hpp"
#include "project/ProjectPresentationCheck.hpp"
#include "project/ProjectCloseCheck.hpp"
#include "project/ProjectDataCheck.hpp"
#include "project/RecentDoubleClick.hpp"
#include "NativeWarnings.hpp"
#include "recording/RecordingWindowCheck.hpp"
#include <DemoDevice.hpp>
#include <Device.hpp>

#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <Telemetry/UX/DeviceBytes.hpp>
#include <Telemetry/UX/UndoHistory.hpp>
#include <Telemetry/UX/UndoScope.hpp>
#include <Telemetry/UX/ColumnArrangement.hpp>
#include <Telemetry/UX/Wording.hpp>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtTest/QSignalSpy>
#include <QtTest/QTest>
#include <kddockwidgets/core/DockRegistry.h>
#include <kddockwidgets/core/DockWidget.h>
#include <kddockwidgets/core/Group.h>
#include <QtCore/QDateTime>
#include <QtGui/QWheelEvent>

#include <QtCore/QCommandLineParser>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QItemSelectionModel>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMap>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtCore/QThread>
#include <QtCore/QUrl>
#include <QtGui/QColor>
#include <QtGui/QClipboard>
#include <QtGui/QFont>
#include <QtGui/QFontMetricsF>
#include <QtGui/QGuiApplication>
#include <QtGui/QPalette>
#include <QtGui/QImage>
#include <QtGui/QKeyEvent>
#include <QtGui/QMouseEvent>
#include <QtQml/QQmlComponent>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQml/QQmlIncubator>
#include <QtQml/QJSValue>
#include <QtQml/private/qqmlengine_p.h>
#include <QtCore/private/qabstractanimation_p.h>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <cstdio>
#include <algorithm>
#include <functional>
#include <limits>

namespace {
void wait(int milliseconds)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < milliseconds)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
}

// The count Qt's "items in the process of being created at engine destruction"
// warning reports. incubatingObjectCount() is another count: the controls of a
// delegate dropped half made stay counted here alone.
int creationsInProgress(QQmlEngine& engine)
{
    return QQmlEnginePrivate::get(&engine)->inProgressCreations;
}

void printCreations(QQmlEngine& engine, const char* where)
{
    auto* controller = engine.incubationController();
    std::printf("creations %s: in progress=%d incubating=%d\n", where, creationsInProgress(engine),
                controller ? controller->incubatingObjectCount() : -1);
}

// A real press and release delivered to the item's window, as a mouse would.
bool click(QQuickItem* item)
{
    if (!item || !item->window() || !item->isVisible())
        return false;
    auto* window = item->window();
    const QPointF scene = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
    const QPointF global = window->mapToGlobal(scene);
    QMouseEvent press(QEvent::MouseButtonPress, scene, scene, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QGuiApplication::sendEvent(window, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, scene, scene, global, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QGuiApplication::sendEvent(window, &release);
    wait(400);
    return true;
}

// KDDockWidgets title bars are visual children: follow childItems().
QQuickItem* findTitleBar(QQuickItem* item, const QString& title)
{
    if (!item || !item->isVisible())
        return nullptr;
    if (item->property("floatButton").isValid() && item->property("title").toString() == title)
        return item;
    for (auto* child : item->childItems())
        if (auto* found = findTitleBar(child, title))
            return found;
    return nullptr;
}

QQuickItem* titleBar(const QString& title)
{
    for (auto* window : QGuiApplication::allWindows())
        if (auto* quick = qobject_cast<QQuickWindow*>(window); quick && quick->isVisible())
            if (auto* found = findTitleBar(quick->contentItem(), title))
                return found;
    return nullptr;
}

// An item by its objectName in any of the program's windows, popups included.
QQuickItem* findItem(const QString& name)
{
    const std::function<QQuickItem*(QQuickItem*)> search = [&](QQuickItem* item) -> QQuickItem* {
        if (!item)
            return nullptr;
        if (item->objectName() == name)
            return item;
        for (auto* child : item->childItems())
            if (auto* found = search(child))
                return found;
        return nullptr;
    };
    for (auto* window : QGuiApplication::allWindows())
        if (auto* quick = qobject_cast<QQuickWindow*>(window))
            if (auto* found = search(quick->contentItem()))
                return found;
    return nullptr;
}

// The shown item of that name: a view's hidden tabs keep theirs too.
QQuickItem* findVisibleItem(const QString& name)
{
    const std::function<QQuickItem*(QQuickItem*)> search = [&](QQuickItem* item) -> QQuickItem* {
        if (!item || !item->isVisible())
            return nullptr;
        if (item->objectName() == name)
            return item;
        for (auto* child : item->childItems())
            if (auto* found = search(child))
                return found;
        return nullptr;
    };
    for (auto* window : QGuiApplication::allWindows())
        if (auto* quick = qobject_cast<QQuickWindow*>(window))
            if (auto* found = search(quick->contentItem()))
                return found;
    return nullptr;
}

// Every view in the window with more than it shows moves under the wheel.
// Returns those that do not, by name; prints which were tried.
QStringList stuckViews(QQuickWindow& window)
{
    QStringList stuck, triedNames;
    int tried = 0;
    const auto nameOf = [](QQuickItem* item) {
        QString path;
        for (auto* at = item; at && path.size() < 200; at = at->parentItem())
            if (!at->objectName().isEmpty())
                path = path.isEmpty() ? at->objectName() : at->objectName() + QLatin1Char('/') + path;
        return path.isEmpty() ? QString::fromLatin1(item->metaObject()->className()) : path;
    };
    const std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
        if (!item->isVisible())
            return;
        // What of it can be seen: its rectangle cut by every clipping parent
        // and the window. A view as tall as all its rows but cut off is the
        // case that matters: it has more than it shows and must scroll.
        QRectF seen = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
        for (auto* at = item->parentItem(); at; at = at->parentItem())
            if (at->clip())
                seen = seen.intersected(at->mapRectToScene(QRectF(0, 0, at->width(), at->height())));
        seen = seen.intersected(QRectF(QPointF{}, window.size()));
        if (item->inherits("QQuickFlickable") && seen.width() > 20 && seen.height() > 20 &&
            item->property("contentHeight").toReal() > seen.height() + 4) {
            ++tried;
            triedNames << nameOf(item);
            const auto before = item->property("contentY").toReal();
            const QPointF centre = seen.center();
            const auto turn = [&](int dy) {
                QWheelEvent wheel(centre, window.mapToGlobal(centre), QPoint(), QPoint(0, dy), Qt::NoButton,
                                  Qt::NoModifier, Qt::NoScrollPhase, false);
                QCoreApplication::sendEvent(&window, &wheel);
                wait(80);
            };
            turn(-360);
            if (qAbs(item->property("contentY").toReal() - before) < 0.5)
                turn(360);  // at its end already: back the other way
            if (qAbs(item->property("contentY").toReal() - before) < 0.5)
                stuck << nameOf(item);
            item->setProperty("contentY", before);
        }
        for (auto* child : item->childItems())
            walk(child);
    };
    walk(window.contentItem());
    std::printf("scrolling: %d views with more than they show (%s), %d stuck%s%s\n", tried,
                qPrintable(triedNames.join(QStringLiteral(", "))), int(stuck.size()), stuck.isEmpty() ? "" : ": ",
                qPrintable(stuck.join(QStringLiteral(", "))));
    return stuck;
}

// Typing into the focused item, one key at a time, as a keyboard would.
void type(QQuickWindow& window, const QString& text)
{
    for (const auto character : text) {
        QKeyEvent press(QEvent::KeyPress, 0, Qt::NoModifier, QString(character));
        QGuiApplication::sendEvent(&window, &press);
        QKeyEvent release(QEvent::KeyRelease, 0, Qt::NoModifier, QString(character));
        QGuiApplication::sendEvent(&window, &release);
    }
    wait(50);
}

QVariant call(QObject* root, const char* function, const QVariant& argument = {}, const QVariant& second = {})
{
    QVariant result;
    if (second.isValid())
        QMetaObject::invokeMethod(root, function, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, argument),
                                  Q_ARG(QVariant, second));
    else if (argument.isValid())
        QMetaObject::invokeMethod(root, function, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, argument));
    else
        QMetaObject::invokeMethod(root, function, Q_RETURN_ARG(QVariant, result));
    return result;
}

QObject* dock(QObject* root, const QString& uniqueName)
{
    for (auto* object : root->findChildren<QObject*>())
        if (object->property("uniqueName").toString() == uniqueName && object->property("isOpen").isValid())
            return object;
    return nullptr;
}

bool layoutMatches(QObject* root, const QString& expected)
{
    QVariant state;
    QMetaObject::invokeMethod(root, "layoutState", Q_RETURN_ARG(QVariant, state));
    const auto s = state.toMap();
    QStringList shown;
    for (auto i = s.cbegin(); i != s.cend(); ++i)
        shown << i.key() + QLatin1Char('=') + (i.value().toBool() ? QStringLiteral("1") : QStringLiteral("0"));
    std::printf("layout %s\n", qPrintable(shown.join(QLatin1Char(' '))));
    if (expected == QStringLiteral("restored"))
        return s["restored"].toBool() && s["batch"].toBool() && s["tree"].toBool() &&
               s["treeFloating"].toBool() && s["trend"].toBool() && s["trendFloating"].toBool() &&
               !s["endpoint"].toBool();
    return !s["restored"].toBool() && !s["batch"].toBool() && s["tree"].toBool() &&
           !s["treeFloating"].toBool() && s["trend"].toBool() && !s["trendFloating"].toBool() &&
           s["endpoint"].toBool() && s["watch"].toBool();
}

QObject* panelMenuItem(QObject* root, const QString& key)
{
    auto* bar = root->property("menuBar").value<QObject*>();
    if (!bar) return nullptr;
    QQmlContext context(QQmlEngine::contextForObject(bar));
    context.setContextProperty(QStringLiteral("wantedPanelItem"), QStringLiteral("viewPanel_") + key);
    QQmlExpression expression(&context, bar, QStringLiteral(R"JS((function() {
        function scan(menu) {
            for (let i = 0; i < menu.count; ++i) {
                const item = menu.itemAt(i)
                if (item && item.objectName === wantedPanelItem) return item
                if (item && item.subMenu) { const found = scan(item.subMenu); if (found) return found }
            }
            return null
        }
        for (let i = 0; i < count; ++i) { const found = scan(menuAt(i)); if (found) return found }
        return null
    })())JS"));
    return expression.evaluate().value<QObject*>();
}

bool workspaceChecks(telemetry_client::App& app, QQuickWindow& window, const QString& screenshot)
{
    window.resize(1280, 720);
    auto* root = app.root();
    auto* views = root->findChild<QObject*>(QStringLiteral("workspaceViews"));
    auto* actions = root->findChild<QObject*>(QStringLiteral("workspaceActions"));
    unsigned passed = 0, failed = 0;
    const auto expect = [&](bool ok, const char* message) {
        std::printf("workspace %s: %s\n", ok ? "PASS" : "FAIL", message);
        (ok ? passed : failed)++;
    };
    expect(views && actions, "one Views and Actions registry belongs to the window");
    if (!views || !actions) return false;
    const QMap<QString, QString> names{
        {QStringLiteral("tree"), QStringLiteral("telemetry.tree")},
        {QStringLiteral("watch"), QStringLiteral("telemetry.watch")},
        {QStringLiteral("plot"), QStringLiteral("telemetry.plot")},
        {QStringLiteral("arrays"), QStringLiteral("telemetry.arrays")},
        {QStringLiteral("trend"), QStringLiteral("telemetry.trend")},
        {QStringLiteral("details"), QStringLiteral("telemetry.endpoint")},
        {QStringLiteral("files"), QStringLiteral("telemetry.files")},
        {QStringLiteral("problems"), QStringLiteral("telemetry.problems")},
        {QStringLiteral("transfers"), QStringLiteral("telemetry.transfers")},
        {QStringLiteral("viewer"), QStringLiteral("telemetry.viewer")},
        {QStringLiteral("batch"), QStringLiteral("telemetry.batch")},
        {QStringLiteral("log"), QStringLiteral("telemetry.log")},
        {QStringLiteral("plot2"), QStringLiteral("telemetry.plot.2")},
        {QStringLiteral("plot3"), QStringLiteral("telemetry.plot.3")},
        {QStringLiteral("plot4"), QStringLiteral("telemetry.plot.4")},
        {QStringLiteral("plot5"), QStringLiteral("telemetry.plot.5")}};
    QVariant keys = call(views, "keys");
    if (keys.metaType() == QMetaType::fromType<QJSValue>()) keys = keys.value<QJSValue>().toVariant();
    expect(keys.toList().size() == names.size(), "the registry exposes the sixteen stable panel keys, Plot 2 to Plot 5 among them");
    for (auto i = names.cbegin(); i != names.cend(); ++i) {
        auto* panel = dock(root, i.value());
        auto* item = panelMenuItem(root, i.key());
        const bool opened = call(root, "showPanelByName", i.key()).toBool();
        wait(20);
        const bool checked = item && item->property("checked").toBool();
        if (panel) QMetaObject::invokeMethod(panel, "close");
        wait(20);
        const bool closed = panel && !panel->property("isOpen").toBool() && item && !item->property("checked").toBool();
        expect(panel && opened && checked && closed, qPrintable(QStringLiteral("named panel and menu stay in sync: ") + i.key()));
    }
    expect(!call(root, "showPanelByName", QStringLiteral("unknown-view")).toBool(), "an unknown panel is refused");
    call(root, "resetLayout");
    wait(150);
    bool resetChecks = true;
    for (auto i = names.cbegin(); i != names.cend(); ++i) {
        auto* panel = dock(root, i.value());
        auto* item = panelMenuItem(root, i.key());
        resetChecks = resetChecks && panel && item &&
            panel->property("isOpen").toBool() == item->property("checked").toBool();
    }
    expect(resetChecks, "every View checkmark follows a layout reset");
    const int fullMinimum = window.minimumWidth();
    window.resize(900, 600);
    wait(150);
    bool boundedDocks = fullMinimum > 900 && window.width() >= fullMinimum;
    for (const auto& key : {QStringLiteral("tree"), QStringLiteral("watch"), QStringLiteral("trend"), QStringLiteral("details"), QStringLiteral("files")}) {
        auto* item = qobject_cast<QQuickItem*>(dock(root, names.value(key)));
        const auto rect = item ? item->mapRectToScene(QRectF(0, 0, item->width(), item->height())) : QRectF{};
        boundedDocks = boundedDocks && item && rect.left() >= 0 && rect.right() <= window.width() + 1;
    }
    expect(boundedDocks, "the host enforces the live docking minimum rather than clipping a narrow layout");
    window.resize(1280, 720);
    for (const auto& key : {QStringLiteral("tree"), QStringLiteral("files"), QStringLiteral("trend"), QStringLiteral("details")}) {
        if (auto* item = dock(root, names.value(key))) QMetaObject::invokeMethod(item, "close");
    }
    wait(150);
    expect(window.minimumWidth() < fullMinimum && window.width() == 1280,
           "closing columns relaxes the host minimum without shrinking a valid window");
    call(root, "resetLayout");
    wait(150);
    expect(window.minimumWidth() >= fullMinimum, "layout reset publishes its docking minimum again");
    auto* problemsDock = dock(root, QStringLiteral("telemetry.problems"));
    if (problemsDock) QMetaObject::invokeMethod(problemsDock, "close");
    window.contentItem()->forceActiveFocus();
    QKeyEvent showProblems(QEvent::KeyPress, Qt::Key_M, Qt::ControlModifier | Qt::ShiftModifier);
    QGuiApplication::sendEvent(&window, &showProblems);
    wait(100);
    expect(problemsDock && problemsDock->property("isOpen").toBool(),
           "the standalone Problems Action owns its window shortcut");
    auto* zoomIn = root->findChild<QObject*>(QStringLiteral("commandZoomIn"));
    auto* menuZoom = root->findChild<QObject*>(QStringLiteral("menuZoomIn"));
    auto* connect = root->findChild<QObject*>(QStringLiteral("connectButton"));
    auto* menuConnect = root->findChild<QObject*>(QStringLiteral("menuConnect"));
    expect(zoomIn && menuZoom && menuZoom->property("action").value<QObject*>() == zoomIn &&
           connect && menuConnect && connect->property("action").value<QObject*>() == menuConnect->property("action").value<QObject*>(),
           "menus and toolbar borrow the same Action objects");
    app.zoom().reset();
    int changes = 0;
    const auto changed = QObject::connect(&app.zoom(), &telemetry_client::Zoom::changed, &window, [&] { ++changes; });
    const bool clicked = menuZoom && QMetaObject::invokeMethod(menuZoom, "click");
    wait(50);
    expect(clicked && app.zoom().percent() == 110 && changes == 1, "a menu click executes its shared command exactly once");
    window.contentItem()->forceActiveFocus();
    QKeyEvent plus(QEvent::KeyPress, Qt::Key_Plus, Qt::ControlModifier, QStringLiteral("+"));
    QGuiApplication::sendEvent(&window, &plus);
    wait(50);
    expect(app.zoom().percent() == 125 && changes == 2, "the shortcut executes once without a duplicate handler");
    auto* resetZoom = root->findChild<QObject*>(QStringLiteral("commandResetZoom"));
    if (resetZoom) QMetaObject::invokeMethod(resetZoom, "trigger");
    wait(50);
    expect(app.zoom().percent() == 100 && changes == 3, "the shared Reset action returns to the normal scale");
    QObject::disconnect(changed);
    // S4-F: View > Protocol terms in messages - one shared Action that turns
    // Telemetry.UX's developer view on and off, kept in the settings.
    auto* terms = root->findChild<QObject*>(QStringLiteral("commandProtocolTerms"));
    auto* menuTerms = root->findChild<QObject*>(QStringLiteral("menuProtocolTerms"));
    expect(terms && menuTerms && menuTerms->property("action").value<QObject*>() == terms &&
               !terms->property("checked").toBool() && !telemetry::ux::Wording::termsShown(),
           "View > Protocol terms in messages is one shared Action, off by default");
    if (terms) QMetaObject::invokeMethod(terms, "trigger");
    wait(50);
    expect(terms && terms->property("checked").toBool() && telemetry::ux::Wording::termsShown(),
           "Protocol terms turns the developer view on");
    if (terms) QMetaObject::invokeMethod(terms, "trigger");
    wait(50);
    expect(terms && !terms->property("checked").toBool() && !telemetry::ux::Wording::termsShown(),
           "and off again");
    {
        QTemporaryDir folder;
        const auto ini = folder.filePath(QStringLiteral("ui.ini"));
        telemetry_client::ProtocolTerms kept(ini);
        const bool startsOff = !kept.on();
        kept.setOn(true);
        telemetry_client::ProtocolTerms reloaded(ini);
        expect(startsOff && reloaded.on() &&
                   QSettings(ini, QSettings::IniFormat).value(QStringLiteral("view/protocolTerms")).toBool(),
               "Protocol terms is kept in the settings and read back");
        reloaded.setOn(false);
    }
    // CO-1: the columns the user arranged, kept beside the zoom and read back;
    // Reset Columns is a step of the window's Undo.
    {
        auto* store = telemetry::ux::ColumnStore::instance();
        const auto before = store->layouts();
        QTemporaryDir folder;
        const auto ini = folder.filePath(QStringLiteral("ui.ini"));
        {
            telemetry_client::ColumnSettings kept(ini);
            store->setLayout(QStringLiteral("watchlist.list"),
                             QVariantMap{{QStringLiteral("version"), 1},
                                         {QStringLiteral("order"), QStringList{QStringLiteral("name"), QStringLiteral("type"), QStringLiteral("value")}}});
        }
        const bool written = QSettings(ini, QSettings::IniFormat).value(QStringLiteral("columns/layouts")).toString()
                                 .contains(QStringLiteral("watchlist.list"));
        store->setLayouts({});
        telemetry_client::ColumnSettings reloaded(ini);
        expect(written && store->layout(QStringLiteral("watchlist.list")).value(QStringLiteral("order")).toStringList().value(1) ==
                              QStringLiteral("type") &&
                   store->history() == &app.workspaceHistory(),
               "The columns the user arranged are kept in the settings and read back; Reset Columns is the window's Undo");
        store->setLayouts(before);
    }
    // LP-2: View > New Plot opens Plot 2, empty, beside the Plot; each Plot its
    // own curves on the shared readings; the Watchlist's Ctrl+P goes to the
    // Plot last opened or in focus; four besides the Plot at most.
    {
        for (const auto* name : {"telemetry.plot.2", "telemetry.plot.3", "telemetry.plot.4", "telemetry.plot.5"})
            if (auto* extra = dock(root, QString::fromLatin1(name))) QMetaObject::invokeMethod(extra, "close");
        wait(20);
        auto* newPlot = root->findChild<QObject*>(QStringLiteral("commandNewPlot"));
        auto* menuNewPlot = root->findChild<QObject*>(QStringLiteral("menuNewPlot"));
        auto* mainTraces = root->property("lastPlotTraces").value<QObject*>();
        expect(newPlot && menuNewPlot && menuNewPlot->property("action").value<QObject*>() == newPlot &&
                   newPlot->property("enabled").toBool() && mainTraces,
               "View > New Plot is one shared Action, enabled while a Plot is free");
        if (newPlot) QMetaObject::invokeMethod(newPlot, "trigger");
        wait(50);
        auto* second = dock(root, QStringLiteral("telemetry.plot.2"));
        auto* secondTraces = second ? second->property("plotTraces").value<QObject*>() : nullptr;
        expect(second && second->property("isOpen").toBool() && second->property("title").toString() == QStringLiteral("Plot 2") &&
                   secondTraces && secondTraces != mainTraces && root->property("lastPlotTraces").value<QObject*>() == secondTraces,
               "New Plot opens Plot 2, the Watchlist's Ctrl+P now going to it");
        QString why;
        if (secondTraces)
            QMetaObject::invokeMethod(secondTraces, "plot", Q_RETURN_ARG(QString, why), Q_ARG(QString, QStringLiteral("measure/Voltage")));
        const auto plotted = [](QObject* traces) { return traces ? traces->property("plotted").toStringList() : QStringList{}; };
        expect(why.isEmpty() && plotted(secondTraces) == QStringList{QStringLiteral("measure/Voltage")} &&
                   !plotted(mainTraces).contains(QStringLiteral("measure/Voltage")),
               "Plot 2 has its own curves; the Plot keeps its own");
        for (int more = 0; more < 3; ++more) {
            if (newPlot) QMetaObject::invokeMethod(newPlot, "trigger");
            wait(30);
        }
        bool allOpen = true;
        for (const auto* name : {"telemetry.plot.3", "telemetry.plot.4", "telemetry.plot.5"})
            allOpen = allOpen && dock(root, QString::fromLatin1(name)) && dock(root, QString::fromLatin1(name))->property("isOpen").toBool();
        expect(allOpen && newPlot && !newPlot->property("enabled").toBool(), "Plot 2 to Plot 5 open, New Plot waits for one to close");
        // The Plot that took Ctrl+P closed (Plot 5, the last opened): the Plot
        // takes it again. Plot 2 closed and opened again by New Plot: empty.
        auto* fifth = dock(root, QStringLiteral("telemetry.plot.5"));
        auto* fifthTraces = fifth ? fifth->property("plotTraces").value<QObject*>() : nullptr;
        expect(fifthTraces && root->property("lastPlotTraces").value<QObject*>() == fifthTraces, "the Plot last opened takes Ctrl+P");
        if (fifth) QMetaObject::invokeMethod(fifth, "close");
        if (second) QMetaObject::invokeMethod(second, "close");
        wait(30);
        expect(root->property("lastPlotTraces").value<QObject*>() == mainTraces && newPlot && newPlot->property("enabled").toBool(),
               "Plot 5 closed: Ctrl+P goes to the Plot again, and New Plot is free");
        if (newPlot) QMetaObject::invokeMethod(newPlot, "trigger");
        wait(30);
        expect(second && second->property("isOpen").toBool() && plotted(secondTraces).isEmpty(), "New Plot gives Plot 2 back, empty");
        // Their tabs stand behind the Plot by number, however and in whatever order they were opened.
        const QString plot = QStringLiteral("telemetry.plot");
        const auto tabs = [&] {
            QStringList names;
            for (auto* group : KDDockWidgets::DockRegistry::self()->groups()) {
                if (!group->containsDockWidget(KDDockWidgets::Core::DockWidget::byName(plot))) continue;
                for (auto* one : group->dockWidgets()) names += one->uniqueName();
            }
            return names;
        };
        const auto closeExtras = [&] {
            for (int number = 2; number <= 5; ++number)
                if (auto* extra = dock(root, plot + QStringLiteral(".%1").arg(number))) QMetaObject::invokeMethod(extra, "close");
            wait(20);
        };
        const auto stand = [&](std::initializer_list<int> numbers) {
            QStringList wanted{plot};
            for (int number : numbers) wanted += plot + QStringLiteral(".%1").arg(number);
            const auto now = tabs();
            if (now.mid(0, wanted.size()) == wanted) return true;
            std::printf("  the tabs: %s\n", qPrintable(now.join(QStringLiteral(", "))));
            return false;
        };
        expect(stand({2, 3, 4}), "Plot 2 opened again stands before Plot 3 and Plot 4");
        closeExtras();
        for (int more = 0; more < 4; ++more) {
            if (newPlot) QMetaObject::invokeMethod(newPlot, "trigger");
            wait(20);
        }
        expect(stand({2, 3, 4, 5}), "New Plot four times: Plot, Plot 2, 3, 4, 5");
        closeExtras();
        call(root, "showPanelByName", QStringLiteral("arrays"));
        for (int number : {2, 3, 4, 5}) call(root, "showPanelByName", QStringLiteral("plot%1").arg(number));
        wait(20);
        expect(stand({2, 3, 4, 5}), "opened from View one after another: the same");
        closeExtras();
        for (int number : {4, 2, 5, 3}) {
            call(root, "showPanelByName", QStringLiteral("plot%1").arg(number));
            auto* front = KDDockWidgets::Core::DockWidget::byName(plot + QStringLiteral(".%1").arg(number));
            expect(front && front->isCurrentTab(), "the Plot opened is the one in front");
        }
        expect(stand({2, 3, 4, 5}), "opened in any order: the same");
        // An arrangement saved by a version that put them backwards comes back in order.
        for (auto* group : KDDockWidgets::DockRegistry::self()->groups()) {
            if (!group->containsDockWidget(KDDockWidgets::Core::DockWidget::byName(plot))) continue;
            for (int number : {4, 3, 2}) {
                auto* one = KDDockWidgets::Core::DockWidget::byName(plot + QStringLiteral(".%1").arg(number));
                one->close();
                group->insertWidget(one, group->dockWidgetCount());
            }
        }
        // The Plot the row menus and Ctrl+P go to stays that, though its tab is moved.
        root->setProperty("lastPlotTraces", QVariant::fromValue(secondTraces));
        call(root, "showPanelByName", QStringLiteral("arrays"));
        expect(stand({2, 3, 4, 5}) && root->property("lastPlotTraces").value<QObject*>() == secondTraces, "putting the tabs in order leaves Ctrl+P with its Plot");
        for (auto* group : KDDockWidgets::DockRegistry::self()->groups())
            if (group->containsDockWidget(KDDockWidgets::Core::DockWidget::byName(plot)))
                for (int number : {4, 3, 2}) {
                    auto* one = KDDockWidgets::Core::DockWidget::byName(plot + QStringLiteral(".%1").arg(number));
                    one->close();
                    group->insertWidget(one, group->dockWidgetCount());
                }
        const auto before = tabs();
        expect(before.indexOf(plot + QStringLiteral(".2")) > before.indexOf(plot + QStringLiteral(".5")) &&
                   app.workspaceState().switchTo(QStringLiteral("files")) && app.workspaceState().switchTo(QStringLiteral("measure")) && stand({2, 3, 4, 5}),
               "a saved arrangement with them backwards comes back in order");
        closeExtras();
        call(root, "showPanelByName", QStringLiteral("plot"));
    }
    auto* read = root->findChild<QObject*>(QStringLiteral("commandReadWatch"));
    auto* poll = root->findChild<QObject*>(QStringLiteral("commandPollWatch"));
    const auto beforeLog = app.eventLog().count();
    if (read) QMetaObject::invokeMethod(read, "trigger");
    if (poll) QMetaObject::invokeMethod(poll, "trigger");
    QKeyEvent f5(QEvent::KeyPress, Qt::Key_F5, Qt::NoModifier);
    QGuiApplication::sendEvent(&window, &f5);
    wait(50);
    expect(read && poll && !read->property("enabled").toBool() && !poll->property("enabled").toBool() &&
           !app.connection().ready() && !app.connection().connecting() && !app.device().watchActive() &&
           app.eventLog().count() == beforeLog,
           "disabled polling actions and shortcuts perform no work");
    if (!screenshot.isEmpty()) {
        const QFileInfo path(screenshot);
        const auto captureMenu = [](QObject* menu, const QString& file) {
            auto* content = menu ? qobject_cast<QQuickItem*>(menu->property("contentItem").value<QObject*>()) : nullptr;
            auto* popupWindow = content ? content->window() : nullptr;
            return menu && menu->property("opened").toBool() && popupWindow && popupWindow->isVisible() &&
                popupWindow->grabWindow().save(file);
        };
        auto* find = root->findChild<QObject*>(QStringLiteral("menuFindEndpoint"));
        auto* viewMenu = find ? find->property("menu").value<QObject*>() : nullptr;
        if (viewMenu) QMetaObject::invokeMethod(viewMenu, "open");
        wait(100);
        expect(captureMenu(viewMenu, path.dir().filePath(path.completeBaseName() + QStringLiteral("-view-menu.png"))),
               "capture the native View menu and shared shortcut labels");
        auto* zoomMenu = menuZoom ? menuZoom->property("menu").value<QObject*>() : nullptr;
        if (zoomMenu) QMetaObject::invokeMethod(zoomMenu, "open");
        wait(100);
        expect(captureMenu(zoomMenu, path.dir().filePath(path.completeBaseName() + QStringLiteral("-zoom-menu.png"))),
               "capture the native Action-based Zoom submenu");
        if (zoomMenu) QMetaObject::invokeMethod(zoomMenu, "close");
        auto* measure = root->findChild<QObject*>(QStringLiteral("perspective_measure"));
        auto* perspectiveMenu = measure ? measure->property("menu").value<QObject*>() : nullptr;
        if (viewMenu && !viewMenu->property("opened").toBool()) QMetaObject::invokeMethod(viewMenu, "open");
        wait(100);
        if (perspectiveMenu) QMetaObject::invokeMethod(perspectiveMenu, "open");
        wait(100);
        expect(captureMenu(perspectiveMenu, path.dir().filePath(path.completeBaseName() + QStringLiteral("-perspectives-menu.png"))),
               "capture the exclusive native perspective menu and its shortcut labels");
        if (perspectiveMenu) QMetaObject::invokeMethod(perspectiveMenu, "close");
        if (viewMenu) QMetaObject::invokeMethod(viewMenu, "close");
    }
    // One press, one step (UR-1): Ctrl+Z with the keys on every place of the
    // real window - each control the Tab key reaches and every list - takes
    // exactly one step of the workspace and says it once; a text field keeps
    // its own typing undo, an inert area (none in this window since the
    // Compare dock went, CD-1) does nothing, and Details only says why. The
    // Edit menu acts from Details, since it names its step.
    {
        for (const auto& key : {QStringLiteral("details"), QStringLiteral("batch"), QStringLiteral("files"),
                                QStringLiteral("plot")})
            call(root, "showPanelByName", key);
        window.requestActivate();
        const bool active = QTest::qWaitForWindowActive(&window);
        wait(150);
        auto* router = root->findChild<QObject*>(QStringLiteral("undoRouter"));
        auto& history = app.workspaceHistory();
        telemetry::ux::UndoHistory::declareKind(QStringLiteral("check.walk"));
        int undone = 0, redone = 0;
        telemetry::ux::UndoFunctions target(
            [&](const QString&, const QVariantMap& state, const QStringList&) {
                (state.value(QStringLiteral("k")).toInt() == 0 ? undone : redone)++;
                return telemetry::ux::UndoOutcome{};
            },
            [] { return QString(); });
        const auto record = [&](const QString& text) {
            return history.record(text, {telemetry::ux::UndoPart{&target, QStringLiteral("check.walk"),
                                                                 {{QStringLiteral("k"), 0}}, {{QStringLiteral("k"), 1}}}});
        };
        const auto twoSteps = [&] {
            history.clear();
            record(QStringLiteral("Add device.First to the Watchlist"));
            record(QStringLiteral("Add device.Second to the Watchlist"));
        };
        QSignalSpy announced(router, SIGNAL(announced(QString,bool)));
        const auto typing = [](const QQuickItem* item) {
            return item && (item->inherits("QQuickTextInput") || item->inherits("QQuickTextEdit")) &&
                   !item->property("readOnly").toBool();
        };
        QList<QQuickItem*> places;
        const std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
            if (!item->isVisible() || !item->isEnabled() || item->width() <= 0 || item->height() <= 0)
                return;
            if (item->activeFocusOnTab() || item->inherits("QQuickItemView") || item->inherits("QQuickTableView"))
                places << item;
            for (auto* child : item->childItems())
                walk(child);
        };
        walk(window.contentItem());
        int walked = 0, taken = 0, typed = 0, refused = 0, inert = 0, missed = 0;
        QStringList wrong;
        const auto pressAt = [&](QQuickItem* place) {
            place->forceActiveFocus(Qt::TabFocusReason);
            wait(10);
            auto* focus = window.activeFocusItem();
            if (!focus || !(focus == place || place->isAncestorOf(focus))) {
                ++missed;
                return;
            }
            twoSteps();
            undone = 0;
            const auto heard = announced.count();
            QTest::keyClick(&window, Qt::Key_Z, Qt::ControlModifier);
            wait(10);
            const auto* scope = telemetry::ux::UndoScope::of(window.activeFocusItem());
            // What went wrong, said: the place, what was heard and taken.
            const auto name = QStringLiteral("%1 %2 (heard %3, undone %4, said \"%5\", focus window %6)")
                                  .arg(QString::fromLatin1(place->metaObject()->className()), place->objectName())
                                  .arg(announced.count() - heard)
                                  .arg(undone)
                                  .arg(announced.isEmpty() ? QString() : announced.last().at(0).toString())
                                  .arg(int(QGuiApplication::focusWindow() == &window));
            if (typing(window.activeFocusItem()) || (scope && scope->inert())) {
                if (announced.count() != heard || undone != 0)
                    wrong << name;
                typing(window.activeFocusItem()) ? ++typed : ++inert;
            } else if (scope && !scope->refusal().isEmpty()) {
                if (announced.count() != heard + 1 || undone != 0 ||
                    announced.last().at(0).toString() != scope->refusal())
                    wrong << name;
                ++refused;
            } else {
                if (announced.count() != heard + 1 || undone != 1 ||
                    history.undoText() != QStringLiteral("Add device.First to the Watchlist"))
                    wrong << name;
                ++taken;
            }
            ++walked;
        };
        for (auto* place : std::as_const(places))
            pressAt(place);
        // Details is a place too, whatever it shows with no device - a click
        // in it gives it the keys - shown first, since it shares a dock's tabs.
        for (const auto& [key, name] : {std::pair{QStringLiteral("details"), QStringLiteral("detailsPanel")}}) {
            call(root, "showPanelByName", key);
            wait(100);
            auto* item = root->findChild<QQuickItem*>(name);
            if (!item || !item->isVisible()) {
                wrong << name + QStringLiteral(" not shown");
                continue;
            }
            pressAt(item);
            for (auto* inner : std::as_const(places))
                if (item->isAncestorOf(inner) && inner->isVisible())
                    pressAt(inner);
        }
        std::printf("workspace undo walk: %d places, %d took a step, %d text, %d refused, %d inert, %d not reached\n",
                    walked, taken, typed, refused, inert, missed);
        if (!wrong.isEmpty())
            std::printf("workspace undo walk wrong at: %s\n", qPrintable(wrong.join(QStringLiteral(" | "))));
        // A text field keeps its typing undo: held in telemetry-ux's
        // undo-keys check; here one shows only when a panel offers it.
        expect(active && router && wrong.isEmpty() && walked >= 20 && taken >= 10 && refused >= 1,
               "one Ctrl+Z on any place of the window takes one step, says it once, or does nothing where it should");
        // Ctrl+Y and Ctrl+Shift+Z redo one step each; the menu acts from
        // Details; the toolbar's pair never takes the keys.
        twoSteps();
        undone = redone = 0;
        auto* plain = root->findChild<QQuickItem*>(QStringLiteral("connectButton"));
        if (plain)
            plain->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(&window, Qt::Key_Z, Qt::ControlModifier);
        QTest::keyClick(&window, Qt::Key_Z, Qt::ControlModifier);
        wait(20);
        QTest::keyClick(&window, Qt::Key_Y, Qt::ControlModifier);
        QTest::keyClick(&window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        wait(20);
        if (undone != 2 || redone != 2)
            std::printf("workspace redo: undone %d, redone %d, focus window %d\n", undone, redone,
                        int(QGuiApplication::focusWindow() == &window));
        expect(undone == 2 && redone == 2 && !history.canRedo(), "Ctrl+Y and Ctrl+Shift+Z redo, one step each");
        auto* undoButton = root->findChild<QQuickItem*>(QStringLiteral("undoButton"));
        expect(undoButton && undoButton->property("text").toString() ==
                                 QStringLiteral("Undo: Add device.Second to the Watchlist") &&
                   undoButton->property("focusPolicy").toInt() == Qt::NoFocus,
               "the toolbar's Undo names its step and never takes the keys");
        auto* details = root->findChild<QQuickItem*>(QStringLiteral("detailsPanel"));
        undone = 0;
        if (details)
            details->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(&window, Qt::Key_Z, Qt::ControlModifier);
        wait(20);
        const bool refusedThere = undone == 0;
        auto* menuUndo = root->findChild<QObject*>(QStringLiteral("menuUndo"));
        const bool named = menuUndo && menuUndo->property("text").toString() ==
                                           QStringLiteral("&Undo: Add device.Second to the Watchlist\tCtrl+Z");
        if (menuUndo)
            QMetaObject::invokeMethod(menuUndo, "triggered");
        wait(20);
        expect(details && refusedThere && named && undone == 1, "Details refuse Ctrl+Z; the Edit menu still acts there");
        history.clear();
    }
    std::printf("workspace: %u passed, %u failed\n", passed, failed);
    return failed == 0;
}
// These checks invoke QML actions and send key events against the real window.
// They do not claim physical mouse/docking coverage or a real device.
bool bottomPanelCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder, const QString& screenshot)
{
    using telemetry::ux::Severity;
    auto* root = app.root();
    auto& log = app.eventLog();
    auto& problems = app.problems();
    unsigned passed = 0, failed = 0;
    const auto shot = [&](QQuickWindow* target, const QString& suffix) {
        if (screenshot.isEmpty())
            return true;
        const QFileInfo file(screenshot);
        wait(150);
        return target && target->grabWindow().save(file.dir().filePath(file.completeBaseName() + suffix));
    };
    window.resize(1280, 720);
    const auto expect = [&](bool ok, const char* what) {
        std::printf("bottom %s: %s\n", ok ? "PASS" : "FAIL", what);
        (ok ? passed : failed)++;
    };
    auto* counts = findItem(QStringLiteral("problemsButton"));
    const auto counted = [&](const char* which) {
        auto* number = findItem(QString::fromLatin1(which));
        return number ? number->property("number").toInt() : -1;
    };
    const auto problemsOf = [](QObject* item) -> QObject* {
        auto* of = item ? item->property("log").value<telemetry::ux::TelemetryLog*>() : nullptr;
        return of ? of->problems() : nullptr;
    };
    expect(problemsOf(counts) == &problems, "status bar binds the App's one Problems model");
    auto* problemDock = dock(root, QStringLiteral("telemetry.problems"));
    expect(problemDock && !problemDock->property("isOpen").toBool(), "Problems stays closed at start");
    expect(call(root, "showPanelByName", QStringLiteral("problems")).toBool() &&
           problemDock && problemDock->property("isOpen").toBool(),
           "the named Problems panel route opens its dock");
    if (problemDock) QMetaObject::invokeMethod(problemDock, "close");
    problems.raise(QStringLiteral("test.warning"), Severity::Warning, QStringLiteral("Test"),
                   QStringLiteral("One warning"));
    problems.raise(QStringLiteral("test.error"), Severity::Error, QStringLiteral("Test"),
                   QStringLiteral("One error"));
    wait(100);
    expect(counted("problemsButtonErrors") == 1 && counted("problemsButtonWarnings") == 1 &&
           problemDock && !problemDock->property("isOpen").toBool(),
           "counts update without raising a dock");
    QMetaObject::invokeMethod(counts, "clicked");
    wait(100);
    auto* problemPanel = findItem(QStringLiteral("problemsPanel"));
    auto* problemList = findItem(QStringLiteral("problemsList"));
    expect(problemDock && problemDock->property("isOpen").toBool() && problemPanel &&
           problemsOf(problemPanel) == &problems && problemList &&
           problemList->hasActiveFocus(), "status action raises Problems and chooses its keyboard focus target");
    if (problemList) {
        problemList->setProperty("currentIndex", 0);
        QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
        QGuiApplication::sendEvent(&window, &down);
    }
    expect(problemList && problemList->property("currentIndex").toInt() == 1,
           "a Down key delivered to the window navigates the Problems list");
    if (!screenshot.isEmpty())
        expect(shot(&window, QStringLiteral("-problems-1280.png")), "Problems screenshot at 1280 by 720");
    if (problemList) {
        problemList->setProperty("currentIndex", 0);
        QKeyEvent menuKey(QEvent::KeyPress, Qt::Key_Menu, Qt::NoModifier);
        QGuiApplication::sendEvent(&window, &menuKey);
    }
    wait(30);
    auto* problemMenu = root->findChild<QObject*>(QStringLiteral("problemsMenu"));
    auto* problemCopy = root->findChild<QObject*>(QStringLiteral("problemCopy"));
    const bool problemMenuOpened = problemMenu && problemMenu->property("visible").toBool();
    problems.resolve(QStringLiteral("test.error"));
    if (problemCopy) QMetaObject::invokeMethod(problemCopy, "triggered");
    expect(problemMenuOpened && QGuiApplication::clipboard()->text().contains(QStringLiteral("One error")) &&
           !QGuiApplication::clipboard()->text().contains(QStringLiteral("One warning")),
           "context Copy keeps its targeted Problem after that row is resolved");
    if (problemMenu) QMetaObject::invokeMethod(problemMenu, "close");
    problems.resolve(QStringLiteral("test.warning"));
    wait(100);
    expect(counted("problemsButtonErrors") == 0 && counted("problemsButtonWarnings") == 0 &&
           (findItem(QStringLiteral("problemsEmpty")) && findItem(QStringLiteral("problemsEmpty"))->isVisible()), "resolved problems disappear and counts return to zero");

    call(root, "showPanelByName", QStringLiteral("log"));
    wait(150);
    auto* logPanel = findItem(QStringLiteral("logPanel"));
    auto* list = findItem(QStringLiteral("logView"));
    auto* filter = findItem(QStringLiteral("logFilter"));
    log.clear();
    log.append(Severity::Info, QStringLiteral("Test"), QStringLiteral("First retained event"));
    log.append(Severity::Warning, QStringLiteral("Test"), QStringLiteral("Second event"));
    wait(100);
    // As a click or the keys open a row.
    const auto open = [&](int row) { QMetaObject::invokeMethod(list, "choose", Q_ARG(QVariant, row)); };
    if (list)
        open(1);
    log.append(Severity::Info, QStringLiteral("Test"), QStringLiteral("New event"));
    wait(100);
    expect(list && list->property("currentIndex").toInt() == 2,
           "new events preserve the current event rather than moving the cursor twice");
    if (list) {
        list->forceActiveFocus();
        QKeyEvent menuKey(QEvent::KeyPress, Qt::Key_Menu, Qt::NoModifier);
        QGuiApplication::sendEvent(&window, &menuKey);
    }
    wait(30);
    auto* logMenu = root->findChild<QObject*>(QStringLiteral("logMenu"));
    auto* logCopy = root->findChild<QObject*>(QStringLiteral("logContextCopy"));
    const bool logMenuOpened = logMenu && logMenu->property("visible").toBool();
    log.clear();
    log.append(Severity::Info, QStringLiteral("Test"), QStringLiteral("A replacement event"));
    if (logCopy) QMetaObject::invokeMethod(logCopy, "triggered");
    expect(logMenuOpened && QGuiApplication::clipboard()->text().contains(QStringLiteral("First retained event")) &&
           !QGuiApplication::clipboard()->text().contains(QStringLiteral("replacement")),
           "context Copy keeps its targeted Log event after the live model replaces it");
    if (logMenu) QMetaObject::invokeMethod(logMenu, "close");
    // NT-1: an event's path alone, as every window copies one (Alt+Shift+C).
    log.clear();
    log.record(QVariantMap{{QStringLiteral("result"), int(telemetry::ux::Outcome::Done)}, {QStringLiteral("source"), QStringLiteral("Test")},
                           {QStringLiteral("kind"), QStringLiteral("value")}, {QStringLiteral("path"), QStringLiteral("device/Config.Gain")},
                           {QStringLiteral("values"), QStringLiteral("= 2")}, {QStringLiteral("text"), QStringLiteral("written")}});
    wait(30);
    QGuiApplication::clipboard()->clear();
    if (list) {
        open(0);
        list->forceActiveFocus();
        QKeyEvent copyPath(QEvent::KeyPress, Qt::Key_C, Qt::AltModifier | Qt::ShiftModifier);
        QGuiApplication::sendEvent(&window, &copyPath);
    }
    wait(30);
    expect(QGuiApplication::clipboard()->text() == QStringLiteral("device/Config.Gain"),
           "Alt+Shift+C copies the current Log event's path alone");
    log.clear();
    log.append(Severity::Info, QStringLiteral("Test"), QStringLiteral("First retained event"));
    log.append(Severity::Warning, QStringLiteral("Test"), QStringLiteral("Second event"));
    log.append(Severity::Info, QStringLiteral("Test"), QStringLiteral("New event"));
    wait(30);
    if (list) {
        // The menus above were windows of their own, closed by the check: nobody gives the window its keys back, as
        // Windows does after a person's click, and a shortcut asks for the window that has them.
        window.requestActivate();
        const bool active = QTest::qWaitForWindowActive(&window);
        list->forceActiveFocus();
        QTest::keyClick(&window, Qt::Key_F, Qt::ControlModifier);
        if (!filter || !filter->hasFocus())
            std::printf("  the window is %sactive, the keys are with %s\n", active ? "" : "not ", window.activeFocusItem() ? qPrintable(window.activeFocusItem()->objectName()) : "nobody");
    }
    expect(filter && filter->hasFocus(), "Ctrl+F from Log chooses its filter as the keyboard focus target");
    if (filter) {
        filter->setProperty("text", QStringLiteral("retained"));
        QMetaObject::invokeMethod(filter, "textEdited");
    }
    wait(100);
    expect(list && list->property("count").toInt() == 1, "filter selects the intended event");
    const auto severityFits = [&] {
        auto* combo = findItem(QStringLiteral("logSeverity"));
        auto* text = combo ? qobject_cast<QQuickItem*>(combo->property("contentItem").value<QObject*>()) : nullptr;
        const auto shown = combo ? combo->property("displayText").toString() : QString{};
        return combo && text && !shown.isEmpty() &&
            text->width() - text->property("leftPadding").toReal() - text->property("rightPadding").toReal() + 1 >=
                QFontMetricsF(combo->property("font").value<QFont>()).horizontalAdvance(shown);
    };
    expect(severityFits(), "the selected Log severity is visible beside the filter");
    if (!screenshot.isEmpty())
        expect(shot(&window, QStringLiteral("-log-1280.png")), "Log screenshot at 1280 by 720");
    auto* logDock = dock(root, QStringLiteral("telemetry.log"));
    if (logDock) logDock->setProperty("isFloating", true);
    wait(150);
    if (logPanel && logPanel->window()) logPanel->window()->resize(320, 240);
    wait(100);
    expect(logPanel && logPanel->width() < 360 && severityFits(),
           "the Log level stays readable in a compact floating dock");
    if (!screenshot.isEmpty())
        expect(shot(logPanel ? logPanel->window() : nullptr, QStringLiteral("-log-compact.png")),
               "compact Log screenshot");
    if (logDock) logDock->setProperty("isFloating", false);
    wait(100);
    // Snapshot when Save is invoked. A native dialog may stay open while new
    // events arrive; the exported words must still be those offered at Save.
    if (logPanel)
        QMetaObject::invokeMethod(logPanel, "save");
    wait(100);
    auto* saveDialog = root->findChild<QObject*>(QStringLiteral("logSaveDialog"));
    const auto captured = saveDialog ? saveDialog->property("captured").toString() : QString{};
    log.append(Severity::Error, QStringLiteral("Test"), QStringLiteral("A newer retained event"));
    const auto target = folder + QStringLiteral("/saved-log.txt");
    if (saveDialog) {
        saveDialog->setProperty("selectedFile", QUrl::fromLocalFile(target));
        QMetaObject::invokeMethod(saveDialog, "accepted");
        QMetaObject::invokeMethod(saveDialog, "reject");
    }
    wait(100);
    QFile saved(target);
    expect(!captured.isEmpty() && captured.contains(QStringLiteral("First retained event")) &&
           !captured.contains(QStringLiteral("Second event")) && saved.open(QIODevice::ReadOnly | QIODevice::Text) &&
           QString::fromUtf8(saved.readAll()) == captured,
           "Save writes captured filtered events even after new events arrive");
    // A repeated session failure is reported by its single SessionProblems
    // adapter, not once there and once again by ConnectionController.
    log.clear();
    auto* method = app.method(QStringLiteral("emulated"));
    call(root, "select", QStringLiteral("emulated"), QVariantMap{});
    auto* connect = findItem(QStringLiteral("connectButton"));
    if (connect)
        QMetaObject::invokeMethod(connect, "click");
    QElapsedTimer deadline;
    deadline.start();
    while (!app.connection().ready() && deadline.elapsed() < 15000)
        wait(20);
    expect(app.connection().ready(), "the disposable built-in device connects");
    deadline.restart();
    while ((!app.deviceFiles().available() || app.deviceFiles().loading()) && deadline.elapsed() < 15000)
        wait(20);
    // Two failed jobs may name the same host path. Retry must identify the
    // selected job, not whichever row last used that destination.
    auto& transfers = app.fileTransfers();
    const auto blocker = folder + QStringLiteral("/blocked");
    { QFile file(blocker); if (file.open(QIODevice::WriteOnly)) file.write("not a directory"); }
    const auto destination = blocker + QStringLiteral("/download.txt");
    const auto readme = app.deviceFiles().fileAt(app.deviceFiles().indexOfPath(QStringLiteral("/readme.txt")));
    const auto events = app.deviceFiles().fileAt(app.deviceFiles().indexOfPath(QStringLiteral("/logs/events.csv")));
    const auto queue = [&](const QVariantMap& file) {
        return transfers.download(file.value(QStringLiteral("path")).toString(),
                                  file.value(QStringLiteral("fileIndex")).toInt(),
                                  file.value(QStringLiteral("size")).toULongLong(), destination);
    };
    const int first = readme.isEmpty() ? -1 : queue(readme);
    const int second = events.isEmpty() ? -1 : queue(events);
    const auto firstKey = QStringLiteral("transfer:") + transfers.idAt(first);
    const auto secondKey = QStringLiteral("transfer:") + transfers.idAt(second);
    expect(first >= 0 && second >= 0 && firstKey != secondKey && problems.has(firstKey) && problems.has(secondKey),
           "failed jobs sharing one host path have separate stable Problems keys");
    QFile::remove(blocker);
    QDir().mkpath(blocker);
    call(root, "fixProblem", firstKey);
    deadline.restart();
    while (transfers.activeCount() > 0 && deadline.elapsed() < 15000)
        wait(20);
    expect(transfers.stateAt(first) == 2 && transfers.stateAt(second) == 4 &&
           !problems.has(firstKey) && problems.has(secondKey),
           "Retry resolves the selected job and leaves the other same-path job untouched");
    transfers.clearFinished();
    expect(!problems.has(secondKey), "clearing a failed job resolves its own Problem");
    log.clear();
    if (method)
        method->close();
    deadline.restart();
    while (!problems.has(QStringLiteral("session.connection")) && deadline.elapsed() < 15000)
        wait(20);
    expect(problems.has(QStringLiteral("session.connection")) && log.errorCount() == 1,
           "a dropped connection is one current Problem and one error in Log");
    // A failed link may still require recovery: Disconnect cannot erase that
    // fact. Reconnect to the same device, then a healthy explicit disconnect.
    call(root, "fixProblem", QStringLiteral("session.connection"));
    deadline.restart();
    while (!app.connection().ready() && deadline.elapsed() < 15000)
        wait(20);
    expect(app.connection().ready() && !problems.has(QStringLiteral("session.connection")),
           "successful reconnect resolves the connection problem");
    // Admission precedes the identity file's own Resource exchange. Closing
    // while that exchange is handed off may still require recovery; the
    // following check specifically covers an idle, healthy disconnect.
    deadline.restart();
    while ((app.connection().busy() ||
            app.connection().identityState() == telemetry::integration::qt::ConnectionSession::IdentityState::Reading) &&
           deadline.elapsed() < 15000)
        wait(20);
    expect(app.connection().ready() && !app.connection().busy() &&
           app.connection().identityState() != telemetry::integration::qt::ConnectionSession::IdentityState::Reading,
           "healthy disconnect waits for the admitted connection's identity exchange to settle");
    app.connection().disconnect();
    wait(100);
    expect(!problems.has(QStringLiteral("session.connection")), "healthy explicit disconnect leaves no session problem");
    if (!screenshot.isEmpty()) {
        window.resize(1600, 900);
        problems.raise(QStringLiteral("test.preview"), Severity::Warning, QStringLiteral("Transfers"),
                       QStringLiteral("capture.bin could not be saved. Check the destination folder, then retry."));
        call(root, "showProblems");
        expect(shot(&window, QStringLiteral("-problems-1600.png")), "Problems screenshot at 1600 by 900");
        if (problemDock) problemDock->setProperty("isFloating", true);
        wait(150);
        if (problemPanel && problemPanel->window()) {
            problemPanel->window()->resize(320, 240);
            expect(shot(problemPanel->window(), QStringLiteral("-problems-compact.png")),
                   "compact Problems screenshot");
        }
        problems.resolve(QStringLiteral("test.preview"));
        if (problemDock) problemDock->setProperty("isFloating", false);
        call(root, "showPanelByName", QStringLiteral("log"));
    }
    std::printf("bottom panel: %u passed, %u failed\n", passed, failed);
    return failed == 0;
}
} // namespace

int main(int argc, char** argv)
{
    // Keep the last completed phase even if a native crash interrupts a check.
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    // The emulated device serves Rich unless told otherwise; these checks
    // count Basic's tree, so every device this process makes serves Basic.
    demo::setDefaultProfile(emulator::Profile::Basic);
    telemetry_client::checks::NativeWarnings nativeWarnings;
#ifdef Q_OS_WIN
    // With -platform offscreen Qt looks for fonts beside itself, where a kit has none.
    if (!qEnvironmentVariableIsSet("QT_QPA_FONTDIR"))
        qputenv("QT_QPA_FONTDIR", qgetenv("SystemRoot") + "/Fonts");
#endif
    QGuiApplication application(argc, argv);
    application.setQuitOnLastWindowClosed(false);
    application.setOrganizationName(QStringLiteral("Telemetry"));
    application.setApplicationName(QStringLiteral("Telemetry Client Checks"));
    QCommandLineParser arguments;
    arguments.setApplicationDescription(QStringLiteral("Checks of the Telemetry Client program against disposable emulators"));
    arguments.addHelpOption();
    arguments.addOption({QStringLiteral("host"), QStringLiteral("Reference TCP server host"), QStringLiteral("host"), QStringLiteral("127.0.0.1")});
    arguments.addOption({QStringLiteral("port"), QStringLiteral("Reference TCP server port"), QStringLiteral("port"), QStringLiteral("5577")});
    arguments.addOption({QStringLiteral("smoke-test"), QStringLiteral("Run read/edit/write/command/service checks against the disposable emulator; changes device state")});
    arguments.addOption({QStringLiteral("lifecycle-test"), QStringLiteral("Run the controlled peer-exit check with its disposable test relay")});
    arguments.addOption({QStringLiteral("batch-lifecycle-test"), QStringLiteral("Run the controlled peer-exit check with a Mixed Batch")});
    arguments.addOption({QStringLiteral("lifecycle-control"), QStringLiteral("External control directory owned by the lifecycle runner"), QStringLiteral("directory")});
    arguments.addOption({QStringLiteral("watch-test"), QStringLiteral("Check 65-Field Watchlist, Stop, Individual reads and reconnect against a paused disposable emulator")});
    arguments.addOption({QStringLiteral("watch-measure"), QStringLiteral("Measure the Watchlist against the device's --watch-load profile (--rows, --mixed, --interval, --seconds); prints one JSON line")});
    arguments.addOption({QStringLiteral("rows"), QStringLiteral("watch-measure: values to watch, 1 to 8192"), QStringLiteral("count"), QStringLiteral("32")});
    arguments.addOption({QStringLiteral("mixed"), QStringLiteral("watch-measure: whole structs and arrays first, then scalars")});
    arguments.addOption({QStringLiteral("interval"), QStringLiteral("watch-measure: the polling interval, 0 for continuous"), QStringLiteral("ms"), QStringLiteral("1000")});
    arguments.addOption({QStringLiteral("seconds"), QStringLiteral("watch-measure: how long to measure after a 3 s warm-up"), QStringLiteral("seconds"), QStringLiteral("20")});
    arguments.addOption({QStringLiteral("scroll"), QStringLiteral("watch-measure: scroll the Watchlist through its rows and back while measuring")});
    arguments.addOption({QStringLiteral("cache-buffer"), QStringLiteral("watch-measure: the Watchlist's cacheBuffer for this run instead of its own"), QStringLiteral("px")});
    arguments.addOption({QStringLiteral("stamp-measure"), QStringLiteral("PL-2: how late each reading's time stamp is against the device's clock (16 waves; --interval, --seconds, --no-plot); prints one JSON line")});
    arguments.addOption({QStringLiteral("no-plot"), QStringLiteral("stamp-measure: watch the waves without drawing them in the Plot")});
    arguments.addOption({QStringLiteral("watch-push-fit-test"), QStringLiteral("Check that the Watchlist asks a device whose push frame holds fewer values than it names for exactly those that fit (--expect-pushed)")});
    arguments.addOption({QStringLiteral("expect-pushed"), QStringLiteral("Rows the device's frame holds"), QStringLiteral("count"), QStringLiteral("0")});
    arguments.addOption({QStringLiteral("watch-batch-test"), QStringLiteral("Check the Watchlist's struct Fields read in one Batch against the device's --watch-load profile (--expect-no-batch: with --read-many-only)")});
    arguments.addOption({QStringLiteral("batch-test"), QStringLiteral("Check ordered Mixed Batch and independent operation results against a disposable emulator")});
    arguments.addOption({QStringLiteral("expect-no-batch"), QStringLiteral("For batch-test: require a peer without Batch and verify local refusal")});
    arguments.addOption({QStringLiteral("layout-file"), QStringLiteral("Layout checks: save and restore the layout in this file"), QStringLiteral("path")});
    arguments.addOption({QStringLiteral("settings-file"), QStringLiteral("Checks: isolated settings reused across restart processes"), QStringLiteral("path")});
    arguments.addOption({QStringLiteral("project"), QStringLiteral("Checks: an isolated project file (.tproj), created when missing"), QStringLiteral("file")});
    arguments.addOption({QStringLiteral("prepare-layout"), QStringLiteral("Layout check: move docks away from the default, save, exit")});
    arguments.addOption({QStringLiteral("expect-layout"), QStringLiteral("Layout check: the restored layout must be 'restored' or 'default'"), QStringLiteral("which")});
    arguments.addOption({QStringLiteral("title-bar-check"), QStringLiteral("Float the Device tree with its title-bar button, maximise and restore it, dock it back")});
    arguments.addOption({QStringLiteral("demo-device-check"), QStringLiteral("Pick the emulated device on the start card, connect, open its settings window, disconnect")});
    arguments.addOption({QStringLiteral("connection-check"), QStringLiteral("The connection selector, its panel and Recent, against a device already listening on --port")});
    arguments.addOption({QStringLiteral("look-again-check"), QStringLiteral("A recorded device that goes for seconds, ten times, for good, and comes back as another one: it is looked for by itself, until somebody stops it")});
    arguments.addOption({QStringLiteral("kept-map-check"), QStringLiteral("Whose Modbus map Device exports without a connection, and from when it is")});
    arguments.addOption({QStringLiteral("device-names-check"), QStringLiteral("Rename the device, one that keeps its name and one that is called so here, and what the header says")});
    arguments.addOption({QStringLiteral("device-places-check"), QStringLiteral("Which device it was: the ports, Recent, the Trend's runs and what is looked for, with two boards of one kind")});
    arguments.addOption({QStringLiteral("one-kind-check"), QStringLiteral("Two devices of one kind one after the other, by every way there is: nothing typed for the first comes to the second")});
    arguments.addOption({QStringLiteral("start-keys-check"), QStringLiteral("The start card and the connection panel with the keyboard alone; which device the card marks as failed; a double click in Recent")});
    arguments.addOption({QStringLiteral("window-words-check"), QStringLiteral("The Log's filter, names with an &, why a command is off, where a problem leads, a download refused after its dialog")});
    arguments.addOption({QStringLiteral("bottom-panel-check"), QStringLiteral("Check Problems, Log filtering, captured export and one connection-failure report")});
    arguments.addOption({QStringLiteral("file-lifecycle-check"), QStringLiteral("The lifecycle of a device's files: the Files explorer's buttons, protocol files, overwriting a saved copy, the state line and the trees' marks, a changed firmware")});
    arguments.addOption({QStringLiteral("file-menus-check"), QStringLiteral("The menus of a tab of the Viewer and of a file of the project: the tab, or the file, goes while they are open")});
    arguments.addOption({QStringLiteral("file-questions-check"), QStringLiteral("What is asked before a device's file takes the place of one here: several opened at once, edits not saved, downloads into a folder that has them")});
    arguments.addOption({QStringLiteral("viewer-tabs-check"), QStringLiteral("The Viewer's tabs: every way to change and close one, its menu, the tabs a project of 1.6.0 saved; the split of Files, Cancel all, Write anyway, the status bar, Show downloaded files")});
    arguments.addOption({QStringLiteral("log-lines-check"), QStringLiteral("Check that each Log line names what it acted on: the start-up warning and its resolution on the emulated device, a Command, a refused write, a Service")});
    arguments.addOption({QStringLiteral("log-and-problems-check"), QStringLiteral("Everything a person can do with the Log and with Problems, point by point: mouse, menus, keys, a saved log, one log in the window; what operations and a Batch write; a failed transfer cancelled, or tried again on another connection")});
    arguments.addOption({QStringLiteral("files-only-check"), QStringLiteral("Keep missing or malformed Descriptor peers connected for Resource List and Read")});
    arguments.addOption({QStringLiteral("workspace-check"), QStringLiteral("Check shared Actions and every named View route and checkmark")});
    arguments.addOption({QStringLiteral("endpoint-requests-check"), QStringLiteral("a decoded file's row leads to the device's endpoint")});
    arguments.addOption({QStringLiteral("value-limits-check"), QStringLiteral("Details shows the device's units, ranges and defaults")});
    arguments.addOption({QStringLiteral("kind-words-check"), QStringLiteral("Every kind glyph in every window sits on a row that says its kind in words, and every row's text stays inside its row")});
    arguments.addOption({QStringLiteral("plot-drops-check"), QStringLiteral("Values dragged onto the Plot from the Device tree and from the Watchlist, as a list and as a tree")});
    arguments.addOption({QStringLiteral("question-check"), QStringLiteral("What the device says for a person: asked before a Command and before a Batch, and decimals in the rows; whole where it is copied")});
    arguments.addOption({QStringLiteral("arrays-check"), QStringLiteral("An array of the device as a picture, from the row menus of the Device tree, Details and the Watchlist, and kept in the project")});
    arguments.addOption({QStringLiteral("own-program-check"), QStringLiteral("\"Your own Qt program\": where it starts, nothing asked before it is opened, it follows the Watchlist, the Plot and the connection, Qt Creator after the question")});
    arguments.addOption({QStringLiteral("own-program-close-check"), QStringLiteral("\"Your own Qt program\": the client closed while the files of a program are made ends, with no window left")});
    arguments.addOption({QStringLiteral("own-program-build-check"), QStringLiteral("\"Your own Qt program\" once from end to end with the libraries installed in this folder: made, built, started, connected; the firmware changed, refused, updated, built, connected"), QStringLiteral("libraries")});
    arguments.addOption({QStringLiteral("python"), QStringLiteral("own-program-build-check: a Python 3.10 or newer to look at first"), QStringLiteral("path")});
    arguments.addOption({QStringLiteral("row-menus-check"), QStringLiteral("Every window's row menu opens at its row from the keyboard, stops only on items on show, in one order")});
    arguments.addOption({QStringLiteral("keyboard-walk-check"), QStringLiteral("Walk every perspective of the main window with Tab and Shift+Tab: named, visible, enabled stops in one cycle")});
    arguments.addOption({QStringLiteral("command-palette-check"), QStringLiteral("Check command search with actual keys, disabled execution, shared Actions and floating-window focus")});
    arguments.addOption({QStringLiteral("endpoint-selection-check"), QStringLiteral("Check endpoint selection and discard ownership through one real TCP session and two providers")});
    arguments.addOption({QStringLiteral("endpoint-selection-ui-check"), QStringLiteral("Check guarded endpoint activation through real menus, Cancel focus and independent panels")});
    arguments.addOption({QStringLiteral("project-check"), QStringLiteral("Check project files, New and Open, conversion, settings, imports, local documents and restoration in the real window")});
    arguments.addOption({QStringLiteral("project-start-check"), QStringLiteral("Check that a project open in another window is refused at start with its own message and no main window")});
    arguments.addOption({QStringLiteral("project-presentation-check"), QStringLiteral("Check saved watch bindings and local files with a real TCP session")});
    arguments.addOption({QStringLiteral("project-close-check"), QStringLiteral("Check actual native Close ordering and cancellation before docking teardown")});
    arguments.addOption({QStringLiteral("project-data-check"), QStringLiteral("Check that a project that was not restored keeps its file's state, Save as and Close project, the Watchlist offline, and a close that cannot write")});
    arguments.addOption({QStringLiteral("recent-double-click-check"), QStringLiteral("Check that a double click on a recent project opens it and connects to nothing that comes under the pointer")});
    arguments.addOption({QStringLiteral("close-during-write-check"), QStringLiteral("Check that closing the window during a write to the device asks and waits")});
    arguments.addOption({QStringLiteral("close-during-call-check"), QStringLiteral("Check that closing the window while the device has not answered a write, a Command, a Service or a Batch waits, asks and stays open when the answer is lost")});
    arguments.addOption({QStringLiteral("write-questions-check"), QStringLiteral("Check that writes to the device that end with a question ask one at a time, each about its own file, and say when their connection or project is gone")});
    arguments.addOption({QStringLiteral("recording-window-check"), QStringLiteral("Check project preparation, native Watch actions and close after recording drain")});
    arguments.addOption({QStringLiteral("close-together-check"), QStringLiteral("Check that closing the window over several things under way asks about each once, and closes: file, call, write, document, missing, recording, held joined by +; or write-wait"), QStringLiteral("what")});
    arguments.addOption({QStringLiteral("close-while-saving-check"), QStringLiteral("Check that closing the window while the recording's file is held says so and has a way out: 'wait' for the file, 'now', or 'lost', a file not given back; 'kept': with an answer that the disk did not take"), QStringLiteral("wait|now|lost|kept")});
    arguments.addOption({QStringLiteral("perspectives-check"), QStringLiteral("Check independent saved perspectives, refusal, shared session and unsaved file state")});
    arguments.addOption({QStringLiteral("retired-panel-check"), QStringLiteral("Check that the program, started with copies of this saved layout, opens it without --retired-panel and with every other panel in place"), QStringLiteral("path")});
    arguments.addOption({QStringLiteral("retired-panel"), QStringLiteral("The unique name of a panel the program no longer has"), QStringLiteral("name")});
    arguments.addOption({QStringLiteral("expect-perspective"), QStringLiteral("Restart check: restore the saved Files perspective"), QStringLiteral("key")});
    arguments.addOption({QStringLiteral("expect-perspective-fallback"), QStringLiteral("Restart check: a damaged Files layout falls back with one warning"), QStringLiteral("key")});
    arguments.addOption({QStringLiteral("files-check"), QStringLiteral("Device files on the emulated device: the list, Open as a table and as hex in the Viewer, Download of every file")});
    arguments.addOption({QStringLiteral("screenshot"), QStringLiteral("Save the program window before exiting"), QStringLiteral("file")});
    arguments.addOption({QStringLiteral("zoom"), QStringLiteral("Start at this View > Zoom step, in percent (80..200)"), QStringLiteral("percent")});
    arguments.process(application);
    const bool smoke = arguments.isSet(QStringLiteral("smoke-test"));
    const bool batchLifecycle = arguments.isSet(QStringLiteral("batch-lifecycle-test"));
    const bool lifecycle = arguments.isSet(QStringLiteral("lifecycle-test")) || batchLifecycle;
    const bool watchBatch = arguments.isSet(QStringLiteral("watch-batch-test"));
    const bool watchPushFit = arguments.isSet(QStringLiteral("watch-push-fit-test"));
    const bool watchMeasure = arguments.isSet(QStringLiteral("watch-measure"));
    const bool stampMeasure = arguments.isSet(QStringLiteral("stamp-measure"));
    const bool watch = arguments.isSet(QStringLiteral("watch-test")) || watchBatch || watchPushFit || watchMeasure ||
                       stampMeasure;
    const bool batch = arguments.isSet(QStringLiteral("batch-test"));
    const bool prepare = arguments.isSet(QStringLiteral("prepare-layout"));
    const QString expected = arguments.value(QStringLiteral("expect-layout"));
    const bool titleBarCheck = arguments.isSet(QStringLiteral("title-bar-check"));
    const bool demoCheck = arguments.isSet(QStringLiteral("demo-device-check"));
    const bool connectionCheck = arguments.isSet(QStringLiteral("connection-check"));
    const bool filesCheck = arguments.isSet(QStringLiteral("files-check"));
    const bool bottomCheck = arguments.isSet(QStringLiteral("bottom-panel-check"));
    const bool filesOnlyCheck = arguments.isSet(QStringLiteral("files-only-check"));
    const bool logLinesCheck = arguments.isSet(QStringLiteral("log-lines-check"));
    const bool workspaceCheck = arguments.isSet(QStringLiteral("workspace-check"));
    const bool commandPaletteCheck = arguments.isSet(QStringLiteral("command-palette-check"));
    const bool keyboardWalkCheck = arguments.isSet(QStringLiteral("keyboard-walk-check"));
    const bool kindWordsCheck = arguments.isSet(QStringLiteral("kind-words-check"));
    const bool plotDropsCheck = arguments.isSet(QStringLiteral("plot-drops-check"));
    const bool arraysCheck = arguments.isSet(QStringLiteral("arrays-check"));
    const bool rowMenusCheck = arguments.isSet(QStringLiteral("row-menus-check"));
    const bool valueLimitsCheck = arguments.isSet(QStringLiteral("value-limits-check"));
    const bool perspectivesCheck = arguments.isSet(QStringLiteral("perspectives-check"));
    const auto expectedPerspective = arguments.value(QStringLiteral("expect-perspective"));
    const auto fallbackPerspective = arguments.value(QStringLiteral("expect-perspective-fallback"));
    const int modes = int(smoke) + int(lifecycle) + int(watch) + int(batch) + int(prepare) +
                      int(!expected.isEmpty()) + int(titleBarCheck) + int(demoCheck) + int(connectionCheck) +
                      int(filesCheck) + int(bottomCheck) + int(filesOnlyCheck) + int(logLinesCheck) + int(workspaceCheck) +
                      int(perspectivesCheck) + int(!expectedPerspective.isEmpty()) + int(!fallbackPerspective.isEmpty()) +
                      int(arguments.isSet(QStringLiteral("kept-map-check"))) + int(arguments.isSet(QStringLiteral("device-names-check"))) + int(arguments.isSet(QStringLiteral("device-places-check"))) + int(arguments.isSet(QStringLiteral("look-again-check"))) + int(arguments.isSet(QStringLiteral("one-kind-check"))) + int(arguments.isSet(QStringLiteral("start-keys-check"))) + int(arguments.isSet(QStringLiteral("window-words-check"))) +
                      int(arguments.isSet(QStringLiteral("log-and-problems-check"))) +
                      int(arguments.isSet(QStringLiteral("endpoint-requests-check"))) +
                      int(arguments.isSet(QStringLiteral("own-program-check"))) + int(arguments.isSet(QStringLiteral("own-program-close-check"))) + int(arguments.isSet(QStringLiteral("own-program-build-check"))) +
                      int(arguments.isSet(QStringLiteral("endpoint-selection-check"))) +
                      int(arguments.isSet(QStringLiteral("endpoint-selection-ui-check"))) +
                      int(commandPaletteCheck) + int(keyboardWalkCheck) + int(kindWordsCheck) + int(rowMenusCheck) + int(plotDropsCheck) + int(arraysCheck) + int(valueLimitsCheck) + int(arguments.isSet(QStringLiteral("project-check"))) +
                      int(arguments.isSet(QStringLiteral("project-presentation-check"))) +
                      int(arguments.isSet(QStringLiteral("project-close-check"))) +
                      int(arguments.isSet(QStringLiteral("project-data-check"))) +
                      int(arguments.isSet(QStringLiteral("recent-double-click-check"))) +
                      int(arguments.isSet(QStringLiteral("close-during-write-check"))) +
                      int(arguments.isSet(QStringLiteral("close-during-call-check"))) +
                      int(arguments.isSet(QStringLiteral("question-check"))) +
                      int(arguments.isSet(QStringLiteral("close-together-check"))) +
                      int(arguments.isSet(QStringLiteral("write-questions-check"))) +
                      int(arguments.isSet(QStringLiteral("retired-panel-check"))) +
                      int(arguments.isSet(QStringLiteral("project-start-check"))) +
                      int(arguments.isSet(QStringLiteral("recording-window-check"))) +
                      int(arguments.isSet(QStringLiteral("close-while-saving-check"))) +
                      int(arguments.isSet(QStringLiteral("file-menus-check"))) +
                      int(arguments.isSet(QStringLiteral("file-questions-check"))) +
                      int(arguments.isSet(QStringLiteral("viewer-tabs-check"))) +
                      int(arguments.isSet(QStringLiteral("file-lifecycle-check")));
    if (modes != 1 || (batchLifecycle && arguments.isSet(QStringLiteral("lifecycle-test"))) ||
        (arguments.isSet(QStringLiteral("expect-no-batch")) && !batch && !watchBatch) ||
        (lifecycle != arguments.isSet(QStringLiteral("lifecycle-control"))) ||
        (!expected.isEmpty() && expected != QStringLiteral("restored") && expected != QStringLiteral("default")) ||
        (!expectedPerspective.isEmpty() && expectedPerspective != QStringLiteral("files")) ||
        (!fallbackPerspective.isEmpty() && fallbackPerspective != QStringLiteral("files"))) {
        std::fprintf(stderr, "Choose exactly one check; --expect-no-batch needs --batch-test, a lifecycle check "
                             "needs --lifecycle-control, --expect-layout takes 'restored' or 'default', "
                             "--expect-perspective takes 'files'\n");
        return 2;
    }
    bool portOk = false;
    const auto port = arguments.value(QStringLiteral("port")).toUInt(&portOk);
    if (!portOk || port == 0 || port > 65535) {
        std::fprintf(stderr, "Port must be between 1 and 65535\n");
        return 2;
    }

    telemetry_client::prepareApplication();
    // Checks never touch the user's own layout or settings: a given file or a
    // temporary one.
    QTemporaryDir temporary;
    const auto host = arguments.value(QStringLiteral("host"));
    const auto devicePort = static_cast<quint16>(port);
    telemetry_client::Options options;
    options.layoutFile = arguments.isSet(QStringLiteral("layout-file"))
        ? arguments.value(QStringLiteral("layout-file"))
        : temporary.filePath(QStringLiteral("layout.json"));
    options.saveLayoutOnClose = false;
    options.settingsFile = arguments.isSet(QStringLiteral("settings-file"))
        ? arguments.value(QStringLiteral("settings-file")) : temporary.filePath(QStringLiteral("settings.ini"));
    // Never the user's own list of recent projects.
    options.recentProjectsFile = temporary.filePath(QStringLiteral("recent-projects.ini"));
    if (arguments.isSet(QStringLiteral("project")) || arguments.isSet(QStringLiteral("question-check")) || filesCheck || commandPaletteCheck || keyboardWalkCheck || kindWordsCheck || rowMenusCheck || valueLimitsCheck || logLinesCheck ||
        arguments.isSet(QStringLiteral("endpoint-requests-check")) || arguments.isSet(QStringLiteral("file-menus-check"))) {
        options.project = arguments.isSet(QStringLiteral("project"))
            ? arguments.value(QStringLiteral("project")) : temporary.filePath(QStringLiteral("project/project.tproj"));
        // A check's project file is made the first time it is named; the
        // window then opens it as it would the user's.
        if (!QFileInfo::exists(options.project)) {
            telemetry_client::ProjectState made;
            if (!made.create(options.project)) {
                std::fprintf(stderr, "%s\n", qPrintable(made.error()));
                return 1;
            }
        }
    }
    if (arguments.isSet(QStringLiteral("project-start-check")))
        return runProjectStartCheck(options, temporary.path()) && nativeWarnings.count() == 0 ? 0 : 1;
    if (connectionCheck) {
        // A history from an earlier run: a TCP device at a documentation address
        // (never contacted) and a method this build does not have.
        const auto entry = [](const QString& method, const QJsonObject& settings, const QString& label) {
            return QJsonObject{{QStringLiteral("method"), method}, {QStringLiteral("settings"), settings},
                               {QStringLiteral("label"), label}, {QStringLiteral("time"), QStringLiteral("2026-11-03T12:04:00")}};
        };
        const QJsonObject earlier{{QStringLiteral("host"), QStringLiteral("192.0.2.10")}, {QStringLiteral("port"), 5577}};
        QSettings stored(options.settingsFile, QSettings::IniFormat);
        stored.setValue(QStringLiteral("connections/recent"), QJsonDocument(QJsonArray{
            entry(QStringLiteral("tcp"), earlier, QStringLiteral("192.0.2.10:5577")),
            entry(QStringLiteral("modbus-tcp"), QJsonObject{{QStringLiteral("host"), QStringLiteral("192.0.2.20")},
                                                            {QStringLiteral("unit"), 2}},
                  QStringLiteral("192.0.2.20:502 · unit 2"))}).toJson(QJsonDocument::Compact));
        stored.setValue(QStringLiteral("connections/last"), QJsonDocument(QJsonObject{
            {QStringLiteral("method"), QStringLiteral("tcp")}, {QStringLiteral("settings"), earlier}})
            .toJson(QJsonDocument::Compact));
        stored.sync();
    }
    // --zoom: the window at that View > Zoom step, for screenshots at each size.
    if (const auto zoom = arguments.value(QStringLiteral("zoom")); !zoom.isEmpty()) {
        QSettings stored(options.settingsFile, QSettings::IniFormat);
        stored.setValue(QStringLiteral("view/zoom"), zoom.toInt());
        stored.sync();
    }
    if (arguments.isSet(QStringLiteral("project-close-check")) || arguments.isSet(QStringLiteral("project-data-check")) ||
        arguments.isSet(QStringLiteral("close-during-write-check")) || arguments.isSet(QStringLiteral("write-questions-check")) ||
        arguments.isSet(QStringLiteral("close-during-call-check")) || arguments.isSet(QStringLiteral("close-together-check")) ||
        arguments.isSet(QStringLiteral("close-while-saving-check")) || arguments.isSet(QStringLiteral("own-program-close-check"))) {
        options.layoutFile.clear();
        options.settingsFile.clear();
    }
    // Never this person's own list of programs, nor their choices.
    options.ownProgramsFile = temporary.filePath(QStringLiteral("own-programs.json"));
    OwnProgramClientCheck ownProgram;
    if (arguments.isSet(QStringLiteral("own-program-check")) || arguments.isSet(QStringLiteral("own-program-close-check")))
        ownProgram.prepare(options);
    OwnProgramBuildCheck ownProgramBuild(temporary.path(), arguments.value(QStringLiteral("own-program-build-check")), arguments.value(QStringLiteral("python")));
    if (arguments.isSet(QStringLiteral("own-program-build-check")))
        ownProgramBuild.prepare(options);
    auto ownedApp = std::make_unique<telemetry_client::App>(options);
    auto& app = *ownedApp;
    if (!temporary.isValid() || !app.load()) {
        for (const auto& error : app.errors())
            std::fprintf(stderr, "%s\n", qPrintable(error));
        return 1;
    }
    auto& connection = app.connection();
    auto& device = app.device();
    auto& window = *app.window();
    auto* root = app.root();
    const auto capture = [&] {
        const auto path = arguments.value(QStringLiteral("screenshot"));
        if (path.isEmpty())
            return true;
        // These journeys deliberately close the native window. They capture the
        // workspace before Close; grabbing a released render surface afterwards
        // is not supported by the native scene graph.
        if (arguments.isSet(QStringLiteral("recording-window-check")) || arguments.isSet(QStringLiteral("close-while-saving-check")) ||
            arguments.isSet(QStringLiteral("close-during-call-check")))
            return QFileInfo::exists(path);
        if (window.grabWindow().save(path))
            return true;
        std::fprintf(stderr, "Could not save screenshot: %s\n", qPrintable(path));
        return false;
    };
    const std::function<bool()> check = [&]() -> bool {
        // Batch is a developer panel, closed in the default layout: open it as a
        // user would (View > Advanced > Batch) before driving it.
        if (bottomCheck)
            return bottomPanelCheck(app, window, temporary.path(), arguments.value(QStringLiteral("screenshot")));
        if (arguments.isSet(QStringLiteral("device-names-check")))
            return runDeviceNamesCheck(app, window, temporary.path(), arguments.value(QStringLiteral("screenshot")));
        if (arguments.isSet(QStringLiteral("device-places-check")))
            return runDevicePlacesCheck(app, window, temporary.path(), arguments.value(QStringLiteral("screenshot")));
        if (arguments.isSet(QStringLiteral("kept-map-check")))
            return runKeptMapCheck(app, window, temporary.path(), arguments.value(QStringLiteral("screenshot")));
        if (arguments.isSet(QStringLiteral("one-kind-check")))
            return runOneKindCheck(app);
        if (arguments.isSet(QStringLiteral("look-again-check")))
            return runLookAgainCheck(app, window, temporary.path(), arguments.value(QStringLiteral("screenshot")));
        if (arguments.isSet(QStringLiteral("start-keys-check")))
            return runStartKeysCheck(app, window, temporary.path(), arguments.value(QStringLiteral("screenshot")));
        if (arguments.isSet(QStringLiteral("window-words-check")))
            return runWindowWordsCheck(app, window, temporary.path(), arguments.value(QStringLiteral("screenshot")));
        if (arguments.isSet(QStringLiteral("file-lifecycle-check")))
            return runFileLifecycleCheck(app, window, temporary.path(), arguments.value(QStringLiteral("screenshot")));
        if (arguments.isSet(QStringLiteral("file-menus-check")))
            return runFileMenusCheck(app, window);
        if (arguments.isSet(QStringLiteral("file-questions-check")))
            return runFileQuestionsCheck(app, window, temporary.path(), arguments.value(QStringLiteral("screenshot")));
        if (arguments.isSet(QStringLiteral("viewer-tabs-check")))
            return runViewerTabsCheck(app, window, temporary.path(), arguments.value(QStringLiteral("screenshot")));
        if (arguments.isSet(QStringLiteral("log-and-problems-check")))
            return runLogAndProblemsCheck(app, window, temporary.path(), arguments.value(QStringLiteral("screenshot")));
        if (logLinesCheck)
            return runLogLinesCheck(app, window, temporary.path(), arguments.value(QStringLiteral("screenshot")));
        if (filesOnlyCheck)
            return runFilesOnlyCheck(app, window, temporary.path(), arguments.value(QStringLiteral("screenshot")));
        if (workspaceCheck)
            return workspaceChecks(app, window, arguments.value(QStringLiteral("screenshot")));
        if (commandPaletteCheck)
            return runCommandPaletteCheck(app, window, arguments.value(QStringLiteral("screenshot")));
        if (keyboardWalkCheck)
            return runKeyboardWalkCheck(app, window, arguments.value(QStringLiteral("screenshot")));
        if (kindWordsCheck)
            return runKindWordsCheck(app, window, arguments.value(QStringLiteral("screenshot")));
        if (plotDropsCheck)
            return runPlotDropsCheck(app, window, arguments.value(QStringLiteral("screenshot")));
        if (arraysCheck)
            return runArraysCheck(app, window, temporary.path(), arguments.value(QStringLiteral("screenshot")));
        if (rowMenusCheck)
            return runRowMenusCheck(app, window, arguments.value(QStringLiteral("screenshot")));
        if (valueLimitsCheck)
            return runValueLimitsCheck(app, window, arguments.value(QStringLiteral("screenshot")));
        if (arguments.isSet(QStringLiteral("recording-window-check")))
            return runRecordingWindowCheck(app, window, temporary.path(), arguments.value(QStringLiteral("screenshot")));
        if (arguments.isSet(QStringLiteral("close-while-saving-check")))
            return runCloseWhileSavingCheck(app, window, temporary.path(), arguments.value(QStringLiteral("screenshot")),
                                            arguments.value(QStringLiteral("close-while-saving-check")));
        if (arguments.isSet(QStringLiteral("own-program-check")))
            return ownProgram.run(app, window, arguments.value(QStringLiteral("screenshot")));
        if (arguments.isSet(QStringLiteral("own-program-close-check")))
            return ownProgram.runClose(app, window);
        if (arguments.isSet(QStringLiteral("own-program-build-check")))
            return ownProgramBuild.run(app, window, arguments.value(QStringLiteral("screenshot")));
        if (arguments.isSet(QStringLiteral("endpoint-requests-check")))
            return runEndpointRequestsCheck(app, window);
        if (arguments.isSet(QStringLiteral("endpoint-selection-check")))
            return runEndpointSelectionCheck();
        if (arguments.isSet(QStringLiteral("endpoint-selection-ui-check")))
            return runEndpointSelectionUiCheck(app, window, arguments.value(QStringLiteral("screenshot")));
        if (arguments.isSet(QStringLiteral("project-check")))
            return runProjectWorkflowCheck(app, window, temporary.path(), arguments.value(QStringLiteral("screenshot")));
        if (arguments.isSet(QStringLiteral("project-presentation-check")))
            return runProjectPresentationCheck(temporary.path());
        if (arguments.isSet(QStringLiteral("project-close-check")))
            return runProjectCloseCheck(app, window, temporary.path());
        if (arguments.isSet(QStringLiteral("project-data-check")))
            return runProjectDataCheck(app, window, temporary.path());
        if (arguments.isSet(QStringLiteral("recent-double-click-check")))
            return runRecentDoubleClickCheck(app, window, temporary.path());
        if (arguments.isSet(QStringLiteral("close-during-write-check")))
            return runCloseDuringWriteCheck(app, window, temporary.path());
        if (arguments.isSet(QStringLiteral("close-together-check")))
            return runCloseTogetherCheck(app, window, temporary.path(), arguments.value(QStringLiteral("close-together-check")));
        if (arguments.isSet(QStringLiteral("question-check")))
            return runQuestionAndDecimalsCheck(app, window, arguments.value(QStringLiteral("screenshot")));
        if (arguments.isSet(QStringLiteral("close-during-call-check")))
            return runCloseDuringCallCheck(app, window, arguments.value(QStringLiteral("screenshot")));
        if (arguments.isSet(QStringLiteral("write-questions-check")))
            return runWriteQuestionsCheck(app, window, temporary.path());
        if (perspectivesCheck)
            return runPerspectivesCheck(app, window,
                app.project().active() ? app.project().documentsRoot() : temporary.path(),
                app.project().active() ? app.project().filePath(QStringLiteral(".telemetry/ui.ini")) : options.settingsFile,
                arguments.value(QStringLiteral("screenshot")));
        if (arguments.isSet(QStringLiteral("retired-panel-check")))
            return runRetiredPanelCheck(app, arguments.value(QStringLiteral("retired-panel-check")),
                                        arguments.value(QStringLiteral("retired-panel")));
        if (!expectedPerspective.isEmpty())
            return expectPerspective(app, window, expectedPerspective);
        if (!fallbackPerspective.isEmpty())
            return expectPerspective(app, window, fallbackPerspective, true);
        if (batch || batchLifecycle) {
            QVariant shown;
            QMetaObject::invokeMethod(root, "showPanelByName", Q_RETURN_ARG(QVariant, shown),
                                      Q_ARG(QVariant, QStringLiteral("batch")));
            wait(200);
            if (!shown.toBool())
                return false;
        }
        if (batch)
            return runBatchCheck(connection, device, window, host, devicePort,
                                 arguments.isSet(QStringLiteral("expect-no-batch")));
        if (watchMeasure) {
            WatchMeasure measure;
            measure.rows = arguments.value(QStringLiteral("rows")).toInt();
            measure.mixed = arguments.isSet(QStringLiteral("mixed"));
            measure.intervalMs = arguments.value(QStringLiteral("interval")).toInt();
            measure.seconds = arguments.value(QStringLiteral("seconds")).toInt();
            measure.scroll = arguments.isSet(QStringLiteral("scroll"));
            if (arguments.isSet(QStringLiteral("cache-buffer")))
                measure.cacheBufferPx = arguments.value(QStringLiteral("cache-buffer")).toInt();
            if (measure.rows < 1 || measure.rows > 8192 || measure.intervalMs < 0 || measure.seconds < 1)
                return false;
            return runWatchMeasure(connection, device, window, host, devicePort, measure);
        }
        if (stampMeasure) {
            StampMeasure measure;
            measure.intervalMs = arguments.value(QStringLiteral("interval")).toInt();
            measure.seconds = arguments.value(QStringLiteral("seconds")).toInt();
            measure.plot = !arguments.isSet(QStringLiteral("no-plot"));
            measure.screenshot = arguments.value(QStringLiteral("screenshot"));
            if (measure.intervalMs < 0 || measure.seconds < 1)
                return false;
            return runStampMeasure(connection, device, window, root, host, devicePort, measure);
        }
        if (watchPushFit)
            return runWatchPushFitCheck(connection, device, host, devicePort,
                                        arguments.value(QStringLiteral("expect-pushed")).toInt());
        if (watchBatch)
            return runWatchlistBatchCheck(connection, device, host, devicePort,
                                          !arguments.isSet(QStringLiteral("expect-no-batch")));
        if (watch)
            return runWatchlistCheck(connection, device, window, host, devicePort);
        if (lifecycle)
            return runPeerLifecycle(connection, app.binding(), device, app.deviceFiles(), window, host, devicePort,
                                    arguments.value(QStringLiteral("lifecycle-control")), batchLifecycle);
        if (smoke)
            return runEmulatorSmoke(connection, device, host, devicePort);
        if (prepare) {
            QVariant prepared, saved;
            QMetaObject::invokeMethod(root, "prepareNonDefaultLayout", Q_RETURN_ARG(QVariant, prepared));
            wait(300);
            // The close path the window filter takes, saving the layout.
            QMetaObject::invokeMethod(root, "prepareWindowClose", Q_RETURN_ARG(QVariant, saved), Q_ARG(QVariant, true));
            std::printf("prepared=%d saved=%d\n", prepared.toBool(), saved.toBool());
            return prepared.toBool() && saved.toBool();
        }
        if (!expected.isEmpty())
            return layoutMatches(root, expected);
        if (filesCheck) {
            // Device files as the user takes them: the emulated device's files
            // are listed; Open shows a CSV as a table and a binary as hex in the
            // Viewer; Download writes every file byte for byte.
            auto& files = app.deviceFiles();
            auto& transfers = app.fileTransfers();
            const bool offered = click(findItem(QStringLiteral("startMethod_emulated")));
            QElapsedTimer timer;
            timer.start();
            while (!(connection.ready() && files.available() && !files.loading() && files.fileCount() > 0) &&
                   timer.elapsed() < 30000)
                wait(50);
            // The profile's own files, then the device's demo files.
            bool listed = offered && files.problem().isEmpty();
            for (const char* path : {"/telemetry/descriptor.bin", "/telemetry/values.bin", "/logs/events.csv",
                                     "/config/settings.csv", "/data/capture.bin", "/readme.txt"})
                listed = listed && files.indexOfPath(QString::fromLatin1(path)).isValid();
            std::printf("listed=%d files=%d\n", listed, files.fileCount());
            // Its identity names its folder beside the program.
            using IdentityState = telemetry::integration::qt::ConnectionSession::IdentityState;
            const auto id = connection.deviceId();
            const bool identified = connection.identityState() == IdentityState::Known &&
                                    id.startsWith(QStringLiteral("EMU-")) &&
                                    connection.deviceName() == QStringLiteral("Emulated device") &&
                                    files.indexOfPath(QStringLiteral("/telemetry/identity.bin")).isValid();
            const auto firstFolder = call(root, "deviceFolder").toString();
            const bool named = QFileInfo(firstFolder).isDir() &&
                               firstFolder.endsWith(QStringLiteral("/devices/Emulated device [%1]").arg(id));
            std::printf("identity: known=%d named=%d (%s)\n", identified, named, qPrintable(firstFolder));
            // The provider names the device in the "+" rows' words, not "this device".
            const bool deviceWords = device.deviceName() == QStringLiteral("Emulated device") &&
                device.checkBatchPath(QStringLiteral("nope/Missing")).value(QStringLiteral("message")).toString() ==
                    QStringLiteral("Nothing on Emulated device matches \"nope/Missing\".");
            std::printf("deviceName: in the words=%d\n", deviceWords);
            // Every panel follows Motion.reduced (DD-1): Windows' "Animation
            // effects", or an override; reset, the system's setting again.
            bool motionFollows = false;
            {
                const auto evaluate = [&](const char* expression) {
                    QQmlExpression e(qmlContext(root), root, QString::fromLatin1(expression));
                    return e.evaluate();
                };
                const bool system = evaluate("Motion.systemReduced").toBool();
                auto* batchPane = findItem(QStringLiteral("batchPane"));
                auto* details = findItem(QStringLiteral("detailsPanel"));
                const auto panelsAre = [&](bool reduced) {
                    return root->property("reducedMotion").toBool() == reduced &&
                           (!batchPane || batchPane->property("reducedMotion").toBool() == reduced) &&
                           (!details || details->property("reducedMotion").toBool() == reduced) && (batchPane || details);
                };
                const bool before = panelsAre(system);
                evaluate(system ? "Motion.reduced = false" : "Motion.reduced = true");
                wait(20);
                const bool flipped = panelsAre(!system);
                evaluate("Motion.reduced = undefined");
                wait(20);
                motionFollows = before && flipped && panelsAre(system);
            }
            std::printf("motion: panels follow Motion.reduced=%d\n", motionFollows);
            // A known unreadable file is selectable, but Enter and the row's
            // double-click route must not start an impossible Read or a tab.
            call(root, "showPanelByName", QStringLiteral("files"));
            if (auto* section = root->findChild<QObject*>(QStringLiteral("deviceFilesSection")))
                section->setProperty("expanded", true);
            wait(150);
            auto* filePanel = findItem(QStringLiteral("deviceFilesPane"));
            auto* fileTree = findItem(QStringLiteral("deviceFilesTree"));
            auto* fileSelection = fileTree
                ? qvariant_cast<QItemSelectionModel*>(fileTree->property("selectionModel")) : nullptr;
            const auto unreadable = files.indexOfPath(QStringLiteral("/telemetry/session.bin"));
            auto* filesMethod = app.method(QStringLiteral("emulated"));
            auto* ownDevice = filesMethod ? filesMethod->property("device").value<QObject*>() : nullptr;
            const auto requestsBefore = ownDevice ? ownDevice->property("requests").toULongLong() : 0;
            const int transfersBefore = transfers.rowCount(), tabsBefore = app.openFiles().count();
            if (fileSelection && unreadable.isValid()) {
                fileSelection->setCurrentIndex(unreadable, QItemSelectionModel::NoUpdate);
                files.selectOnly(unreadable);
                fileTree->forceActiveFocus();
                QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                QGuiApplication::sendEvent(&window, &enter);
                if (filePanel)
                    call(filePanel, "openIndex", QVariant::fromValue(unreadable));
            }
            wait(100);
            const bool unreadableRefused = unreadable.isValid() && ownDevice && filePanel && fileSelection &&
                transfers.rowCount() == transfersBefore && app.openFiles().count() == tabsBefore &&
                ownDevice->property("requests").toULongLong() == requestsBefore;
            files.clearSelection();
            std::printf("unreadable: Enter and row-open create no requests, tabs or transfers=%d\n", unreadableRefused);
            const auto open = [&](const char* path) {
                call(root, "openDeviceFile", files.fileAt(files.indexOfPath(QString::fromLatin1(path))));
            };
            // The Viewer's tabs on show, in their order; and the one in front.
            const auto viewerTabs = [&] {
                QList<QQuickItem*> out;
                const std::function<void(QQuickItem*)> look = [&](QQuickItem* item) {
                    if (item->isVisible() && item->objectName() == QLatin1String("fileTab"))
                        out << item;
                    for (auto* child : item->childItems())
                        look(child);
                };
                if (auto* tabs = findVisibleItem(QStringLiteral("fileTabs")))
                    look(tabs);
                return out;
            };
            const auto frontTab = [&]() -> QQuickItem* {
                for (auto* tab : viewerTabs())
                    if (tab->property("front").toBool())
                        return tab;
                return nullptr;
            };
            const auto awaitItem = [&](const char* name, const std::function<bool(QQuickItem*)>& done) {
                QElapsedTimer limit;
                limit.start();
                while (limit.elapsed() < 20000) {
                    if (auto* item = findVisibleItem(QString::fromLatin1(name)); item && done(item))
                        return true;
                    wait(50);
                }
                return false;
            };
            open("/logs/events.csv");
            const bool table = awaitItem("fileViewerTable", [](QQuickItem* item) {
                return item->property("rows").toInt() == 240 && item->property("columns").toInt() == 4;
            });
            // The table sorted by a heading and filtered: every fifth event is a
            // WARN, so 48 of the 240 rows stay.
            bool sortedFiltered = false;
            if (auto* tablePane = findVisibleItem(QStringLiteral("tablePane"))) {
                auto* rows = tablePane->property("rows").value<QObject*>();
                QMetaObject::invokeMethod(rows, "sortBy", Q_ARG(int, 3));
                QMetaObject::invokeMethod(rows, "sortBy", Q_ARG(int, 3));
                findVisibleItem(QStringLiteral("tableFilter"))->setProperty("text", QStringLiteral("WARN"));
                sortedFiltered = awaitItem("tableShown", [](QQuickItem* item) {
                    return item->property("text").toString() == QStringLiteral("48 of 240 rows");
                }) && rows->property("sortedColumn").toInt() == 3 && rows->property("descending").toBool();
                if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty() && sortedFiltered) {
                    const QFileInfo file(path);
                    wait(250);
                    window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-table-sorted.png")));
                }
                findVisibleItem(QStringLiteral("tableFilter"))->setProperty("text", QString());
                // Back to the file's order, as the tab is shown again later.
                QMetaObject::invokeMethod(rows, "clearSort");
            }
            std::printf("table: sorted and filtered=%d\n", sortedFiltered);
            // A text file: numbered lines, Find with its matches marked.
            open("/readme.txt");
            bool textView = awaitItem("textLines", [](QQuickItem* item) { return item->property("count").toInt() >= 5; });
            if (textView) {
                auto* textPane = findVisibleItem(QStringLiteral("textPane"));
                auto* lines = textPane ? textPane->property("lines").value<QObject*>() : nullptr;
                QMetaObject::invokeMethod(textPane, "openFind");
                wait(100);
                if (auto* field = findVisibleItem(QStringLiteral("textFindField")))
                    field->setProperty("text", QStringLiteral(".bin"));
                // descriptor.bin, values.bin (twice) and capture.bin: matches marked, counted.
                textView = lines && awaitItem("textFindCount", [&](QQuickItem* item) {
                    return lines->property("matchCount").toInt() >= 3 &&
                           item->property("text").toString().startsWith(QStringLiteral("1 of "));
                });
                if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty() && textView) {
                    const QFileInfo file(path);
                    wait(250);
                    window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-text-find.png")));
                }
                QMetaObject::invokeMethod(textPane, "closeFind");
            }
            std::printf("text: lines and Find=%d\n", textView);
            call(root, "closeViewerTab", app.openFiles().rowOf(
                QDir(call(root, "deviceFolder").toString()).filePath(QStringLiteral("readme.txt"))));
            open("/data/capture.bin");
            const bool hex = awaitItem("fileViewerHex", [](QQuickItem* item) {
                return item->property("size").toLongLong() == 1048592 &&
                       item->property("rowCount").toLongLong() ==
                           (1048592 + item->property("bytesPerRow").toInt() - 1) / item->property("bytesPerRow").toInt();
            });
            // The descriptor opens in its own view: a tree whose first row is Fields.
            open("/telemetry/descriptor.bin");
            const bool descriptorView = awaitItem("descriptorTree", [](QQuickItem* item) {
                return item->property("rows").toInt() >= 1;
            });
            std::printf("descriptor: its own view=%d\n", descriptorView);
            // A tree row's depth and name, as the view shows them.
            const auto rowDepth = [](QQuickItem* tree, int row) {
                int depth = -1;
                QMetaObject::invokeMethod(tree, "depth", Q_RETURN_ARG(int, depth), Q_ARG(int, row));
                return depth;
            };
            const auto rowName = [](QQuickItem* tree, int row) {
                QModelIndex index;
                QMetaObject::invokeMethod(tree, "index", Q_RETURN_ARG(QModelIndex, index), Q_ARG(int, row), Q_ARG(int, 0));
                return index.data().toString();
            };
            // Opens the first row with this name; false when there is none.
            const auto expandNamed = [&](QQuickItem* tree, const QString& name) {
                for (int row = 0; row < tree->property("rows").toInt(); ++row) {
                    if (rowName(tree, row) == name) {
                        QMetaObject::invokeMethod(tree, "expand", Q_ARG(int, row));
                        wait(100);
                        return true;
                    }
                }
                return false;
            };
            // It opens folded: only the top groups, every one closed.
            bool descriptorFolded = false;
            if (auto* tree = descriptorView ? findVisibleItem(QStringLiteral("descriptorTree")) : nullptr) {
                wait(150);
                const int rows = tree->property("rows").toInt();
                descriptorFolded = rows >= 1;
                for (int row = 0; row < rows; ++row) {
                    bool expanded = true;
                    QMetaObject::invokeMethod(tree, "isExpanded", Q_RETURN_ARG(bool, expanded), Q_ARG(int, row));
                    descriptorFolded = descriptorFolded && rowDepth(tree, row) == 0 && !expanded;
                }
            }
            std::printf("descriptor: opens folded=%d\n", descriptorFolded);
            const auto descriptorShot = [&](const char* suffix) {
                if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty() && descriptorView) {
                    const QFileInfo file(path);
                    wait(200);
                    window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QLatin1String(suffix)));
                }
            };
            descriptorShot("-descriptor.png");
            // A row opened makes its members: the group "device", its Config struct
            // (DV-1: no Fields / Commands / Services level above the groups).
            bool membersOnOpen = false;
            if (auto* tree = descriptorFolded ? findVisibleItem(QStringLiteral("descriptorTree")) : nullptr) {
                if (expandNamed(tree, QStringLiteral("device"))) {
                    const int before = tree->property("rows").toInt();
                    int configRow = -1;
                    for (int row = 0; row < before && configRow < 0; ++row)
                        configRow = rowName(tree, row) == QStringLiteral("Config") ? row : -1;
                    membersOnOpen = configRow >= 0 && expandNamed(tree, QStringLiteral("Config")) &&
                                    tree->property("rows").toInt() > before && rowDepth(tree, configRow + 1) == 2;
                }
            }
            std::printf("descriptor: members made when opened=%d\n", membersOnOpen);
            descriptorShot("-descriptor-open.png");
            // Find waits for the typing to pause, then counts: Config's SamplePeriodMs, once.
            bool descriptorFound = false;
            if (auto* findField = descriptorView ? findVisibleItem(QStringLiteral("descriptorFind")) : nullptr) {
                findField->setProperty("text", QStringLiteral("SamplePeriod"));
                descriptorFound = awaitItem("descriptorMatches", [](QQuickItem* item) {
                    return item->property("text").toString() == QStringLiteral("1 match");
                });
                findField->setProperty("text", QString());
            }
            std::printf("descriptor: Find counts after typing=%d\n", descriptorFound);
            // With --screenshot, the descriptor's bytes with their regions.
            if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty() && descriptorView) {
                const QFileInfo file(path);
                if (auto* hexButton = findVisibleItem(QStringLiteral("fileViewerMode_hex"))) {
                    QMetaObject::invokeMethod(hexButton, "clicked");
                    wait(150);
                    if (auto* grid = findVisibleItem(QStringLiteral("fileViewerHex")))
                        QMetaObject::invokeMethod(grid, "moveTo", Q_ARG(qint64, 17), Q_ARG(bool, false));
                    wait(150);
                    window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-descriptor-hex.png")));
                }
            }
            call(root, "closeViewerTab", 2);
            // values.bin opens as every Field with its value, read against the
            // connected device's descriptor; Live reads it again and again.
            open("/telemetry/values.bin");
            const bool valuesView = awaitItem("valuesTree", [](QQuickItem* item) {
                return item->property("rows").toInt() >= 1;
            });
            QObject* valuesLive = nullptr;
            if (auto* view = findVisibleItem(QStringLiteral("valuesView")))
                valuesLive = view->property("live").value<QObject*>();
            const bool liveOffered = valuesLive && findVisibleItem(QStringLiteral("valuesLive"));
            if (liveOffered)
                QMetaObject::invokeMethod(findVisibleItem(QStringLiteral("valuesLive")), "clicked");
            bool liveRead = false;
            for (QElapsedTimer limit; liveOffered && !liveRead;) {
                if (!limit.isValid())
                    limit.start();
                liveRead = valuesLive->property("reads").toInt() >= 3;
                if (limit.elapsed() > 10000)
                    break;
                wait(50);
            }
            std::printf("values: its own view=%d live offered=%d reads=%d\n", valuesView, liveOffered,
                        valuesLive ? valuesLive->property("reads").toInt() : -1);
            // Every read reached the view and was taken (the first snapshot is the
            // download); behind another tab Live reads nothing, and in front again
            // it goes on.
            bool everyReadShown = false, pausedHidden = false, resumedShown = false;
            if (liveRead) {
                auto* view = findVisibleItem(QStringLiteral("valuesView"));
                auto* decoded = view ? view->property("decoded").value<QObject*>() : nullptr;
                everyReadShown = decoded && decoded->property("snapshots").toInt() ==
                                                valuesLive->property("reads").toInt() + 1;
                const auto valuesRow = app.openFiles().rowOf(
                    QDir(call(root, "deviceFolder").toString()).filePath(QStringLiteral("telemetry/values.bin")));
                call(root, "showViewerTab", 0);
                wait(200);
                const int readsHidden = valuesLive->property("reads").toInt();
                pausedHidden = !valuesLive->property("running").toBool();
                wait(1500);
                pausedHidden = pausedHidden && valuesLive->property("reads").toInt() <= readsHidden + 1;
                call(root, "showViewerTab", valuesRow);
                wait(300);
                resumedShown = valuesRow >= 0 && valuesLive->property("running").toBool();
            }
            std::printf("values: every read shown=%d paused when hidden=%d resumed=%d\n", everyReadShown, pausedHidden,
                        resumedShown);
            // A decoded view is prepared BEFORE Loader clears its context.
            // Normal menu dismissal still restores focus, but retiring views
            // stop their own timers/Live and cannot focus the old tree.
            bool retiredMode = false;
            if (valuesLive && valuesView) {
                QPointer<QQuickItem> oldView(findVisibleItem(QStringLiteral("valuesView")));
                QPointer<QQuickItem> oldTree(findVisibleItem(QStringLiteral("valuesTree")));
                QPointer<QObject> menu(oldView ? oldView->findChild<QObject*>(QStringLiteral("valuesMenu")) : nullptr);
                QPointer<QQuickItem> viewer(findVisibleItem(QStringLiteral("fileTabsViewer")));
                if (oldView && oldTree && menu && viewer) {
                    oldTree->forceActiveFocus();
                    QMetaObject::invokeMethod(menu, "open");
                    const bool openedNormally = awaitItem("valuesView", [&](QQuickItem*) { return menu && menu->property("visible").toBool(); });
                    QMetaObject::invokeMethod(menu, "close");
                    const bool focusedNormally = awaitItem("valuesTree", [&](QQuickItem*) {
                        return menu && !menu->property("visible").toBool() && oldTree && oldTree->hasActiveFocus();
                    });
                    QMetaObject::invokeMethod(menu, "open");
                    const bool openAtRetirement = awaitItem("valuesView", [&](QQuickItem*) { return menu && menu->property("visible").toBool(); });
                    const auto originalMode = viewer->property("mode");
                    const auto beforeRetirement = valuesLive->property("reads").toInt();
                    oldView->setProperty("findText", QStringLiteral("Value")); // Pending Find timer, no wait.
                    viewer->setProperty("mode", QStringLiteral("hex"));
                    const bool preparedSynchronously = oldView && oldView->property("retiring").toBool() &&
                        !valuesLive->property("running").toBool();
                    const bool hexShown = awaitItem("fileViewerHex", [](QQuickItem*) { return true; });
                    // Two minimum Live periods: no automatic new read may be
                    // scheduled after unload; one accepted read may finish.
                    wait(450);
                    const bool stopped = !valuesLive->property("running").toBool() &&
                        valuesLive->property("reads").toInt() <= beforeRetirement + 1 &&
                        (!menu || !menu->property("visible").toBool()) &&
                        (!oldTree || !oldTree->hasActiveFocus());
                    viewer->setProperty("mode", originalMode);
                    const bool decodedAgain = awaitItem("valuesTree", [](QQuickItem*) { return true; });
                    auto* newView = findVisibleItem(QStringLiteral("valuesView"));
                    retiredMode = openedNormally && focusedNormally && openAtRetirement && preparedSynchronously &&
                        hexShown && stopped && decodedAgain && newView && (!oldView || newView != oldView) &&
                        !newView->property("retiring").toBool() && !valuesLive->property("running").toBool();
                    // Explicit Start restores the state expected by the
                    // following live snapshot/visibility checks and captures.
                    if (auto* start = findVisibleItem(QStringLiteral("valuesLive")))
                        QMetaObject::invokeMethod(start, "clicked");
                    retiredMode = retiredMode && awaitItem("valuesTree", [&](QQuickItem*) {
                        return valuesLive->property("reads").toInt() > beforeRetirement + 1;
                    });
                }
            }
            std::printf("values: explicit mode retirement=%d\n", retiredMode);
            if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty() && valuesView) {
                const QFileInfo file(path);
                // Live, the groups open and one Field's members shown.
                if (auto* tree = findVisibleItem(QStringLiteral("valuesTree"))) {
                    for (int row = tree->property("rows").toInt() - 1; row >= 0; --row)
                        QMetaObject::invokeMethod(tree, "expand", Q_ARG(int, row));
                }
                wait(400);
                window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-values.png")));
                if (auto* hold = findVisibleItem(QStringLiteral("valuesHold"))) {
                    QMetaObject::invokeMethod(hold, "clicked");
                    wait(700);
                    window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-values-held.png")));
                    QMetaObject::invokeMethod(hold, "clicked");
                }
            }
            if (liveOffered)
                QMetaObject::invokeMethod(findVisibleItem(QStringLiteral("valuesLive")), "clicked");
            if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty() && liveOffered) {
                const QFileInfo file(path);
                wait(1500);
                window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-values-stopped.png")));
            }
            // A values file whose descriptor is nowhere: it says which one it needs.
            bool asksForDescriptor = false;
            {
                const auto valuesCopy = QDir(call(root, "deviceFolder").toString()).filePath(QStringLiteral("telemetry/values.bin"));
                QFile source(valuesCopy);
                QByteArray foreign = source.open(QIODevice::ReadOnly) ? source.readAll() : QByteArray{};
                if (foreign.size() >= 24) {
                    foreign[16] = char(foreign[16] ^ 0x5a);
                    const auto unknown = QDir(QFileInfo(valuesCopy).absolutePath()).filePath(QStringLiteral("../unknown-values.bin"));
                    QFile out(unknown);
                    if (out.open(QIODevice::WriteOnly) && out.write(foreign) == foreign.size()) {
                        out.close();
                        // File › Open file…'s own path: a file from disk in the Viewer.
                        call(root, "openLocalFile", QFileInfo(unknown).absoluteFilePath());
                        asksForDescriptor = awaitItem("valuesNeedsDescriptor", [](QQuickItem*) { return true; });
                        if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty() && asksForDescriptor) {
                            const QFileInfo file(path);
                            wait(200);
                            window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-values-needs.png")));
                        }
                        call(root, "closeViewerTab", app.openFiles().rowOf(QFileInfo(unknown).absoluteFilePath()));
                        QFile::remove(unknown);
                    }
                }
            }
            std::printf("values: asks for its descriptor=%d\n", asksForDescriptor);
            // An array longer than a step: 256 elements, then a "Show 256 more
            // of 600" row that brings the next ones; the tree opens folded.
            bool valuesFolded = false, rangesShown = false, rangeOpened = false;
            {
                QTemporaryDir wideFolder(app.project().documentsRoot() + QStringLiteral("/wide-XXXXXX"));
                const auto wideValues = wideFolder.isValid() ? checks::writeWideValues(wideFolder.path()) : QString{};
                if (!wideValues.isEmpty()) {
                    call(root, "openLocalFile", wideValues);
                    auto* tree = awaitItem("valuesTree", [](QQuickItem* item) { return item->property("rows").toInt() >= 1; })
                                     ? findVisibleItem(QStringLiteral("valuesTree"))
                                     : nullptr;
                    if (tree) {
                        wait(150);
                        valuesFolded = tree->property("rows").toInt() == 1 && rowDepth(tree, 0) == 0;
                        // The group, then Counts: three ranges, as Eclipse shows a long array.
                        if (expandNamed(tree, QStringLiteral("wide")) && expandNamed(tree, QStringLiteral("Counts"))) {
                            rangesShown = tree->property("rows").toInt() == 1 + 2 + 3 &&
                                          rowName(tree, 2) == QStringLiteral("[0 … 255]") &&
                                          rowName(tree, 4) == QStringLiteral("[512 … 599]");
                        }
                        // A range opens like any row: its 256 elements.
                        if (rangesShown && expandNamed(tree, QStringLiteral("[256 … 511]"))) {
                            rangeOpened = tree->property("rows").toInt() == 1 + 2 + 3 + 256 &&
                                          rowName(tree, 4) == QStringLiteral("[256]") &&
                                          rowName(tree, 260) == QStringLiteral("[512 … 599]") && rowDepth(tree, 4) == 3;
                            QQmlExpression scroll(qmlContext(tree), tree, QStringLiteral("positionViewAtRow(0, TableView.AlignTop)"));
                            scroll.evaluate();
                        }
                        if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty() && rangeOpened) {
                            const QFileInfo file(path);
                            wait(250);
                            window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-values-ranges.png")));
                        }
                    }
                    call(root, "closeViewerTab", app.openFiles().rowOf(QFileInfo(wideValues).absoluteFilePath()));
                }
            }
            std::printf("values: opens folded=%d ranges=%d a range opened=%d\n", valuesFolded, rangesShown, rangeOpened);
            const auto shotAs = [&](const char* suffix) {
                if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty()) {
                    const QFileInfo file(path);
                    wait(250);
                    window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QLatin1String(suffix)));
                }
            };
            // The device's read-many record: what it allows, bound to the connected descriptor.
            open("/telemetry/read-many.bin");
            const bool capabilityShown = awaitItem("capabilityView", [](QQuickItem* item) {
                auto* decoded = item->property("decoded").value<QObject*>();
                return decoded && decoded->property("kind").toString() == QStringLiteral("Read many") &&
                       decoded->property("binding").toString() == QStringLiteral("connected") &&
                       decoded->property("fields").toList().size() == 5;
            });
            if (capabilityShown)
                shotAs("-capability.png");
            call(root, "closeViewerTab", app.openFiles().rowOf(
                QDir(call(root, "deviceFolder").toString()).filePath(QStringLiteral("telemetry/read-many.bin"))));
            std::printf("capability: read-many shown=%d\n", capabilityShown);
            // A JSON file: the top level in the file's order, a member opened.
            bool jsonShown = false, jsonOpened = false;
            {
                QTemporaryDir jsonFolder(app.project().documentsRoot() + QStringLiteral("/json-XXXXXX"));
                const auto jsonPath = QDir(jsonFolder.path()).filePath(QStringLiteral("settings.json"));
                QFile jsonFile(jsonPath);
                if (jsonFolder.isValid() && jsonFile.open(QIODevice::WriteOnly)) {
                    jsonFile.write("{\n  \"zeta\": true,\n  \"device\": {\"name\": \"Bench A\", \"limits\": [1, 2.50, 3],"
                                   " \"note\": null}\n}\n");
                    jsonFile.close();
                    call(root, "openLocalFile", jsonPath);
                    jsonShown = awaitItem("jsonTree", [](QQuickItem* item) { return item->property("rows").toInt() == 2; });
                    if (auto* tree = jsonShown ? findVisibleItem(QStringLiteral("jsonTree")) : nullptr) {
                        jsonShown = rowName(tree, 0) == QStringLiteral("zeta") && rowName(tree, 1) == QStringLiteral("device");
                        jsonOpened = expandNamed(tree, QStringLiteral("device")) && tree->property("rows").toInt() == 5 &&
                                     expandNamed(tree, QStringLiteral("limits")) && tree->property("rows").toInt() == 8;
                        shotAs("-json.png");
                    }
                    call(root, "closeViewerTab", app.openFiles().rowOf(QFileInfo(jsonPath).absoluteFilePath()));
                }
            }
            std::printf("json: file order=%d members made when opened=%d\n", jsonShown, jsonOpened);
            // Editing the bytes: Edit, two hex digits, the change marked; closing
            // the tab asks first and Discard keeps the copy on disk; edited again
            // and saved, the copy on disk has the byte; then put back.
            bool editTyped = false, tabMenuEdits = false, closeAsked = false, discardKept = false, saveWritten = false,
                 replacedAll = false, deviceLayer = false;
            {
                const auto capturePath = QDir(call(root, "deviceFolder").toString()).filePath(QStringLiteral("data/capture.bin"));
                const auto typeHex = [&](QQuickItem* grid, const QString& digits) {
                    for (const QChar c : digits) {
                        const auto upper = c.toUpper().unicode();
                        const int key = upper >= 'A' ? Qt::Key_A + (upper - 'A') : Qt::Key_0 + (upper - '0');
                        QKeyEvent down(QEvent::KeyPress, key, Qt::NoModifier, QString(c));
                        QKeyEvent up(QEvent::KeyRelease, key, Qt::NoModifier, QString(c));
                        QCoreApplication::sendEvent(grid, &down);
                        QCoreApplication::sendEvent(grid, &up);
                    }
                    wait(100);
                };
                const auto firstByte = [&] {
                    QFile file(capturePath);
                    return file.open(QIODevice::ReadOnly) ? file.read(1) : QByteArray{};
                };
                const auto startEditing = [&]() -> QQuickItem* {
                    open("/data/capture.bin");
                    if (!awaitItem("fileViewerHex", [](QQuickItem* item) { return item->property("size").toLongLong() > 0; }))
                        return nullptr;
                    auto* grid = findVisibleItem(QStringLiteral("fileViewerHex"));
                    if (auto* edit = findVisibleItem(QStringLiteral("hexEdit")))
                        QMetaObject::invokeMethod(edit, "clicked");
                    wait(100);
                    QMetaObject::invokeMethod(grid, "moveTo", Q_ARG(qint64, 0), Q_ARG(bool, false));
                    grid->forceActiveFocus();
                    return grid;
                };
                if (auto* grid = startEditing()) {
                    auto* content = grid->property("content").value<QObject*>();
                    typeHex(grid, QStringLiteral("58"));
                    editTyped = content && content->property("editing").toBool() &&
                                content->property("editedBytes").toLongLong() == 1 &&
                                findVisibleItem(QStringLiteral("hexEditState")) != nullptr &&
                                findVisibleItem(QStringLiteral("hexEditState"))->property("text").toString() ==
                                    QStringLiteral("Editing · 1 byte changed") &&
                                // The window's toolbar acts on the tab in front and names its file.
                                findVisibleItem(QStringLiteral("hexSave")) != nullptr &&
                                findVisibleItem(QStringLiteral("hexSave"))->property("enabled").toBool() &&
                                findVisibleItem(QStringLiteral("hexSave"))->property("text").toString().contains(
                                    QStringLiteral("capture.bin"));
                    // The file's actions are its tab's menu - no ⋯ and, for a file
                    // with one view, no row above the bytes - with the edits'
                    // actions while there are edits; Shift+F10 on the tab opens it.
                    auto* tab = frontTab();
                    if (auto* tabMenu = root->findChild<QObject*>(QStringLiteral("fileTabMenu")); tabMenu && tab) {
                        QKeyEvent shiftF10(QEvent::KeyPress, Qt::Key_F10, Qt::ShiftModifier);
                        QCoreApplication::sendEvent(tab, &shiftF10);
                        wait(150);
                        auto* discard = root->findChild<QObject*>(QStringLiteral("fileTabMenuDiscard"));
                        // Save a copy as… writes what the tab shows, edits included:
                        // one item, no separate "Save the edited bytes as…" (FL-1e).
                        auto* saveCopy = root->findChild<QObject*>(QStringLiteral("fileTabMenuSave"));
                        tabMenuEdits = tabMenu->property("visible").toBool() &&
                                       tab->property("index").toInt() == app.openFiles().rowOf(capturePath) &&
                                       discard && discard->property("visible").toBool() && saveCopy &&
                                       saveCopy->property("text").toString() ==
                                           QStringLiteral("Save a cop&y as…\tCtrl+Shift+S") &&
                                       findVisibleItem(QStringLiteral("fileViewerTopRow")) == nullptr &&
                                       findVisibleItem(QStringLiteral("fileViewerMore")) == nullptr;
                        if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty()) {
                            const QFileInfo file(path);
                            window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-tab-menu-edits.png")));
                        }
                        tabMenu->setProperty("visible", false);
                        wait(100);
                        grid->forceActiveFocus();
                    }
                    if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty() && editTyped) {
                        const QFileInfo file(path);
                        wait(250);
                        window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-hex-edit.png")));
                    }
                    const auto row = app.openFiles().rowOf(capturePath);
                    call(root, "closeViewerTab", row);
                    wait(150);
                    auto* tabsShown = findVisibleItem(QStringLiteral("fileTabs"));
                    auto* dialog = tabsShown ? tabsShown->findChild<QObject*>(QStringLiteral("fileTabsUnsaved")) : nullptr;
                    closeAsked = dialog && dialog->property("visible").toBool() && app.openFiles().rowOf(capturePath) >= 0;
                    if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty() && closeAsked) {
                        const QFileInfo file(path);
                        wait(250);
                        window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-hex-unsaved.png")));
                    }
                    if (dialog)
                        QMetaObject::invokeMethod(dialog, "discarded");
                    wait(150);
                    discardKept = app.openFiles().rowOf(capturePath) < 0 && firstByte() == QByteArray("T");
                }
                if (auto* grid = startEditing()) {
                    auto* content = grid->property("content").value<QObject*>();
                    typeHex(grid, QStringLiteral("58"));
                    if (auto* save = findVisibleItem(QStringLiteral("hexSave")))
                        QMetaObject::invokeMethod(save, "clicked");
                    wait(150);
                    saveWritten = firstByte() == QByteArray("X") && content && !content->property("modified").toBool();
                    // The device's layer: saved here, not the device's - said on
                    // the status line; Restore puts the device's bytes back as one
                    // step, then saved like any edit.
                    if (content) {
                        content->setProperty("editing", false);
                        wait(100);
                        auto* state = findVisibleItem(QStringLiteral("hexEditState"));
                        deviceLayer = content->property("hasReference").toBool() &&
                                      content->property("referenceDiffers").toLongLong() == 1 && state &&
                                      state->property("text").toString() ==
                                          QStringLiteral("Changed on this computer · 1 byte differs from the device's");
                        if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty()) {
                            const QFileInfo file(path);
                            window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-hex-device-layer.png")));
                        }
                        auto* viewer = findVisibleItem(QStringLiteral("fileTabsViewer"));
                        if (viewer)
                            QMetaObject::invokeMethod(viewer, "askRestore");
                        wait(150);
                        auto* restore = viewer ? viewer->findChild<QObject*>(QStringLiteral("restoreDeviceDialog")) : nullptr;
                        deviceLayer = deviceLayer && restore && restore->property("visible").toBool();
                        if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty() && restore) {
                            const QFileInfo file(path);
                            wait(150);
                            window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-hex-restore.png")));
                        }
                        if (restore)
                            QMetaObject::invokeMethod(restore, "accept");
                        wait(150);
                        deviceLayer = deviceLayer && content->property("referenceDiffers").toLongLong() == 0 &&
                                      content->property("modified").toBool();
                        QMetaObject::invokeMethod(content, "save");
                    }
                    saveWritten = saveWritten && firstByte() == QByteArray("T");
                    call(root, "closeViewerTab", app.openFiles().rowOf(capturePath));
                }
                // Replace by the Edit menu's path: the bar under Find, every
                // match written over as one step, taken back by one Undo.
                if (auto* grid = startEditing()) {
                    auto* content = grid->property("content").value<QObject*>();
                    if (auto* viewer = findVisibleItem(QStringLiteral("fileTabsViewer")))
                        QMetaObject::invokeMethod(viewer, "openReplace");
                    wait(150);
                    auto* findField = findVisibleItem(QStringLiteral("hexFindField"));
                    auto* replaceField = findVisibleItem(QStringLiteral("hexReplaceField"));
                    if (content && findField && replaceField) {
                        findField->setProperty("text", QStringLiteral("TLM"));
                        replaceField->setProperty("text", QStringLiteral("XYZ"));
                        if (auto* all = findVisibleItem(QStringLiteral("hexReplaceAll")))
                            QMetaObject::invokeMethod(all, "clicked");
                        wait(150);
                        auto* problem = findVisibleItem(QStringLiteral("hexReplaceResult"));
                        replacedAll = content->property("editedBytes").toLongLong() == 3 && problem &&
                                      problem->property("text").toString() == QStringLiteral("Replaced 1");
                        if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty()) {
                            const QFileInfo file(path);
                            window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-hex-replace.png")));
                        }
                        // One step: the router acts on the file, which recorded
                        // last (UR-1), and the Edit menu names it.
                        auto* router = root->findChild<QObject*>(QStringLiteral("undoRouter"));
                        auto* menuUndo = root->findChild<QObject*>(QStringLiteral("menuUndo"));
                        replacedAll = replacedAll && router && menuUndo &&
                                      menuUndo->property("text").toString().startsWith(QStringLiteral("&Undo: Replace 1 place in "));
                        if (router)
                            QMetaObject::invokeMethod(router, "undo");
                        replacedAll = replacedAll && !content->property("modified").toBool();
                    }
                    if (content)
                        content->setProperty("editing", false);
                    call(root, "closeViewerTab", app.openFiles().rowOf(capturePath));
                }
            }
            std::printf("hex: typed=%d tab menu=%d close asks=%d discard keeps the copy=%d save writes=%d replace all=%d "
                        "device layer=%d\n",
                        editTyped, tabMenuEdits, closeAsked, discardKept, saveWritten, replacedAll, deviceLayer);
            call(root, "closeViewerTab", 2);
            const bool twoTabs = viewerTabs().size() == 2;
            // With --screenshot, the Viewer for the designer's review: the hex
            // grid with a selection and its status, then with Find open.
            bool propertiesBeside = true;
            if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty()) {
                const QFileInfo file(path);
                const auto shot = [&](const char* suffix) {
                    wait(150);
                    window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QLatin1String(suffix)));
                    // A menu opens in a window of its own, which the main
                    // window's picture misses: each shown one is saved beside it.
                    int popup = 0;
                    for (auto* other : QGuiApplication::topLevelWindows())
                        if (auto* quick = qobject_cast<QQuickWindow*>(other); quick && quick != &window && quick->isVisible())
                            quick->grabWindow().save(file.dir().filePath(
                                file.completeBaseName() + QStringLiteral("-popup%1-").arg(++popup) + QLatin1String(suffix)));
                };
                if (auto* grid = findVisibleItem(QStringLiteral("fileViewerHex"))) {
                    QMetaObject::invokeMethod(grid, "selectRange", Q_ARG(qint64, 8), Q_ARG(qint64, 8));
                    grid->forceActiveFocus();
                    shot("-hex.png");
                    QString found;
                    QMetaObject::invokeMethod(grid, "find", Q_RETURN_ARG(QString, found), Q_ARG(QString, QStringLiteral("E8 03")),
                                              Q_ARG(QString, QStringLiteral("hex")), Q_ARG(int, 4), Q_ARG(bool, true));
                    // As a user would: Find the selection from the menu's path.
                    if (auto* pane = findVisibleItem(QStringLiteral("hexPane")))
                        QMetaObject::invokeMethod(pane, "findSelection");
                    shot("-hex-find.png");
                }
                call(root, "showViewerTab", 0);
                shot("-table.png");
                // The menus instead of buttons: a file's in the Device files
                // tree, and a Viewer tab's.
                call(root, "showPanelByName", QStringLiteral("files"));
                wait(150);
                auto* filesPane = findVisibleItem(QStringLiteral("deviceFilesPane"));
                auto* filesTree = findVisibleItem(QStringLiteral("deviceFilesTree"));
                if (filesPane && filesTree) {
                    QMetaObject::invokeMethod(filesPane, "openMenu",
                                              Q_ARG(QVariant, QVariant::fromValue(files.indexOfPath(QStringLiteral("/logs/events.csv")))),
                                              Q_ARG(QVariant, QVariant::fromValue<QObject*>(filesTree)), Q_ARG(QVariant, 40),
                                              Q_ARG(QVariant, 60));
                    shot("-filemenu.png");
                    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
                    QGuiApplication::sendEvent(&window, &escape);
                    QMetaObject::invokeMethod(filesPane, "showProperties",
                                              Q_ARG(QVariant, QVariant::fromValue(files.indexOfPath(QStringLiteral("/data/capture.bin")))));
                    shot("-properties.png");
                    // Beside the row it describes, never over it: capture.bin
                    // is at the list's edge and is scrolled to first.
                    {
                        auto* properties = root->findChild<QObject*>(QStringLiteral("deviceFileProperties"));
                        auto* popupParent = properties ? properties->property("parent").value<QQuickItem*>() : nullptr;
                        QQuickItem* described = nullptr;
                        const std::function<void(QQuickItem*)> look = [&](QQuickItem* item) {
                            if (item->objectName() == QLatin1String("deviceFileRow") && item->isVisible() &&
                                item->property("name").toString() == QLatin1String("capture.bin"))
                                described = item;
                            for (auto* child : item->childItems())
                                look(child);
                        };
                        look(filesTree);
                        propertiesBeside = false;
                        if (properties && popupParent && described) {
                            const auto rowRect = described->mapRectToItem(
                                popupParent, QRectF(0, 0, described->width(), described->height()));
                            const QRectF popupRect(properties->property("x").toReal(), properties->property("y").toReal(),
                                                   properties->property("width").toReal(),
                                                   properties->property("height").toReal());
                            propertiesBeside = popupRect.height() > 0 && !popupRect.intersects(rowRect.adjusted(0, 1, 0, -1));
                        }
                        std::printf("properties: beside its row=%d\n", propertiesBeside);
                    }
                    QGuiApplication::sendEvent(&window, &escape);
                }
                {
                    // A right click on the first tab, as a user opens it: the
                    // menu stands at the click, not at the window's corner.
                    const auto all = viewerTabs();
                    auto* firstTab = all.isEmpty() ? nullptr : all[0];
                    if (firstTab && firstTab->window()) {
                        auto* tabWindow = firstTab->window();
                        const QPointF scene = firstTab->mapToScene(QPointF(firstTab->width() / 2, firstTab->height() / 2));
                        const QPointF global = tabWindow->mapToGlobal(scene);
                        QMouseEvent press(QEvent::MouseButtonPress, scene, scene, global, Qt::RightButton,
                                          Qt::RightButton, Qt::NoModifier);
                        QGuiApplication::sendEvent(tabWindow, &press);
                        QMouseEvent release(QEvent::MouseButtonRelease, scene, scene, global, Qt::RightButton,
                                            Qt::NoButton, Qt::NoModifier);
                        QGuiApplication::sendEvent(tabWindow, &release);
                    }
                    shot("-tabmenu.png");
                    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
                    QGuiApplication::sendEvent(&window, &escape);
                }
            }
            std::printf("viewer: table=%d hex=%d tabs=%d\n", table, hex, int(viewerTabs().size()));
            // Download every file into a folder, under the device's paths.
            QTemporaryDir downloads;
            files.markAll(true);
            const auto selection = files.selection();
            int queued = 0;
            QStringList taken;
            for (const auto& entry : selection) {
                const auto file = entry.toMap();
                const auto path = file.value(QStringLiteral("path")).toString();
                taken.append(path);
                if (transfers.download(path, file.value(QStringLiteral("fileIndex")).toInt(),
                                       file.value(QStringLiteral("size")).toULongLong(),
                                       transfers.localPathFor(downloads.path(), path)) >= 0)
                    ++queued;
            }
            // Transfers in a dock of their own (WINDOW_LAYOUT.md, slice 1): it
            // opens with the rows, and Device files keeps only its list.
            call(root, "showPanelByName", QStringLiteral("transfers"));
            wait(150);
            auto* transfersList = findVisibleItem(QStringLiteral("deviceFilesTransfers"));
            auto* filesTransfers = findItem(QStringLiteral("deviceFilesTransfersPanel"));
            const bool transfersDocked = transfersList && transfersList->property("count").toInt() >= queued &&
                                         filesTransfers && !filesTransfers->property("visible").toBool();
            if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty()) {
                const QFileInfo file(path);
                window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-transfers.png")));
                // The same selection with the keyboard in the list and its
                // cursor inside the run: the full fill and the framed row.
                auto* tree = findVisibleItem(QStringLiteral("deviceFilesTree"));
                auto* treeSelection =
                    tree ? qvariant_cast<QItemSelectionModel*>(tree->property("selectionModel")) : nullptr;
                if (treeSelection && !selection.isEmpty()) {
                    const auto inside = selection.value(selection.size() / 2).toMap().value(QStringLiteral("path"));
                    treeSelection->setCurrentIndex(files.indexOfPath(inside.toString()), QItemSelectionModel::NoUpdate);
                    tree->forceActiveFocus();
                    wait(150);
                    window.grabWindow().save(
                        file.dir().filePath(file.completeBaseName() + QStringLiteral("-selection-focused.png")));
                    // And without the keyboard, which goes to the Device
                    // tree's search: the quieter fill.
                    if (auto* search = findVisibleItem(QStringLiteral("endpointSearch")))
                        search->forceActiveFocus();
                    wait(150);
                    window.grabWindow().save(
                        file.dir().filePath(file.completeBaseName() + QStringLiteral("-selection-unfocused.png")));
                }
                // The list wider than the dock, nothing selected: the Kind
                // column, every icon and the program's hue on plain rows, for
                // the designer. The same panel the dock shows, in a window of
                // its own.
                files.markAll(false);
                QQmlComponent wide(qmlEngine(root));
                wide.setData("import QtQuick\nimport Telemetry.UX\nDeviceFilesPanel { width: 460; height: 600; transfersShown: false }",
                             QUrl(QStringLiteral("wide-files.qml")));
                QQuickWindow wideWindow;
                wideWindow.resize(460, 600);
                wideWindow.setColor(window.color());
                if (auto* panel = qobject_cast<QQuickItem*>(wide.createWithInitialProperties(
                        {{QStringLiteral("files"), QVariant::fromValue<QObject*>(&files)},
                         {QStringLiteral("transfers"), QVariant::fromValue<QObject*>(&transfers)}}))) {
                    panel->setParentItem(wideWindow.contentItem());
                    wideWindow.show();
                    wait(400);
                    wideWindow.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-wide.png")));
                    wideWindow.hide();
                    delete panel;
                } else {
                    std::printf("wide files panel: %s\n", qPrintable(wide.errorString()));
                }
            }
            timer.restart();
            while (transfers.activeCount() > 0 && timer.elapsed() < 60000)
                wait(50);
            QFile capture(downloads.filePath(QStringLiteral("data/capture.bin")));
            const bool captured = capture.open(QIODevice::ReadOnly) && capture.size() == 1048592 &&
                                  capture.read(8) == QByteArrayLiteral("TLMCAP01");
            // Every readable file: /telemetry/session.bin is the session the
            // client writes, so it is listed but not marked.
            const bool downloaded = queued == files.fileCount() - 1 &&
                                    !taken.contains(QStringLiteral("/telemetry/session.bin")) &&
                                    transfers.activeCount() == 0 && captured &&
                                    QFile::exists(downloads.filePath(QStringLiteral("logs/events.csv"))) &&
                                    QFile::exists(downloads.filePath(QStringLiteral("readme.txt")));
            std::printf("download: queued=%d saved capture=%d all=%d transfers docked=%d (%s)\n", queued, captured,
                        downloaded, transfersDocked, qPrintable(taken.join(QLatin1Char(' '))));
            // The tab menu's closes: to the right of the first leaves one tab,
            // and every tab carries its own close button.
            // Every Viewer tab, and the Watchlist/Viewer dock group (no title bar), close by a cross.
            const bool closeButtons = findVisibleItem(QStringLiteral("fileTabClose")) != nullptr &&
                                      findVisibleItem(QStringLiteral("dockTabClose")) != nullptr;
            call(root, "showViewerTab", 0);
            if (auto* right = root->findChild<QObject*>(QStringLiteral("fileTabMenuCloseRight")))
                QMetaObject::invokeMethod(right, "triggered");
            wait(100);
            const bool closedRight = viewerTabs().size() == 1;
            std::printf("tabs: close buttons=%d closed to the right=%d\n", closeButtons, closedRight);
            // Write to the device, as the user takes it, each ending real:
            // capture.bin's first byte edited, the question, the run - checked,
            // kept until the emulated device closes - and the device's layer
            // the same again; a record that is not the device's any more, so
            // the conflict, then Write anyway; a write cancelled part way, its
            // dialog, then Write again (the finished rows cleared on the way,
            // so its row moves); settings.csv, which the device keeps. With
            // --screenshot the question, the finished row and both dialogs.
            bool writeAsked = false, written = false, conflicted = false, stoppedPartWay = false, kept = false,
                 identityHeld = false, accentOnAccept = true;
            {
                using Transfers = telemetry::ux::DeviceFileTransfers;
                const auto shotWrite = [&](const QString& suffix) {
                    if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty()) {
                        const QFileInfo file(path);
                        wait(250);
                        window.grabWindow().save(file.dir().filePath(file.completeBaseName() + suffix));
                    }
                };
                if (auto* allow = findVisibleItem(QStringLiteral("allowChanges"));
                    allow && allow->property("text").toString() == QStringLiteral("Read-only"))
                    click(allow);
                wait(100);
                enum class Way { Plain, Conflict, CancelMidway };
                // Returns whether it was asked and how its row ended; content is the copy's.
                QObject* content = nullptr;
                const auto writeFirstByte = [&](const char* devicePath, const QString& hex, Way way,
                                                bool shots) -> std::pair<bool, QString> {
                    open(devicePath);
                    if (!awaitItem("fileTabsViewer", [](QQuickItem* item) { return item->property("ready").toBool(); }))
                        return {false, {}};
                    if (auto* edit = findVisibleItem(QStringLiteral("hexEdit")))
                        QMetaObject::invokeMethod(edit, "clicked");
                    if (!awaitItem("fileViewerHex", [](QQuickItem* item) { return item->property("size").toLongLong() > 0; }))
                        return {false, {}};
                    auto* grid = findVisibleItem(QStringLiteral("fileViewerHex"));
                    content = grid->property("content").value<QObject*>();
                    QMetaObject::invokeMethod(grid, "moveTo", Q_ARG(qint64, 0), Q_ARG(bool, false));
                    grid->forceActiveFocus();
                    for (const QChar c : hex) {
                        const auto key = c.isDigit() ? Qt::Key_0 + (c.unicode() - '0') : Qt::Key_A + (c.toUpper().unicode() - 'A');
                        QKeyEvent down(QEvent::KeyPress, key, Qt::NoModifier, QString(c));
                        QKeyEvent up(QEvent::KeyRelease, key, Qt::NoModifier, QString(c));
                        QCoreApplication::sendEvent(grid, &down);
                        QCoreApplication::sendEvent(grid, &up);
                    }
                    wait(100);
                    if (way == Way::Conflict && content) {
                        // The device's bytes as this copy's record says they were,
                        // but one other than the device's now: changed behind it.
                        QFile copy(content->property("localFile").toString());
                        auto other = copy.open(QIODevice::ReadOnly) ? copy.readAll() : QByteArray{};
                        copy.close();
                        if (other.size() > 1)
                            other[1] = char(other[1] ^ 0x20);
                        telemetry::ux::DeviceBytes::keepBytes(call(root, "deviceFolder").toString(),
                                                              content->property("localFile").toString(),
                                                              QString::fromLatin1(devicePath), other,
                                                              QDateTime::currentDateTime());
                        QMetaObject::invokeMethod(content, "refreshReference");
                        wait(100);
                    }
                    auto* button = findVisibleItem(QStringLiteral("writeToDevice"));
                    if (!content || !button || !button->property("enabled").toBool()) {
                        std::printf("write: not offered (%s)\n",
                                    button ? qPrintable(button->property("text").toString()) : "no button");
                        return {false, {}};
                    }
                    QMetaObject::invokeMethod(button, "clicked");
                    wait(200);
                    const AskedWrite question(app, root);
                    const bool asked = question.comes();
                    if (shots && asked)
                        shotWrite(QStringLiteral("-write-question.png"));
                    // The accepting button carries the accent; Cancel does not.
                    if (asked) {
                        auto* accept = question.part(QStringLiteral("filesQuestionWrite"));
                        auto* cancel = question.part(QStringLiteral("filesQuestionCancel"));
                        accentOnAccept = accentOnAccept && accept && cancel && accept->property("accented").toBool() &&
                                         !cancel->property("accented").toBool();
                    }
                    if (!asked)
                        return {false, {}};
                    const auto localFile = content->property("localFile").toString();
                    const auto rowNow = [&] {
                        for (int row = transfers.rowCount() - 1; row >= 0; --row)
                            if (transfers.localFileAt(row) == localFile && transfers.outcomeAt(row) != 0)
                                return row;
                        return int(transfers.rowCount()) - 1;
                    };
                    // Cancelled at the first reply after some bytes went, every
                    // run alike: a loopback write is too quick to catch by time.
                    // The finished rows are cleared under it, so its row moves.
                    QMetaObject::Connection stopper;
                    // Also disconnect if the expected progress never arrives:
                    // the callback borrows rowNow, localFile and stopper.
                    QObject stopperContext;
                    if (way == Way::CancelMidway)
                        stopper = QObject::connect(&connection, &telemetry::integration::qt::ConnectionSession::progressed,
                                                   &stopperContext, [&] {
                            const auto row = rowNow();
                            if (transfers.data(transfers.index(row), Transfers::StepRole).toInt() !=
                                    int(Transfers::Step::Write) ||
                                transfers.data(transfers.index(row), Transfers::ReceivedRole).toULongLong() == 0)
                                return;
                            QObject::disconnect(stopper);
                            transfers.clearFinished();
                            transfers.cancel(rowNow());
                        });
                    (void)question.press("filesQuestionWrite");
                    timer.restart();
                    wait(150);
                    if (way == Way::CancelMidway) {
                        stoppedPartWay = question.comes("partial", 30000) &&
                                         transfers.outcomeAt(rowNow()) == int(Transfers::Outcome::Partial) &&
                                         !content->property("hasReference").toBool();
                        std::printf("write: %s\n", qPrintable(transfers.data(transfers.index(rowNow()), Transfers::ResultRole).toString()));
                        if (stoppedPartWay)
                            shotWrite(QStringLiteral("-write-partial.png"));
                        (void)question.press("filesQuestionWrite");
                        wait(150);
                    }
                    if (way == Way::Conflict) {
                        conflicted = question.comes("changed", 30000) &&
                                     transfers.outcomeAt(rowNow()) == int(Transfers::Outcome::Changed);
                        if (conflicted)
                            shotWrite(QStringLiteral("-write-conflict.png"));
                        (void)question.press("filesQuestionWrite");
                        wait(150);
                    }
                    while (transfers.activeCount() > 0 && timer.elapsed() < 60000)
                        wait(50);
                    wait(200);
                    const auto result = transfers.data(transfers.index(rowNow()), Transfers::ResultRole).toString();
                    std::printf("write: %s\n", qPrintable(result));
                    if (shots) {
                        call(root, "showPanelByName", QStringLiteral("transfers"));
                        shotWrite(QStringLiteral("-write-done.png"));
                    }
                    content->setProperty("editing", false);
                    return {asked, result};
                };
                const auto writtenSame = [&] {
                    auto* state = findVisibleItem(QStringLiteral("hexEditState"));
                    return content && !content->property("modified").toBool() && content->property("hasReference").toBool() &&
                           content->property("referenceDiffers").toLongLong() == 0 &&
                           content->property("referenceLabel").toString().contains(QStringLiteral("as written")) && state &&
                           state->property("text").toString() == QStringLiteral("Written to the device · checked");
                };
                const auto untilRestart = QStringLiteral("Written · checked · kept until the device restarts");
                // The downloads' rows go, so the write's row is the one shown.
                transfers.clearFinished();
                const auto first = writeFirstByte("/data/capture.bin", QStringLiteral("58"), Way::Plain, true);
                writeAsked = first.first;
                written = first.second == untilRestart && writtenSame();
                conflicted = writeFirstByte("/data/capture.bin", QStringLiteral("54"), Way::Conflict, false).second ==
                                 untilRestart &&
                             conflicted && writtenSame();
                stoppedPartWay = writeFirstByte("/data/capture.bin", QStringLiteral("58"), Way::CancelMidway, false).second ==
                                     untilRestart &&
                                 stoppedPartWay && writtenSame();
                kept = writeFirstByte("/config/settings.csv", QStringLiteral("4E"), Way::Plain, false).second ==
                           QStringLiteral("Written · checked") &&
                       writtenSame();
                // The identity: its Stat says Writable, but it is the
                // protocol's; the write is not offered, and the rename named.
                open("/telemetry/identity.bin");
                if (awaitItem("fileTabsViewer", [](QQuickItem* item) { return item->property("ready").toBool(); })) {
                    wait(100);
                    auto* tools = findVisibleItem(QStringLiteral("windowEditTools"));
                    auto* button = findVisibleItem(QStringLiteral("writeToDevice"));
                    identityHeld = tools && button && !button->property("enabled").toBool() &&
                                   tools->property("writeBlocked").toString().contains(QStringLiteral("Rename the device"));
                }
                call(root, "closeAllViewerTabs");
            }
            std::printf("write: asked=%d accent on Write=%d written=%d conflict=%d stopped part way=%d kept=%d identity held=%d\n",
                        writeAsked, accentOnAccept, written, conflicted, stoppedPartWay, kept, identityHeld);
            // Renamed from the program: Device > Rename the device… - off while
            // Read-only - a name the identity cannot hold refused as it is
            // typed, then the name, the device's answer read back and the
            // emulator's window following. The folder: kept while a file in it
            // is open, and said so; then, with nothing open, renamed after a
            // name with a colon and longer than a folder takes. With
            // --screenshot the dialog before and after.
            bool renameOffWhenLocked = false, refusedAsTyped = false, folderKept = false, renamedHere = false;
            {
                const auto shotRename = [&](const QString& suffix) {
                    if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty()) {
                        const QFileInfo file(path);
                        wait(250);
                        window.grabWindow().save(file.dir().filePath(file.completeBaseName() + suffix));
                    }
                };
                auto* menuItem = root->findChild<QObject*>(QStringLiteral("renameDeviceItem"));
                auto* dialog = root->findChild<QObject*>(QStringLiteral("renameDeviceDialog"));
                if (auto* allow = findVisibleItem(QStringLiteral("allowChanges")); allow && menuItem) {
                    click(allow);
                    wait(100);
                    renameOffWhenLocked = !menuItem->property("enabled").toBool();
                    click(allow);
                    wait(100);
                }
                // Renames to name and returns what the dialog says once the device answered.
                const auto renameTo = [&](const QString& name, bool shots) -> QString {
                    QMetaObject::invokeMethod(dialog, "open");
                    wait(250);
                    auto* field = findVisibleItem(QStringLiteral("renameDeviceName"));
                    auto* button = findVisibleItem(QStringLiteral("renameDeviceButton"));
                    if (!field || !button)
                        return {};
                    if (shots) {
                        field->setProperty("text", name + QStringLiteral(" "));
                        wait(80);
                        auto* problem = findVisibleItem(QStringLiteral("renameDeviceProblem"));
                        refusedAsTyped = !button->property("enabled").toBool() && problem &&
                                         problem->property("text").toString().isEmpty();
                        field->setProperty("text", QStringLiteral(" ") + name);
                        wait(80);
                        refusedAsTyped = refusedAsTyped && !button->property("enabled").toBool() &&
                                         problem->property("text").toString() == QStringLiteral("It starts or ends with a space.");
                    }
                    field->setProperty("text", name);
                    wait(80);
                    if (shots)
                        shotRename(QStringLiteral("-rename.png"));
                    QMetaObject::invokeMethod(button, "clicked");
                    timer.restart();
                    wait(100);
                    while (timer.elapsed() < 15000 && dialog->property("running").toBool())
                        wait(50);
                    wait(200);
                    auto* outcome = findVisibleItem(QStringLiteral("renameDeviceOutcome"));
                    const auto said = outcome ? outcome->property("text").toString() : QString{};
                    std::printf("rename: %s\n", qPrintable(said));
                    if (shots)
                        shotRename(QStringLiteral("-rename-done.png"));
                    QMetaObject::invokeMethod(dialog, "close");
                    wait(150);
                    return said;
                };
                if (menuItem && dialog && menuItem->property("enabled").toBool()) {
                    auto* renameMethod = app.method(QStringLiteral("emulated"));
                    auto* renamedDevice = renameMethod ? renameMethod->property("device").value<QObject*>() : nullptr;
                    // A file open in its folder: the folder keeps its name.
                    open("/readme.txt");
                    awaitItem("fileTabsViewer", [](QQuickItem* item) { return item->property("ready").toBool(); });
                    const auto before = QFileInfo(call(root, "deviceFolder").toString()).fileName();
                    const auto kept = renameTo(QStringLiteral("Bench R"), true);
                    folderKept = kept.startsWith(QStringLiteral("Renamed to Bench R.")) &&
                                 kept.contains(QStringLiteral("Its folder in the project stays %1 while something in it is open").arg(before)) &&
                                 connection.deviceName() == QStringLiteral("Bench R") && renamedDevice &&
                                 renamedDevice->property("deviceName").toString() == QStringLiteral("Bench R");
                    call(root, "closeAllViewerTabs");
                    wait(150);
                    // Nothing open: renamed, after a name a folder takes in its own way.
                    const auto longName = QStringLiteral("Bay 2: pump station north, line 3 inverter");
                    const auto renamed = renameTo(longName, false);
                    const auto folderName = app.fileTransfers().deviceFolderName();
                    renamedHere = renamed.startsWith(QStringLiteral("Renamed to %1.").arg(longName)) &&
                                  renamed.contains(QStringLiteral("Its folder in the project is now %1.").arg(folderName)) &&
                                  folderName.startsWith(QStringLiteral("Bay 2_ pump")) &&
                                  call(root, "deviceFolder").toString().endsWith(QLatin1Char('/') + folderName) &&
                                  renamedDevice->property("deviceName").toString() == longName;
                }
            }
            std::printf("rename: off when locked=%d refused as typed=%d folder kept while open=%d renamed=%d\n",
                        renameOffWhenLocked, refusedAsTyped, folderKept, renamedHere);
            // Renamed on the device: the next connection keeps the same folder
            // under the new name, once no tab holds a file in it.
            call(root, "closeAllViewerTabs");
            auto* method = app.method(QStringLiteral("emulated"));
            auto* emulated = method ? method->property("device").value<QObject*>() : nullptr;
            const bool renamedOnDevice =
                emulated && emulated->setProperty("deviceName", QStringLiteral("Bench 2")) &&
                emulated->property("deviceName").toString() == QStringLiteral("Bench 2");
            connection.disconnect();
            const bool reopened = method && method->open({}).isEmpty();
            timer.restart();
            while (!(connection.ready() && connection.identityState() == IdentityState::Known) &&
                   timer.elapsed() < 15000)
                wait(50);
            const auto secondFolder = call(root, "deviceFolder").toString();
            const bool followed = renamedOnDevice && reopened && connection.deviceName() == QStringLiteral("Bench 2") &&
                                  secondFolder.endsWith(QStringLiteral("/devices/Bench 2 [%1]").arg(id)) &&
                                  QFileInfo(secondFolder).isDir() && !QFileInfo::exists(firstFolder) &&
                                  QFileInfo::exists(secondFolder + QStringLiteral("/logs/events.csv"));
            std::printf("renamed: on the device=%d folder followed=%d (%s)\n", renamedOnDevice, followed,
                        qPrintable(secondFolder));
            // Back to its own name, so the next run starts where this one did.
            if (emulated)
                emulated->setProperty("deviceName", QStringLiteral("Emulated device"));
            // Last, as it ends the connection: Live loses the device and says so,
            // the values it read staying on screen.
            bool liveWaits = false;
            // The reconnect re-lists the device's files; a file opened from the
            // old listing, or while the new one is still being read, is lost.
            timer.restart();
            while (!(connection.ready() && !files.loading() && files.indexOfPath(QStringLiteral("/telemetry/values.bin")).isValid()) &&
                   timer.elapsed() < 15000)
                wait(50);
            open("/telemetry/values.bin");
            if (awaitItem("valuesTree", [](QQuickItem* item) { return item->property("rows").toInt() >= 1; })) {
                auto* view = findVisibleItem(QStringLiteral("valuesView"));
                auto* live = view ? view->property("live").value<QObject*>() : nullptr;
                if (live && findVisibleItem(QStringLiteral("valuesLive"))) {
                    QMetaObject::invokeMethod(findVisibleItem(QStringLiteral("valuesLive")), "clicked");
                    const int before = live->property("reads").toInt();
                    awaitItem("valuesTree", [&](QQuickItem*) { return live->property("reads").toInt() > before; });
                    connection.disconnect();
                    liveWaits = awaitItem("valuesLiveState", [](QQuickItem* item) {
                        return item->property("text").toString().startsWith(QStringLiteral("Not connected · values from "));
                    });
                    if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty() && liveWaits) {
                        const QFileInfo file(path);
                        wait(300);
                        window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-values-offline.png")));
                    }
                }
            }
            std::printf("values: Live waits for the device=%d\n", liveWaits);
            return listed && identified && named && deviceWords && motionFollows && unreadableRefused && table && sortedFiltered && textView && hex && descriptorView &&
                   descriptorFolded && membersOnOpen && descriptorFound && valuesView && liveRead && valuesFolded && rangesShown && rangeOpened && capabilityShown && jsonShown && jsonOpened && editTyped && tabMenuEdits && replacedAll && deviceLayer && closeAsked && discardKept && saveWritten &&
                   everyReadShown && pausedHidden && resumedShown && retiredMode && asksForDescriptor && liveWaits && twoTabs &&
                   downloaded && transfersDocked && closeButtons && closedRight && followed && writeAsked && accentOnAccept && written && conflicted && stoppedPartWay && kept && identityHeld && renameOffWhenLocked && refusedAsTyped && folderKept && renamedHere &&
                   propertiesBeside;
        }
        if (demoCheck) {
            // The first-run path, as the user takes it: the start card lists the
            // emulated device; one click starts it and connects. Disconnect
            // closes it again.
            auto* method = app.method(QStringLiteral("emulated"));
            auto* emulated = method ? method->property("device").value<QObject*>() : nullptr;
            // Where the Watchlist fills and empties, the creations still in
            // progress: a row left half made shows here first.
            const auto probe = [&](const char* where) { printCreations(app.engine(), where); };
            const bool offered = click(findItem(QStringLiteral("startMethod_emulated")));
            QElapsedTimer timer;
            timer.start();
            while (!connection.ready() && timer.elapsed() < 15000)
                wait(50);
            QVariant newest;
            QMetaObject::invokeMethod(root, "newestLogEntry", Q_RETURN_ARG(QVariant, newest));
            auto* selection = findItem(QStringLiteral("selectionText"));
            const bool connected = offered && connection.ready() && emulated &&
                root->property("activeText").toString() == QStringLiteral("Emulated device") &&
                selection && selection->property("text").toString() == QStringLiteral("Emulated device") &&
                newest.toString() == QStringLiteral("Connected to Emulated device") &&
                root->property("errorCount").toInt() == 0 && emulated->property("running").toBool();
            std::printf("start card offered=%d; log: %s; errors %d\n", offered, qPrintable(newest.toString()),
                        root->property("errorCount").toInt());
            // Its window is offered in the Device menu while connected, and a
            // changed input reaches the device.
            const auto settingsWindow = [] {
                for (auto* candidate : QGuiApplication::allWindows())
                    if (candidate->title() == QStringLiteral("Emulated device settings"))
                        return candidate;
                return static_cast<QWindow*>(nullptr);
            };
            const bool menuOffered = root->property("methodWindowOffered").toBool();
            const bool shown = call(root, "showMethodWindow").toBool();
            wait(100);
            const bool settingsOpen = menuOffered && shown && settingsWindow() && settingsWindow()->isVisible();
            const bool inputReaches = emulated && emulated->setProperty("voltage", 100.0) &&
                qAbs(emulated->property("power").toDouble() - 100.0 * emulated->property("current").toDouble() *
                     emulated->property("gain").toDouble()) < 1e-3;
            std::printf("settings window: offered=%d open=%d input reaches the device=%d\n", menuOffered,
                        settingsOpen, inputReaches);
            const bool inputsTyped = checkEmulatedInputs(app.engine(), method);
            // The Device tree (T-1): closed when it arrives, the user opens it.
            // A group's box watches every Field under it at once and says so,
            // with Undo; a box shows all, some or none; unticked, the Fields go.
            bool treeClosed = false, groupWatched = false, groupStates = false, undone = false,
                 allAndNone = false, rowsAgree = true, pollingSaid = false, scrollsEverywhere = false;
            {
                using Model = telemetry::ux::EndpointModel;
                auto* model = device.endpoints();
                const std::function<QModelIndex(const QModelIndex&, const QString&)> named =
                    [&](const QModelIndex& parent, const QString& name) -> QModelIndex {
                    for (int row = 0; model && row < model->rowCount(parent); ++row) {
                        const auto index = model->index(row, 0, parent);
                        if (model->data(index, Model::NameRole).toString() == name)
                            return index;
                        if (const auto child = named(index, name); child.isValid())
                            return child;
                    }
                    return {};
                };
                wait(200);
                auto* tree = findVisibleItem(QStringLiteral("endpointTreePane"));
                auto* view = findVisibleItem(QStringLiteral("endpointTree"));
                auto* status = findVisibleItem(QStringLiteral("endpointWatchSelectionStatus"));
                auto* undo = tree ? tree->findChild<QQuickItem*>(QStringLiteral("undoNoticeLink")) : nullptr;
                // One tree of groups (UX tree/one-tree): the five top-level
                // groups (demo holds the nested demo/adc branch), no Fields,
                // Commands and Services level.
                treeClosed = view && view->property("rows").toInt() == 5;
                const auto signalGroup = named({}, QStringLiteral("signals"));
                const auto measure = named({}, QStringLiteral("measure"));
                const auto deviceGroup = named({}, QStringLiteral("device"));
                const auto control = named({}, QStringLiteral("control"));
                const auto demo = named({}, QStringLiteral("demo"));
                const auto config = named({}, QStringLiteral("Config"));
                const auto toggle = [&](const QModelIndex& index) {
                    const bool changed = call(tree, "toggleWatch", QVariant::fromValue(index)).toBool();
                    wait(50);
                    return changed;
                };
                // Every Field of the device at once, on or off: the tree's own
                // "Watch all Fields" and the same change undone by its groups.
                const auto everything = [&](bool watched) {
                    QVariant changed;
                    const QVariantList groups{QVariant::fromValue(measure), QVariant::fromValue(deviceGroup),
                                              QVariant::fromValue(signalGroup), QVariant::fromValue(control),
                                              QVariant::fromValue(demo)};
                    if (watched)
                        changed = call(tree, "watchAll");
                    else
                        QMetaObject::invokeMethod(tree, "applyWatch", Q_RETURN_ARG(QVariant, changed),
                                                  Q_ARG(QVariant, groups), Q_ARG(QVariant, false),
                                                  Q_ARG(QVariant, QStringLiteral("the device")), Q_ARG(QVariant, true));
                    wait(50);
                    return changed.toBool();
                };
                const auto statusText = [&] { return status ? status->property("text").toString() : QString(); };
                if (tree && status && undo && measure.isValid() && signalGroup.isValid() && control.isValid()) {
                    groupWatched = toggle(signalGroup) && device.watchCount() == 65 &&
                                   statusText() == QStringLiteral("Added 65") &&
                                   undo->isVisible();
                    probe("after 65 added");
                    groupStates = device.watchState(signalGroup) == Qt::Checked &&
                                  device.watchState(measure) == Qt::Unchecked && device.watchState(config) == Qt::Unchecked &&
                                  device.watchRefusal(control).isEmpty();
                    undone = undo->property("text").toString() == QStringLiteral("Undo") && click(undo) &&
                             device.watchCount() == 0 && device.watchState(signalGroup) == Qt::Unchecked &&
                             undo->isVisible() && undo->property("text").toString() == QStringLiteral("Redo") &&
                             statusText().startsWith(QStringLiteral("Undone: Add "));
                    // Everything the Watchlist can hold: 69 Fields and Config's
                    // 3 values (S3-A), and demo/adc's Gain and its Config's 3
                    // values two and three groups down, then none.
                    const bool all = everything(true) && device.watchCount() == 76 &&
                                     device.watchState(measure) == Qt::Checked && device.watchState(deviceGroup) == Qt::Checked &&
                                     device.watchState(signalGroup) == Qt::Checked && device.watchState(demo) == Qt::Checked;
                    // With 76 values watched and the whole tree open, every
                    // view that has more than it shows scrolls under the wheel;
                    // then the tree as it was, its open rows open again
                    // (top-down, so each parent opens before its children).
                    QList<QPersistentModelIndex> wasOpen;
                    if (view) {
                        const int rows = view->property("rows").toInt();
                        for (int row = 0; row < rows; ++row) {
                            bool open = false;
                            QModelIndex index;
                            QMetaObject::invokeMethod(view, "isExpanded", Q_RETURN_ARG(bool, open), Q_ARG(int, row));
                            QMetaObject::invokeMethod(view, "index", Q_RETURN_ARG(QModelIndex, index), Q_ARG(int, row),
                                                      Q_ARG(int, 0));
                            if (open && index.isValid())
                                wasOpen << QPersistentModelIndex(index);
                        }
                        QMetaObject::invokeMethod(view, "expandRecursively");
                    }
                    wait(300);
                    scrollsEverywhere = all && stuckViews(window).isEmpty();
                    if (view) {
                        QMetaObject::invokeMethod(view, "collapseRecursively");
                        for (const auto& index : std::as_const(wasOpen)) {
                            int row = -1;
                            QMetaObject::invokeMethod(view, "rowAtIndex", Q_RETURN_ARG(int, row), Q_ARG(QModelIndex, index));
                            if (row >= 0)
                                QMetaObject::invokeMethod(view, "expand", Q_ARG(int, row));
                        }
                    }
                    wait(100);
                    allAndNone = all && everything(false) && device.watchCount() == 0 &&
                                 statusText() == QStringLiteral("Removed 76");
                    // For the designer: measure ticked and opened by hand.
                    toggle(measure);
                    if (view)
                        QMetaObject::invokeMethod(view, "expand", Q_ARG(int, 0));
                    wait(300);
                    std::printf("tree: %d rows once measure is opened\n", view ? view->property("rows").toInt() : -1);
                    // The rows the tree shows, one per row, as the tree has them:
                    // not every delegate under it, since a TreeView keeps the
                    // delegates of rows that went (a fold, a scroll) for reuse,
                    // culled but still "visible".
                    const auto shownRows = [view] {
                        QList<QQuickItem*> shown;
                        const int rows = view ? view->property("rows").toInt() : 0;
                        for (int row = 0; row < rows; ++row) {
                            QModelIndex cell;
                            QQuickItem* delegate = nullptr;
                            QMetaObject::invokeMethod(view, "index", Q_RETURN_ARG(QModelIndex, cell), Q_ARG(int, row),
                                                      Q_ARG(int, 0));
                            QMetaObject::invokeMethod(view, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, delegate),
                                                      Q_ARG(QModelIndex, cell));
                            const std::function<QQuickItem*(QQuickItem*)> rowIn = [&](QQuickItem* item) -> QQuickItem* {
                                if (item->objectName() == QStringLiteral("endpointRow"))
                                    return item;
                                for (auto* child : item->childItems())
                                    if (auto* found = rowIn(child))
                                        return found;
                                return nullptr;
                            };
                            if (auto* found = delegate ? rowIn(delegate) : nullptr)
                                shown << found;
                        }
                        return shown;
                    };
                    // Every row shows the box of the node it shows, after opening
                    // a branch moved nodes to other rows.
                    const auto shown = shownRows();
                    for (auto* item : shown) {
                        const auto index = item->property("sourceIndex").value<QModelIndex>();
                        if (model->data(index, Model::NameRole).toString() != item->property("name").toString() ||
                            item->property("boxState").toInt() != device.watchState(index)) {
                            rowsAgree = false;
                            std::printf("tree: the row showing %s has box %d; its node %s has %d\n",
                                        qPrintable(item->property("name").toString()), item->property("boxState").toInt(),
                                        qPrintable(model->data(index, Model::NameRole).toString()),
                                        device.watchState(index));
                        }
                    }
                    // The five groups and measure's four Fields.
                    rowsAgree = rowsAgree && shown.size() == 9 && device.watchState(measure) == Qt::Checked;
                    // A zoom reaches rows the tree has already laid out: each is
                    // Type's row high after a step in and after the reset.
                    {
                        auto* type = app.engine().singletonInstance<QObject*>("Telemetry.UX", "Type");
                        const auto rowsAreTypeRows = [&] {
                            const auto rows = shownRows();
                            const qreal row = type ? type->property("rowHeight").toReal() : -1;
                            return !rows.isEmpty() && std::all_of(rows.begin(), rows.end(), [&](QQuickItem* item) {
                                return qAbs(item->height() - row) < 0.5;
                            });
                        };
                        app.zoom().zoomIn();
                        wait(150);
                        const bool zoomed = rowsAreTypeRows();
                        app.zoom().reset();
                        wait(150);
                        rowsAgree = rowsAgree && zoomed && rowsAreTypeRows();
                        std::printf("tree: rows follow a zoom=%d\n", zoomed);
                    }
                    if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty()) {
                        const QFileInfo file(path);
                        window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-tree.png")));
                    }
                    // While it polls the boxes still work: the Watchlist takes
                    // changes between two reads (fix 8), and no line says to stop.
                    device.startWatch();
                    wait(300);
                    const int beforePolling = device.watchCount();
                    pollingSaid = statusText() != QStringLiteral("Stop polling to change the Watchlist.");
                    pollingSaid = toggle(signalGroup) && pollingSaid && device.watchCount() != beforePolling;
                    probe("polling, after 65 added");
                    if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty()) {
                        const QFileInfo file(path);
                        window.grabWindow().save(
                            file.dir().filePath(file.completeBaseName() + QStringLiteral("-tree-polling.png")));
                    }
                    device.stopWatch();
                    timer.restart();
                    while (device.watchActive() && timer.elapsed() < 5000)
                        wait(50);
                    device.clearWatch();
                    wait(50);
                    probe("after the Watchlist was cleared");
                }
                std::printf("tree: closed=%d group watched=%d all, some, none=%d undo=%d every Field and none=%d "
                            "rows show their node's box=%d boxes while polling=%d\n",
                            treeClosed, groupWatched, groupStates, undone, allAndNone, rowsAgree, pollingSaid);
            }
            // Disconnect with a read in flight, then Connect again. The operator's
            // Disconnect lets the request on the wire finish first: no recovery is owed,
            // so another target can be chosen at once. A link that really drops with a
            // read out still does owe it, and the client says so.
            const auto watchEndpoint = [&](const QString& name) {
                auto* model = device.endpoints();
                const std::function<QModelIndex(const QModelIndex&)> find =
                    [&](const QModelIndex& parent) -> QModelIndex {
                    for (int row = 0; model && row < model->rowCount(parent); ++row) {
                        const auto index = model->index(row, 0, parent);
                        if (model->data(index, telemetry::ux::EndpointModel::IsEndpointRole).toBool() &&
                            model->data(index, telemetry::ux::EndpointModel::NameRole).toString() == name)
                            return index;
                        if (const auto child = find(index); child.isValid())
                            return child;
                    }
                    return {};
                };
                return device.selectEndpoint(find({})) && device.addWatch();
            };
            const bool watching = watchEndpoint(QStringLiteral("Voltage")) && watchEndpoint(QStringLiteral("Counter"));
            // A read handed to the link and not yet answered, then Disconnect.
            device.refreshWatch();
            const bool polling = device.watchPending();
            connection.process();
            click(findItem(QStringLiteral("connectButton")));
            // While the answer is awaited the button and the chip say so (nothing to say
            // when the wire was idle and the close was at once).
            const bool closingSaid = !connection.ready() ||
                findItem(QStringLiteral("connectButton"))->property("text").toString() == QStringLiteral("Disconnecting…");
            timer.restart();
            while ((connection.ready() || (emulated && emulated->property("running").toBool())) &&
                   timer.elapsed() < 5000)
                wait(50);
            const bool quiet = !connection.recoveryRequired();
            call(root, "select", QStringLiteral("tcp"),
                 QVariantMap{{QStringLiteral("host"), QStringLiteral("192.0.2.30")}, {QStringLiteral("port"), 5577}});
            const bool anotherTarget = root->property("selectionProblem").toString().isEmpty();
            call(root, "select", QStringLiteral("emulated"), QVariantMap{});
            click(findItem(QStringLiteral("connectButton")));
            timer.restart();
            while (!connection.ready() && timer.elapsed() < 15000)
                wait(50);
            const bool reconnectedQuiet = connection.ready() && !connection.recoveryRequired();
            // The boxes answer again on the new connection: an empty answer
            // while it was settling is not kept.
            bool boxesBackQuiet = false;
            {
                auto* model = device.endpoints();
                const std::function<QModelIndex(const QModelIndex&)> signalsGroup =
                    [&](const QModelIndex& parent) -> QModelIndex {
                    for (int row = 0; model && row < model->rowCount(parent); ++row) {
                        const auto index = model->index(row, 0, parent);
                        if (model->data(index, telemetry::ux::EndpointModel::NameRole).toString() ==
                            QStringLiteral("signals"))
                            return index;
                        if (const auto child = signalsGroup(index); child.isValid())
                            return child;
                    }
                    return {};
                };
                timer.restart();
                while (!boxesBackQuiet && timer.elapsed() < 5000) {
                    boxesBackQuiet = device.watchState(signalsGroup({})) >= 0;
                    if (!boxesBackQuiet)
                        wait(50);
                }
            }
            // A real drop: the emulated device goes away while a read is out.
            device.refreshWatch();
            const bool pollingAgain = device.watchPending();
            connection.process();
            if (method)
                method->close();
            timer.restart();
            while (connection.ready() && timer.elapsed() < 5000)
                wait(50);
            const bool interrupted = connection.recoveryRequired();
            bool namesRecovery = interrupted;
            if (interrupted) {
                call(root, "select", QStringLiteral("tcp"),
                     QVariantMap{{QStringLiteral("host"), QStringLiteral("192.0.2.30")}, {QStringLiteral("port"), 5577}});
                // Another target can be connected as well: the main button is for that one then.
                auto* button = findItem(QStringLiteral("connectButton"));
                namesRecovery = root->property("selectionProblem").toString().isEmpty() && button && button->isEnabled() &&
                                button->property("text").toString() == QStringLiteral("Connect");
                auto* shown = findItem(QStringLiteral("selectionText"));
                namesRecovery = namesRecovery && shown &&
                                shown->property("text").toString().endsWith(QStringLiteral("192.0.2.30:5577"));
                // With --screenshot, the window while the request waits, beside the final picture.
                device.clearWatch();
                wait(200);
                // The start card says the connection dropped, in one sentence,
                // with Reconnect as its primary button.
                auto* heading = findItem(QStringLiteral("startHeading"));
                auto* reconnect = findItem(QStringLiteral("startReconnect"));
                auto* chipWords = findItem(QStringLiteral("connectionState"));
                auto* chipSign = findItem(QStringLiteral("connectionWarning"));
                namesRecovery = namesRecovery && chipWords && chipSign && chipSign->isVisible() &&
                                chipWords->property("text").toString() == QStringLiteral("Connection dropped");
                namesRecovery = namesRecovery && heading && reconnect && reconnect->isVisible() &&
                                heading->property("text").toString() == QStringLiteral("Connection dropped") &&
                                reconnect->property("text").toString() == QStringLiteral("Reconnect") &&
                                reconnect->property("highlighted").toBool();
                if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty()) {
                    const QFileInfo file(path);
                    window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-recovery.png")));
                }
                call(root, "select", QStringLiteral("emulated"), QVariantMap{});
                namesRecovery = namesRecovery && button->property("text").toString() == QStringLiteral("Reconnect");
            }
            click(findItem(QStringLiteral("connectButton")));
            timer.restart();
            while (!connection.ready() && timer.elapsed() < 15000)
                wait(50);
            const bool reconnected = connection.ready() && !connection.recoveryRequired();
            // The boxes answer again on the new connection: an empty answer
            // while it was settling is not kept.
            bool boxesBack = false;
            {
                auto* model = device.endpoints();
                const std::function<QModelIndex(const QModelIndex&)> signalsGroup =
                    [&](const QModelIndex& parent) -> QModelIndex {
                    for (int row = 0; model && row < model->rowCount(parent); ++row) {
                        const auto index = model->index(row, 0, parent);
                        if (model->data(index, telemetry::ux::EndpointModel::NameRole).toString() ==
                            QStringLiteral("signals"))
                            return index;
                        if (const auto child = signalsGroup(index); child.isValid())
                            return child;
                    }
                    return {};
                };
                timer.restart();
                while (!boxesBack && timer.elapsed() < 5000) {
                    boxesBack = device.watchState(signalsGroup({})) >= 0;
                    if (!boxesBack)
                        wait(50);
                }
            }
            std::printf("disconnect with a read in flight: watching=%d read handed off=%d closing said=%d, no recovery owed=%d, another target "
                        "selectable=%d, reconnected=%d boxes back=%d; real drop with a read out: handed off=%d recovery required=%d, another target "
                        "named the device to reconnect=%d; connect again: reconnected=%d boxes back=%d %s\n", watching, polling, closingSaid,
                        quiet, anotherTarget, reconnectedQuiet, boxesBackQuiet, pollingAgain, interrupted, namesRecovery, reconnected, boxesBack,
                        qPrintable(connection.lastError()));
            device.stopWatch();
            timer.restart();
            while (device.watchActive() && timer.elapsed() < 5000)
                wait(50);
            device.clearWatch();
            // A model chosen in the emulator's window (EM-1): the device starts
            // again serving it and the client connects again to its tree, the
            // window still open. Rich mounts five groups after Basic's five;
            // Basic again brings the check's tree back.
            const auto chooseModel = [&](const QString& profile, int groups) {
                const bool shown = call(root, "showMethodWindow").toBool();
                auto* quick = qobject_cast<QQuickWindow*>(settingsWindow());
                auto* radio = quick ? quick->findChild<QQuickItem*>(QStringLiteral("emulatedModel_") + profile)
                                    : nullptr;
                auto* model = device.endpoints();
                const auto topLevel = [&] { return model ? model->rowCount({}) : -1; };
                // From the click to the moment the tree has the new model's
                // groups and the session is ready: the reconnect, the
                // descriptor and the tree together.
                QElapsedTimer loading;
                qint64 loadedMs = -1;
                QTimer watcher;
                watcher.setTimerType(Qt::PreciseTimer);
                watcher.setInterval(1);
                QObject::connect(&watcher, &QTimer::timeout, &watcher, [&] {
                    if (loadedMs < 0 && connection.ready() && topLevel() == groups &&
                        emulated && emulated->property("profile").toString() == profile)
                        loadedMs = loading.elapsed();
                });
                loading.start();
                watcher.start();
                const bool clicked = shown && click(radio);
                timer.restart();
                while ((!connection.ready() || topLevel() != groups) && timer.elapsed() < 15000)
                    wait(10);
                watcher.stop();
                const bool served = clicked && connection.ready() && topLevel() == groups && emulated &&
                                    emulated->property("profile").toString() == profile &&
                                    settingsWindow() && settingsWindow()->isVisible() &&
                                    root->property("methodWindowOffered").toBool();
                std::printf("model %s: clicked=%d connected again=%d top-level groups=%d window open=%d, "
                            "tree in %lld ms\n",
                            qPrintable(profile), clicked, connection.ready(), topLevel(),
                            settingsWindow() && settingsWindow()->isVisible(), static_cast<long long>(loadedMs));
                // For the designer: the window, the tree with power, types
                // and waves open, and four waves on the Plot.
                const auto path = arguments.value(QStringLiteral("screenshot"));
                if (served && profile == QStringLiteral("rich") && !path.isEmpty()) {
                    const QFileInfo file(path);
                    const auto save = [&](QQuickWindow* target, const char* suffix) {
                        target->grabWindow().save(
                            file.dir().filePath(file.completeBaseName() + QString::fromLatin1(suffix)));
                    };
                    save(quick, "-emulator.png");
                    auto* view = findVisibleItem(QStringLiteral("endpointTree"));
                    const auto open = [&](const QStringList& names) {
                        QModelIndex at;
                        for (const auto& name : names) {
                            for (int row = 0; row < model->rowCount(at); ++row)
                                if (const auto child = model->index(row, 0, at);
                                    model->data(child, telemetry::ux::EndpointModel::NameRole).toString() == name) {
                                    at = child;
                                    break;
                                }
                            int shown = -1;
                            QMetaObject::invokeMethod(view, "rowAtIndex", Q_RETURN_ARG(int, shown), Q_ARG(QModelIndex, at));
                            if (shown >= 0)
                                QMetaObject::invokeMethod(view, "expand", Q_ARG(int, shown));
                            wait(300);
                        }
                    };
                    if (view) {
                        open({QStringLiteral("power"), QStringLiteral("metrology"), QStringLiteral("phaseA")});
                        open({QStringLiteral("types")});
                        open({QStringLiteral("actions")});
                        open({QStringLiteral("waves")});
                    }
                    window.resize(1600, 900);
                    wait(300);
                    save(&window, "-rich-tree.png");
                    QVariantList items;
                    for (const auto* wave : {"SineSlow", "Harmonic", "Square", "Saw"})
                        items.append(QVariantMap{{QStringLiteral("kind"), QStringLiteral("field")},
                                                 {QStringLiteral("path"), QStringLiteral("waves/") + QLatin1String(wave)}});
                    const auto dropped = device.dropOn(items, QStringLiteral("plot"));
                    device.setWatchIntervalMs(20);
                    device.startWatch();
                    call(root, "showPanelByName", QStringLiteral("plot"));
                    wait(300);
                    click(findVisibleItem(QStringLiteral("plotPreset_10")));
                    wait(10000);
                    save(&window, "-plot.png");
                    std::printf("screenshots: plotted %d (%s)\n", dropped.value(QStringLiteral("added")).toInt(),
                                qPrintable(dropped.value(QStringLiteral("message")).toString()));
                    device.stopWatch();
                    timer.restart();
                    while (device.watchActive() && timer.elapsed() < 5000)
                        wait(50);
                    device.clearWatch();
                }
                return served;
            };
            const bool richServed = chooseModel(QStringLiteral("rich"), 10);
            // The Rich model's Services through the client: Sweep answers
            // after 2.5 s, Calibrate always fails.
            const auto callService = [&](const QString& name, const QList<std::pair<QString, QString>>& request,
                                         qint64& elapsed) {
                auto* model = device.endpoints();
                const std::function<QModelIndex(const QModelIndex&)> find = [&](const QModelIndex& parent) {
                    for (int row = 0; model && row < model->rowCount(parent); ++row) {
                        const auto index = model->index(row, 0, parent);
                        if (model->data(index, telemetry::ux::EndpointModel::IsEndpointRole).toBool() &&
                            model->data(index, telemetry::ux::EndpointModel::NameRole).toString() == name)
                            return index;
                        if (const auto child = find(index); child.isValid())
                            return child;
                    }
                    return QModelIndex{};
                };
                if (!device.selectEndpoint(find({})))
                    return -1;
                auto* values = device.values();
                const auto top = values->index(0, 0);
                if (values->canFetchMore(top))
                    values->fetchMore(top);
                for (const auto& [member, value] : request)
                    for (int row = 0; row < values->rowCount(top); ++row)
                        if (const auto index = values->index(row, 0, top);
                            values->data(index, telemetry::ux::ValueModel::NameRole).toString() == member)
                            device.setScalarText(index, value);
                int finished = -1;
                const auto connection = QObject::connect(&device, &telemetry::ux::DynamicConfiguratorProvider::serviceFinished,
                                                         &device, [&](bool succeeded, bool) { finished = succeeded ? 1 : 0; });
                QElapsedTimer took;
                took.start();
                if (device.callService())
                    while (finished < 0 && took.elapsed() < 15000)
                        wait(20);
                elapsed = took.elapsed();
                QObject::disconnect(connection);
                return finished;
            };
            qint64 sweepMs = 0, calibrateMs = 0;
            device.setAllowMutations(true);
            const int swept = richServed ? callService(QStringLiteral("Sweep"),
                                                       {{QStringLiteral("FromHz"), QStringLiteral("10")},
                                                        {QStringLiteral("ToHz"), QStringLiteral("1000")},
                                                        {QStringLiteral("Steps"), QStringLiteral("100")}},
                                                       sweepMs)
                                         : -1;
            const int calibrated = richServed ? callService(QStringLiteral("Calibrate"), {}, calibrateMs) : -1;
            device.setAllowMutations(false);
            const bool richServices = swept == 1 && sweepMs >= 2400 && calibrated == 0;
            std::printf("rich model Services: Sweep succeeded=%d after %lld ms, Calibrate succeeded=%d\n", swept,
                        static_cast<long long>(sweepMs), calibrated);
            // Large: Rich and scale, about 1,000 Fields.
            const bool largeServed = chooseModel(QStringLiteral("large"), 11);
            const bool basicAgain = chooseModel(QStringLiteral("basic"), 5);
            const bool disconnectClicked = click(findItem(QStringLiteral("connectButton")));
            timer.restart();
            while ((connection.ready() || (emulated && emulated->property("running").toBool())) &&
                   timer.elapsed() < 5000)
                wait(50);
            const bool closed = disconnectClicked && !connection.ready() && emulated &&
                !emulated->property("running").toBool() && !(settingsWindow() && settingsWindow()->isVisible()) &&
                !root->property("methodWindowOffered").toBool();
            // Remembered as the last connection, not repeated in Recent.
            const auto& history = app.history();
            const bool remembered = history.last().value(QStringLiteral("method")).toString() == QStringLiteral("emulated") &&
                                    history.recent().isEmpty();
            std::printf("emulated device: connected=%d closed on disconnect=%d last, not in Recent=%d\n", connected,
                        closed, remembered);
            probe("at the check's end");
            return connected && settingsOpen && inputReaches && inputsTyped && treeClosed && groupWatched && groupStates &&
                   undone && allAndNone && scrollsEverywhere && rowsAgree && pollingSaid && watching && polling && closingSaid && quiet && anotherTarget && reconnectedQuiet && boxesBackQuiet && pollingAgain && namesRecovery && reconnected && boxesBack && closed &&
                   remembered && richServed && richServices && largeServed && basicAgain;
        }
        if (connectionCheck) {
            unsigned passed = 0, failed = 0;
            const auto expect = [&](bool ok, const char* what) {
                ok ? ++passed : ++failed;
                if (!ok)
                    std::printf("connection check failed: %s\n", what);
                return ok;
            };
            // Nothing connects by itself: the last connection is only selected.
            wait(500);
            expect(!connection.ready() && !connection.connecting() && connection.lastError().isEmpty(),
                   "no automatic connection at start");
            expect(root->property("selectedId").toString() == QStringLiteral("tcp"), "the last connection selected");
            auto* selection = findItem(QStringLiteral("selectionText"));
            expect(selection && selection->property("text").toString() == QStringLiteral("TCP · 192.0.2.10:5577"),
                   "the selector shows the method and its target");
            // Recent keeps an entry this build cannot use, shown disabled.
            // Recent shows only what this build can use; the rest stays stored.
            auto* known = findItem(QStringLiteral("startRecent_0"));
            expect(known && known->isEnabled() && !findItem(QStringLiteral("startRecent_1")) &&
                   app.history().recent().size() == 2,
                   "an unknown method's entry kept in storage, not shown on the start card");
            // The panel: every method's form opens.
            expect(click(findItem(QStringLiteral("connectionSelector"))), "the selector opens");
            auto* panel = findItem(QStringLiteral("connectionPanel"));
            Q_UNUSED(panel);
            auto* form = root->findChild<QObject*>(QStringLiteral("methodForm"));
            const auto formLoader = [&] {
                auto* loader = findItem(QStringLiteral("methodForm"));
                return loader;
            };
            expect(formLoader() != nullptr, "the panel is open with its form area");
            Q_UNUSED(form);
            expect(findItem(QStringLiteral("panelRecent_0")) && !findItem(QStringLiteral("panelRecent_1")),
                   "an unknown method's entry not shown in the panel");
            unsigned forms = 0;
#ifdef TELEMETRY_CLIENT_SERIAL
            // Not this computer's ports: what is plugged in must not matter here.
            using telemetry::integration::qt::SerialPorts;
            telemetry::integration::qt::SerialComputer::replace({[] { return QList<SerialPorts::Port>{}; }, {}});
#endif
            for (const auto& id : {QStringLiteral("emulated"), QStringLiteral("serial"), QStringLiteral("tcp")}) {
                auto* method = app.method(id);
                if (!method)
                    continue;
                expect(click(findItem(QStringLiteral("panelMethod_") + id)), "a method row selects");
                const bool hasForm = !method->settingsForm().isEmpty();
                auto* loader = formLoader();
                auto* item = loader ? loader->property("item").value<QObject*>() : nullptr;
                expect(root->property("selectedId").toString() == id && (hasForm ? item != nullptr : item == nullptr),
                       "every method's form opens");
                forms += hasForm ? 1 : 0;
            }
            // TCP: the stored settings come back in the form; pasting host:port
            // fills both fields; a missing host is named and Connect is off.
            auto* hostField = findItem(QStringLiteral("tcpHost"));
            auto* portField = findItem(QStringLiteral("tcpPort"));
            expect(hostField && hostField->property("text").toString() == QStringLiteral("192.0.2.10") &&
                   portField && portField->property("text").toString() == QStringLiteral("5577"),
                   "the stored settings fill the TCP form");
            auto* connectButton = findItem(QStringLiteral("connectButton"));
            if (hostField) {
                hostField->forceActiveFocus();
                hostField->setProperty("text", QString());
                type(window, QStringLiteral(" "));
                type(window, QStringLiteral("\b"));
            }
            expect(root->property("selectionProblem").toString() == QStringLiteral("Enter a host") &&
                   connectButton && !connectButton->isEnabled(), "a missing host named, Connect off");
            // Deliver the ordinary keyboard paste to the focused Host field.
            // A key-0 event carrying a long string is not a platform paste.
            if (hostField) hostField->forceActiveFocus();
            QGuiApplication::clipboard()->setText(QStringLiteral("198.51.100.7:6000"));
            QKeyEvent paste(QEvent::KeyPress, Qt::Key_V, Qt::ControlModifier);
            QGuiApplication::sendEvent(&window, &paste);
            QKeyEvent pasteReleased(QEvent::KeyRelease, Qt::Key_V, Qt::ControlModifier);
            QGuiApplication::sendEvent(&window, &pasteReleased);
            wait(50);
            expect(hostField && hostField->property("text").toString() == QStringLiteral("198.51.100.7") &&
                   portField && portField->property("text").toString() == QStringLiteral("6000") &&
                   root->property("selectionText").toString() == QStringLiteral("TCP · 198.51.100.7:6000"),
                   "pasting host:port fills both fields");
            // Typed key by key, it stays whole until the field is left.
            if (hostField) {
                hostField->forceActiveFocus();
                hostField->setProperty("text", QString());
                type(window, QStringLiteral("198.51.100.8:7000"));
            }
            const bool wholeWhileTyping = hostField &&
                hostField->property("text").toString() == QStringLiteral("198.51.100.8:7000");
            if (portField)
                portField->forceActiveFocus();
            wait(50);
            expect(wholeWhileTyping && hostField->property("text").toString() == QStringLiteral("198.51.100.8") &&
                   portField && portField->property("text").toString() == QStringLiteral("7000"),
                   "typed host:port split only when the field is left");
            // With --screenshot, the panel as it is now, beside the final picture.
            if (const auto path = arguments.value(QStringLiteral("screenshot")); !path.isEmpty()) {
                const QFileInfo file(path);
                window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-panel.png")));
            }
            // The menus read as written: every title and item, in order.
            const QStringList menus = call(root, "menuTexts").toStringList();
            auto* router = root->findChild<QObject*>(QStringLiteral("undoRouter"));
            const auto undoName = router ? router->property("undoText").toString() : QString();
            const auto redoName = router ? router->property("redoText").toString() : QString();
            const QStringList expectedMenus{
                QStringLiteral("&File"), QStringLiteral("&New project…"), QStringLiteral("Open &project…"),
                QStringLiteral("&Recent projects"), QStringLiteral("&Clear the list"),
                QStringLiteral("Sa&ve project"), QStringLiteral("Save project as…"), QStringLiteral("Project &settings…"),
                QStringLiteral("Clear record&ings…"), QStringLiteral("Close pro&ject"),
                QStringLiteral("&Connect"), QStringLiteral("&Disconnect"),
                QStringLiteral("&Open file…"), QStringLiteral("&Save on this computer\tCtrl+S"),
                QStringLiteral("&Write to the device…"),
                QStringLiteral("Save a cop&y as…\tCtrl+Shift+S"), QStringLiteral("&Read again from the device\tCtrl+R"),
                QStringLiteral("Clos&e\tCtrl+W"), QStringLiteral("Close o&thers"),
                QStringLiteral("Close a&ll\tCtrl+Shift+W"), QStringLiteral("Copy &path\tAlt+Shift+C"),
                QStringLiteral("Copy local pat&h"), QStringLiteral("Show in &folder\tAlt+Shift+R"),
                QStringLiteral("Open in another pro&gram"), QStringLiteral("E&xit"),
                QStringLiteral("&Edit"),
                undoName.isEmpty() ? QStringLiteral("&Undo\tCtrl+Z") : QStringLiteral("&Undo: %1\tCtrl+Z").arg(undoName),
                redoName.isEmpty() ? QStringLiteral("&Redo\tCtrl+Y") : QStringLiteral("&Redo: %1\tCtrl+Y").arg(redoName),
                QStringLiteral("&Find…\tCtrl+F"), QStringLiteral("&Go to…\tCtrl+G"),
                QStringLiteral("&Paste over the bytes\tCtrl+V"), QStringLiteral("Repl&ace…\tCtrl+H"),
                QStringLiteral("&Next difference\tF8"), QStringLiteral("Prev&ious difference\tShift+F8"),
                QStringLiteral("&Edit the bytes"), QStringLiteral("Restore the device's &version…"),
                QStringLiteral("&Discard the changes…"),
                QStringLiteral("&View"), QStringLiteral("&Device tree"), QStringLiteral("&Watchlist"), QStringLiteral("&Plot"), QStringLiteral("Arra&ys"), QStringLiteral("&Trend"),
                QStringLiteral("D&etails"), QStringLiteral("F&iles"), QStringLiteral("Pro&blems\tCtrl+Shift+M"),
                QStringLiteral("Tra&nsfers"), QStringLiteral("&Log"), QStringLiteral("&Viewer"),
                QStringLiteral("New Pl&ot"), QStringLiteral("&Advanced"),
                QStringLiteral("&Batch"),
                QStringLiteral("Plot &2"), QStringLiteral("Plot &3"), QStringLiteral("Plot &4"), QStringLiteral("Plot &5"),
                QStringLiteral("&Perspectives"), QStringLiteral("&Measure"), QStringLiteral("&Files"), QStringLiteral("&Diagnose"),
                QStringLiteral("Command &palette…"),
                QStringLiteral("&Find in Device tree"), QStringLiteral("&Reset perspective"),
                QStringLiteral("&Zoom"), QStringLiteral("Zoom &in"), QStringLiteral("Zoom &out"),
                QStringLiteral("&Reset zoom (100 %)"), QStringLiteral("Protocol terms in &messages"),
                QStringLiteral("&Device"),
                QStringLiteral("&Read all now"), QStringLiteral("&Start polling"),
                QStringLiteral("&Allow changes and calls"), QStringLiteral("Re&name the device…"),
                QStringLiteral("Export &Modbus Map (none kept in the project)"),
                QStringLiteral("Your &own Qt program…"),
                QStringLiteral("Show &downloaded files (nothing downloaded yet)"),
                QStringLiteral("&Help"), QStringLiteral("&About Telemetry Client")};
            if (menus != expectedMenus)
                std::printf("menus: %s\n", qPrintable(menus.join(QStringLiteral(" | "))));
            expect(menus == expectedMenus, "every menu title and item reads as written");
            // The application palette is Theme's own colours, read from the
            // singleton, so dock title bars and floating docks match the panels.
            {
                auto* theme = app.engine().singletonInstance<QObject*>("Telemetry.UX", "Theme");
                const auto palette = QGuiApplication::palette();
                expect(theme && palette.color(QPalette::Window) == theme->property("surfaceTitleBar").value<QColor>() &&
                           palette.color(QPalette::Highlight) == theme->property("stateSelected").value<QColor>() &&
                           palette.color(QPalette::Text) == theme->property("textPrimary").value<QColor>(),
                       "the application palette carries Theme's roles");
            }
            // View > Zoom: text and frames scale together, the percentage shows
            // in the status bar while it is not 100 %, and Reset comes back.
            {
                auto& zoom = app.zoom();
                auto* connect = findItem(QStringLiteral("connectButton"));
                auto* zoomLink = findItem(QStringLiteral("statusZoom"));
                const qreal before = connect ? connect->height() : 0;
                const qreal bodyBefore = zoom.body();
                // A tree row already laid out follows the zoom (the views relay out).
                auto* type = app.engine().singletonInstance<QObject*>("Telemetry.UX", "Type");
                bool rowSeen = false;
                const auto rowFollows = [&] {
                    auto* row = findVisibleItem(QStringLiteral("endpointRow"));
                    rowSeen = rowSeen || row;
                    return !row || (type && qAbs(row->height() - type->property("rowHeight").toReal()) < 0.5);
                };
                zoom.zoomIn();
                wait(100);
                const bool grew = zoom.percent() == 110 && connect && connect->height() > before &&
                                  zoom.body() > bodyBefore && zoomLink && zoomLink->isVisible() && rowFollows();
                zoom.zoomOut();
                zoom.zoomOut();
                wait(100);
                const bool shrank = zoom.percent() == 90 && connect && connect->height() < before && rowFollows();
                std::printf("zoom: a tree row %s\n", rowSeen ? "followed" : "was not on screen");
                zoom.reset();
                wait(100);
                const bool back = zoom.percent() == 100 && connect && qFuzzyCompare(connect->height(), before) &&
                                  zoomLink && !zoomLink->isVisible();
                std::printf("zoom: grew=%d shrank=%d back=%d (control %.0f px at 100 %%)\n", grew, shrank, back, before);
                expect(grew && shrank && back, "View > Zoom scales the controls and comes back to 100 %");
            }
            // Every action is reachable from the keyboard and named for a screen reader.
            auto* problemsLink = findItem(QStringLiteral("problemsButton"));
            auto* selectorItem = findItem(QStringLiteral("connectionSelector"));
            auto* problemErrors = findItem(QStringLiteral("problemsButtonErrors"));
            auto* problemWarnings = findItem(QStringLiteral("problemsButtonWarnings"));
            expect(problemsLink && problemErrors && problemErrors->property("number").toInt() == 0 &&
                   problemWarnings && problemWarnings->property("number").toInt() == 0,
                   "Problems counts read zero until a current problem appears");
            expect(problemsLink && problemsLink->property("focusPolicy").toInt() == Qt::StrongFocus &&
                   selectorItem && !selectorItem->property("text").toString().isEmpty(),
                   "links take keyboard focus; the selector has a name");
            // Labels and problems from the method itself.
            auto* tcp = app.method(QStringLiteral("tcp"));
            expect(tcp && tcp->label({{QStringLiteral("host"), QStringLiteral("::1")}, {QStringLiteral("port"), 5577}}) ==
                              QStringLiteral("[::1]:5577"), "an IPv6 host in brackets");
            expect(tcp && tcp->folderName({{QStringLiteral("host"), QStringLiteral("10.0.0.5")},
                                           {QStringLiteral("port"), 5577}}) == QStringLiteral("TCP 10.0.0.5 port 5577"),
                   "a device without an identity keeps its files under a plain folder name");
            expect(tcp && tcp->problem({{QStringLiteral("host"), QStringLiteral("h")}, {QStringLiteral("port"), 0}}) ==
                              QStringLiteral("Enter a port from 1 to 65535"), "a missing port named");
            // Port validation must precede float-to-int conversion, including
            // values from imported JSON and nonfinite QML/C++ properties.
            for (const double invalid : {std::numeric_limits<double>::quiet_NaN(),
                                         std::numeric_limits<double>::infinity(),
                                         -std::numeric_limits<double>::infinity(),
                                         1e100, -1e100, -1.0, 0.0, 65536.0, 5577.25}) {
                const QVariantMap settings{{QStringLiteral("host"), QStringLiteral("h")},
                                           {QStringLiteral("port"), invalid}};
                expect(tcp && !tcp->problem(settings).isEmpty() &&
                           tcp->label(settings) == QStringLiteral("h:0") &&
                           tcp->folderName(settings) == QStringLiteral("TCP h port 0") &&
                           !tcp->open(settings).isEmpty(),
                       "an invalid numeric port is refused by every entry point before conversion");
            }
            for (const int valid : {1, 5577, 65535}) {
                const QVariantMap settings{{QStringLiteral("host"), QStringLiteral("h")},
                                           {QStringLiteral("port"), valid}};
                expect(tcp && tcp->problem(settings).isEmpty() &&
                           tcp->label(settings) == QStringLiteral("h:%1").arg(valid),
                       "valid TCP port boundaries remain usable");
            }
            // A real connection to the device on --port: remembered first, the
            // unknown entry still kept, and the same after a restart.
            QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
            QGuiApplication::sendEvent(&window, &escape);
            wait(100);
            const QVariantMap target{{QStringLiteral("host"), host}, {QStringLiteral("port"), int(devicePort)}};
            expect(call(root, "select", QStringLiteral("tcp"), target).toBool(), "a target selected");
            const auto label = host + QLatin1Char(':') + QString::number(devicePort);
            for (int round = 0; round < 2; ++round) {
                expect(click(connectButton), "Connect clicked");
                QElapsedTimer timer;
                timer.start();
                while (!connection.ready() && timer.elapsed() < 15000)
                    wait(50);
                expect(connection.ready(), "connected to the device on --port");
                const auto recent = app.history().recent();
                expect(recent.size() == 3 && recent.at(0).toMap().value(QStringLiteral("label")).toString() == label &&
                       recent.at(2).toMap().value(QStringLiteral("method")).toString() == QStringLiteral("modbus-tcp"),
                       "the connection first in Recent, once, the unknown entry kept");
                click(connectButton);
                timer.restart();
                while (connection.ready() && timer.elapsed() < 5000)
                    wait(50);
            }
            {
                const auto legacyFile = temporary.filePath(QStringLiteral("legacy.ini"));
                {
                    QSettings legacy(legacyFile, QSettings::IniFormat);
                    legacy.setValue(QStringLiteral("recentConnections"),
                                    QStringList{QStringLiteral("Bench-7:6000"), QStringLiteral("192.0.2.40:5577")});
                }
                telemetry_client::ConnectionHistory migrated(legacyFile);
                const auto newest = migrated.recent().value(0).toMap();
                expect(migrated.recent().size() == 2 &&
                       newest.value(QStringLiteral("settings")).toMap().value(QStringLiteral("host")).toString() ==
                           QStringLiteral("Bench-7") &&
                       migrated.last().value(QStringLiteral("method")).toString() == QStringLiteral("tcp") &&
                       migrated.last().value(QStringLiteral("settings")).toMap().value(QStringLiteral("port")).toInt() == 6000,
                       "an old host:port list migrates, its newest the last connection");
                migrated.remember(QStringLiteral("tcp"),
                                  {{QStringLiteral("host"), QStringLiteral("bench-7")}, {QStringLiteral("port"), 6000}},
                                  QStringLiteral("bench-7:6000"), true);
                expect(migrated.recent().size() == 2, "the same target in another case is one Recent entry");
            }
            telemetry_client::ConnectionHistory reloaded(options.settingsFile);
            expect(reloaded.recent() == app.history().recent() && reloaded.last() == app.history().last() &&
                   reloaded.last().value(QStringLiteral("settings")).toMap().value(QStringLiteral("port")).toInt() == devicePort,
                   "Recent and the last connection read back from the settings file");
            std::printf("connection check: %u passed, %u failed, %u forms\n", passed, failed, forms);
            return failed == 0 && forms >= 1;
        }
        auto* tree = dock(root, QStringLiteral("telemetry.tree"));
        // This check exercises the single-dock title bar. Measure now starts
        // with Tree/Files tabs, whose shared tab strip intentionally hides it.
        if (auto* files = dock(root, QStringLiteral("telemetry.files")))
            QMetaObject::invokeMethod(files, "close");
        QObject* bar = nullptr;
        QElapsedTimer titleReady;
        titleReady.start();
        do {
            QCoreApplication::processEvents();
            bar = titleBar(QStringLiteral("Device tree"));
            if (bar) break;
            QThread::msleep(1);
        } while (titleReady.elapsed() < 3000);
        const auto button = [](QObject* titleBar, const char* name) {
            return titleBar ? qobject_cast<QQuickItem*>(titleBar->property(name).value<QObject*>()) : nullptr;
        };
        // Docked, a bar has no maximise button (WN-1).
        auto* dockedMaximize = button(bar, "maximizeButton");
        const bool dockedPlain = dockedMaximize && !dockedMaximize->isVisible();
        const bool floated = tree && click(button(bar, "floatButton")) && tree->property("isFloating").toBool();
        auto* floatingBar = floated ? titleBar(QStringLiteral("Device tree")) : nullptr;
        // Floating, it maximises and restores from its own button.
        auto* floatingItem = qobject_cast<QQuickItem*>(floatingBar);
        auto* floatingWindow = floatingItem ? floatingItem->window() : nullptr;
        auto* maximize = button(floatingBar, "maximizeButton");
        const auto maximized = [&] { return floatingWindow && (floatingWindow->windowStates() & Qt::WindowMaximized); };
        const bool maximizes = floatingWindow && floatingWindow != &window && maximize && maximize->isVisible() &&
                               click(maximize) && maximized() &&
                               maximize->property("text").toString() == QStringLiteral("Restore");
        const bool restores = maximizes && click(maximize) && !maximized() &&
                              maximize->property("text").toString() == QStringLiteral("Maximize");
        const bool docked = floatingBar && click(button(floatingBar, "floatButton")) &&
                            !tree->property("isFloating").toBool() && tree->property("isOpen").toBool();
        std::printf("title bar: floated=%d docked=%d docked-plain=%d maximizes=%d restores=%d\n", floated, docked,
                    dockedPlain, maximizes, restores);
        return floated && docked && dockedPlain && maximizes && restores;
    };

    // Layout completion can precede the first exposed/polished frame. Deliver
    // user input only after the window has actually rendered its item geometry.
    bool firstFrame = false;
    QObject firstFrameContext;
    QObject::connect(&window, &QQuickWindow::frameSwapped, &firstFrameContext, [&] { firstFrame = true; });
    window.update();
    QTimer timer;
    int attempts = 0;
    QObject::connect(&timer, &QTimer::timeout, &application, [&] {
        const auto* content = window.contentItem();
        const bool inputReady = root->property("layoutReady").toBool() && window.isExposed() && firstFrame &&
                                content && content->width() > 0 && content->height() > 0;
        if (!inputReady && ++attempts < 200)
            return;
        timer.stop();
        if (!inputReady)
            std::fprintf(stderr, "Window did not expose a rendered layout before the input deadline.\n");
        const bool passed = inputReady && check();
        QCoreApplication::processEvents();
        const bool captured = capture();
        // Let animations end, and deliver what their end queued, while the
        // loop still runs: Qt stops its animation driver through a queued call
        // once the last animation ends, and delivered in the drain below, after
        // exec() has returned, that call warned "QUnifiedTimer::
        // stopAnimationDriver: driver is not running" (the endpoint activation
        // check, 1 to 3 runs in 30 before this flush, none in 40 after).
        QElapsedTimer settle;
        settle.start();
        do {
            QCoreApplication::processEvents();
            QThread::msleep(1);
        } while (QUnifiedTimer::instance()->runningAnimationCount() > 0 && settle.elapsed() < 2000);
        QCoreApplication::sendPostedEvents();
        connection.disconnect();
        std::printf("QML warnings: %u\n", app.warnings());
        for (const auto& error : app.errors())
            std::printf("  %s\n", qPrintable(error));
        std::fflush(stdout);
        application.exit(passed && captured && app.warnings() == 0 ? 0 : 1);
    });
    timer.start(25);
    const int result = application.exec();
    timer.stop();
    // A finished check can leave a view delegate being made. Complete it while
    // its engine and borrowed models still exist, rather than classifying Qt's
    // engine-destruction warning as harmless. The gate is the count that
    // warning reports, at zero for five turns of 16 ms: incubatingObjectCount()
    // alone missed a delegate left half made, which no incubator holds any
    // more. Never wait without a bound.
    QElapsedTimer incubationDeadline;
    incubationDeadline.start();
    int quietTurns = 0;
    do {
        if (auto* controller = app.engine().incubationController())
            controller->incubateFor(5);
        wait(16);
        quietTurns = creationsInProgress(app.engine()) == 0 ? quietTurns + 1 : 0;
    } while (quietTurns < 5 && incubationDeadline.elapsed() < 2000);
    const bool incubationIdle = quietTurns >= 5;
    auto* incubation = app.engine().incubationController();
    std::printf("QML creations before teardown: %d in progress, %d incubating, %s\n",
                creationsInProgress(app.engine()), incubation ? incubation->incubatingObjectCount() : 0,
                incubationIdle ? "idle" : "FAILED");
    const bool teardownQmlClean = app.warnings() == 0;
    ownedApp.reset();
    std::printf("Native Qt warnings: %u\n", nativeWarnings.count());
    std::printf("Recorded platform geometry/size-hint limitations: %u\n", nativeWarnings.platformAdjustments());
    std::printf("Scoped expected native warnings: %u\n", nativeWarnings.expectedWarnings());
    return result == 0 && incubationIdle && teardownQmlClean && nativeWarnings.count() == 0 ? 0 : 1;
}
