// Real endpoint activation, native menu/dialog focus and two independent panels. MIT.
#include "EndpointSelectionUi.hpp"
#include "App.hpp"
#include "EndpointSelection.hpp"
#include "DemoDevice.hpp"
#include "DeviceServer.hpp"
#include <Telemetry/UX/DynamicModels.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QDir>
#include <QtCore/QItemSelectionModel>
#include <QtCore/QThread>
#include <QtCore/qscopeguard.h>
#include <QtGui/QGuiApplication>
#include <QtGui/QKeyEvent>
#include <QtTest/QTest>
#include <QtTest/QSignalSpy>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <cstdio>
#include <functional>

namespace {
namespace ux = telemetry::ux;
bool await(const std::function<bool()>& ready)
{
    QElapsedTimer clock; clock.start();
    while (!ready() && clock.elapsed() < 10000) {
        QCoreApplication::processEvents();
        QThread::msleep(1);
    }
    return ready();
}
QVariant expression(QObject* object, const QString& source)
{
    QQmlExpression code(qmlContext(object), object, source);
    return code.evaluate();
}
QQuickItem* findItem(QQuickItem* parent, const QString& name)
{
    if (!parent || !parent->isVisible()) return nullptr;
    if (parent->objectName() == name) return parent;
    for (auto* child : parent->childItems())
        if (auto* found = findItem(child, name)) return found;
    return nullptr;
}
QQuickItem* popupItem(QObject* popup, const QString& name)
{
    auto* content = popup ? popup->property("contentItem").value<QQuickItem*>() : nullptr;
    // Dialog footers are siblings of contentItem under this popup's visual item.
    // Never search the whole window: two independent dialogs use the same button names.
    return content ? findItem(content->parentItem(), name) : nullptr;
}
QObject* dock(QObject* root, const QString& name)
{
    for (auto* candidate : root->findChildren<QObject*>())
        if (candidate->property("uniqueName").toString() == name) return candidate;
    return nullptr;
}
bool show(QObject* root, const QString& key)
{
    QVariant result;
    return QMetaObject::invokeMethod(root, "showPanelByName", Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, key)) && result.toBool();
}
void key(QQuickWindow* window, int code, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
    if (!window) return;
    QKeyEvent press(QEvent::KeyPress, code, modifiers), release(QEvent::KeyRelease, code, modifiers);
    QGuiApplication::sendEvent(window, &press);
    QGuiApplication::sendEvent(window, &release);
}
bool click(QQuickItem* target)
{
    if (!target || !target->window() || !target->isVisible() || target->width() <= 0 || target->height() <= 0) return false;
    auto* window = target->window();
    const auto scene = target->mapToScene(QPointF(target->width() / 2, target->height() / 2));
    // Use Qt's window-system test input path, including button state and
    // timestamps, rather than delivering raw events to a native popup.
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, scene.toPoint());
    return true;
}
QModelIndex endpoint(ux::DynamicConfiguratorProvider& provider, const QString& name, const QModelIndex& parent = {})
{
    auto* model = provider.endpoints();
    for (int row = 0; row < model->rowCount(parent); ++row) {
        const auto index = model->index(row, 0, parent);
        if (index.data(ux::EndpointModel::IsEndpointRole).toBool() && index.data(ux::EndpointModel::NameRole) == name) return index;
        if (const auto child = endpoint(provider, name, index); child.isValid()) return child;
    }
    return {};
}
QModelIndex gain(ux::DynamicConfiguratorProvider& provider)
{
    auto* model = provider.values();
    const auto root = model->index(0, 0);
    if (model->canFetchMore(root)) model->fetchMore(root);
    for (int row = 0; row < model->rowCount(root); ++row) {
        const auto index = model->index(row, 0, root);
        if (index.data(ux::ValueModel::NameRole) == QStringLiteral("Gain")) return index;
    }
    return {};
}
bool cursor(QQuickItem* tree, const QModelIndex& index)
{
    if (!tree || !tree->window() || !index.isValid()) return false;
    expression(tree, QStringLiteral("expandRecursively(); forceLayout()"));
    auto* selection = qvariant_cast<QItemSelectionModel*>(tree->property("selectionModel"));
    if (!selection) return false;
    // The Device tree shows the provider's model through its find filter:
    // the tree's own index of the endpoint (UX tree/kinds, shownOf).
    QModelIndex shown = index;
    for (auto* at = tree->parentItem(); at; at = at->parentItem()) {
        if (at->objectName() != QStringLiteral("endpointTreePane")) continue;
        QVariant mapped;
        if (!QMetaObject::invokeMethod(at, "shownOf", Q_RETURN_ARG(QVariant, mapped), Q_ARG(QVariant, QVariant::fromValue(index))))
            return false;
        shown = mapped.value<QModelIndex>();
        break;
    }
    if (!shown.isValid()) return false;
    selection->setCurrentIndex(shown, QItemSelectionModel::ClearAndSelect);
    tree->window()->requestActivate();
    tree->forceActiveFocus(Qt::OtherFocusReason);
    return await([&] { return QGuiApplication::focusWindow() == tree->window() && tree->hasActiveFocus(); });
}
} // namespace

