// The Arrays tab in the program's own window: "Show as a picture" in the row
// menus of the Device tree, Details and the Watchlist opens it with that array;
// what was typed for its step stays in the project; nothing is asked of the
// device while the tab is behind another; a layout of before has a place for it,
// and a project is changed although a picture is being read. The emulated
// device's Rich model has the arrays: a wave of 32 numbers, a spectrum of 64. MIT.
#include "ArraysTab.hpp"
#include "App.hpp"
#include <Telemetry/TelemetryArray.hpp>
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DeviceFilesModel.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <kddockwidgets/core/DockWidget.h>
#include <kddockwidgets/qtquick/views/DockWidget.h>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QThread>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <cstdio>
#include <functional>

namespace {
namespace ux = telemetry::ux;
using KDDockWidgets::Core::DockWidget;

void settle(int milliseconds = 60)
{
    QElapsedTimer time;
    time.start();
    while (time.elapsed() < milliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
}

bool await(const std::function<bool()>& done, int milliseconds = 8000)
{
    QElapsedTimer time;
    time.start();
    while (!done() && time.elapsed() < milliseconds)
        settle(5);
    return done();
}

QVariant call(QObject* object, const char* method, const QVariantList& given = {})
{
    QVariant result;
    if (!object)
        return result;
    if (given.isEmpty())
        QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result));
    else if (given.size() == 1)
        QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, given[0]));
    else
        QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, given[0]), Q_ARG(QVariant, given[1]));
    return result;
}

QVariant expression(QObject* object, const QString& text)
{
    QQmlExpression code(qmlContext(object), object, text);
    const auto value = code.evaluate();
    if (code.hasError())
        std::printf("  %s\n", qPrintable(code.error().toString()));
    return value;
}

QQuickItem* named(QQuickItem* from, const QString& name)
{
    if (!from || !from->isVisible())
        return nullptr;
    if (from->objectName() == name)
        return from;
    for (auto* child : from->childItems())
        if (auto* found = named(child, name))
            return found;
    return nullptr;
}

QModelIndex endpoint(const QAbstractItemModel* model, const QString& path, const QModelIndex& parent = {})
{
    for (int row = 0; row < model->rowCount(parent); ++row) {
        const auto index = model->index(row, 0, parent);
        if (index.data(ux::EndpointModel::PathRole).toString() == path)
            return index;
        if (const auto inside = endpoint(model, path, index); inside.isValid())
            return inside;
    }
    return {};
}
} // namespace

