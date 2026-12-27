// Values dragged with the mouse onto the Plot: from the Device tree, one the
// Watchlist reads and one it does not, and from the Watchlist, as a list and
// as a tree. In the program's own window, where the docks lie under the
// panels: the library's own checks have the panels alone.
//
// Drawn offscreen, where a drag has no system to carry it: that one begins is
// seen on the row, and what it carries is then handed to the Plot as a window
// gets it. The desktop's own mouse is not touched. MIT.
#include "PlotDrops.hpp"
#include "App.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <Telemetry/UX/PlotFeed.hpp>
#include <Telemetry/UX/TreeDrops.hpp>
#include <Telemetry/UX/WatchTraces.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QThread>
#include <QtCore/QMimeData>
#include <QtGui/QDragEnterEvent>
#include <QtQml/QJSValue>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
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

bool await(const std::function<bool()>& done, int milliseconds = 4000)
{
    QElapsedTimer time;
    time.start();
    while (!done() && time.elapsed() < milliseconds)
        settle(5);
    return done();
}

bool shown(const QQuickItem* item)
{
    for (auto* at = item; at; at = at->parentItem())
        if (!at->isVisible())
            return false;
    return item && item->width() > 0 && item->height() > 0;
}

QQuickItem* onShow(QQuickItem* from, const std::function<bool(QQuickItem*)>& wanted)
{
    if (wanted(from) && shown(from))
        return from;
    for (auto* child : from->childItems())
        if (auto* found = onShow(child, wanted))
            return found;
    return nullptr;
}

QQuickItem* named(QQuickItem* from, const QString& name)
{
    return from ? onShow(from, [&](QQuickItem* item) { return item->objectName() == name; }) : nullptr;
}

QPoint centre(const QQuickItem* item, qreal x)
{
    return item->mapToScene(QPointF(x, item->height() / 2)).toPoint();
}

// Presses the row, moves past the threshold and releases. Gives what the drag
// that began carries; nothing when none began.
QVariantMap lifted(QQuickWindow& window, QQuickItem* row)
{
    const auto from = row->mapToScene(QPointF(row->width() / 4, row->height() / 2)).toPoint();
    QVariantMap carried;
    QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, from);
    for (int step = 1; step <= 10; ++step) {
        QTest::mouseMove(&window, from + QPoint(step * 5, -step * 5));
        settle(10);
        const auto of = [&](const char* type) -> QObject* {
            for (auto* child : row->children())
                if (child->inherits(type))
                    return child;
            return nullptr;
        };
        // The row's DragHandler, and its Drag attached to it.
        const auto* handler = of("QQuickDragHandler");
        const auto* attached = of("QQuickDragAttached");
        if (carried.isEmpty() && handler && attached && handler->property("active").toBool()) {
            auto data = attached->property("mimeData");
            if (data.metaType() == QMetaType::fromType<QJSValue>())
                data = data.value<QJSValue>().toVariant();
            carried = data.toMap();
        }
    }
    QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, from + QPoint(50, -50));
    settle(50);
    return carried;
}

// Hands it to whatever is there in the window; the words shown over it first.
QString dropped(QQuickWindow& window, QPoint at, const QVariantMap& carried)
{
    QMimeData data;
    for (auto it = carried.cbegin(); it != carried.cend(); ++it)
        data.setData(it.key(), it.value().toString().toUtf8());
    QDragEnterEvent enter(at, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &enter);
    QDragMoveEvent move(at, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &move);
    auto* words = named(window.contentItem(), QStringLiteral("plotDropText"));
    const auto said = words ? words->property("text").toString() : QString();
    QDropEvent drop(at, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &drop);
    return said;
}
} // namespace

