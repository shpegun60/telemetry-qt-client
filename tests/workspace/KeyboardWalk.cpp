// S4-E: the main window walked with Tab and Shift+Tab, through the window's
// own key events (never the desktop's input), in every perspective, connected
// to the emulated device. Each stop must be a control the user can see and
// use, with a name a screen reader says; the walk must close into one cycle
// with no trap (a control that keeps Tab), and Shift+Tab must walk the same
// stops back. Every stop is printed, so a failure names the control. A last
// walk has every pane open; every text drawn on the way - not connected, in
// each perspective, at each stop with the focus and with the pointer over it
// - is held to WCAG 2.2 contrast as the window draws it. MIT.
#include "KeyboardWalk.hpp"
#include "App.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include "ScreenContrast.hpp"
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QPointer>
#include <QtCore/QSet>
#include <QtCore/QThread>
#include <QtGui/QAccessible>
#include <QtGui/QGuiApplication>
#include <QtGui/QKeyEvent>
#include <QtGui/QMouseEvent>
#include <QtQml/QJSValue>
#include <QtQml/QQmlComponent>
#include <QtQml/QQmlEngine>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <vector>

namespace {
void settle(int milliseconds = 40)
{
    QElapsedTimer time;
    time.start();
    while (time.elapsed() < milliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
}

bool await(const std::function<bool()>& done, int milliseconds = 15000)
{
    QElapsedTimer time;
    time.start();
    while (!done() && time.elapsed() < milliseconds)
        settle(1);
    return done();
}

QVariant qml(QObject* object, const char* method, const QVariant& value = {}, const QVariant& second = {})
{
    QVariant result;
    if (second.isValid())
        QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, value), Q_ARG(QVariant, second));
    else if (value.isValid())
        QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, value));
    else
        QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result));
    return result;
}

// The name a screen reader says: the accessible interface's, which a
// control fills from its text when Accessible.name is not set.
QString spokenName(QQuickItem* item)
{
    auto* face = item ? QAccessible::queryAccessibleInterface(item) : nullptr;
    return face ? face->text(QAccessible::Name) : QString();
}

// A key, as the window's own event; the window is made the active one first,
// since a key reaches focus only there.
void key(QQuickWindow& window, int code, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
    if (QGuiApplication::focusWindow() != &window) {
        window.requestActivate();
        await([&] { return QGuiApplication::focusWindow() == &window; }, 2000);
    }
    QKeyEvent press(QEvent::KeyPress, code, modifiers);
    QKeyEvent release(QEvent::KeyRelease, code, modifiers);
    QGuiApplication::sendEvent(&window, &press);
    QGuiApplication::sendEvent(&window, &release);
    settle();
}

// The item with the keys. A window that is not the active one has none: the
// checks run on a desktop in use, where another program can take the
// foreground between two keys. Then the window is made active again (its
// focus comes back) and the note says so; no item with the keys while the
// window is active stays a finding.
QQuickItem* focused(QQuickWindow& window)
{
    if (!window.activeFocusItem() && QGuiApplication::focusWindow() != &window) {
        std::printf("  (the window lost the foreground; made active again)\n");
        window.requestActivate();
        await([&] { return QGuiApplication::focusWindow() == &window && window.activeFocusItem(); }, 3000);
    }
    return window.activeFocusItem();
}

// Seen: the item and every item above it visible, of some size, and within
// the window.
bool seen(QQuickItem* item)
{
    if (!item || item->width() <= 0 || item->height() <= 0)
        return false;
    for (auto* at = item; at; at = at->parentItem())
        if (!at->isVisible() || at->opacity() <= 0)
            return false;
    const auto box = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    const QRectF window(0, 0, item->window()->width(), item->window()->height());
    return box.intersects(window);
}

QString describe(QQuickItem* item)
{
    if (!item)
        return QStringLiteral("(none)");
    QString name = item->objectName();
    if (name.isEmpty())
        name = QString::fromLatin1(item->metaObject()->className());
    return name;
}

struct Stop {
    QPointer<QQuickItem> item;
    QString what, spoken;
    // Seen and enabled when it took the focus (a field that closes when the
    // focus leaves it is gone by the end of the walk).
    bool usable = false;
};

// One walk forwards from where the focus is: the stops until the first comes
// round again, at most limit. trapped names the stop that kept Tab. atStop
// sees each new stop while it has the focus.
std::vector<Stop> walk(QQuickWindow& window, int limit, QString& trapped,
                       const std::function<void(const Stop&)>& atStop = {})
{
    std::vector<Stop> stops;
    for (int i = 0; i < limit; ++i) {
        auto* at = focused(window);
        if (!stops.empty() && at == stops.front().item)
            return stops;
        const bool again = std::any_of(stops.begin(), stops.end(), [&](const Stop& stop) { return stop.item == at; });
        if (again || !at) {
            trapped = describe(at);
            return stops;
        }
        stops.push_back({at, describe(at), spokenName(at), seen(at) && at->isEnabled()});
        if (atStop)
            atStop(stops.back());
        key(window, Qt::Key_Tab);
    }
    trapped = QStringLiteral("(more than %1 stops)").arg(limit);
    return stops;
}

