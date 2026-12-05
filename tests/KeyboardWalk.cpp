// S4-E: the main window walked with Tab and Shift+Tab, through the window's
// own key events (never the desktop's input), in every perspective, connected
// to the emulated device. Each stop must be a control the user can see and
// use, with a name a screen reader says; the walk must close into one cycle
// with no trap (a control that keeps Tab), and Shift+Tab must walk the same
// stops back. Every stop is printed, so a failure names the control. MIT.
#include "KeyboardWalk.hpp"
#include "App.hpp"
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QPointer>
#include <QtCore/QThread>
#include <QtGui/QAccessible>
#include <QtGui/QGuiApplication>
#include <QtGui/QKeyEvent>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <algorithm>
#include <cstdio>
#include <functional>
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
// round again, at most limit. trapped names the stop that kept Tab.
std::vector<Stop> walk(QQuickWindow& window, int limit, QString& trapped)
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
        key(window, Qt::Key_Tab);
    }
    trapped = QStringLiteral("(more than %1 stops)").arg(limit);
    return stops;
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

    for (const auto& perspective : {QStringLiteral("measure"), QStringLiteral("files"), QStringLiteral("diagnose")}) {
        app.workspaceState().switchTo(perspective);
        settle(300);
        window.requestActivate();
        await([&] { return QGuiApplication::focusWindow() == &window; }, 3000);
        window.contentItem()->forceActiveFocus();
        settle();
        key(window, Qt::Key_Tab);
        QString trapped;
        const auto stops = walk(window, 400, trapped);
        std::printf("%s: %zu stops\n", qPrintable(perspective), stops.size());
        int index = 0;
        for (const auto& stop : stops)
            std::printf("  %3d %-40s %s\n", index++, qPrintable(stop.what), qPrintable(stop.spoken));
        check(trapped.isEmpty() && stops.size() >= 3,
              QStringLiteral("%1: Tab closes into one cycle of %2 stops%3")
                  .arg(perspective)
                  .arg(stops.size())
                  .arg(trapped.isEmpty() ? QString() : QStringLiteral(", kept at %1").arg(trapped)));
        for (const auto& stop : stops) {
            check(stop.usable,
                  QStringLiteral("%1: %2 is seen and enabled when it takes focus").arg(perspective, stop.what));
            check(!stop.spoken.trimmed().isEmpty(),
                  QStringLiteral("%1: %2 has a name a screen reader says").arg(perspective, stop.what));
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
        check(back, QStringLiteral("%1: Shift+Tab walks the same stops back").arg(perspective));
    }
    app.workspaceState().switchTo(QStringLiteral("measure"));
    if (!screenshot.isEmpty())
        window.grabWindow().save(screenshot);
    app.connection().disconnect();
    QAccessible::setActive(wasActive);
    std::printf("keyboard walk: %u failed\n", failed);
    return failed == 0;
}