bool runPlotDropsCheck(telemetry_client::App& app, QQuickWindow& window, const QString& screenshot)
{
    unsigned failed = 0;
    const auto check = [&](bool ok, const QString& description) {
        std::printf("plot drops %s: %s\n", ok ? "PASS" : "FAIL", qPrintable(description));
        std::fflush(stdout);
        if (!ok)
            ++failed;
        return ok;
    };
    auto* root = app.root();
    auto* controller = root ? root->findChild<QObject*>(QStringLiteral("connectionController")) : nullptr;
    QMetaObject::invokeMethod(controller, "select", Q_ARG(QVariant, QStringLiteral("emulated")), Q_ARG(QVariant, QVariantMap{}));
    QMetaObject::invokeMethod(controller, "connectSelected");
    if (!check(controller && await([&] {
                   return app.connection().ready() && !app.connection().busy() && !app.deviceFiles().loading();
               }, 15000),
               QStringLiteral("the emulated device is connected")))
        return false;
    auto& device = app.device();
    auto* traces = device.plot()->traces();
    const QString read = QStringLiteral("measure/Voltage"), unread = QStringLiteral("measure/Power");
    device.addWatchPaths({read, QStringLiteral("measure/Current")});
    device.setWatchIntervalMs(200);
    device.startWatch();
    auto* content = window.contentItem();
    auto* plot = named(content, QStringLiteral("livePlot"));
    if (!check(plot && await([&] { return device.watchPace().value(QStringLiteral("cycles")).toInt() > 2; }),
               QStringLiteral("the Plot is on show and the Watchlist reads")))
        return false;
    check(plot->property("adds").toBool(), QStringLiteral("+ Value is offered on the Plot"));
    // A row by the path it stands for, in whichever list.
    const auto row = [&](const QString& list, const QString& path) {
        return onShow(content, [&](QQuickItem* item) {
            if (item->objectName() != list)
                return false;
            const auto name = item->property("name").toString();
            return item->property("pathText").toString() == path || name == path || name == path.section(QLatin1Char('/'), -1);
        });
    };
    const auto dragged = [&](const QString& list, const QString& path, const QString& words) {
        traces->unplotMany(traces->plotted());
        const auto watched = device.watchCount();
        auto* at = row(list, path);
        if (!check(at != nullptr, QStringLiteral("%1: the row of %2 is on show").arg(words, path)))
            return;
        const auto carried = lifted(window, at);
        if (!check(!carried.isEmpty(), QStringLiteral("%1: a drag of %2 begins").arg(words, path)))
            return;
        const auto said = dropped(window, centre(plot, plot->width() / 2), carried);
        (void)await([&] { return !traces->plotted().isEmpty(); }, 1500);
        check(traces->plotted() == QStringList{path}, QStringLiteral("%1: %2 is drawn; over the Plot: \"%3\", then \"%4\"")
                                                          .arg(words, path, said, plot->property("notice").toString()));
        const auto had = traces->count(path);
        check(await([&] { return traces->count(path) > had + 2; }), QStringLiteral("%1: its readings come").arg(words));
        check(device.watchCount() == watched, QStringLiteral("%1: the Watchlist is as it was").arg(words));
    };
    dragged(QStringLiteral("watchlistRow"), read, QStringLiteral("Watchlist, a list"));
    if (auto* tree = named(content, QStringLiteral("watchViewTree")))
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, centre(tree, tree->width() / 2));
    settle(300);
    auto* unit = named(row(QStringLiteral("watchlistRow"), read), QStringLiteral("watchValueUnit"));
    check(unit && unit->property("text").toString() == QStringLiteral("V"), QStringLiteral("Watchlist, a tree: a value keeps its unit"));
    dragged(QStringLiteral("watchlistRow"), read, QStringLiteral("Watchlist, a tree"));
    if (!screenshot.isEmpty())
        (void)window.grabWindow().save(screenshot);
    if (auto* group = row(QStringLiteral("endpointRow"), QStringLiteral("measure"))) {
        for (auto* view = group->parentItem(); view; view = view->parentItem())
            if (view->inherits("QQuickTreeView"))
                QMetaObject::invokeMethod(view, "expand", Q_ARG(int, group->property("row").toInt()));
    }
    settle(300);
    dragged(QStringLiteral("endpointRow"), read, QStringLiteral("Device tree, a watched value"));
    dragged(QStringLiteral("endpointRow"), unread, QStringLiteral("Device tree, one that is not watched"));

    // Plot 2 has its own curves, from the Watchlist and from the tree. A group larger than what
    // it has free it refuses in words, and changes nothing.
    QVariant opened;
    QMetaObject::invokeMethod(root, "newPlot", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, QVariant()));
    settle(400);
    auto* second = named(content, QStringLiteral("livePlot2"));
    if (check(second != nullptr, QStringLiteral("Plot 2 is on show"))) {
        auto* its = second->property("traces").value<telemetry::ux::WatchTraces*>();
        const auto drop = [&](const QString& list, const QString& path) {
            auto* at = row(list, path);
            const auto carried = at ? lifted(window, at) : QVariantMap{};
            if (!carried.isEmpty())
                (void)dropped(window, centre(second, second->width() / 2), carried);
            settle(200);
            return !carried.isEmpty();
        };
        const auto before = traces->plotted();
        check(drop(QStringLiteral("watchlistRow"), read) && its && its->plotted() == QStringList{read} && traces->plotted() == before,
              QStringLiteral("Plot 2: %1 dragged from the Watchlist is drawn there and not on the first Plot").arg(read));
        check(second->property("adds").toBool(), QStringLiteral("Plot 2: + Value is offered"));
        const auto watched = device.watchCount();
        const QStringList both{read, unread};
        check(drop(QStringLiteral("endpointRow"), unread) && its && its->plotted() == both && traces->plotted() == before && device.watchCount() == watched,
              QStringLiteral("Plot 2: %1 dragged from the Device tree is drawn there, the Watchlist as it was").arg(unread));
        const auto had = its ? its->count(unread) : 0;
        check(its && await([&] { return its->count(unread) > had + 2; }), QStringLiteral("Plot 2: its readings come"));
        check(drop(QStringLiteral("endpointRow"), QStringLiteral("signals")) && its && its->plotted() == both && device.watchCount() == watched &&
                  !second->property("notice").toString().isEmpty(),
              QStringLiteral("Plot 2: the group signals is refused in words, nothing changed: \"%1\"").arg(second->property("notice").toString()));
        // The tree's menu and keys plot on the Plot last in focus, as the Watchlist's do.
        auto* tree = root->findChild<QObject*>(QStringLiteral("endpointTreePane"));
        auto* drops = tree ? tree->property("drops").value<telemetry::ux::TreeDrops*>() : nullptr;
        check(drops && device.drops() && drops == device.drops()->forPlot(its), QStringLiteral("the Device tree's menu plots on Plot 2, the one last in focus"));
        // What Plot 2 has no room for goes to a new one.
        check(second->property("newPlotAvailable").toBool(), QStringLiteral("Plot 2 can offer another Plot"));
        QMetaObject::invokeMethod(second, "newPlot", Q_ARG(QVariant, QVariant(QStringList{unread})));
        settle(400);
        auto* third = named(content, QStringLiteral("livePlot3"));
        auto* thirds = third ? third->property("traces").value<telemetry::ux::WatchTraces*>() : nullptr;
        check(thirds && thirds->plotted() == QStringList{unread} && its && its->plotted() == both,
              QStringLiteral("Plot 3 opens with %1").arg(unread));
        // Closed, a Plot goes on reading its curves, so that they have no gap when it is opened again:
        // View says so of what is read for it alone, while something is read.
        const auto dockOf = [&](const char* number) { return QQmlExpression(qmlContext(root), root, QStringLiteral("plotDock") + QString::fromLatin1(number)).evaluate().value<QObject*>(); };
        const auto viewSays = [&](const char* number) {
            auto* bar = root->property("menuBar").value<QObject*>();
            // The words of its item as the menu opens; the bar itself is not opened.
            return QQmlExpression(qmlContext(bar), bar, QStringLiteral(R"JS((function() {
                function scan(menu) {
                    for (let i = 0; i < menu.count; ++i) {
                        const item = menu.itemAt(i)
                        if (item && item.objectName === "viewPanel_plot%1") return item
                        const found = item && item.subMenu ? scan(item.subMenu) : null
                        if (found) return found
                    }
                    return null
                }
                for (let i = 0; i < count; ++i) {
                    const found = scan(menuAt(i))
                    if (found) { menuAt(i).aboutToShow(); return found.text }
                }
                return ""
            })())JS").arg(QString::fromLatin1(number))).evaluate().toString();
        };
        auto *two = dockOf("2"), *three = dockOf("3");
        const auto closeAndShow = [&](QObject* dock, const char* what) { if (dock) QMetaObject::invokeMethod(dock, what); settle(100); };
        closeAndShow(three, "close");
        closeAndShow(two, "close");
        const auto shared = viewSays("2"); // the first Plot has it as well, and is open
        traces->unplot(unread);
        const auto alone = viewSays("2");
        device.stopWatch();
        (void)await([&] { return !device.watchActive(); });
        const auto resting = viewSays("2");
        device.startWatch();
        (void)traces->plot(unread);
        closeAndShow(three, "show");
        closeAndShow(two, "show");
        check(shared == QStringLiteral("Plot &2") && alone == QStringLiteral("Plot &2 (closed, still reads 1 value)") && resting == QStringLiteral("Plot &2"),
              QStringLiteral("View says what a closed Plot still reads for itself: \"%1\"; what an open Plot has too: \"%2\"; while nothing is read: \"%3\"").arg(alone, shared, resting));
        // Its curves are its own for as long as the window lives: a read in Details, and the
        // device that goes and comes back, change nothing of them.
        const auto keeps = [&](const QString& after) {
            settle(200);
            auto* now = second->property("traces").value<telemetry::ux::WatchTraces*>();
            check(now && now == its && now->plotted() == both,
                  QStringLiteral("Plot 2 keeps its curve after %1: \"%2\"").arg(after, now ? now->plotted().join(QStringLiteral(", ")) : QString()));
        };
        const std::function<QModelIndex(const QModelIndex&, const QString&)> find = [&](const QModelIndex& parent, const QString& path) {
            auto* model = device.endpoints();
            for (int i = 0; i < model->rowCount(parent); ++i) {
                const auto index = model->index(i, 0, parent);
                if (model->data(index, telemetry::ux::EndpointModel::PathRole).toString() == path)
                    return index;
                if (const auto inside = find(index, path); inside.isValid())
                    return inside;
            }
            return QModelIndex{};
        };
        check(device.selectEndpoint(find({}, unread)) && device.refresh() && await([&] { return !device.busy(); }),
              QStringLiteral("%1 is read in Details").arg(unread));
        keeps(QStringLiteral("a read in Details"));
        QMetaObject::invokeMethod(controller, "connectOrDisconnect");
        check(await([&] { return !app.connection().ready(); }), QStringLiteral("the device is gone"));
        keeps(QStringLiteral("the device went"));
        QMetaObject::invokeMethod(controller, "connectSelected");
        check(await([&] { return app.connection().ready() && !app.connection().busy(); }, 15000), QStringLiteral("the device is back"));
        keeps(QStringLiteral("the device came back"));
    }
    return failed == 0;
}