// The pointer over the middle of an item and away again, as the window's own
// events: the hover state, never the desktop's cursor.
void hover(QQuickWindow& window, QQuickItem* item)
{
    const QPointF at = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
    QMouseEvent move(QEvent::MouseMove, at, window.mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QGuiApplication::sendEvent(&window, &move);
    settle();
}

void unhover(QQuickWindow& window)
{
    QEvent leave(QEvent::Leave);
    QGuiApplication::sendEvent(&window, &leave);
    settle(1);
}

// The measurement proved on two planted labels of known colours on a known
// fill: grey on the window's dark (about 1.8:1) must be found at its ratio,
// the primary text (about 15:1) must pass.
bool contrastMeasuresPlanted(telemetry_client::App& app, QQuickWindow& window, QString& note)
{
    auto* engine = qmlEngine(app.root());
    if (!engine)
        return false;
    QQmlComponent component(engine);
    component.setData(R"(import QtQuick
Rectangle {
    objectName: "plantedFill"
    x: 40; y: 40; z: 100000; width: 240; height: 60; color: "#11151c"
    Text { objectName: "plantedLow"; x: 8; y: 6; text: "Planted low contrast"; color: "#3a4a5a"; font.pixelSize: 14 }
    Text { objectName: "plantedHigh"; x: 8; y: 32; text: "Planted primary text"; color: "#e8edf5"; font.pixelSize: 14 }
})",
                      QUrl());
    std::unique_ptr<QObject> planted(component.create());
    auto* fill = qobject_cast<QQuickItem*>(planted.get());
    if (!fill) {
        note = component.errorString();
        return false;
    }
    fill->setParentItem(window.contentItem());
    settle(100);
    ScreenContrast probe;
    probe.measure(window, QStringLiteral("planted"), fill);
    const double expected = ScreenContrast::ratio(QColor("#3a4a5a"), QColor("#11151c"));
    bool low = false, high = true;
    for (const auto& finding : probe.findings()) {
        if (finding.what == QStringLiteral("plantedLow"))
            low = std::abs(finding.ratio - expected) < 0.1 && finding.background == QColor("#11151c");
        if (finding.what == QStringLiteral("plantedHigh"))
            high = false;
        note += QStringLiteral(" %1 %2:1 (%3 on %4)")
                    .arg(finding.what)
                    .arg(finding.ratio, 0, 'f', 2)
                    .arg(finding.foreground.name(), finding.background.name());
    }
    note = QStringLiteral("expected %1:1, %2 measured;%3").arg(expected, 0, 'f', 2).arg(probe.measured()).arg(note);
    fill->setParentItem(nullptr);
    planted.reset();
    settle();
    return low && high && probe.measured() == 2;
}
} // namespace

