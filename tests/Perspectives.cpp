// Existing docks change placement while the existing connection and files live. MIT.
#include "Perspectives.hpp"
#include "App.hpp"
#include "WorkspaceState.hpp"
#include "NativeWarnings.hpp"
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
    const auto hostGeometry = window.geometry();
    tree->setProperty("isFloating", true);
    QMetaObject::invokeMethod(trend, "close");
    settle();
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
    check(state.resetCurrent() && !floating(tree) && opened(trend) && untouched(),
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
    for (const auto& broken : {QByteArray(), QByteArray("{ not json"), QByteArray("{\"serializationVersion\":3}")}) {
        const bool corrupted = put(target, broken);
        check(corrupted && !state.switchTo(QStringLiteral("diagnose")) && state.currentKey() == QStringLiteral("files") &&
              window.geometry() == geometryBeforeFailure && floating(viewer) && untouched(),
              broken.isEmpty() ? "an empty target layout is refused without losing current data or placement"
                               : "an invalid target layout is refused without losing current data or placement");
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
            !state.switchTo(QStringLiteral("diagnose"));
        nativeRefusalWarnings = expected.count();
    }
    check(refusedNativeLayout && nativeRefusalWarnings == 1 &&
          state.currentKey() == QStringLiteral("files") && exclusiveMenus(root, QStringLiteral("files")) &&
          window.geometry() == geometryBeforeFailure && floating(viewer) && untouched(),
          "one expected native refusal after dock teardown rolls the previous arrangement and its live data back");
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
            check(window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QLatin1Char('-') + key + QStringLiteral(".png"))),
                  "capture the actual native perspective");
            window.resize(1024, 640);
            settle();
            bool inside = window.width() >= window.minimumWidth();
            for (const auto& name : {QStringLiteral("telemetry.tree"), QStringLiteral("telemetry.watch"), QStringLiteral("telemetry.trend"),
                                    QStringLiteral("telemetry.endpoint"), QStringLiteral("telemetry.files"), QStringLiteral("telemetry.viewer"),
                                    QStringLiteral("telemetry.problems"), QStringLiteral("telemetry.transfers"), QStringLiteral("telemetry.log")}) {
                auto* view = dockView(dock(root, name));
                if (!view || !view->isVisible() || view->window() != &window) continue;
                const auto rect = view->mapRectToScene(QRectF(0, 0, view->width(), view->height()));
                inside = inside && rect.left() >= 0 && rect.top() >= 0 && rect.right() <= window.width() + 1 && rect.bottom() <= window.height() + 1;
            }
            check(inside && window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QLatin1Char('-') + key + QStringLiteral("-compact.png"))),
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
    check(state.save() && state.currentKey() == QStringLiteral("files") && floating(viewer),
          "save the selected Files perspective for the separate restart process");
    QObject::disconnect(changed);
    app.connection().disconnect();
    std::printf("perspectives: %u checks, %u failed\n", checks, failed);
    return failed == 0;
}

bool expectPerspective(telemetry_client::App& app, QQuickWindow& window, const QString& key, bool fallback)
{
    auto& state = app.workspaceState();
    const bool ready = await([&] { return state.ready(); });
    const bool restored = fallback ? !state.restored() : state.restored();
    const bool placement = fallback ? opened(dock(app.root(), QStringLiteral("telemetry.files"))) &&
        opened(dock(app.root(), QStringLiteral("telemetry.viewer"))) && !floating(dock(app.root(), QStringLiteral("telemetry.viewer"))) :
        floating(dock(app.root(), QStringLiteral("telemetry.viewer"))) && window.size() == QSize(1180, 680);
    const bool warning = !fallback || (app.problems().has(QStringLiteral("workspace.layout")) &&
        app.problems().warningCount() == 1 && !opened(dock(app.root(), QStringLiteral("telemetry.problems"))) &&
        !opened(dock(app.root(), QStringLiteral("telemetry.log"))));
    const bool ok = ready && restored && placement && warning && state.currentKey() == key && exclusiveMenus(app.root(), key) &&
        !app.connection().ready() && !app.connection().connecting();
    std::printf("perspective restart: key=%s restored=%d viewerFloating=%d size=%dx%d passed=%d\n",
        qPrintable(state.currentKey()), state.restored(), floating(dock(app.root(), QStringLiteral("telemetry.viewer"))),
        window.width(), window.height(), ok);
    return ok;
}
