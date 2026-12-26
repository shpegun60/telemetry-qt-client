// NT-1: one row menu. In every window that lists rows - the Device tree,
// Details, the Watchlist, the Batch, Files, the Viewer's trees - the Menu key
// opens the current row's menu at that row; Down goes only to items one can
// see; a hidden section leaves no separator behind; Copy path names the same
// key everywhere and Properties comes last; a tree's menu folds and opens the
// branch; Esc gives the keyboard back to the rows. MIT.
#include "RowMenus.hpp"
#include "App.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QItemSelectionModel>
#include <QtCore/QRegularExpression>
#include <QtCore/QThread>
#include <QtQml/QJSValue>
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

QVariant qml(QObject* object, const char* method, const QVariant& value = {})
{
    QVariant result;
    if (value.isValid())
        QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, value));
    else
        QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result));
    if (result.metaType() == QMetaType::fromType<QJSValue>())
        result = result.value<QJSValue>().toVariant();
    return result;
}

bool shown(const QQuickItem* item)
{
    for (auto* at = item; at; at = at->parentItem())
        if (!at->isVisible())
            return false;
    return item && item->width() > 0 && item->height() > 0;
}

// The item of that name on show; the Viewer loads its views, so the items are
// walked, not the objects' children.
QQuickItem* onShow(QQuickItem* from, const QString& name)
{
    if (from->objectName() == name && shown(from))
        return from;
    for (auto* child : from->childItems())
        if (auto* found = onShow(child, name))
            return found;
    return nullptr;
}

// The menu open now.
QObject* openMenu(QQuickItem* from)
{
    for (auto* object : from->children())
        if (object->inherits("QQuickMenu") && object->property("visible").toBool())
            return object;
    for (auto* child : from->childItems())
        if (auto* found = openMenu(child))
            return found;
    return nullptr;
}

QQuickItem* itemAt(QObject* menu, int index)
{
    QQuickItem* item = nullptr;
    QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem*, item), Q_ARG(int, index));
    return item;
}

QString plain(const QQuickItem* item)
{
    return item->property("text").toString().replace(QRegularExpression(QStringLiteral("&(?!&)")), QString());
}
} // namespace