bool runEndpointSelectionUiCheck(telemetry_client::App& app, QQuickWindow& window, const QString& screenshot)
{
    unsigned checks = 0;
    const auto check = [&](bool ok, const char* message) {
        std::printf("Endpoint UI %s %u: %s\n", ok ? "PASS" : "FAIL", ++checks, message);
        std::fflush(stdout);
        return ok;
    };
#define REQUIRE(condition, message) do { if (!check(bool(condition), message)) return false; } while (false)
    auto* root = app.root();
    auto& provider = app.device();
    auto* compare = qobject_cast<ux::DynamicConfiguratorProvider*>(
        app.engine().rootContext()->contextProperty(QStringLiteral("compareDevice")).value<QObject*>());
    auto& selection = app.endpointSelection();
    auto& comparison = app.compareEndpointSelection();
    auto* dialog = root->findChild<QObject*>(QStringLiteral("endpointDiscardDialog"));
    auto* compareDialog = root->findChild<QObject*>(QStringLiteral("compareEndpointDiscardDialog"));
    auto* panel = dialog ? dialog->property("sourcePanel").value<QQuickItem*>() : nullptr;
    auto* comparePanel = compareDialog ? compareDialog->property("sourcePanel").value<QQuickItem*>() : nullptr;
    auto* tree = panel ? panel->findChild<QQuickItem*>(QStringLiteral("endpointTree")) : nullptr;
    auto* menu = panel ? panel->findChild<QObject*>(QStringLiteral("endpointContextMenu")) : nullptr;
    auto* details = dock(root, QStringLiteral("telemetry.endpoint"));
    auto* treeDock = dock(root, QStringLiteral("telemetry.tree"));
    REQUIRE(compare && dialog && compareDialog && panel && comparePanel && tree && menu && details && treeDock &&
        await([&] { return app.workspaceState().ready(); }), "two real source panels and one initialized host workspace exist");
    // This journey isolates explicit activation and shortcut dispatch. Visible
    // lazy previews are separately qualified and may legitimately read while
    // the discard dialog is open. Disable both panels before session admission
    // so the network baseline below counts only this journey's explicit work.
    REQUIRE(panel->setProperty("previewValues", false) && comparePanel->setProperty("previewValues", false) &&
        !panel->property("previewValues").toBool() && !comparePanel->property("previewValues").toBool(),
        "both navigator previews are disabled before admission to isolate explicit activation I/O");
    demo::DemoDevice peer;
    demo::DemoDevice::Options options; options.paused = true;
    REQUIRE(peer.start(options) && app.connection().connectTcpReference(QStringLiteral("127.0.0.1"), peer.server()->port()) &&
        await([&] { return app.connection().ready() && provider.connected() && compare->connected() && !app.connection().busy() &&
            app.deviceFiles().available() && !app.deviceFiles().loading() &&
            app.connection().identityState() != telemetry::integration::qt::ConnectionSession::IdentityState::Reading; }),
        "one real localhost connection admits both existing providers and finishes ordinary file discovery");
    app.binding().setMutationsAllowed(true);
    provider.setAllowMutations(true);
    compare->setAllowMutations(true);
    const auto config = endpoint(provider, QStringLiteral("Config"));
    const auto command = endpoint(provider, QStringLiteral("SetEnabled"));
    const auto service = endpoint(provider, QStringLiteral("Scale"));
    REQUIRE(config.isValid() && command.isValid() && service.isValid(), "actual Config, Command and Service endpoints are present");
    const auto prepareDraft = [&](ux::DynamicConfiguratorProvider& owner, telemetry_client::EndpointSelection& coordinator, const QString& text) {
        coordinator.cancel();
        owner.cancelEdit();
        return coordinator.request(endpoint(owner, QStringLiteral("Config"))) && owner.refresh() &&
            await([&] { return !owner.busy(); }) && owner.beginEdit() && owner.setScalarText(gain(owner), text) && owner.selectionRequiresDiscard();
    };
    const auto draftIs = [&](ux::DynamicConfiguratorProvider& owner, const QString& text) {
        return owner.editing() && owner.selectionRequiresDiscard() && gain(owner).data(ux::ValueModel::EditorTextRole).toString() == text;
    };
    const auto opened = [](QObject* popup) { return popup && popup->property("opened").toBool(); };
    const auto cancelItem = [&] { return popupItem(dialog, QStringLiteral("endpointDiscardCancel")); };
    const auto confirmItem = [&](QObject* popup) { return popupItem(popup, QStringLiteral("endpointDiscardConfirm")); };
    const auto cancelReady = [&](QObject* popup) {
        auto* button = popupItem(popup, QStringLiteral("endpointDiscardCancel"));
        return opened(popup) && button && button->hasActiveFocus();
    };
    unsigned activated = 0, compareActivated = 0;
    QObject observers;
    QObject::connect(&selection, &telemetry_client::EndpointSelection::activated, &observers, [&] { ++activated; });
    QObject::connect(&comparison, &telemetry_client::EndpointSelection::activated, &observers, [&] { ++compareActivated; });
    QJSValue observations = app.engine().newObject();
    observations.setProperty(QStringLiteral("closed"), 0);
    observations.setProperty(QStringLiteral("opened"), 0);
    observations.setProperty(QStringLiteral("ordered"), true);
    auto attach = app.engine().evaluate(QStringLiteral(R"JS((function(menu, dialog, state) {
        function closed() { ++state.closed }
        function opened() {
            if (!dialog.opened) return
            ++state.opened
            state.ordered = state.ordered && state.closed >= state.opened && !menu.visible && !dialog.sourceMenuVisible
        }
        menu.closed.connect(closed)
        dialog.openedChanged.connect(opened)
        return function() { menu.closed.disconnect(closed); dialog.openedChanged.disconnect(opened) }
    }))JS"));
    auto detach = attach.call({app.engine().newQObject(menu), app.engine().newQObject(dialog), observations});
    REQUIRE(detach.isCallable(), "real Menu closed and Dialog opened transitions are observed");
    const auto releaseSignals = qScopeGuard([&] { detach.call(); });
    const auto menuPrompt = [&] {
        if (!cursor(tree, command)) {
            std::printf("Endpoint UI menu: cursor refused nativeFocus=%d treeFocus=%d\n",
                        QGuiApplication::focusWindow() == tree->window(), tree->hasActiveFocus());
            return false;
        }
        key(tree->window(), Qt::Key_F10, Qt::ShiftModifier);
        if (!await([&] { return menu->property("opened").toBool(); })) {
            std::printf("Endpoint UI menu: shortcut produced no menu\n");
            return false;
        }
        auto* action = popupItem(menu, QStringLiteral("endpointMenuDetails"));
        if (!await([&] { return action && action->isVisible() && action->isEnabled() &&
            action->window() && action->window()->isExposed() && action->width() > 0 && action->height() > 0; }))
            return false;
        // Native pointer activation precedes a real click on a Popup.Window;
        // QTest injects through QPA and does not send the OS activation message.
        auto* popupWindow = action->window();
        popupWindow->requestActivate();
        if (!await([&] { return QGuiApplication::focusWindow() == popupWindow; }))
            return false;
        QSignalSpy triggered(action, SIGNAL(triggered()));
        if (!triggered.isValid()) return false;
        const auto actionRect = action->mapRectToScene(QRectF(0, 0, action->width(), action->height()));
        const auto scene = action->mapToScene(QPointF(action->width() / 2, action->height() / 2));
        const auto popupGeometry = action->window()->geometry();
        const auto global = action->window()->mapToGlobal(scene);
        const auto popupSize = action->window()->size();
        const bool popupFocused = QGuiApplication::focusWindow() == action->window();
        const bool popupExposed = action->window()->isExposed();
        const auto target = qvariant_cast<QModelIndex>(menu->property("target"));
        const bool targetMatches = target == command;
        const bool targetEndpoint = menu->property("targetIsEndpoint").toBool();
        const bool dirtyBefore = provider.selectionRequiresDiscard();
        const bool busyBefore = provider.busy();
        const auto beforeClickActivation = activated;
        const bool clicked = click(action);
        const bool prompt = clicked && await([&] { return selection.pending() && cancelReady(dialog); });
        if (!prompt) {
            std::printf("Endpoint UI menu probe: sent=%d triggered=%d pending=%d dialogOpened=%d cancelFocus=%d menuVisible=%d targetCommand=%d targetEndpoint=%d dirtyBefore=%d dirtyNow=%d busyBefore=%d busyNow=%d currentConfig=%d currentCommand=%d activations=%u\n",
                clicked, static_cast<int>(triggered.count()), selection.pending(), opened(dialog), cancelReady(dialog),
                menu->property("visible").toBool(), targetMatches, targetEndpoint, dirtyBefore, provider.selectionRequiresDiscard(),
                busyBefore, provider.busy(), provider.selectedEndpointIndex() == config, provider.selectedEndpointIndex() == command,
                activated - beforeClickActivation);
            std::printf("Endpoint UI menu geometry: action=(%.1f,%.1f %.1fx%.1f) scene=(%.1f,%.1f) global=(%.1f,%.1f) window=(%d,%d %dx%d) exposed=%d nativeFocus=%d enabledNow=%d\n",
                actionRect.x(), actionRect.y(), actionRect.width(), actionRect.height(), scene.x(), scene.y(), global.x(), global.y(),
                popupGeometry.x(), popupGeometry.y(), popupSize.width(), popupSize.height(), popupExposed, popupFocused, action->isEnabled());
            std::fflush(stdout);
        }
        return prompt && triggered.count() == 1;
    };
    REQUIRE(prepareDraft(provider, selection, QStringLiteral("4.25")) && show(root, QStringLiteral("tree")), "ordinary Field input and its real navigator are ready");
    REQUIRE(provider.addWatchMany({QVariant::fromValue(endpoint(provider, QStringLiteral("Power")))}).value(QStringLiteral("added")).toInt() == 1 &&
        provider.watchCount() == 1 && !provider.watchActive() && draftIs(provider, QStringLiteral("4.25")),
        "one explicit Watch entry enables a meaningful F5 guard without polling or replacing Details input");
    QMetaObject::invokeMethod(details, "close");
    const auto requests = peer.requests();
    const auto beforeCancel = activated;
    REQUIRE(menuPrompt() && observations.property(QStringLiteral("closed")).toInt() == 1 &&
        observations.property(QStringLiteral("opened")).toInt() == 1 && observations.property(QStringLiteral("ordered")).toBool(),
        "actual Shift+F10 and Show details close their native menu before the discard dialog opens");
    REQUIRE(cancelReady(dialog) && provider.selectedEndpointIndex() == config && draftIs(provider, QStringLiteral("4.25")) &&
        !details->property("isOpen").toBool(), "Cancel owns initial keyboard focus; pending activation does not reveal Details or replace input");
    key(cancelItem()->window(), Qt::Key_F5);
    key(cancelItem()->window(), Qt::Key_2, Qt::ControlModifier);
    if (!selection.pending() || peer.requests() != requests || app.workspaceState().currentKey() != QStringLiteral("measure"))
        std::fprintf(stderr, "Endpoint UI modal probe: pending=%d requests=%llu baseline=%llu perspective=%s watchActive=%d dialogOpened=%d cancelFocus=%d\n",
            selection.pending(), static_cast<unsigned long long>(peer.requests()), static_cast<unsigned long long>(requests),
            qPrintable(app.workspaceState().currentKey()), provider.watchActive(), opened(dialog), cancelReady(dialog));
    REQUIRE(selection.pending() && peer.requests() == requests && app.workspaceState().currentKey() == QStringLiteral("measure"),
        "modal confirmation does not dispatch background reads or perspective shortcuts");
    auto* restoreItem = dialog->property("returnFocus").value<QQuickItem*>();
    REQUIRE(restoreItem == tree && restoreItem->isVisible() && restoreItem->window() == tree->window() &&
        dialog->property("returnWindow").value<QObject*>() == tree->window(),
        "Cancel retains the actual pre-menu navigator before native popup activation");
    key(cancelItem()->window(), Qt::Key_Return);
    REQUIRE(await([&] { return !selection.pending() && !opened(dialog); }) && provider.selectedEndpointIndex() == config &&
        draftIs(provider, QStringLiteral("4.25")) && activated == beforeCancel && peer.requests() == requests &&
        !details->property("isOpen").toBool(), "Enter activates Cancel, preserving selection, input, network counters and closed Details");
    const bool sourceFocused = await([&] { return QGuiApplication::focusWindow() == tree->window() && tree->hasActiveFocus(); });
    if (!sourceFocused)
        std::printf("Endpoint UI focus after Cancel: nativeSource=%d activeItem=%s dialogActive=%d\n",
                    QGuiApplication::focusWindow() == tree->window(),
                    tree->window()->activeFocusItem() ? qPrintable(tree->window()->activeFocusItem()->objectName()) : "null",
                    dialog->property("activeFocus").toBool());
    REQUIRE(sourceFocused,
        "Cancel restores native keyboard focus to the source navigator");
    REQUIRE(cursor(tree, command), "tree keyboard navigation has a concrete endpoint target");
    key(tree->window(), Qt::Key_Return);
    REQUIRE(await([&] { return selection.pending() && cancelReady(dialog); }), "plain tree Enter uses the same guarded route");
    key(cancelItem()->window(), Qt::Key_Escape);
    REQUIRE(await([&] { return !selection.pending() && !opened(dialog); }) && draftIs(provider, QStringLiteral("4.25")),
        "Escape cancels without discarding the Field input");
    treeDock->setProperty("isFloating", true);
    REQUIRE(await([&] { return treeDock->property("isFloating").toBool() && tree->window() && tree->window() != &window; }) && menuPrompt(),
        "the real detached navigator invokes the same native menu and confirmation");
    auto* floating = tree->window();
    key(cancelItem()->window(), Qt::Key_Return);
    REQUIRE(await([&] { return !selection.pending() && !opened(dialog) && QGuiApplication::focusWindow() == floating && tree->hasActiveFocus(); }) &&
        draftIs(provider, QStringLiteral("4.25")) && peer.requests() == requests,
        "Cancel returns focus to the actual floating origin, with no guessed main-window item");
    treeDock->setProperty("isFloating", false);
    const bool redocked = await([&] { return !treeDock->property("isFloating").toBool() && tree->window() == &window; });
    REQUIRE(redocked && menuPrompt(),
        "redocked native activation still requires explicit confirmation");
    if (!screenshot.isEmpty()) {
        const QFileInfo image(screenshot);
        REQUIRE(window.grabWindow().save(image.dir().filePath(image.completeBaseName() + QStringLiteral("-discard.png"))),
                "capture the real guarded-input dialog separately from the final host window");
    }
    const auto beforeDiscard = activated;
    REQUIRE(click(confirmItem(dialog)) && await([&] { return !selection.pending() && !opened(dialog); }) &&
        provider.selectedEndpointIndex() == command && provider.canExecute() && activated == beforeDiscard + 1 &&
        details->property("isOpen").toBool() && peer.requests() == requests && peer.writes() == 0 && peer.commands() == 0 && peer.services() == 0,
        "one actual Discard click selects and reveals Details once, without executing or replaying a mutation");

    // Two independent panels share transport ownership but never one pending input decision.
    REQUIRE(prepareDraft(provider, selection, QStringLiteral("4.25")) &&
        prepareDraft(*compare, comparison, QStringLiteral("3.5")) && show(root, QStringLiteral("compare")),
        "both existing providers own independent unsaved Field input through one connection");
    const auto compareCommand = endpoint(*compare, QStringLiteral("SetEnabled"));
    const auto compareRequests = peer.requests();
    REQUIRE(!selection.request(command) && selection.pending() && await([&] { return cancelReady(dialog); }) &&
        !comparison.request(compareCommand) && comparison.pending() && await([&] { return cancelReady(compareDialog); }),
        "each coordinator owns a separate live confirmation and target");
    auto* compareCancel = popupItem(compareDialog, QStringLiteral("endpointDiscardCancel"));
    key(compareCancel ? compareCancel->window() : nullptr, Qt::Key_Return);
    REQUIRE(await([&] { return !comparison.pending() && !opened(compareDialog); }) && selection.pending() &&
        draftIs(provider, QStringLiteral("4.25")) && draftIs(*compare, QStringLiteral("3.5")),
        "Cancel in Compare cannot clear the ordinary panel's pending target or either input buffer");
    key(cancelItem() ? cancelItem()->window() : nullptr, Qt::Key_Escape);
    REQUIRE(await([&] { return !selection.pending() && !opened(dialog); }), "the earlier ordinary confirmation remains independently cancelable");
    QMetaObject::invokeMethod(details, "close");
    const auto ordinaryBeforeCompare = activated;
    const auto compareBeforeConfirm = compareActivated;
    REQUIRE(!comparison.request(compareCommand) && await([&] { return cancelReady(compareDialog); }) && click(confirmItem(compareDialog)) &&
        await([&] { return !comparison.pending() && !opened(compareDialog); }) && compare->selectedEndpointIndex() == compareCommand &&
        compareActivated == compareBeforeConfirm + 1 && activated == ordinaryBeforeCompare && draftIs(provider, QStringLiteral("4.25")) &&
        !details->property("isOpen").toBool() && peer.requests() == compareRequests,
        "confirmed Compare activation reveals only its own dock and preserves the ordinary draft without I/O");

    // Busy is a refusal, not a revision. The explicit refresh below intentionally ends the draft.
    REQUIRE(!selection.request(command) && selection.pending() && provider.refresh() && provider.busy() &&
        !selection.confirm() && selection.pending(), "a busy foreground operation refuses confirmation while retaining its pending target");
    const auto beforeBusyReveal = activated;
    REQUIRE(!selection.request(service) && selection.pending() && activated == beforeBusyReveal,
        "another activation cannot replace the pending target during foreground work");
    REQUIRE(await([&] { return !provider.busy(); }) && cancelReady(dialog), "the explicit foreground read completes without automatically confirming");
    key(cancelItem()->window(), Qt::Key_Escape);
    REQUIRE(await([&] { return !selection.pending() && !opened(dialog); }) && provider.selectedEndpointIndex() == config,
        "the retained busy decision remains explicitly cancelable after completion");
    REQUIRE(prepareDraft(provider, selection, QStringLiteral("4.25")) && !selection.request(command) &&
        await([&] { return cancelReady(dialog); }), "a nonvacuous live prompt is ready for source-model invalidation");
    const auto beforeReset = activated;
    const auto resetRequests = peer.requests();
    auto* model = qobject_cast<ux::EndpointModel*>(provider.endpoints());
    REQUIRE(model, "the pending target belongs to the actual source EndpointModel");
    model->clear();
    REQUIRE(await([&] { return !selection.pending() && !opened(dialog); }) && !selection.confirm() &&
        activated == beforeReset && peer.requests() == resetRequests && peer.writes() == 0 && peer.commands() == 0 && peer.services() == 0,
        "model reset invalidates the persistent target and closes its dialog without stale selection, I/O or late confirmation");
    std::printf("Endpoint UI: %u checks passed\n", checks);
    return true;
#undef REQUIRE
}