bool runArraysCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder, const QString& screenshot)
{
    unsigned failed = 0;
    const auto check = [&](bool ok, const QString& description) {
        std::printf("arrays %s: %s\n", ok ? "PASS" : "FAIL", qPrintable(description));
        std::fflush(stdout);
        if (!ok)
            ++failed;
        return ok;
    };
    const auto shot = [&](QQuickWindow* of, const char* name) {
        if (screenshot.isEmpty())
            return;
        settle(300);
        const QFileInfo file(screenshot);
        (void)of->grabWindow().save(file.dir().filePath(file.completeBaseName() + QLatin1Char('-') + QLatin1String(name) + QStringLiteral(".png")));
    };
    const QString wave = QStringLiteral("types/arrays/Wave"), spectrum = QStringLiteral("power/metrology/Spectrum.Bins");
    window.resize(1360, 860);
    auto* root = app.root();
    auto* controller = root->findChild<QObject*>(QStringLiteral("connectionController"));
    auto* method = app.method(QStringLiteral("emulated"));
    auto* peer = method ? method->property("device").value<QObject*>() : nullptr;
    if (!check(controller && peer && peer->setProperty("profile", QStringLiteral("rich")), QStringLiteral("the emulated device serves its Rich model")))
        return false;
    const auto connect = [&] {
        QMetaObject::invokeMethod(controller, "select", Q_ARG(QVariant, QStringLiteral("emulated")), Q_ARG(QVariant, QVariantMap{}));
        QMetaObject::invokeMethod(controller, "connectSelected");
        return await([&] { return app.connection().ready() && !app.connection().busy() && !app.deviceFiles().loading(); }, 20000);
    };
    if (!check(connect(), QStringLiteral("it is connected")))
        return false;
    auto& device = app.device();

    auto* arrays = DockWidget::byName(QStringLiteral("telemetry.arrays"));
    auto* plot = DockWidget::byName(QStringLiteral("telemetry.plot"));
    if (!check(arrays && plot && !arrays->isOpen(), QStringLiteral("there is an Arrays panel, closed until it is wanted")))
        return false;
    // By the dock: what is in a closed one is not among the window's children.
    auto* panel = expression(root, QStringLiteral("arraysDock.panel")).value<QQuickItem*>();
    auto* array = panel ? panel->property("array").value<ux::TelemetryArray*>() : nullptr;
    if (!check(panel && array, QStringLiteral("it has the picture of the library, over this program's own connection")))
        return false;
    const auto beside = [&] {
        const auto group = [](DockWidget* of) {
            auto* view = qobject_cast<KDDockWidgets::QtQuick::DockWidget*>(KDDockWidgets::QtQuick::asQQuickItem(of->view()));
            return view ? view->groupVisualItem() : nullptr;
        };
        return arrays->isOpen() && !arrays->isFloating() && arrays->isCurrentTab() && plot->isOpen() && group(arrays) && group(arrays) == group(plot);
    };

    // From each menu, the panel closed before: open, in front, with that array and its numbers.
    const auto shows = [&](const char* item, const QString& path, const QString& where) {
        auto* entry = root->findChild<QObject*>(QLatin1String(item));
        if (!check(entry && entry->property("offered").toBool(), QStringLiteral("%1: \"Show as a picture\" is offered on %2").arg(where, path)))
            return;
        QMetaObject::invokeMethod(entry, "triggered");
        const bool there = await([&] { return array->available() && array->path() == path; });
        check(there && beside(),
              QStringLiteral("%1: the Arrays tab is in front, beside the Plot, with %2 (%3 numbers)").arg(where, array->path()).arg(array->count()));
        for (const char* menu : {"endpointContextMenu", "detailsRowMenu", "watchRowMenu"})
            if (auto* open = root->findChild<QObject*>(QLatin1String(menu)))
                QMetaObject::invokeMethod(open, "close");
        settle(120);
    };
    auto* tree = root->findChild<QQuickItem*>(QStringLiteral("endpointTreePane"));
    const auto treeMenu = [&](const QString& path) {
        QVariant opened;
        QMetaObject::invokeMethod(tree, "openEndpointMenu", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, QVariant(endpoint(device.endpoints(), path))),
                                  Q_ARG(QVariant, true), Q_ARG(QVariant, QVariant::fromValue(tree)), Q_ARG(QVariant, 60), Q_ARG(QVariant, 60));
        settle(120);
    };
    treeMenu(wave);
    shows("endpointMenuPicture", wave, QStringLiteral("Device tree"));
    shot(&window, "wave");
    arrays->close();

    auto* details = root->findChild<QQuickItem*>(QStringLiteral("detailsPanel"));
    call(root, "showPanelByName", {QStringLiteral("details")});
    bool read = false;
    QObject::connect(&device, &ux::DynamicConfiguratorProvider::readFinished, panel, [&read] { read = true; });
    device.selectEndpoint(endpoint(device.endpoints(), wave));
    check(await([&] { return read && !device.busy(); }), QStringLiteral("%1 is read in Details").arg(wave));
    settle(200);
    if (auto* rows = named(details, QStringLiteral("valueTree")))
        QMetaObject::invokeMethod(details, "openMenu", Q_ARG(QVariant, QVariant::fromValue(rows)), Q_ARG(QVariant, 0), Q_ARG(QVariant, 4), Q_ARG(QVariant, 4));
    settle(120);
    shows("detailsPicture", wave, QStringLiteral("Details"));
    arrays->close();

    device.addWatchPaths({spectrum});
    settle(300);
    if (auto* list = named(window.contentItem(), QStringLiteral("watchlistView"))) {
        QQuickItem* row = nullptr;
        QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, row), Q_ARG(int, 0));
        if (auto* watch = root->findChild<QObject*>(QStringLiteral("watchlistPane")); watch && row)
            QMetaObject::invokeMethod(watch, "openRowMenu", Q_ARG(QVariant, 0), Q_ARG(QVariant, QVariant::fromValue(row)), Q_ARG(QVariant, 4), Q_ARG(QVariant, 4));
    }
    settle(120);
    shows("watchRowPicture", spectrum, QStringLiteral("Watchlist"));
    device.clearWatch();

    // Read again and again while it is in front, and not at all behind another tab.
    const auto requests = [&] { return peer->property("requests").toULongLong(); };
    const auto asked = [&](int milliseconds) {
        const auto before = requests();
        settle(milliseconds);
        return requests() - before;
    };
    check(asked(2500) >= 3, QStringLiteral("in front it is read again and again"));
    plot->setAsCurrentTab();
    settle(400);
    const auto behind = asked(1500);
    check(behind == 0 && !array->active(), QStringLiteral("behind the Plot nothing is asked of the device (%1 requests)").arg(behind));
    arrays->setAsCurrentTab();
    check(asked(2500) >= 3, QStringLiteral("in front again it goes on by itself"));

    // A picture being read is nobody's work: it does not keep a project from being changed.
    panel->setProperty("interval", 100);
    bool met = false;
    QElapsedTimer looking;
    looking.start();
    while (!met && looking.elapsed() < 5000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 1);
        met = app.connection().busy();
    }
    check(met && !call(root, "occupied").toBool(), QStringLiteral("while it is read the program is not called busy"));
    // A Batch on its way is somebody's: the project waits for it.
    device.addBatchPaths({wave, QStringLiteral("measure/Voltage")});
    check(device.executeBatch() && device.batchPending() && call(root, "occupied").toBool(), QStringLiteral("a Batch on its way is waited for"));
    check(await([&] { return !device.batchPending(); }) && !call(root, "occupied").toBool(), QStringLiteral("and when it has ended the project may change"));
    device.clearBatch();
    panel->setProperty("interval", 500);

    // The project keeps what was said of each array, and which one is shown.
    const auto file = [&](const char* name) { return QDir(folder).filePath(QStringLiteral("%1/%1.tproj").arg(QLatin1String(name))); };
    const auto open = [&](const char* name, bool creating) {
        return call(root, "activateProject", {file(name), creating}).toBool() &&
               await([&] { return app.project().active() && app.project().file().endsWith(QStringLiteral("%1.tproj").arg(QLatin1String(name))) &&
                                  !root->property("projectChanging").toBool(); });
    };
    const auto close = [&] {
        return call(root, "closeProject", {false, QVariant()}).toBool() && await([&] { return !app.project().active() && !root->property("projectChanging").toBool(); });
    };
    const auto text = [&](const char* name) {
        auto* item = panel->findChild<QObject*>(QLatin1String(name));
        return item ? item->property("text").toString() : QStringLiteral("no %1").arg(QLatin1String(name));
    };
    const auto type = [&](const QString& step) {
        auto* field = panel->findChild<QQuickItem*>(QStringLiteral("arrayStepField"));
        window.requestActivate();
        (void)await([&] { return window.isActive(); }, 2000);
        field->forceActiveFocus(Qt::TabFocusReason);
        settle();
        QMetaObject::invokeMethod(field, "selectAll");
        for (const QChar each : step)
            QTest::keyClick(&window, each.toLatin1());
        if (field->property("text").toString() != step)
            std::printf("  typed \"%s\", window active %d, the keys are on %s\n", qPrintable(field->property("text").toString()), int(window.isActive()),
                        window.activeFocusItem() ? qPrintable(window.activeFocusItem()->objectName() + QLatin1Char(' ') + QString::fromLatin1(window.activeFocusItem()->metaObject()->className())) : "nothing");
        QTest::keyClick(&window, Qt::Key_Return);
    };
    check(open("Alpha", true), QStringLiteral("a project is made while a picture is read"));
    check(array->path() == spectrum, QStringLiteral("the new project takes the array on show along"));
    call(root, "showPanelByName", {QStringLiteral("arrays")}); // a new project begins with the panels of the start
    type(QStringLiteral("50 Hz"));
    auto* bars = named(panel, QStringLiteral("arrayBars"));
    check(bars && QMetaObject::invokeMethod(bars, "clicked"), QStringLiteral("the spectrum is drawn as bars"));
    call(root, "showArray", {wave});
    type(QStringLiteral("1/6400 s"));
    call(root, "showArray", {spectrum});
    check(text("arrayStepField") == QStringLiteral("50 Hz") && await([&] { return array->available(); }), QStringLiteral("each array has a step of its own"));
    auto* view = panel->findChild<QQuickItem*>(QStringLiteral("arrayView"));
    panel->findChild<QObject*>(QStringLiteral("arrayPlot"))->setProperty("cursor", 3);
    check(view && view->property("cursorText").toString().startsWith(QStringLiteral("150 Hz")),
          QStringLiteral("the cursor speaks in it: \"%1\"").arg(view ? view->property("cursorText").toString() : QString()));
    shot(&window, "spectrum");
    check(call(root, "saveProject").toBool(), QStringLiteral("the project is saved"));
    check(close() && array->path().isEmpty() && panel->property("problem").toString().startsWith(QStringLiteral("Choose an array")),
          QStringLiteral("the project closed, the tab is as without one"));
    shot(&window, "nothing-chosen");
    const auto stands = [&](const QString& what) {
        check(array->path() == spectrum && text("arrayStepField") == QStringLiteral("50 Hz") && view->property("form").toInt() == 1,
              QStringLiteral("%1: %2, %3, as bars").arg(what, array->path(), text("arrayStepField")));
        call(root, "showArray", {wave});
        check(text("arrayStepField") == QStringLiteral("1/6400 s") && view->property("form").toInt() == 0, QStringLiteral("%1: the wave's step too, as a line").arg(what));
        call(root, "showArray", {spectrum});
    };
    if (check(open("Alpha", false), QStringLiteral("the project is opened again")))
        stands(QStringLiteral("opened again"));

    // Save project as: the copy has them; another project has its own, and the first keeps its.
    const auto copy = file("Copy");
    check(call(root, "copyProject", {copy, false}).toBool() &&
              await([&] { return app.project().file().endsWith(QStringLiteral("Copy.tproj")) && !root->property("projectChanging").toBool(); }, 20000),
          QStringLiteral("saved as another project, which is open now"));
    stands(QStringLiteral("in the copy"));
    check(open("Beta", true) && array->path().isEmpty() && text("arrayStepField").isEmpty(), QStringLiteral("a project made after it starts with nothing"));
    check(open("Alpha", false), QStringLiteral("back to the first"));
    stands(QStringLiteral("back in the first"));
    check(close(), QStringLiteral("closed"));

    // A project file and a layout from before there was this tab: opened without a word,
    // and the tab has a place beside the Plot when it is asked for.
    const auto json = [](const QString& path) {
        QFile in(path);
        return in.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.readAll()).object() : QJsonObject();
    };
    const auto keep = [](const QString& path, const QJsonObject& object) {
        QFile out(path);
        return out.open(QIODevice::WriteOnly) && out.write(QJsonDocument(object).toJson(QJsonDocument::Compact)) > 0;
    };
    auto older = json(file("Alpha"));
    auto state = older.value(QStringLiteral("state")).toObject();
    const bool had = state.contains(QStringLiteral("arrays"));
    state.remove(QStringLiteral("arrays"));
    older.insert(QStringLiteral("state"), state);
    const auto layoutPath = QDir(folder).filePath(QStringLiteral("Alpha/.telemetry/layout.json"));
    auto layout = json(layoutPath);
    const auto without = [](const QJsonArray& all) {
        QJsonArray left;
        for (const auto& each : all)
            if ((each.isString() ? each.toString() : each.toObject().value(QStringLiteral("uniqueName")).toString()) != QStringLiteral("telemetry.arrays"))
                left.append(each);
        return left;
    };
    // The tab was open when it was saved: out of its group too, the Plot in front.
    const int named_before = int(layout.value(QStringLiteral("allDockWidgets")).toArray().size());
    for (const auto& key : {QStringLiteral("allDockWidgets"), QStringLiteral("closedDockWidgets")})
        layout.insert(key, without(layout.value(key).toArray()));
    auto windows = layout.value(QStringLiteral("mainWindows")).toArray();
    auto host = windows.first().toObject();
    auto splitter = host.value(QStringLiteral("multiSplitterLayout")).toObject();
    auto frames = splitter.value(QStringLiteral("frames")).toObject();
    for (auto it = frames.begin(); it != frames.end(); ++it) {
        auto frame = it.value().toObject();
        frame.insert(QStringLiteral("dockWidgets"), without(frame.value(QStringLiteral("dockWidgets")).toArray()));
        frame.insert(QStringLiteral("currentTabIndex"), 0);
        it.value() = frame;
    }
    splitter.insert(QStringLiteral("frames"), frames);
    host.insert(QStringLiteral("multiSplitterLayout"), splitter);
    windows.replace(0, host);
    layout.insert(QStringLiteral("mainWindows"), windows);
    check(had && named_before == int(layout.value(QStringLiteral("allDockWidgets")).toArray().size()) + 1 && keep(file("Alpha"), older) && keep(layoutPath, layout),
          QStringLiteral("the project's file and its layout are made as 1.2 had them"));
    check(open("Alpha", false) && !arrays->isOpen() && array->path().isEmpty(), QStringLiteral("it opens: the tab closed, no array chosen"));
    auto* problem = root->findChild<QObject*>(QStringLiteral("projectErrorDialog"));
    check(problem && !problem->property("visible").toBool() && app.workspaceState().error().isEmpty(), QStringLiteral("and nothing is said to be wrong"));
    call(root, "showArray", {wave});
    check(await([&] { return array->available(); }) && beside(), QStringLiteral("asked for, the tab opens beside the Plot (floating %1)").arg(arrays->isFloating()));
    arrays->close();
    call(root, "showPanelByName", {QStringLiteral("arrays")});
    settle(200);
    check(beside(), QStringLiteral("and from the View menu too"));

    // Alone and narrow.
    arrays->setFloating(true);
    settle(200);
    if (auto* own = panel->window(); own && own != &window) {
        own->resize(360, 420);
        settle(300);
        shot(own, "narrow");
        const auto edge = panel->mapRectToScene(QRectF(0, 0, panel->width(), panel->height()));
        check(panel->width() > 300 && edge.right() <= own->width() + 1, QStringLiteral("alone in a window of 360 px it is whole"));
    } else
        check(false, QStringLiteral("it floats in a window of its own"));
    arrays->setFloating(false);

    // The device gone: the last picture stays, and says so.
    QMetaObject::invokeMethod(controller, "connectOrDisconnect");
    check(await([&] { return !app.connection().ready(); }) && await([&] { return panel->property("problem").toString() == QStringLiteral("No device is connected."); }),
          QStringLiteral("without the device it says so"));
    check(close(), QStringLiteral("the project is closed"));
    std::printf("arrays: %u failed\n", failed);
    return failed == 0;
}
