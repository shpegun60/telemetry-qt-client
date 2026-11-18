// Existing docks change placement while the existing connection and files live. MIT.
#include "Perspectives.hpp"
#include "App.hpp"
#include "WorkspaceState.hpp"
#include "NativeWarnings.hpp"
#include <kddockwidgets/core/DockWidget.h>
#include <kddockwidgets/core/MainWindow.h>
#include <kddockwidgets/qtquick/views/DockWidget.h>
#include <QtCore/QHash>
#include <QtCore/QSet>
#include <Telemetry/UX/DynamicModels.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QThread>
#include <QtGui/QGuiApplication>
#include <QtGui/QKeyEvent>
#include <QtQml/QQmlExpression>
#include <QtQml/QQmlContext>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <cstdio>
#include <functional>

namespace {
void settle(int milliseconds = 100)
{
    QElapsedTimer time;
    time.start();
    while (time.elapsed() < milliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
}
bool await(const std::function<bool()>& done)
{
    QElapsedTimer time;
    time.start();
    while (!done() && time.elapsed() < 15000) settle(1);
    return done();
}
QVariant qml(QObject* object, const char* method, const QVariant& value = {}, const QVariant& second = {})
{
    QVariant result;
    if (second.isValid()) QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result),
        Q_ARG(QVariant, value), Q_ARG(QVariant, second));
    else if (value.isValid()) QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, value));
    else QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result));
    return result;
}
QObject* dock(QObject* root, const QString& name)
{
    for (auto* item : root->findChildren<QObject*>())
        if (item->property("uniqueName").toString() == name) return item;
    return nullptr;
}
bool opened(QObject* item) { return item && item->property("isOpen").toBool(); }
bool floating(QObject* item) { return item && item->property("isFloating").toBool(); }
QQuickItem* dockView(QObject* item)
{
    if (!item) return nullptr;
    auto* actual = item->property("dockWidget").value<QObject*>();
    return qobject_cast<QQuickItem*>(actual ? actual : item);
}
bool visible(QObject* item) { auto* view = dockView(item); return view && view->isVisible(); }
// Public vendor views expose their actual tab container; no d-pointer, child-name
// assumptions or private layout-JSON schema is needed to prove group identity.
const QStringList& dockNames()
{
    static const QStringList names{QStringLiteral("telemetry.tree"), QStringLiteral("telemetry.watch"),
        QStringLiteral("telemetry.plot"), QStringLiteral("telemetry.trend"), QStringLiteral("telemetry.endpoint"), QStringLiteral("telemetry.files"),
        QStringLiteral("telemetry.viewer"), QStringLiteral("telemetry.problems"), QStringLiteral("telemetry.transfers"),
        QStringLiteral("telemetry.log"), QStringLiteral("telemetry.batch"), QStringLiteral("telemetry.compare"),
        QStringLiteral("example.own")};
    return names;
}
KDDockWidgets::QtQuick::DockWidget* actualDock(QObject* item)
{
    return qobject_cast<KDDockWidgets::QtQuick::DockWidget*>(dockView(item));
}
QQuickItem* group(QObject* item)
{
    auto* actual = actualDock(item);
    return actual ? actual->groupVisualItem() : nullptr;
}
bool current(QObject* item)
{
    auto* actual = actualDock(item);
    return opened(item) && actual && actual->dockWidget()->isCurrentTab();
}
QRectF sceneRect(QQuickItem* item)
{
    return item ? item->mapRectToScene(QRectF(0, 0, item->width(), item->height())) : QRectF{};
}
QQuickItem* visibleItem(QQuickItem* item, const QString& name)
{
    if (!item || !item->isVisible()) return nullptr;
    if (item->objectName() == name) return item;
    for (auto* child : item->childItems())
        if (auto* found = visibleItem(child, name)) return found;
    return nullptr;
}
QRectF viewport(QObject* root)
{
    return sceneRect(qobject_cast<QQuickItem*>(dock(root, QStringLiteral("telemetry-qt-client"))));
}
bool sameGroup(QObject* first, QObject* second)
{
    return opened(first) && opened(second) && group(first) && group(first) == group(second);
}
bool insideViewport(QObject* root, QQuickWindow& host)
{
    const auto bounds = viewport(root).adjusted(-1, -1, 1, 1);
    if (bounds.isEmpty()) return false;
    QSet<QQuickItem*> visited;
    for (const auto& name : dockNames()) {
        auto* item = dock(root, name);
        auto* frame = group(item);
        if (!opened(item) || !frame || !frame->isVisible() || frame->window() != &host || visited.contains(frame)) continue;
        visited.insert(frame);
        if (sceneRect(frame).isEmpty() || !bounds.contains(sceneRect(frame))) return false;
    }
    return !visited.isEmpty();
}
bool advancedClosed(QObject* root)
{
    return !opened(dock(root, QStringLiteral("telemetry.batch"))) &&
        !opened(dock(root, QStringLiteral("telemetry.compare"))) && !opened(dock(root, QStringLiteral("example.own")));
}
bool measureGeometry(QObject* root)
{
    const auto left = sceneRect(group(dock(root, QStringLiteral("telemetry.tree"))));
    const auto centre = sceneRect(group(dock(root, QStringLiteral("telemetry.trend"))));
    const auto right = sceneRect(group(dock(root, QStringLiteral("telemetry.endpoint"))));
    const auto bottom = sceneRect(group(dock(root, QStringLiteral("telemetry.watch"))));
    const auto area = viewport(root);
    constexpr qreal tolerance = 3;
    return opened(dock(root, QStringLiteral("telemetry.tree"))) && opened(dock(root, QStringLiteral("telemetry.watch"))) &&
        opened(dock(root, QStringLiteral("telemetry.trend"))) && opened(dock(root, QStringLiteral("telemetry.endpoint"))) &&
        !left.isEmpty() && !centre.isEmpty() && !right.isEmpty() && !bottom.isEmpty() &&
        left.right() <= centre.left() && centre.right() <= right.left() &&
        centre.width() + tolerance >= 320 &&
        qAbs(left.top() - area.top()) <= tolerance && qAbs(left.bottom() - area.bottom()) <= tolerance &&
        qAbs(centre.top() - right.top()) <= tolerance && qAbs(centre.bottom() - right.bottom()) <= tolerance &&
        bottom.top() >= qMax(centre.bottom(), right.bottom()) &&
        qAbs(bottom.left() - centre.left()) <= tolerance && qAbs(bottom.right() - right.right()) <= tolerance &&
        qAbs(bottom.bottom() - area.bottom()) <= tolerance;
}
bool measureTabs(QObject* root)
{
    auto* tree = dock(root, QStringLiteral("telemetry.tree"));
    auto* trend = dock(root, QStringLiteral("telemetry.trend"));
    auto* watch = dock(root, QStringLiteral("telemetry.watch"));
    const QStringList names{QStringLiteral("telemetry.files"), QStringLiteral("telemetry.viewer"),
        QStringLiteral("telemetry.problems"), QStringLiteral("telemetry.transfers"), QStringLiteral("telemetry.log")};
    QHash<QString, bool> wasOpen;
    for (const auto& name : names) {
        auto* item = dock(root, name);
        wasOpen.insert(name, opened(item));
        if (!item || !QMetaObject::invokeMethod(item, "show")) return false;
    }
    QMetaObject::invokeMethod(tree, "setAsCurrentTab");
    QMetaObject::invokeMethod(trend, "setAsCurrentTab");
    QMetaObject::invokeMethod(watch, "setAsCurrentTab");
    settle();
    const bool matches = sameGroup(tree, dock(root, QStringLiteral("telemetry.files"))) &&
        sameGroup(trend, dock(root, QStringLiteral("telemetry.viewer"))) &&
        sameGroup(trend, dock(root, QStringLiteral("telemetry.plot"))) &&
        sameGroup(watch, dock(root, QStringLiteral("telemetry.problems"))) &&
        sameGroup(watch, dock(root, QStringLiteral("telemetry.transfers"))) &&
        sameGroup(watch, dock(root, QStringLiteral("telemetry.log"))) && group(tree) != group(trend) &&
        group(trend) != group(watch) && group(dock(root, QStringLiteral("telemetry.endpoint"))) != group(watch);
    for (const auto& name : names)
        if (!wasOpen.value(name)) QMetaObject::invokeMethod(dock(root, name), "close");
    settle();
    return matches;
}
bool filesGeometry(QObject* root)
{
    const auto left = sceneRect(group(dock(root, QStringLiteral("telemetry.files"))));
    const auto centre = sceneRect(group(dock(root, QStringLiteral("telemetry.viewer"))));
    const auto area = viewport(root);
    return opened(dock(root, QStringLiteral("telemetry.files"))) && opened(dock(root, QStringLiteral("telemetry.viewer"))) &&
        !left.isEmpty() && !centre.isEmpty() && left.right() <= centre.left() &&
        left.width() <= area.width() * 0.35 + 3 && centre.width() >= area.width() * 0.60 - 3 &&
        qAbs(left.top() - centre.top()) <= 3 && qAbs(left.bottom() - centre.bottom()) <= 3 &&
        !opened(dock(root, QStringLiteral("telemetry.tree"))) && !opened(dock(root, QStringLiteral("telemetry.watch"))) &&
        !opened(dock(root, QStringLiteral("telemetry.trend"))) && !opened(dock(root, QStringLiteral("telemetry.endpoint"))) &&
        !opened(dock(root, QStringLiteral("telemetry.problems"))) && !opened(dock(root, QStringLiteral("telemetry.transfers"))) &&
        !opened(dock(root, QStringLiteral("telemetry.log"))) && advancedClosed(root);
}
bool diagnoseGeometry(QObject* root)
{
    auto* watch = dock(root, QStringLiteral("telemetry.watch"));
    auto* problems = dock(root, QStringLiteral("telemetry.problems"));
    auto* log = dock(root, QStringLiteral("telemetry.log"));
    auto* diagnostic = opened(problems) ? problems : log;
    const auto left = sceneRect(group(dock(root, QStringLiteral("telemetry.tree"))));
    const auto centre = sceneRect(group(watch));
    const auto right = sceneRect(group(dock(root, QStringLiteral("telemetry.endpoint"))));
    const auto bottom = sceneRect(group(diagnostic));
    const auto area = viewport(root);
    return opened(dock(root, QStringLiteral("telemetry.tree"))) && opened(watch) &&
        opened(dock(root, QStringLiteral("telemetry.endpoint"))) && opened(diagnostic) &&
        !left.isEmpty() && !centre.isEmpty() && !right.isEmpty() && !bottom.isEmpty() &&
        group(watch) != group(diagnostic) && left.right() <= centre.left() && centre.right() <= right.left() &&
        qAbs(left.top() - centre.top()) <= 3 && qAbs(centre.top() - right.top()) <= 3 &&
        bottom.top() >= qMax(left.bottom(), qMax(centre.bottom(), right.bottom())) &&
        qAbs(bottom.left() - area.left()) <= 3 && qAbs(bottom.right() - area.right()) <= 3 &&
        qAbs(bottom.bottom() - area.bottom()) <= 3 && !opened(dock(root, QStringLiteral("telemetry.files"))) &&
        !opened(dock(root, QStringLiteral("telemetry.viewer"))) && !opened(dock(root, QStringLiteral("telemetry.trend"))) && advancedClosed(root);
}
QJsonArray rectangle(const QRectF& rect)
{
    return {rect.x(), rect.y(), rect.width(), rect.height()};
}
QJsonObject placementSnapshot(QObject* root)
{
    QJsonObject result;
    for (const auto& name : dockNames()) {
        auto* item = dock(root, name);
        QJsonObject placement{{QStringLiteral("open"), opened(item)}, {QStringLiteral("floating"), floating(item)}};
        if (opened(item)) {
            auto* frame = group(item);
            QStringList members;
            for (const auto& otherName : dockNames())
                if (sameGroup(item, dock(root, otherName))) members.push_back(otherName);
            members.sort();
            placement.insert(QStringLiteral("members"), QJsonArray::fromStringList(members));
            placement.insert(QStringLiteral("current"), current(item));
            placement.insert(QStringLiteral("rect"), rectangle(sceneRect(frame)));
            if (frame && frame->window()) placement.insert(QStringLiteral("window"), rectangle(frame->window()->geometry()));
        }
        result.insert(name, placement);
    }
    return result;
}
bool samePlacement(const QJsonObject& expected, const QJsonObject& actual)
{
    if (expected.isEmpty() || expected.keys() != actual.keys()) return false;
    for (const auto& name : expected.keys()) {
        auto old = expected.value(name).toObject();
        auto now = actual.value(name).toObject();
        for (const auto& dimension : {QStringLiteral("rect"), QStringLiteral("window")}) {
            const auto oldRect = old.take(dimension).toArray();
            const auto newRect = now.take(dimension).toArray();
            if (oldRect.size() != newRect.size()) return false;
            for (qsizetype i = 0; i < oldRect.size(); ++i)
                if (qAbs(oldRect[i].toDouble() - newRect[i].toDouble()) > 2) return false;
        }
        if (old != now) return false;
    }
    return true;
}
bool oldStylePlacement(QObject* root)
{
    const auto core = [&](const char* name) {
        auto* item = actualDock(dock(root, QString::fromLatin1(name)));
        return item ? item->dockWidget() : nullptr;
    };
    auto* tree = core("telemetry.tree");
    auto* watch = core("telemetry.watch");
    auto* trend = core("telemetry.trend");
    auto* details = core("telemetry.endpoint");
    auto* files = core("telemetry.files");
    auto* viewer = core("telemetry.viewer");
    // Layouts saved before LP-1 had no Plot: it stays closed in this one.
    auto* plot = core("telemetry.plot");
    auto* main = tree ? tree->mainWindow() : nullptr;
    if (!main || !watch || !trend || !details || !files || !viewer || !plot) return false;
    plot->close();
    main->addDockWidget(watch, KDDockWidgets::Location_OnRight, tree, KDDockWidgets::InitialOption(QSize(600, 600)));
    watch->addDockWidgetAsTab(viewer);
    main->addDockWidget(trend, KDDockWidgets::Location_OnRight, watch, KDDockWidgets::InitialOption(QSize(320, 400)));
    main->addDockWidget(details, KDDockWidgets::Location_OnBottom, trend, KDDockWidgets::InitialOption(QSize(320, 300)));
    main->addDockWidget(files, KDDockWidgets::Location_OnBottom, tree, KDDockWidgets::InitialOption(QSize(300, 300)));
    watch->setAsCurrentTab();
    settle();
    return sameGroup(dock(root, QStringLiteral("telemetry.watch")), dock(root, QStringLiteral("telemetry.viewer"))) &&
        !sameGroup(dock(root, QStringLiteral("telemetry.tree")), dock(root, QStringLiteral("telemetry.files")));
}
QModelIndex endpoint(QAbstractItemModel* model, const QString& name, const QModelIndex& parent = {})
{
    for (int row = 0; row < model->rowCount(parent); ++row) {
        const auto item = model->index(row, 0, parent);
        if (model->data(item, telemetry::ux::EndpointModel::IsEndpointRole).toBool() &&
            model->data(item, telemetry::ux::EndpointModel::NameRole).toString() == name) return item;
        if (auto found = endpoint(model, name, item); found.isValid()) return found;
    }
    return {};
}
QModelIndex gain(QAbstractItemModel* model)
{
    const auto parent = model->index(0, 0);
    if (model->canFetchMore(parent)) model->fetchMore(parent);
    for (int row = 0; row < model->rowCount(parent); ++row) {
        const auto item = model->index(row, 0, parent);
        if (model->data(item, telemetry::ux::ValueModel::NameRole).toString() == QStringLiteral("Gain")) return item;
    }
    return {};
}
bool put(const QString& path, const QByteArray& bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}
QByteArray read(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
bool shortcut(QQuickWindow& window, int key)
{
    window.requestActivate();
    if (!await([&] { return QGuiApplication::focusWindow() == &window; })) return false;
    window.contentItem()->forceActiveFocus();
    QKeyEvent press(QEvent::KeyPress, key, Qt::ControlModifier);
    QKeyEvent release(QEvent::KeyRelease, key, Qt::ControlModifier);
    QGuiApplication::sendEvent(&window, &press);
    QGuiApplication::sendEvent(&window, &release);
    settle();
    return true;
}
bool exclusiveMenus(QObject* root, const QString& current)
{
    for (const auto& key : {QStringLiteral("measure"), QStringLiteral("files"), QStringLiteral("diagnose")}) {
        auto* item = root->findChild<QObject*>(QStringLiteral("perspective_") + key);
        if (!item || item->property("checked").toBool() != (current == key)) return false;
    }
    return true;
}
} // namespace