bool runKeyboardWalkCheck(telemetry_client::App& app, QQuickWindow& window, const QString& screenshot)
{
    unsigned failed = 0;
    const auto check = [&](bool ok, const QString& description) {
        std::printf("keyboard walk %s: %s\n", ok ? "PASS" : "FAIL", qPrintable(description));
        if (!ok)
            ++failed;
        return ok;
    };
    // Accessibility on, as with a screen reader running: the controls fill
    // their accessible names only then.
    const bool wasActive = QAccessible::isActive();
    QAccessible::setActive(true);
    auto* root = app.root();
    ScreenContrast contrast;
    QString planted;
    const bool plantedFound = contrastMeasuresPlanted(app, window, planted);
    check(plantedFound,
          QStringLiteral("the contrast measurement finds a planted low-contrast label at its ratio and passes a "
                         "high one (%1)")
              .arg(planted.trimmed()));
    // Before a connection: the window a user meets first, its controls
    // disabled until there is a device.
    window.requestActivate();
    settle(300);
    contrast.measure(window, QStringLiteral("not connected"));
    // Connected to the emulated device, so the panels hold what a user meets.
    auto* controller = root ? root->findChild<QObject*>(QStringLiteral("connectionController")) : nullptr;
    qml(controller, "select", QStringLiteral("emulated"), QVariantMap{});
    qml(controller, "connectSelected");
    if (!check(controller && await([&] {
                   return app.connection().ready() && !app.connection().busy() && !app.deviceFiles().loading();
               }),
               QStringLiteral("the emulated device is connected and discovered")))
        return false;
    settle(300);

    // One walk: Tab round the window and Shift+Tab back, with each stop's
    // text measured while it has the focus and while the pointer is over it
    // (once per control: a later walk meets the same stops again).
    QSet<QQuickItem*> measuredStops;
    const auto pass = [&](const QString& label) {
        window.requestActivate();
        await([&] { return QGuiApplication::focusWindow() == &window; }, 3000);
        contrast.measure(window, label);
        window.contentItem()->forceActiveFocus();
        settle();
        key(window, Qt::Key_Tab);
        QString trapped;
        const auto stops = walk(window, 400, trapped, [&](const Stop& stop) {
            if (!stop.item || measuredStops.contains(stop.item))
                return;
            measuredStops.insert(stop.item);
            contrast.measure(window, QStringLiteral("%1, focus on %2").arg(label, stop.what), stop.item);
            hover(window, stop.item);
            contrast.measure(window, QStringLiteral("%1, pointer over %2").arg(label, stop.what), stop.item);
            unhover(window);
        });
        std::printf("%s: %zu stops\n", qPrintable(label), stops.size());
        int index = 0;
        for (const auto& stop : stops)
            std::printf("  %3d %-40s %s\n", index++, qPrintable(stop.what), qPrintable(stop.spoken));
        check(trapped.isEmpty() && stops.size() >= 3,
              QStringLiteral("%1: Tab closes into one cycle of %2 stops%3")
                  .arg(label)
                  .arg(stops.size())
                  .arg(trapped.isEmpty() ? QString() : QStringLiteral(", kept at %1").arg(trapped)));
        for (const auto& stop : stops) {
            check(stop.usable, QStringLiteral("%1: %2 is seen and enabled when it takes focus").arg(label, stop.what));
            check(!stop.spoken.trimmed().isEmpty(),
                  QStringLiteral("%1: %2 has a name a screen reader says").arg(label, stop.what));
        }
        // Shift+Tab walks the same stops back: the walk ended on the first.
        bool back = !stops.empty() && focused(window) == stops.front().item;
        for (std::size_t at = 0, step = 0; back && step < stops.size(); ++step) {
            key(window, Qt::Key_Backtab, Qt::ShiftModifier);
            const auto expected = (at + stops.size() - 1) % stops.size();
            back = focused(window) == stops[expected].item;
            if (!back)
                std::printf("  Shift+Tab from %s reached %s, expected %s\n", qPrintable(stops[at].what),
                            qPrintable(describe(focused(window))), qPrintable(stops[expected].what));
            at = expected;
        }
        check(back, QStringLiteral("%1: Shift+Tab walks the same stops back").arg(label));
        return stops;
    };

    for (const auto& perspective : {QStringLiteral("measure"), QStringLiteral("files"), QStringLiteral("diagnose")}) {
        app.workspaceState().switchTo(perspective);
        settle(300);
        pass(perspective);
    }

    // Every pane open at once in Measure: the panes a perspective leaves
    // closed (Problems, Transfers, the Batch, Details and the rest) join the
    // walk, each in the window rather than floating beside it.
    app.workspaceState().switchTo(QStringLiteral("measure"));
    settle(300);
    auto* views = root->findChild<QObject*>(QStringLiteral("workspaceViews"));
    QVariant keys = qml(views, "keys");
    if (keys.metaType() == QMetaType::fromType<QJSValue>())
        keys = keys.value<QJSValue>().toVariant();
    QStringList opened, refused;
    for (const auto& name : keys.toStringList())
        (qml(views, "show", name).toBool() ? opened : refused) << name;
    settle(400);
    check(views && opened.size() >= 4 && refused.isEmpty(),
          QStringLiteral("every pane opens: %1%2")
              .arg(opened.join(QStringLiteral(", ")))
              .arg(refused.isEmpty() ? QString() : QStringLiteral("; refused: %1").arg(refused.join(QStringLiteral(", ")))));
    for (const auto& name : {QStringLiteral("problems"), QStringLiteral("transfers"), QStringLiteral("batch"),
                             QStringLiteral("details")}) {
        QVariant entry = qml(views, "entry", name);
        if (entry.metaType() == QMetaType::fromType<QJSValue>())
            entry = entry.value<QJSValue>().toVariant();
        auto* dock = entry.toMap().value(QStringLiteral("dock")).value<QObject*>();
        check(dock && dock->property("isOpen").toBool() && !dock->property("isFloating").toBool(),
              QStringLiteral("every pane open: %1 is open in the window, not floating").arg(name));
    }
    // A docked pane shows its controls only while its tab is in front, so
    // each of them is brought to the front in turn and walked; the walk must
    // reach its controls when it has any.
    const struct {
        const char* key;
        const char* title;
        const char* marker; // the pane's own item: its QML type or object name
    } fronts[]{{"problems", "Problems", "TelemetryProblemsPanel"},
               {"transfers", "Transfers", "DeviceTransfersPanel"},
               {"batch", "the Batch", "BatchPanel"},
               {"arrays", "Arrays", "arraysPanel"},
               {"details", "Details", "detailsPanel"}};
    const auto isPane = [](const QQuickItem* item, const QString& marker) {
        const QString type = QString::fromLatin1(item->metaObject()->className());
        return item->objectName() == marker || type == marker || type.startsWith(marker + QStringLiteral("_QML"));
    };
    // Details shows a Field and the Batch holds an item, with changes
    // allowed, so their editors are on screen to be walked.
    auto& device = app.device();
    auto* endpoints = device.endpoints();
    const std::function<QModelIndex(const QModelIndex&)> findConfig = [&](const QModelIndex& parent) -> QModelIndex {
        for (int row = 0; endpoints && row < endpoints->rowCount(parent); ++row) {
            const auto index = endpoints->index(row, 0, parent);
            if (endpoints->data(index, telemetry::ux::EndpointModel::IsEndpointRole).toBool() &&
                endpoints->data(index, telemetry::ux::EndpointModel::PathRole).toString() == QStringLiteral("device/Config"))
                return index;
            if (const auto child = findConfig(index); child.isValid())
                return child;
        }
        return {};
    };
    device.setAllowMutations(true);
    const bool chosen = device.selectEndpoint(findConfig({})) && device.refresh() &&
                        await([&] { return !device.busy(); }) &&
                        device.addBatchPaths({QStringLiteral("device/Config")}).value(QStringLiteral("added")).toInt() == 1;
    check(chosen, QStringLiteral("every pane open: Details shows device/Config and the Batch holds it"));
    settle(300);
    for (const auto& front : fronts) {
        const QString marker = QString::fromLatin1(front.marker);
        if (QByteArray(front.key) == "batch") {
            device.selectBatch(0);
            settle(200);
        }
        // This model has no array: a path that names none has every control of
        // the tab and its words on screen all the same.
        if (QByteArray(front.key) == "arrays")
            qml(app.root(), "showArray", QStringLiteral("device/Config"));
        qml(views, "show", QString::fromLatin1(front.key));
        settle(300);
        // The pane's item, and how many controls in it take Tab.
        QQuickItem* pane = nullptr;
        const std::function<void(QQuickItem*)> find = [&](QQuickItem* item) {
            if (pane || !item->isVisible())
                return;
            if (isPane(item, marker) && seen(item)) {
                pane = item;
                return;
            }
            for (auto* child : item->childItems())
                find(child);
        };
        find(window.contentItem());
        int focusable = 0;
        const std::function<void(QQuickItem*)> count = [&](QQuickItem* item) {
            if (!item->isVisible())
                return;
            if (item->activeFocusOnTab() && item->isEnabled() && seen(item))
                ++focusable;
            for (auto* child : item->childItems())
                count(child);
        };
        if (pane)
            count(pane);
        const auto stops = pass(QStringLiteral("every pane open, %1 in front").arg(QString::fromLatin1(front.title)));
        const bool reached = std::any_of(stops.begin(), stops.end(), [&](const Stop& stop) {
            for (auto* at = stop.item.data(); at; at = at->parentItem())
                if (at == pane)
                    return true;
            return false;
        });
        check(pane && (focusable == 0 || reached),
              QStringLiteral("every pane open: %1 in front is shown, and the walk %2")
                  .arg(QString::fromLatin1(front.title))
                  .arg(focusable == 0 ? QStringLiteral("finds nothing in it that takes Tab")
                                      : QStringLiteral("reaches its controls (%1 take Tab)").arg(focusable)));
    }
    if (!screenshot.isEmpty())
        window.grabWindow().save(screenshot);
    device.clearBatch();
    device.setAllowMutations(false);
    qml(root, "resetLayout");
    settle(200);

    // Contrast in every state the walk met.
    for (const auto& finding : contrast.findings())
        std::printf("  contrast %.2f:1 < %.1f:1  %s \"%s\" (%s on %s) in %s\n", finding.ratio, finding.needed,
                    qPrintable(finding.what), qPrintable(finding.text), qPrintable(finding.foreground.name()),
                    qPrintable(finding.background.name()), qPrintable(finding.state));
    check(contrast.findings().empty() && contrast.measured() > 100,
          QStringLiteral("every text drawn in every state meets WCAG 2.2 contrast: %1 texts measured, %2 below, %3 "
                         "of disabled controls exempt")
              .arg(contrast.measured())
              .arg(contrast.findings().size())
              .arg(contrast.exempt()));

    app.workspaceState().switchTo(QStringLiteral("measure"));
    app.connection().disconnect();
    QAccessible::setActive(wasActive);
    std::printf("keyboard walk: %u failed\n", failed);
    return failed == 0;
}
