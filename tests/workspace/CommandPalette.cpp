// Search and invoke the existing host commands through the real keyboard. MIT.
#include "CommandPalette.hpp"
#include <Telemetry/UX/UndoHistory.hpp>
#include "App.hpp"
#include <Telemetry/UX/DynamicModels.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QDir>
#include <QtCore/QMetaMethod>
#include <QtCore/QPointer>
#include <QtCore/QThread>
#include <QtCore/qscopeguard.h>
#include <QtGui/QGuiApplication>
#include <QtGui/QKeyEvent>
#include <QtGui/QKeySequence>
#include <QtGui/QMouseEvent>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QSignalSpy>
#include <cstdio>
#include <functional>

namespace {
void settle(int milliseconds = 60)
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
QQuickItem* find(QQuickItem* item, const QString& name)
{
    if (!item || !item->isVisible()) return nullptr;
    if (item->objectName() == name) return item;
    for (auto* child : item->childItems())
        if (auto* found = find(child, name)) return found;
    return nullptr;
}
QQuickItem* item(const QString& name)
{
    for (auto* window : QGuiApplication::allWindows())
        if (auto* quick = qobject_cast<QQuickWindow*>(window))
            if (auto* found = find(quick->contentItem(), name)) return found;
    return nullptr;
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
QVariant expression(QObject* object, const QString& source)
{
    QQmlExpression code(qmlContext(object), object, source);
    return code.evaluate();
}
// A key reaches shortcuts, and a popup's focus survives, only while the window
// is the active one. The desktop now and then takes the activation away from
// the test window for a while (measured: isActive() false, no active focus
// item, then back); activating it again restores the focus item it had.
void keepActive(QQuickWindow& window)
{
    if (QGuiApplication::focusWindow() == &window) return;
    window.requestActivate();
    await([&] { return QGuiApplication::focusWindow() == &window; });
}
void key(QQuickWindow& window, int code, Qt::KeyboardModifiers modifiers = Qt::NoModifier,
         const QString& text = {})
{
    keepActive(window);
    QKeyEvent press(QEvent::KeyPress, code, modifiers, text);
    QKeyEvent release(QEvent::KeyRelease, code, modifiers, text);
    QGuiApplication::sendEvent(&window, &press);
    QGuiApplication::sendEvent(&window, &release);
    settle();
}
bool focus(QQuickWindow& window)
{
    window.requestActivate();
    if (!await([&] { return QGuiApplication::focusWindow() == &window; })) return false;
    window.contentItem()->forceActiveFocus();
    settle();
    return true;
}
bool click(QQuickItem* target)
{
    if (!target || !target->window() || !target->isVisible() || target->width() <= 0 || target->height() <= 0) return false;
    auto* window = target->window();
    const auto scene = target->mapToScene(QPointF(target->width() / 2, target->height() / 2));
    const auto global = window->mapToGlobal(scene);
    QMouseEvent press(QEvent::MouseButtonPress, scene, scene, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease, scene, scene, global, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QGuiApplication::sendEvent(window, &press);
    QGuiApplication::sendEvent(window, &release);
    settle();
    return true;
}
QObject* dock(QObject* root, const QString& name)
{
    for (auto* candidate : root->findChildren<QObject*>())
        if (candidate->property("uniqueName").toString() == name) return candidate;
    return nullptr;
}
QQuickItem* dockView(QObject* object)
{
    const auto actual = object ? object->property("dockWidget").value<QObject*>() : nullptr;
    return qobject_cast<QQuickItem*>(actual ? actual : object);
}
QModelIndex endpoint(QAbstractItemModel* model, const QString& name, const QModelIndex& parent = {})
{
    for (int row = 0; row < model->rowCount(parent); ++row) {
        const auto index = model->index(row, 0, parent);
        if (model->data(index, telemetry::ux::EndpointModel::IsEndpointRole).toBool() &&
            model->data(index, telemetry::ux::EndpointModel::NameRole).toString() == name) return index;
        if (const auto found = endpoint(model, name, index); found.isValid()) return found;
    }
    return {};
}
} // namespace

bool runCommandPaletteCheck(telemetry_client::App& app, QQuickWindow& window, const QString& screenshot)
{
    unsigned checks = 0, failures = 0;
    const auto check = [&](bool result, const char* description) {
        ++checks;
        if (!result) ++failures;
        std::printf("palette %s: %s\n", result ? "PASS" : "FAIL", description);
        std::fflush(stdout);
        return result;
    };
    auto* root = app.root();
    auto* palette = root->findChild<QObject*>(QStringLiteral("commandPalette"));
    if (!check(palette && await([&] { return app.workspaceState().ready(); }),
               "one palette uses the initialized host workspace")) return false;
    const auto opened = [&] { return palette->property("opened").toBool(); };
    const auto search = [&] { return item(QStringLiteral("commandPaletteSearch")); };
    const auto resultCount = [&] { return palette->property("resultCount").toInt(); };
    const auto send = [&](int code, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        auto* edit = search();
        if (!edit || !edit->window()) return false;
        key(*edit->window(), code, modifiers);
        return true;
    };
    const auto open = [&](QQuickWindow& origin) {
        if (!focus(origin)) return false;
        key(origin, Qt::Key_P, Qt::ControlModifier | Qt::ShiftModifier);
        return await([&] { return opened() && search() && search()->hasActiveFocus(); });
    };
    const auto query = [&](const QString& value) {
        auto* edit = search();
        if (!edit || !edit->window()) return false;
        edit->forceActiveFocus();
        auto* host = edit->window();
        key(*host, Qt::Key_A, Qt::ControlModifier);
        key(*host, Qt::Key_Backspace);
        for (const auto character : value) key(*host, 0, Qt::NoModifier, QString(character));
        // The selection follows the filter a turn later (Qt.callLater): an Enter
        // or arrow sent before that acts on the previous filter's selection.
        return await([&] { return palette->property("query").toString() == value; }) &&
               await([&] {
                   return expression(palette, QStringLiteral(
                       "currentIndex === (currentKey === '' ? -1 : filteredEntries.findIndex(e => e.key === currentKey))"
                       " && (currentKey !== '' || similar || !filteredEntries.some(e => e.action ? e.action.enabled : true))"))
                       .toBool();
               });
    };
    const auto dismiss = [&] { return send(Qt::Key_Escape) && await([&] { return !opened(); }); };
    const auto row = [&](const QString& name) { return item(QStringLiteral("commandPaletteRow_") + name); };
    const auto label = [&](const QString& name) {
        auto* text = item(QStringLiteral("commandPaletteLabel_") + name);
        return text ? text->property("text").toString() : QString();
    };
    const auto shot = [&](const QString& suffix) {
        if (screenshot.isEmpty()) return true;
        const QFileInfo path(screenshot);
        auto* edit = search();
        return edit && edit->window() && edit->window()->grabWindow().save(
            path.dir().filePath(path.completeBaseName() + suffix + QStringLiteral(".png")));
    };
    window.resize(1024, 640);
    if (!check(open(window), "Ctrl+Shift+P opens search and gives it keyboard focus")) return false;
    check(resultCount() == 43 && search() && search()->hasActiveFocus(),
          "the catalog contains twenty-seven shared commands, Undo and Redo, Protocol terms, New Plot and Your own Qt program among them, and sixteen panel routes");
    check(expression(palette, QStringLiteral("filteredEntries[currentIndex].key")).toString() == QStringLiteral("find"),
          "opening selects Find endpoint as the initial safe host action");
    check(shot(QStringLiteral("-palette-compact")), "capture the actual compact palette when requested");
    {
        // The selection follows the filter a turn after the typed query.
        const bool typed = query(QStringLiteral("clear recordings"));
        const bool found = typed && await([&] {
            return resultCount() == 1 && palette->property("currentKey").toString() == QStringLiteral("clearRecordings") &&
                expression(palette, QStringLiteral("filteredEntries[0].action.enabled")).toBool();
        });
        if (!found)
            std::printf("palette: typed=%d query=\"%s\" results=%d current=\"%s\"\n", typed,
                qPrintable(palette->property("query").toString()), resultCount(),
                qPrintable(palette->property("currentKey").toString()));
        check(found, "Clear recordings is a Project command of the open project");
    }
    // Each at its place, the nearest to the name first; what can run before what can't.
    {
        const auto order = [&] {
            return expression(palette, QStringLiteral(
                "filteredEntries.map(e => 2 * placeOf(e, query.trim().toLocaleLowerCase().split(/\\s+/)) + (available(e) ? 0 : 1))")).toList();
        };
        bool sorted = true;
        int places = 0;
        for (const auto* typed : {"connect", "project", "watch", "device", "file", "polling", "e"}) {
            query(QLatin1String(typed));
            const auto found = order();
            QStringList said;
            int last = 0;
            for (const auto& each : found) {
                sorted = sorted && each.toInt() >= last;
                places += each.toInt() > last;
                last = each.toInt();
                said << each.toString();
            }
            std::printf("palette: \"%s\" finds %lld: %s, \"%s\" first\n", typed, static_cast<long long>(found.size()), qPrintable(said.join(QLatin1Char(' '))),
                qPrintable(expression(palette, QStringLiteral("filteredEntries.length ? labelFor(filteredEntries[0]) : ''")).toString()));
        }
        check(sorted && places >= 7, "a match in the name stands before one in the category, and that before one in the reason; what can run first in each");
        // What Enter takes. One or two letters show the panel that begins with them; what acts at once and cannot be taken back needs more.
        QStringList other;
        for (const auto& [typed, key] : {std::pair{"w", "panel.watch"}, {"p", "panel.plot"}, {"a", "panel.arrays"}, {"sp", "find"}, {"or", "find"}, {"an", "panel.tree"}, {"s", "saveProjectAs"}, {"re", "find"},
                 {"sa", "saveProject"}, {"res", "resetLayout"}, {"watchlist", "panel.watch"}, {"connect", "connect"}}) {
            query(QLatin1String(typed));
            const auto first = expression(palette, QStringLiteral("(filteredEntries.find(e => available(e)) || {}).key || ''")).toString();
            if (first != QLatin1String(key)) other << QStringLiteral("%1: %2").arg(QLatin1String(typed), first);
        }
        std::printf("palette: other first ones than wanted: %s\n", qPrintable(other.isEmpty() ? QStringLiteral("none") : other.join(QStringLiteral(", "))));
        check(other.isEmpty(), "one letter shows its panel, and sp resets nothing");
        // Beside the rule of 1.9.0, which looked through all the words in the order of the catalog.
        const auto beside = expression(palette, QStringLiteral(
            "(() => { const all = commands.entries.concat(views.catalog), letters = 'abcdefghijklmnopqrstuvwxyz'.split(''), said = [], texts = letters.concat(...letters.map(a => letters.map(b => a + b)));"
            " for (const e of all) for (const part of [labelFor(e)].concat(labelFor(e).split(' '))) for (const n of [3, 4]) if (part.trim().length >= n) texts.push(part.slice(0, n).trim().toLocaleLowerCase());"
            " for (const t of texts) { const words = t.split(/\\s+/);"
            "  const was = all.find(e => available(e) && words.every(w => (labelFor(e) + ' ' + e.category + ' ' + (e.reason || '')).toLocaleLowerCase().indexOf(w) >= 0));"
            "  let now; for (let i = 0; i < 7 && !now; ++i) now = all.find(e => available(e) && placeOf(e, words) === i);"
            "  if (was !== now && (t.length > 2 || (now.needs || 0) > t.length)) said.push(t + ': ' + was.key + ' -> ' + now.key) }"
            " return said })()")).toStringList();
        std::printf("palette: against 1.9.0: %s\n", qPrintable(beside.isEmpty() ? QStringLiteral("nothing") : beside.join(QStringLiteral(", "))));
        check(beside.isEmpty(), "from three letters on it is what 1.9.0 had, and nothing that cannot be taken back came first for fewer");
        query(QStringLiteral("connect"));
        check(expression(palette, QStringLiteral("filteredEntries[0].key")).toString() == QStringLiteral("connect") &&
              palette->property("currentKey").toString() == QStringLiteral("connect"), "connect finds Connect first, not what says that it needs a connection");
        // Another text means its own first entry, whatever was marked for the one before.
        query(QStringLiteral("pro"));
        send(Qt::Key_Down);
        const auto marked = palette->property("currentKey").toString();
        for (const auto character : QStringLiteral("ject")) key(*search()->window(), 0, Qt::NoModifier, QString(character));
        await([&] { return palette->property("query").toString() == QStringLiteral("project") && !palette->property("currentKey").toString().isEmpty(); });
        check(!marked.isEmpty() && palette->property("currentKey").toString() == expression(palette, QStringLiteral("filteredEntries.find(e => available(e)).key")).toString() &&
              marked != palette->property("currentKey").toString(), "typing on marks the first of what is found now");
        send(Qt::Key_Down);
        const auto chosen = palette->property("currentKey").toString();
        key(*search()->window(), 0, Qt::NoModifier, QStringLiteral(" "));
        check(await([&] { return palette->property("query").toString() == QStringLiteral("project "); }), "a blank is typed");
        settle();
        check(!chosen.isEmpty() && palette->property("currentKey").toString() == chosen, "a blank is no other text: what was marked by hand stays");
    }
    query(QStringLiteral("open file"));
    // The row's delegate is made a turn after the filter; wait for it.
    await([&] { return item(QStringLiteral("commandPaletteShortcut_openFile")) != nullptr; });
    auto* shortcutLabel = item(QStringLiteral("commandPaletteShortcut_openFile"));
    const auto openShortcut = shortcutLabel ? shortcutLabel->property("text").toString() : QString();
    bool numericShortcut = false;
    openShortcut.toInt(&numericShortcut);
    check(resultCount() == 1 && !openShortcut.isEmpty() && !numericShortcut &&
          openShortcut == QKeySequence(QKeySequence::Open).toString(QKeySequence::NativeText),
          "the StandardKey.Open shortcut is shown as a native key sequence rather than its integer value");
    query(QStringLiteral("perspective"));
    send(Qt::Key_P, Qt::ControlModifier | Qt::ShiftModifier);
    // The refocus is the opener's own key, handled on a later turn than the key call returns.
    check(await([&] { return opened() && search() && search()->hasActiveFocus(); }) &&
          root->findChildren<QObject*>(QStringLiteral("commandPalette")).size() == 1 &&
          palette->property("query").toString() == QStringLiteral("perspective"),
          "repeating the opener reuses one palette, retains the query and refocuses search");
    check(query(QStringLiteral("no-such-telemetry-command")) && resultCount() == 0 &&
          item(QStringLiteral("commandPaletteEmpty")), "an unmatched typed query shows the empty state");
    send(Qt::Key_Return);
    check(opened() && resultCount() == 0 && !app.connection().ready() && !app.connection().connecting(),
          "Enter with no result performs no connection or command");
    check(shot(QStringLiteral("-palette-empty")), "capture the actual empty result when requested");
    // Typed in haste: the nearest by name under a word that says so. Enter runs none of them until one is chosen.
    {
        const bool typed = query(QStringLiteral("zmin"));
        auto* heading = item(QStringLiteral("commandPaletteSimilar"));
        const auto first = expression(palette, QStringLiteral("filteredEntries.length ? filteredEntries[0].key : ''")).toString();
        std::printf("palette: \"zmin\" is near to %s\n", qPrintable(expression(palette, QStringLiteral("filteredEntries.map(e => labelFor(e)).join(' | ')")).toString()));
        check(typed && palette->property("similar").toBool() && first == QStringLiteral("zoomIn") && heading && heading->property("text").toString() == QStringLiteral("No commands match “zmin”. Similar:") &&
              palette->property("currentKey").toString().isEmpty(), "zmin finds nothing, and Zoom in stands under Similar, marked by nobody");
        const auto zoom = app.zoom().percent();
        send(Qt::Key_Return);
        check(opened() && app.zoom().percent() == zoom, "Enter runs none of the similar ones");
        check(shot(QStringLiteral("-palette-similar")), "capture the similar ones when requested");
        send(Qt::Key_Down);
        check(await([&] { return palette->property("currentKey").toString() == QStringLiteral("zoomIn"); }), "Down chooses the nearest");
        query(QStringLiteral("zoom in"));
        check(!palette->property("similar").toBool() && resultCount() == 1 && !item(QStringLiteral("commandPaletteSimilar")), "what is found stands alone");
    }
    query(QStringLiteral("perspective"));
    // The selection follows the filter a turn after the query (Qt.callLater):
    // wait for it before reading where it is, and for each arrow's effect.
    await([&] { return resultCount() == 4 && palette->property("currentIndex").toInt() >= 0; });
    const auto currentIndex = [&] { return palette->property("currentIndex").toInt(); };
    const auto beforeArrow = currentIndex();
    send(Qt::Key_Down);
    await([&] { return currentIndex() != beforeArrow; });
    const auto afterArrow = currentIndex();
    send(Qt::Key_Up);
    await([&] { return currentIndex() == beforeArrow; });
    check(resultCount() == 4 && beforeArrow != afterArrow && palette->property("currentIndex").toInt() == beforeArrow &&
          app.workspaceState().currentKey() == QStringLiteral("measure") && !app.connection().connecting(),
          "arrows move the filtered selection without invoking a perspective or connection");
    dismiss();
    focus(window);
    QPointer<QQuickItem> previousFocus = window.activeFocusItem();
    key(window, Qt::Key_P, Qt::ControlModifier | Qt::ShiftModifier);
    check(await(opened) && dismiss() && previousFocus &&
          await([&] { return window.activeFocusItem() == previousFocus; }),
          "Escape returns focus to the item that opened the palette");

    app.zoom().reset();
    int zoomChanges = 0;
    const auto zoomConnection = QObject::connect(&app.zoom(), &telemetry_client::Zoom::changed, &window, [&] { ++zoomChanges; });
    const auto zoomCleanup = qScopeGuard([&] { QObject::disconnect(zoomConnection); });
    check(open(window) && query(QStringLiteral("zoom in")) && resultCount() == 1 && send(Qt::Key_Return) &&
          await([&] { return !opened() && app.zoom().percent() == 110; }) && zoomChanges == 1,
          "one Enter invokes the shared Zoom in Action exactly once");
    check(open(window) && query(QStringLiteral("zoom out")) && resultCount() == 1 && click(row(QStringLiteral("zoomOut"))) &&
          await([&] { return !opened() && app.zoom().percent() == 100; }) && zoomChanges == 2,
          "one enabled result click invokes the shared Zoom out Action exactly once");
    // Undo and Redo under Edit (UR-1): their keys are the router's, shown on
    // the row; with nothing to undo the entry says so, and with a step it
    // takes it once, as the Edit menu does.
    {
        auto& history = app.workspaceHistory();
        history.clear();
        // Off, it is found and says why, as every disabled entry does.
        check(open(window) && query(QStringLiteral("undo")) && resultCount() == 1 &&
              expression(palette, QStringLiteral("filteredEntries[0].key")).toString() == QStringLiteral("undo") &&
              expression(palette, QStringLiteral("filteredEntries[0].category")).toString() == QStringLiteral("Edit") &&
              !expression(palette, QStringLiteral("filteredEntries[0].action.enabled")).toBool() &&
              expression(palette, QStringLiteral("filteredEntries[0].reason")).toString() ==
                  QStringLiteral("Nothing to undo.") && dismiss(),
              "Undo is under Edit, off with nothing to undo, and says why");
        auto* undoKeys = item(QStringLiteral("commandPaletteShortcut_undo"));
        telemetry::ux::UndoHistory::declareKind(QStringLiteral("check.palette"));
        int undone = 0;
        telemetry::ux::UndoFunctions target(
            [&](const QString&, const QVariantMap& state, const QStringList&) {
                if (state.value(QStringLiteral("k")).toInt() == 0)
                    ++undone;
                return telemetry::ux::UndoOutcome{};
            },
            [] { return QString(); });
        history.record(QStringLiteral("Add device.Voltage to the Watchlist"),
                       {telemetry::ux::UndoPart{&target, QStringLiteral("check.palette"), {{QStringLiteral("k"), 0}},
                                                {{QStringLiteral("k"), 1}}}});
        check(open(window) && query(QStringLiteral("undo")) && resultCount() == 1 &&
              palette->property("currentAvailable").toBool() &&
              (undoKeys = item(QStringLiteral("commandPaletteShortcut_undo"))) &&
              undoKeys->property("text").toString() ==
                  QKeySequence(QStringLiteral("Ctrl+Z")).toString(QKeySequence::NativeText) &&
              send(Qt::Key_Return) && await([&] { return !opened() && undone == 1; }) && history.canRedo(),
              "the palette's Undo takes the step once and shows the router's keys");
        history.clear();
    }
    const auto originalPerspective = app.workspaceState().currentKey();
    int transitions = 0;
    QString last = originalPerspective;
    const auto perspectiveConnection = QObject::connect(&app.workspaceState(), &telemetry_client::WorkspaceState::stateChanged,
        &window, [&] { if (last != app.workspaceState().currentKey()) { last = app.workspaceState().currentKey(); ++transitions; } });
    const auto perspectiveCleanup = qScopeGuard([&] { QObject::disconnect(perspectiveConnection); });
    check(open(window) && query(QStringLiteral("diagnose")) && resultCount() == 1 && send(Qt::Key_Return) &&
          await([&] { return !opened() && app.workspaceState().currentKey() == QStringLiteral("diagnose"); }) && transitions == 1,
          "the filtered perspective invokes its existing Action exactly once");
    auto* tree = dock(root, QStringLiteral("telemetry.tree"));
    if (!check(tree != nullptr, "the catalog reuses the registered Device tree dock")) return false;
    QMetaObject::invokeMethod(tree, "close");
    check(open(window) && query(QStringLiteral("device tree panel")) && resultCount() == 1 && send(Qt::Key_Return) &&
          await([&] { return !opened() && tree->property("isOpen").toBool(); }),
          "a panel entry shows the existing dock through the View registry");
    tree->setProperty("isFloating", true);
    settle();
    auto* floating = dockView(tree);
    auto* floatingWindow = floating ? floating->window() : nullptr;
    const bool floatingFocused = floatingWindow && floatingWindow != &window && focus(*floatingWindow);
    QPointer<QQuickItem> floatingFocus = floatingFocused ? floatingWindow->activeFocusItem() : nullptr;
    if (floatingFocused) key(*floatingWindow, Qt::Key_P, Qt::ControlModifier | Qt::ShiftModifier);
    check(floatingFocused && await([&] { return opened() && search() && search()->hasActiveFocus(); }),
          "Ctrl+Shift+P also opens search from an active floating dock");
    check(dismiss() && floatingFocus && await([&] {
              return QGuiApplication::focusWindow() == floatingWindow && floatingWindow->activeFocusItem() == floatingFocus;
          }), "Escape restores focus to the floating dock that opened search");
    tree->setProperty("isFloating", false);
    app.workspaceState().switchTo(QStringLiteral("measure"));
    app.zoom().reset();

    // A disposable localhost device gives request/mutation counters. The
    // palette is never allowed to mutate merely because its results changed.
    auto* controller = root->findChild<QObject*>(QStringLiteral("connectionController"));
    qml(controller, "select", QStringLiteral("emulated"), QVariantMap{});
    qml(controller, "connectSelected");
    auto* method = app.method(QStringLiteral("emulated"));
    auto* peer = method ? method->property("device").value<QObject*>() : nullptr;
    if (!check(peer && await([&] { return app.connection().ready() && !app.connection().busy() &&
               app.connection().identityState() != telemetry::integration::qt::ConnectionSession::IdentityState::Reading &&
               !app.deviceFiles().loading(); }), "the disposable peer finishes discovery before counter checks")) return false;
    auto& provider = app.device();
    provider.clearWatch();
    app.workspaceState().switchTo(QStringLiteral("files"));
    const auto beforeDisabled = peer->property("requests").toULongLong();
    check(open(window) && query(QStringLiteral("read all now")) && resultCount() == 1 &&
          !expression(palette, QStringLiteral("filteredEntries[0].action.enabled")).toBool(),
          "a disabled command stays discoverable and reflects its actual Action state");
    const bool disabledClick = click(row(QStringLiteral("readWatch")));
    send(Qt::Key_Return);
    check(disabledClick && opened() && !provider.watchActive() && peer->property("requests").toULongLong() == beforeDisabled,
          "click and Enter on a disabled result send no request");
    const auto added = provider.addWatchMany({QVariant::fromValue(endpoint(provider.endpoints(), QStringLiteral("Counter")))});
    check(added.value(QStringLiteral("added")).toInt() == 1 &&
          await([&] { return expression(palette, QStringLiteral("filteredEntries[0].action.enabled")).toBool() &&
              palette->property("currentKey").toString() == QStringLiteral("readWatch"); }),
          "a result becomes enabled from the shared provider while the palette remains open");
    send(Qt::Key_F5);
    send(Qt::Key_1, Qt::ControlModifier);
    check(opened() && app.workspaceState().currentKey() == QStringLiteral("files") &&
          peer->property("requests").toULongLong() == beforeDisabled,
          "F5 and Ctrl+1 in search do not leak into underlying polling or perspective actions");
    provider.clearWatch();
    check(await([&] { return !expression(palette, QStringLiteral("filteredEntries[0].action.enabled")).toBool(); }) &&
          send(Qt::Key_Return) && opened() && peer->property("requests").toULongLong() == beforeDisabled,
          "execution rechecks enabled after the selected command becomes disabled");
    provider.addWatchMany({QVariant::fromValue(endpoint(provider.endpoints(), QStringLiteral("Counter")))});
    check(await([&] { return expression(palette, QStringLiteral("filteredEntries[0].action.enabled")).toBool() &&
              palette->property("currentKey").toString() == QStringLiteral("readWatch"); }) &&
          send(Qt::Key_Return) && await([&] { return !opened() && !app.connection().busy() && !app.watchRecording().busy() &&
              peer->property("requests").toULongLong() == beforeDisabled + 1; }),
          "an explicit enabled Read all now runs once through the existing session");
    check(open(window) && query(QStringLiteral("device")) && resultCount() > 1,
          "a broad category query exposes multiple available and unavailable commands");
    for (int move = 0; move < resultCount() && palette->property("currentKey").toString() != QStringLiteral("readWatch"); ++move)
        send(Qt::Key_Down);
    check(palette->property("currentKey").toString() == QStringLiteral("readWatch"),
          "keyboard navigation selects Read all now by its stable identity among other commands");
    const auto beforeBroad = peer->property("requests").toULongLong();
    provider.clearWatch();
    settle();
    check(palette->property("currentKey").toString() == QStringLiteral("readWatch") &&
          !expression(palette, QStringLiteral("entryFor('readWatch').action.enabled")).toBool(),
          "disabling a selected result retains its identity instead of retargeting another command");
    send(Qt::Key_Return);
    check(opened() && app.connection().ready() && peer->property("requests").toULongLong() == beforeBroad,
          "Enter on that disabled broad-query selection sends nothing and does not disconnect");
    dismiss();
    provider.addWatchMany({QVariant::fromValue(endpoint(provider.endpoints(), QStringLiteral("Counter")))});
    provider.setWatchIntervalMs(60000);
    check(open(window) && query(QStringLiteral("watchlist")) && label(QStringLiteral("undo")).contains(QStringLiteral("Watchlist")) &&
          palette->property("currentKey").toString() == QStringLiteral("panel.watch"), "watchlist shows the Watchlist, though a step to undo names it");
    dismiss();
    check(open(window) && query(QStringLiteral("polling")) && resultCount() == 1 &&
          label(QStringLiteral("pollWatch")).contains(QStringLiteral("Start")), "polling initially exposes the live Start action text");
    provider.startWatch();
    check(await([&] { return provider.watchActive() && label(QStringLiteral("pollWatch")).contains(QStringLiteral("Stop")); }),
          "a running watch updates the already displayed action to Stop");
    provider.stopWatch();
    check(await([&] { return !provider.watchActive() && label(QStringLiteral("pollWatch")).contains(QStringLiteral("Start")); }),
          "stopping updates the same result back to Start without reopening");
    dismiss();
    auto* allowAction = root->findChild<QObject*>(QStringLiteral("commandAllowChanges"));
    const auto triggeredSignal = allowAction ? allowAction->metaObject()->indexOfSignal("triggered(QObject*)") : -1;
    if (!check(allowAction && triggeredSignal >= 0,
               "the shared checkable Action exposes its public triggered signal")) return false;
    QSignalSpy allowTriggered(allowAction, allowAction->metaObject()->method(triggeredSignal));
    unsigned allowTransitions = 0;
    bool lastAllowed = provider.allowMutations();
    const auto allowConnection = QObject::connect(&provider, &telemetry::ux::DynamicConfiguratorProvider::stateChanged,
        &window, [&] {
            const bool allowed = provider.allowMutations();
            if (allowed != lastAllowed) {
                lastAllowed = allowed;
                ++allowTransitions;
            }
        });
    const auto allowCleanup = qScopeGuard([&] { QObject::disconnect(allowConnection); });
    const auto allowDiagnostic = [&](const char* stage) {
        auto* edit = search();
        auto* focused = window.activeFocusItem();
        std::printf("palette diagnostic: stage=%s opened=%d activating=%d query=\"%s\" key=\"%s\" "
                    "results=%d available=%d enabled=%d checked=%d allowed=%d providerBusy=%d "
                    "sessionReady=%d sessionBusy=%d recorderBusy=%d searchFocus=%d "
                    "focusWindow=%p hostWindow=%p activeFocus=\"%s\" triggered=%lld transitions=%u\n",
                    stage, opened(), palette->property("activating").toBool(),
                    qPrintable(palette->property("query").toString()),
                    qPrintable(palette->property("currentKey").toString()), resultCount(),
                    palette->property("currentAvailable").toBool(), allowAction->property("enabled").toBool(),
                    allowAction->property("checked").toBool(), provider.allowMutations(), provider.busy(),
                    app.connection().ready(), app.connection().busy(), app.watchRecording().busy(),
                    edit && edit->hasActiveFocus(), static_cast<void*>(QGuiApplication::focusWindow()),
                    static_cast<void*>(&window), qPrintable(focused ? focused->objectName() : QString()),
                    static_cast<long long>(allowTriggered.count()), allowTransitions);
        std::fflush(stdout);
    };
    const auto acceptAllowChanges = [&](bool allowedBefore) {
        if (!open(window)) {
            allowDiagnostic("open");
            return false;
        }
        if (!query(QStringLiteral("allow changes"))) {
            allowDiagnostic("query");
            return false;
        }
        // Query text can settle before the palette's deferred identity sync.
        // Do not send Enter until the actual shared Action is selected and
        // agrees with the authoritative provider; never retry an activation.
        if (!await([&] {
                return allowTriggered.isValid() && opened() && search() && search()->hasActiveFocus() &&
                    resultCount() == 1 && palette->property("currentKey").toString() == QStringLiteral("allowChanges") &&
                    palette->property("currentAvailable").toBool() && allowAction->property("enabled").toBool() &&
                    provider.allowMutations() == allowedBefore &&
                    allowAction->property("checked").toBool() == provider.allowMutations();
            })) {
            allowDiagnostic(allowedBefore ? "precondition-lock" : "precondition-unlock");
            return false;
        }
        const auto triggeredBefore = allowTriggered.count();
        const auto transitionsBefore = allowTransitions;
        if (!send(Qt::Key_Return)) {
            allowDiagnostic("send-enter");
            return false;
        }
        const bool accepted = await([&] {
            return !opened() && !palette->property("activating").toBool() &&
                allowTriggered.count() == triggeredBefore + 1 && allowTransitions == transitionsBefore + 1 &&
                provider.allowMutations() == !allowedBefore &&
                allowAction->property("checked").toBool() == provider.allowMutations();
        });
        if (!accepted) allowDiagnostic(allowedBefore ? "completion-lock" : "completion-unlock");
        return accepted;
    };
    check(acceptAllowChanges(false),
          "a checkable command updates the authoritative Allow changes state");
    check(acceptAllowChanges(true),
          "reopening reflects the checked action and a second explicit acceptance locks it again");
    check(peer->property("writes").toULongLong() == 0 && peer->property("commands").toULongLong() == 0 &&
          peer->property("services").toULongLong() == 0,
          "search, selection and host commands have performed no device mutation");
    app.connection().disconnect();
    check(open(window) && window.close() && await([&] {
              return !window.isVisible() && !palette->property("visible").toBool();
          }), "closing the host while search is open leaves no orphan palette");
    window.show();
    settle();
    std::printf("palette: %u checks, %u failed\n", checks, failures);
    return failures == 0;
}