bool runPerspectivesCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder,
                          const QString& settingsFile, const QString& screenshot)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool ok, const char* description) {
        ++checks;
        std::printf("perspectives %s: %s\n", ok ? "PASS" : "FAIL", description);
        if (!ok) ++failed;
        return ok;
    };
    auto& state = app.workspaceState();
    auto* root = app.root();
    auto* tree = dock(root, QStringLiteral("telemetry.tree"));
    auto* trend = dock(root, QStringLiteral("telemetry.trend"));
    auto* details = dock(root, QStringLiteral("telemetry.endpoint"));
    auto* viewer = dock(root, QStringLiteral("telemetry.viewer"));
    auto* files = dock(root, QStringLiteral("telemetry.files"));
    auto* problems = dock(root, QStringLiteral("telemetry.problems"));
    auto* log = dock(root, QStringLiteral("telemetry.log"));
    window.resize(1280, 720);
    if (!check(await([&] { return state.ready(); }) && state.currentKey() == QStringLiteral("measure") &&
               !state.restored() && exclusiveMenus(root, QStringLiteral("measure")),
               "the first run starts in Measure with one checked perspective")) return false;
    if (!check(tree && trend && details && viewer && files && problems && log,
               "all perspectives use the same existing dock objects")) return false;

    QHash<QString, QObject*> identities;
    for (const auto& name : dockNames()) identities.insert(name, dock(root, name));
    const auto sameObjects = [&] {
        if (identities.size() != 13) return false;
        for (auto i = identities.cbegin(); i != identities.cend(); ++i)
            if (!i.value() || dock(root, i.key()) != i.value()) return false;
        return true;
    };
    check(current(tree) && current(dock(root, QStringLiteral("telemetry.plot"))) && opened(trend) &&
          current(dock(root, QStringLiteral("telemetry.watch"))) && opened(files) && !opened(viewer) && advancedClosed(root),
          "fresh Measure selects Device tree, Plot and Watchlist without opening advanced panels");
    check(measureTabs(root) && measureGeometry(root) && sameObjects(),
          "Measure has Tree/Files and Trend/Viewer stacks plus exactly one Watchlist/diagnostics bottom group");
    for (const QSize requested : {QSize(1360, 860), QSize(1000, 640), QSize(1280, 720), QSize(1024, 640)}) {
        window.resize(requested);
        settle();
        std::printf("layout A requested=%dx%d actual=%dx%d minimum=%dx%d viewport=%gx%g\n",
            requested.width(), requested.height(), window.width(), window.height(), window.minimumWidth(), window.minimumHeight(),
            viewport(root).width(), viewport(root).height());
        check(window.width() >= requested.width() && window.width() >= window.minimumWidth() &&
              window.height() >= window.minimumHeight() && insideViewport(root, window) && measureGeometry(root),
              "normal and compact geometry fits the real source viewport or is honestly clamped to its minimum");
        if (requested.width() == 1360) {
            auto* treeView = visibleItem(window.contentItem(), QStringLiteral("endpointTree"));
            auto* lastHeader = visibleItem(window.contentItem(), QStringLiteral("endpointColumnHeader_3"));
            QQuickItem* detailsBody = nullptr;
            auto* detailsView = actualDock(details);
            auto* detailsGuest = detailsView ? detailsView->guestItem() : nullptr;
            if (detailsGuest) {
                // Details (EndpointPanel) is the guest's item with its progress
                // switch; its tables stack, so its own width is what counts.
                for (auto* item : detailsGuest->childItems())
                    if (item->isVisible() && item->property("progressShown").isValid()) detailsBody = item;
            }
            std::printf("default table widths Device=%g TreeViewport=%g TreeContent=%g Details=%g Available=%g Minimum=%g Trend=%g\n",
                sceneRect(group(tree)).width(), treeView ? treeView->width() : 0,
                treeView ? treeView->property("contentWidth").toDouble() : 0,
                sceneRect(group(details)).width(), detailsBody ? detailsBody->property("availableWidth").toDouble() : 0,
                360.0,
                sceneRect(group(trend)).width());
            // The tree shows its column headers only with rows (UX d7aba18);
            // before a device connects its width alone is checked.
            const bool noRows = treeView && treeView->property("rows").toInt() == 0;
            check(treeView && (lastHeader || noRows) && detailsBody &&
                  treeView->property("contentWidth").toDouble() <= treeView->width() + 1 &&
                  (!lastHeader || sceneRect(lastHeader).right() <= sceneRect(treeView).right() + 1) &&
                  detailsBody->property("availableWidth").toDouble() >= 360,
                  "fresh normal-width Measure shows all Device and Details columns without horizontal scrolling");
        }
    }
    const auto beforeCloseSize = window.size();
    const int threeColumnMinimum = window.minimumWidth();
    QMetaObject::invokeMethod(details, "close");
    settle();
    check(window.size() == beforeCloseSize && window.minimumWidth() < threeColumnMinimum && insideViewport(root, window),
          "closing Details relaxes the required minimum without shrinking the user's current window");
    QMetaObject::invokeMethod(details, "show");
    check(state.resetCurrent() && measureTabs(root) && measureGeometry(root) && sameObjects(),
          "Reset Measure restores the new topology using all thirteen existing dock objects");
    const auto filesFit = [&](const QSize& requested) {
        window.resize(requested);
        return await([&] { return filesGeometry(root) && insideViewport(root, window); });
    };
    check(state.switchTo(QStringLiteral("files")) && filesFit(QSize(1280, 720)) && filesFit(QSize(1024, 640)) &&
          state.resetCurrent() && filesFit(QSize(1024, 640)) && filesFit(QSize(1280, 720)) && sameObjects(),
          "fresh and reset Files keep Explorer narrow and Viewer large at normal and compact host sizes");
    check(state.switchTo(QStringLiteral("diagnose")) && await([&] { return diagnoseGeometry(root) && insideViewport(root, window); }) &&
          state.resetCurrent() && await([&] { return diagnoseGeometry(root) && insideViewport(root, window); }) && sameObjects(),
          "fresh and reset Diagnose put Watchlist above one full-width diagnostic bottom group");
    check(state.switchTo(QStringLiteral("measure")) && state.resetCurrent() && measureTabs(root) && sameObjects(),
          "return to the new Measure default before the existing lifecycle checks");
    window.resize(1280, 720);
    settle();

    // A real session, a local file with unsaved edits and an endpoint draft.
    auto* controller = root->findChild<QObject*>(QStringLiteral("connectionController"));
    qml(controller, "select", QStringLiteral("emulated"), QVariantMap{});
    qml(controller, "connectSelected");
    auto* method = app.method(QStringLiteral("emulated"));
    auto* peer = method ? method->property("device").value<QObject*>() : nullptr;
    if (!check(peer && await([&] { return app.connection().ready() && !app.connection().busy() &&
               app.connection().identityState() != telemetry::integration::qt::ConnectionSession::IdentityState::Reading &&
               !app.deviceFiles().loading(); }), "the disposable device connects and finishes background discovery")) return false;
    auto& provider = app.device();
    const auto counter = endpoint(provider.endpoints(), QStringLiteral("Counter"));
    const auto added = provider.addWatchMany({QVariant::fromValue(counter)});
    if (!check(added.value(QStringLiteral("added")).toInt() == 1 &&
               provider.selectEndpoint(endpoint(provider.endpoints(), QStringLiteral("Config"))) && provider.refresh() &&
               await([&] { return !provider.busy(); }), "one watch and the Config value are available")) return false;
    provider.setAllowMutations(true);
    if (!check(provider.beginEdit() && provider.setScalarText(gain(provider.values()), QStringLiteral("4.25")),
               "a Field draft is deliberately left unapplied")) return false;
    const auto path = folder + QStringLiteral("/perspective-note.txt");
    if (!check(put(path, QByteArray("alpha\nbeta\n")) && qml(root, "openLocalFile", path).toInt() >= 0,
               "a local file opens through the existing Viewer")) return false;
    auto* content = app.openFiles().contentFor(path);
    if (!check(content && await([&] { return content->loaded(); }), "the local file finishes loading")) return false;
    content->setEditing(true);
    if (!check(content->overwrite(0, QByteArray("X")) && content->modified(), "the open file has unsaved edits")) return false;
    auto* sessionIdentity = &app.connection();
    auto* providerIdentity = &provider;
    const auto untouched = [&] {
        return &app.connection() == sessionIdentity && &app.device() == providerIdentity && app.connection().ready() &&
            app.openFiles().count() == 1 && app.openFiles().contentFor(path) == content && content->modified() &&
            read(path) == QByteArray("alpha\nbeta\n") && provider.watchCount() == 1;
    };
    const auto requests = peer->property("requests").toULongLong();
    check(oldStylePlacement(root), "create an old-style user layout with central Watchlist/Viewer and Files below the tree");
    tree->setProperty("isFloating", true);
    QMetaObject::invokeMethod(trend, "close");
    settle();
    // Programmatic moves can leave a transient splitter extent larger than
    // the host. Prepare an actually valid user layout before testing restore;
    // the native resize round-trip must converge, not change the comparator.
    if (!insideViewport(root, window)) {
        const auto original = window.geometry();
        window.resize(original.width() + 1, original.height());
        const bool expanded = await([&] {
            return window.width() == original.width() + 1 && insideViewport(root, window);
        });
        window.setGeometry(original);
        if (!check(expanded && await([&] {
                return window.geometry() == original && insideViewport(root, window);
            }), "the old-style fixture fits the original host before its exact placement is captured"))
            return false;
    }
    const auto hostGeometry = window.geometry();
    const auto oldUserPlacement = placementSnapshot(root);
    int transitions = 0;
    QString last = state.currentKey();
    const auto changed = QObject::connect(&state, &telemetry_client::WorkspaceState::stateChanged, &window, [&] {
        if (state.currentKey() != last) { last = state.currentKey(); ++transitions; }
    });
    const bool filesShortcut = shortcut(window, Qt::Key_2);
    check(filesShortcut && state.currentKey() == QStringLiteral("files") && transitions == 1 && exclusiveMenus(root, QStringLiteral("files")),
          "Ctrl+2 switches once and checks only Files");
    check(opened(files) && opened(viewer) && !opened(tree) && !opened(trend) && !opened(details),
          "Files gives the explorer and Viewer the workspace");
    check(untouched() && provider.editing() && provider.values()->data(gain(provider.values()), telemetry::ux::ValueModel::ValueRole).toString() == QStringLiteral("4.25") &&
          peer->property("requests").toULongLong() == requests && window.geometry() == hostGeometry,
          "switching preserves the session, watch, Field draft, unsaved file, window and sends no request");
    viewer->setProperty("isFloating", true);
    settle();
    auto* floatingViewer = dockView(viewer);
    const bool diagnoseShortcut = floatingViewer && floatingViewer->window() &&
        shortcut(*floatingViewer->window(), Qt::Key_3);
    std::printf("perspectives Diagnose: focusedShortcut=%d key=%s transitions=%d menus=%d LogOpen=%d LogVisible=%d ProblemsOpen=%d ProblemsVisible=%d\n",
        diagnoseShortcut, qPrintable(state.currentKey()), transitions, exclusiveMenus(root, QStringLiteral("diagnose")),
        opened(log), visible(log), opened(problems), visible(problems));
    check(diagnoseShortcut && state.currentKey() == QStringLiteral("diagnose") && transitions == 2 && exclusiveMenus(root, QStringLiteral("diagnose")) &&
          visible(log) && !visible(problems), "Ctrl+3 from a floating dock selects Diagnose once with Log when no problem exists");
    details->setProperty("isFloating", true);
    settle();
    const bool measureShortcut = shortcut(window, Qt::Key_1);
    check(measureShortcut && state.currentKey() == QStringLiteral("measure") && transitions == 3 && floating(tree) && !opened(trend) &&
          exclusiveMenus(root, QStringLiteral("measure")), "Ctrl+1 restores Measure's own floating and closed panels");
    const auto restoredUserPlacement = placementSnapshot(root);
    if (!samePlacement(oldUserPlacement, restoredUserPlacement)) {
        std::printf("Perspective expected placement: %s\n", QJsonDocument(oldUserPlacement).toJson(QJsonDocument::Compact).constData());
        std::printf("Perspective actual placement: %s\n", QJsonDocument(restoredUserPlacement).toJson(QJsonDocument::Compact).constData());
    }
    check(samePlacement(oldUserPlacement, restoredUserPlacement) && sameObjects(),
          "a valid old-style saved arrangement restores its groups, current tabs, rectangles and floating window unchanged");
    check(state.resetCurrent() && !floating(tree) && opened(trend) && untouched() && measureTabs(root) && measureGeometry(root) && sameObjects(),
          "Reset restores only the current perspective and leaves data intact");
    check(state.switchTo(QStringLiteral("files")) && floating(viewer) && state.switchTo(QStringLiteral("diagnose")) && floating(details),
          "resetting Measure does not replace Files or Diagnose arrangements");
    check(state.switchTo(QStringLiteral("files")) && untouched(), "returning to Files retains the same unsaved file and provider");
    const auto beforeUnknown = window.geometry();
    check(!state.switchTo(QStringLiteral("unknown")) && state.currentKey() == QStringLiteral("files") &&
          window.geometry() == beforeUnknown && floating(viewer), "an unknown perspective leaves current placement unchanged");

    // An existing accepted read must finish once across a synchronous switch.
    provider.cancelEdit();
    const auto beforeRead = peer->property("requests").toULongLong();
    int reads = 0;
    const auto completion = QObject::connect(&provider, &telemetry::ux::DynamicConfiguratorProvider::readFinished,
                                             &window, [&](bool) { ++reads; });
    const bool submitted = provider.refresh() && provider.busy();
    const bool switched = state.switchTo(QStringLiteral("measure"));
    check(submitted && switched && untouched() && await([&] { return !provider.busy(); }) && reads == 1 &&
          peer->property("requests").toULongLong() == beforeRead + 1,
          "a pending read survives the switch and completes once without extra I/O");
    QObject::disconnect(completion);
    state.switchTo(QStringLiteral("files"));
    settle();

    // Deterministic refusal: a directory cannot be atomically replaced by a file.
    const auto saved = state.savedPath(QStringLiteral("files"));
    const auto previous = read(saved);
    const auto geometryBeforeFailure = window.geometry();
    const int beforeFailureLog = app.eventLog().count();
    if (problems) QMetaObject::invokeMethod(problems, "close");
    if (log) QMetaObject::invokeMethod(log, "close");
    const bool blocked = !previous.isEmpty() && QFile::remove(saved) && QDir().mkdir(saved);
    auto* diagnoseMenu = root->findChild<QObject*>(QStringLiteral("perspective_diagnose"));
    const bool dispatched = blocked && diagnoseMenu && QMetaObject::invokeMethod(diagnoseMenu, "click");
    const bool refused = dispatched && !state.error().isEmpty();
    auto* status = root->findChild<QObject*>(QStringLiteral("statusProblems"));
    check(refused && state.currentKey() == QStringLiteral("files") && window.geometry() == geometryBeforeFailure && floating(viewer) &&
          app.problems().has(QStringLiteral("workspace.layout")) && app.problems().warningCount() == 1 &&
          app.problems().errorCount() == 0 && status && status->property("warnings").toInt() == 1 &&
          !opened(problems) && !opened(log) && app.eventLog().count() == beforeFailureLog + 1 &&
          exclusiveMenus(root, QStringLiteral("files")),
          "a refused save keeps placement and raises one discoverable warning without opening a panel");
    check(!state.switchTo(QStringLiteral("diagnose")) && app.eventLog().count() == beforeFailureLog + 1,
          "the same current layout problem does not duplicate Log history");
    qml(root, "goToProblem", QStringLiteral("workspace.layout"));
    settle();
    check(visible(log), "explicitly following the layout problem opens its Log history");
    if (log) QMetaObject::invokeMethod(log, "close");
    const bool repaired = blocked && QDir().rmdir(saved) && put(saved, previous);
    check(repaired && state.save() && !app.problems().has(QStringLiteral("workspace.layout")) &&
          app.eventLog().count() == beforeFailureLog + 2, "a successful save resolves the warning with one resolution event");
    const auto target = state.savedPath(QStringLiteral("diagnose"));
    const auto targetBytes = read(target);
    // A saved target that cannot be read opens its default arrangement with a
    // warning, as at start; leaving it keeps that default as the saved one.
    for (const auto& broken : {QByteArray(), QByteArray("{ not json"), QByteArray("{\"serializationVersion\":3}")}) {
        const bool corrupted = put(target, broken);
        check(corrupted && state.switchTo(QStringLiteral("diagnose")) && state.currentKey() == QStringLiteral("diagnose") &&
              app.problems().has(QStringLiteral("workspace.layout")) && untouched(),
              broken.isEmpty() ? "an empty target layout opens its default with a warning, the live data untouched"
                               : "an invalid target layout opens its default with a warning, the live data untouched");
        check(state.switchTo(QStringLiteral("files")) && state.currentKey() == QStringLiteral("files") &&
              floating(viewer) && untouched(), "the previous arrangement comes back as it was left");
    }
    auto nativeRefusal = QJsonDocument::fromJson(targetBytes).object();
    auto mainWindows = nativeRefusal.value(QStringLiteral("mainWindows")).toArray();
    auto main = mainWindows.first().toObject();
    main.insert(QStringLiteral("options"), main.value(QStringLiteral("options")).toInt() ^ 1);
    mainWindows[0] = main;
    nativeRefusal.insert(QStringLiteral("mainWindows"), mainWindows);
    bool refusedNativeLayout = false;
    unsigned nativeRefusalWarnings = 0;
    {
        telemetry_client::checks::ExpectedNativeWarningScope expected(
            QStringLiteral("Refusing to restore MainWindow with different options ; expected={}, has={} 1 0"));
        refusedNativeLayout = put(target, QJsonDocument(nativeRefusal).toJson()) &&
            state.switchTo(QStringLiteral("diagnose"));
        nativeRefusalWarnings = expected.count();
    }
    check(refusedNativeLayout && nativeRefusalWarnings == 1 &&
          state.currentKey() == QStringLiteral("diagnose") && exclusiveMenus(root, QStringLiteral("diagnose")) &&
          app.problems().has(QStringLiteral("workspace.layout")) && untouched(),
          "one expected native refusal opens the default arrangement with a warning, the live data untouched");
    check(state.switchTo(QStringLiteral("files")) && state.currentKey() == QStringLiteral("files") && floating(viewer) &&
          untouched(), "the arrangement left for the refusal comes back as it was");
    check(!targetBytes.isEmpty() && put(target, targetBytes) && state.switchTo(QStringLiteral("diagnose")) &&
          !app.problems().has(QStringLiteral("workspace.layout")), "repairing the target allows an explicit switch and clears its problem");

    state.switchTo(QStringLiteral("files"));
    settle();
    const auto settingsBytes = read(settingsFile);
    const auto beforeSettings = window.geometry();
    const auto settingsBlocked = !settingsBytes.isEmpty() && QFile::remove(settingsFile) && QDir().mkdir(settingsFile);
    check(settingsBlocked && !state.switchTo(QStringLiteral("diagnose")) && state.currentKey() == QStringLiteral("files") &&
          exclusiveMenus(root, QStringLiteral("files")) && window.geometry() == beforeSettings && floating(viewer) && untouched(),
          "failure to keep the selected perspective in settings rolls the dock arrangement back");
    check(settingsBlocked && QDir().rmdir(settingsFile) && put(settingsFile, settingsBytes) && state.save() &&
          !app.problems().has(QStringLiteral("workspace.layout")), "repairing isolated settings permits a deliberate save");

    bool attempted = false, reentered = false;
    auto* guardedView = dockView(viewer);
    const auto reentry = QObject::connect(guardedView, &QQuickItem::visibleChanged, &window, [&] {
        if (!attempted && !guardedView->isVisible()) {
            attempted = true;
            reentered = state.switchTo(QStringLiteral("measure"));
        }
    });
    const bool diagnosticSwitch = state.switchTo(QStringLiteral("diagnose"));
    QObject::disconnect(reentry);
    check(diagnosticSwitch && attempted && !reentered && state.currentKey() == QStringLiteral("diagnose"),
          "a dock publication cannot reenter a perspective switch in progress");
    app.problems().raise(QStringLiteral("test.perspective"), telemetry::ux::Severity::Warning,
                         QStringLiteral("Checks"), QStringLiteral("Inspect this current problem"));
    qml(root, "resetLayout");
    settle();
    check(visible(problems) && !visible(log), "reset Diagnose shows current problems when there are any");
    qml(root, "showPanelByName", QStringLiteral("log"));
    app.problems().raise(QStringLiteral("test.another"), telemetry::ux::Severity::Warning,
                         QStringLiteral("Checks"), QStringLiteral("A later problem must not steal the tab"));
    settle();
    check(visible(log) && !visible(problems), "later problems do not steal an explicitly selected Log tab");
    app.problems().resolve(QStringLiteral("test.perspective"));
    app.problems().resolve(QStringLiteral("test.another"));

    if (!screenshot.isEmpty()) {
        const QFileInfo file(screenshot);
        for (const auto& key : {QStringLiteral("measure"), QStringLiteral("files"), QStringLiteral("diagnose")}) {
            state.switchTo(key);
            state.resetCurrent();
            settle();
            const auto correctGeometry = [&] {
                return key == QStringLiteral("files") ? filesGeometry(root)
                     : key == QStringLiteral("measure") ? measureGeometry(root) : diagnoseGeometry(root);
            };
            check(correctGeometry() && window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QLatin1Char('-') + key + QStringLiteral(".png"))),
                  "capture the actual native perspective");
            window.resize(1024, 640);
            settle();
            bool inside = window.width() >= window.minimumWidth();
            for (const auto& name : {QStringLiteral("telemetry.tree"), QStringLiteral("telemetry.watch"), QStringLiteral("telemetry.plot"), QStringLiteral("telemetry.trend"),
                                    QStringLiteral("telemetry.endpoint"), QStringLiteral("telemetry.files"), QStringLiteral("telemetry.viewer"),
                                    QStringLiteral("telemetry.problems"), QStringLiteral("telemetry.transfers"), QStringLiteral("telemetry.log")}) {
                auto* view = dockView(dock(root, name));
                if (!view || !view->isVisible() || view->window() != &window) continue;
                const auto rect = view->mapRectToScene(QRectF(0, 0, view->width(), view->height()));
                inside = inside && rect.left() >= 0 && rect.top() >= 0 && rect.right() <= window.width() + 1 && rect.bottom() <= window.height() + 1;
            }
            check(inside && correctGeometry() && window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QLatin1Char('-') + key + QStringLiteral("-compact.png"))),
                  "capture the compact perspective with visible docks inside the host minimum");
            window.resize(1280, 720);
            settle();
        }
    }
    state.switchTo(QStringLiteral("files"));
    qml(root, "showPanelByName", QStringLiteral("viewer"));
    viewer->setProperty("isFloating", true);
    settle();
    window.resize(1180, 680);
    settle();
    check(state.save() && state.currentKey() == QStringLiteral("files") && floating(viewer) && sameObjects() &&
          put(state.savedPath(QStringLiteral("files")) + QStringLiteral(".checks-snapshot.json"),
              QJsonDocument(placementSnapshot(root)).toJson()),
          "save the selected Files perspective and exact public placement snapshot for the separate restart process");
    QObject::disconnect(changed);
    app.connection().disconnect();
    std::printf("perspectives: %u checks, %u failed\n", checks, failed);
    return failed == 0;
}