bool runRowMenusCheck(telemetry_client::App& app, QQuickWindow& window, const QString& screenshot)
{
    unsigned failed = 0, menus = 0;
    const auto check = [&](bool ok, const QString& description) {
        std::printf("row menus %s: %s\n", ok ? "PASS" : "FAIL", qPrintable(description));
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
    device.setAllowMutations(true);
    device.addWatchPaths({QStringLiteral("device/Config"), QStringLiteral("measure/Voltage")});
    device.addBatchPaths({QStringLiteral("device/Config"), QStringLiteral("control/Reset")});
    auto* views = root->findChild<QObject*>(QStringLiteral("workspaceViews"));
    // Each panel is made when first shown; then the folded lists open.
    for (const auto& name : qml(views, "keys").toStringList())
        qml(views, "show", name);
    settle(300);
    for (auto* toggle : root->findChildren<QObject*>(QStringLiteral("batchToggle")))
        toggle->setProperty("checked", true);

    const auto select = [](QQuickItem* view, int row) {
        if (view->inherits("QQuickTreeView")) {
            QModelIndex index;
            QMetaObject::invokeMethod(view, "index", Q_RETURN_ARG(QModelIndex, index), Q_ARG(int, row), Q_ARG(int, 0));
            if (auto* selection = view->property("selectionModel").value<QItemSelectionModel*>())
                selection->setCurrentIndex(index, QItemSelectionModel::NoUpdate);
        } else
            view->setProperty("currentIndex", row);
        view->forceActiveFocus(Qt::TabFocusReason);
        settle();
    };
    const auto delegateAt = [](QQuickItem* view, int row) {
        QQuickItem* item = nullptr;
        if (view->inherits("QQuickTreeView"))
            QMetaObject::invokeMethod(view, "itemAtCell", Q_RETURN_ARG(QQuickItem*, item), Q_ARG(QPoint, QPoint(0, row)));
        else
            QMetaObject::invokeMethod(view, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, item), Q_ARG(int, row));
        return item;
    };

    // One row's menu, opened, walked and closed.
    const auto probe = [&](const QString& where, const QString& viewName, int row, bool tree, bool branch, bool properties) {
        auto* view = onShow(window.contentItem(), viewName);
        if (!check(view != nullptr, QStringLiteral("%1: its rows (%2) are on show").arg(where, viewName)))
            return;
        select(view, row);
        auto* at = delegateAt(view, row);
        if (!check(at != nullptr, QStringLiteral("%1: row %2 is there").arg(where).arg(row)))
            return;
        // Away from the row: a menu placed at the pointer would show it.
        QTest::keyClick(&window, Qt::Key_Menu);
        QObject* menu = nullptr;
        if (!check(await([&] { return (menu = openMenu(window.contentItem())) != nullptr; }),
                   QStringLiteral("%1: the Menu key opens the row's menu").arg(where)))
            return;
        ++menus;
        settle(120);
        auto* content = menu->property("contentItem").value<QQuickItem*>();
        auto* popup = content ? content->window() : nullptr;
        const QRectF rowBox(at->mapToGlobal(QPointF(0, 0)), QSizeF(at->width(), at->height()));
        const QRectF menuBox(content ? content->mapToGlobal(QPointF(0, 0)) : QPointF(),
                             content ? QSizeF(content->width(), content->height()) : QSizeF());
        check(menuBox.adjusted(0, -8, 0, 8).intersects(rowBox),
              QStringLiteral("%1: the menu opens at its row (row %2,%3 %4x%5; menu %6,%7 %8x%9)")
                  .arg(where).arg(rowBox.x(), 0, 'f', 0).arg(rowBox.y(), 0, 'f', 0).arg(rowBox.width(), 0, 'f', 0).arg(rowBox.height(), 0, 'f', 0)
                  .arg(menuBox.x(), 0, 'f', 0).arg(menuBox.y(), 0, 'f', 0).arg(menuBox.width(), 0, 'f', 0).arg(menuBox.height(), 0, 'f', 0));
        if (!screenshot.isEmpty() && popup) {
            const QFileInfo file(screenshot);
            QString name = where;
            name.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9]+")), QStringLiteral("-"));
            popup->grabWindow().save(file.dir().filePath(file.completeBaseName() + QLatin1Char('-') + name + QStringLiteral(".png")));
        }

        // What it shows, in order; "-" for a separator.
        QStringList lines;
        const int count = menu->property("count").toInt();
        for (int i = 0; i < count; ++i) {
            auto* item = itemAt(menu, i);
            if (!item || !item->isVisible() || item->height() <= 0)
                continue;
            lines << (item->inherits("QQuickMenuSeparator") ? QStringLiteral("-") : plain(item));
        }
        bool tidy = !lines.isEmpty() && lines.first() != QStringLiteral("-") && lines.last() != QStringLiteral("-");
        for (int i = 1; i < lines.size(); ++i)
            tidy = tidy && !(lines.at(i) == QStringLiteral("-") && lines.at(i - 1) == QStringLiteral("-"));
        std::printf("  %s: %s\n", qPrintable(where), qPrintable(QString(lines.join(QStringLiteral(" | "))).replace(QLatin1Char('\t'), QStringLiteral(" [")).replace(QStringLiteral(" | "), QStringLiteral(" | "))));
        check(tidy, QStringLiteral("%1: separators only between sections").arg(where));
        // No row here is an array of numbers (--arrays-check has those).
        check(!lines.contains(QStringLiteral("Show as a picture")), QStringLiteral("%1: no picture is offered of what is none").arg(where));
        for (const auto& line : lines)
            if (line.startsWith(QStringLiteral("Copy path")))
                check(line == QStringLiteral("Copy path\tAlt+Shift+C"),
                      QStringLiteral("%1: Copy path names the key every window has (\"%2\")").arg(where, QString(line).replace(QLatin1Char('\t'), QLatin1Char(' '))));
        // A branch opens and folds; a leaf has nothing under it to offer.
        const bool under = lines.contains(QStringLiteral("Expand all under\t*")) && lines.contains(QStringLiteral("Collapse all under\t-"));
        check(lines.contains(QStringLiteral("Collapse all")) == tree && under == branch,
              QStringLiteral("%1: the menu %2").arg(where, branch ? QStringLiteral("opens and folds the branch")
                                                        : tree ? QStringLiteral("folds the tree, and offers nothing under a leaf")
                                                               : QStringLiteral("has no folding in a list")));
        // What only a value has is not offered on a group - or left over from
        // the row an earlier menu was opened on.
        if (where.endsWith(QStringLiteral("a group")))
            check(lines.filter(QRegularExpression(QStringLiteral("^(Write the|Limits|Copy value|Properties)"))).isEmpty(),
                  QStringLiteral("%1: nothing a group cannot do is offered").arg(where));
        if (properties)
            check(!lines.isEmpty() && lines.last() == QStringLiteral("Properties\tAlt+Enter"),
                  QStringLiteral("%1: Properties is there, last").arg(where));
        if (properties)
            check(lines.size() > 1 && lines.at(lines.size() - 2) == QStringLiteral("-"),
                  QStringLiteral("%1: Properties stands apart").arg(where));
        if (where.endsWith(QStringLiteral("a folder")))
            check(lines.filter(QRegularExpression(QStringLiteral("^Open"))).isEmpty(),
                  QStringLiteral("%1: nothing only a file has is offered").arg(where));

        // Down through the whole menu: each stop is an item on show.
        QStringList hidden;
        int stops = 0, last = -2;
        for (int step = 0; step < count + 2; ++step) {
            QTest::keyClick(popup ? static_cast<QWindow*>(popup) : &window, Qt::Key_Down);
            settle(8);
            const int now = menu->property("currentIndex").toInt();
            if (now == last || now < 0)
                break;
            last = now;
            ++stops;
            auto* item = itemAt(menu, now);
            if (item && (!item->isVisible() || item->height() <= 0))
                hidden << plain(item);
        }
        check(stops > 0 && hidden.isEmpty(),
              hidden.isEmpty() ? QStringLiteral("%1: Down stops on %2 items, all on show").arg(where).arg(stops)
                               : QStringLiteral("%1: Down stops on hidden items: %2").arg(where, hidden.join(QStringLiteral(", ")).replace(QLatin1Char('\t'), QLatin1Char(' '))));
        QTest::keyClick(popup ? static_cast<QWindow*>(popup) : &window, Qt::Key_Escape);
        // Where the keyboard goes when the window is in front; another program
        // may be (someone works beside the check), and then the window only
        // remembers it.
        const auto onRows = [&] {
            auto* focus = window.activeFocusItem();
            return window.isActive() ? focus && (focus == view || view->isAncestorOf(focus)) : view->hasFocus();
        };
        const bool back = await([&] { return !menu->property("visible").toBool() && onRows(); });
        auto* holder = window.activeFocusItem();
        check(back, QStringLiteral("%1: Esc closes it and the rows have the keyboard again%2")
                        .arg(where, back ? QString()
                                         : QStringLiteral(" (menu open %1, window active %2, focus on %3)")
                                               .arg(menu->property("visible").toBool())
                                               .arg(window.isActive())
                                               .arg(holder ? QString::fromLatin1(holder->metaObject()->className()) + QLatin1Char(' ') + holder->objectName()
                                                           : QStringLiteral("nothing"))));
    };
    const auto show = [&](const char* view) {
        qml(views, "show", QString::fromLatin1(view));
        settle(250);
    };
    const auto expand = [&](const QString& viewName, int row) {
        if (auto* view = onShow(window.contentItem(), viewName)) {
            QMetaObject::invokeMethod(view, "expand", Q_ARG(int, row));
            settle(80);
        }
    };

    show("tree");
    expand(QStringLiteral("endpointTree"), 0);
    probe(QStringLiteral("Device tree, a group"), QStringLiteral("endpointTree"), 0, true, true, false);
    probe(QStringLiteral("Device tree, a Field"), QStringLiteral("endpointTree"), 1, true, false, true);

    show("details");
    const auto find = [&](const QString& path) {
        auto* endpoints = device.endpoints();
        const std::function<QModelIndex(const QModelIndex&)> in = [&](const QModelIndex& parent) -> QModelIndex {
            for (int row = 0; endpoints && row < endpoints->rowCount(parent); ++row) {
                const auto index = endpoints->index(row, 0, parent);
                if (endpoints->data(index, telemetry::ux::EndpointModel::IsEndpointRole).toBool() &&
                    endpoints->data(index, telemetry::ux::EndpointModel::PathRole).toString() == path)
                    return index;
                if (const auto child = in(index); child.isValid())
                    return child;
            }
            return {};
        };
        return in({});
    };
    device.selectEndpoint(find(QStringLiteral("device/Config")));
    device.refresh();
    await([&] { return !device.busy(); });
    settle(250);
    expand(QStringLiteral("valueTree"), 0);
    probe(QStringLiteral("Details, a struct"), QStringLiteral("valueTree"), 0, true, true, true);
    probe(QStringLiteral("Details, a value"), QStringLiteral("valueTree"), 1, true, false, true);

    show("watch");
    for (const bool asTree : {false, true}) {
        const std::function<void(QQuickItem*)> each = [&](QQuickItem* item) {
            if (QString::fromLatin1(item->metaObject()->className()).startsWith(QStringLiteral("WatchlistPanel_QML")))
                QMetaObject::invokeMethod(item, "showTree", Q_ARG(QVariant, asTree));
            for (auto* child : item->childItems())
                each(child);
        };
        each(window.contentItem());
        settle(250);
        if (asTree)
            probe(QStringLiteral("Watchlist tree, a group"), QStringLiteral("watchlistView"), 0, true, true, false);
        probe(asTree ? QStringLiteral("Watchlist tree, a value") : QStringLiteral("Watchlist list, a value"),
              QStringLiteral("watchlistView"), asTree ? 1 : 0, asTree, false, true);
    }

    show("batch");
    probe(QStringLiteral("Batch, an item"), QStringLiteral("batchList"), 0, false, false, false);

    show("files");
    // Both of Files' sections open, the device's among them.
    const std::function<void(QQuickItem*)> unfold = [&](QQuickItem* item) {
        if (QString::fromLatin1(item->metaObject()->className()).startsWith(QStringLiteral("ExplorerSection_QML")))
            item->setProperty("expanded", true);
        for (auto* child : item->childItems())
            unfold(child);
    };
    unfold(window.contentItem());
    settle(250);
    probe(QStringLiteral("Files, a folder"), QStringLiteral("deviceFilesTree"), 0, false, false, false);
    probe(QStringLiteral("Files, a file"), QStringLiteral("deviceFilesTree"), 1, false, false, true);

    auto& files = app.deviceFiles();
    for (const auto& [path, viewName] : {std::pair{QStringLiteral("/telemetry/descriptor.bin"), QStringLiteral("descriptorTree")},
                                         std::pair{QStringLiteral("/telemetry/values.bin"), QStringLiteral("valuesTree")}}) {
        QMetaObject::invokeMethod(root, "openDeviceFile", Q_ARG(QVariant, QVariant(files.fileAt(files.indexOfPath(path)))));
        show("viewer");
        await([&] { return onShow(window.contentItem(), viewName) != nullptr; });
        settle(300);
        expand(viewName, 0);
        const QString name = path.section(QLatin1Char('/'), -1);
        probe(QStringLiteral("Viewer, %1, a group").arg(name), viewName, 0, true, true, false);
        probe(QStringLiteral("Viewer, %1, a Field").arg(name), viewName, 1, true, false, false);
    }

    check(menus == 14, QStringLiteral("%1 of 14 menus opened").arg(menus));
    device.clearBatch();
    device.clearWatch();
    device.setAllowMutations(false);
    qml(root, "resetLayout");
    app.connection().disconnect();
    std::printf("row menus: %u failed\n", failed);
    return failed == 0;
}