bool expectPerspective(telemetry_client::App& app, QQuickWindow& window, const QString& key, bool fallback)
{
    auto& state = app.workspaceState();
    const bool ready = await([&] { return state.ready(); });
    settle();
    const bool restored = fallback ? !state.restored() : state.restored();
    const bool placement = fallback ? opened(dock(app.root(), QStringLiteral("telemetry.files"))) &&
        opened(dock(app.root(), QStringLiteral("telemetry.viewer"))) && !floating(dock(app.root(), QStringLiteral("telemetry.viewer"))) :
        floating(dock(app.root(), QStringLiteral("telemetry.viewer"))) && window.size() == QSize(1180, 680);
    const bool warning = !fallback || (app.problems().has(QStringLiteral("workspace.layout")) &&
        app.problems().warningCount() == 1 && !opened(dock(app.root(), QStringLiteral("telemetry.problems"))) &&
        !opened(dock(app.root(), QStringLiteral("telemetry.log"))));
    const bool savedPlacement = fallback || samePlacement(QJsonDocument::fromJson(
        read(state.savedPath(key) + QStringLiteral(".checks-snapshot.json"))).object(), placementSnapshot(app.root()));
    const bool ok = ready && restored && placement && savedPlacement && warning && state.currentKey() == key && exclusiveMenus(app.root(), key) &&
        !app.connection().ready() && !app.connection().connecting();
    std::printf("perspective restart: key=%s restored=%d viewerFloating=%d size=%dx%d passed=%d\n",
        qPrintable(state.currentKey()), state.restored(), floating(dock(app.root(), QStringLiteral("telemetry.viewer"))),
        window.width(), window.height(), ok);
    return ok;
}
