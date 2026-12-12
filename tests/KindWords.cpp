// NT-1: everywhere it is plain what a thing is. Every kind glyph on screen -
// in the Device tree, the Watchlist, the Batch, Details, the Viewer and the
// Log, connected to the emulated device with a Field, a Command and a Service
// in them - must sit on a row whose words say the same kind: "group",
// "Command", "Service", or for a value "Field", "member" or "element", in the
// name a screen reader says and in the row's tooltip where it has one. MIT.
#include "KindWords.hpp"
#include "App.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QJsonDocument>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>
#include <QtCore/QThread>
#include <QtGui/QAccessible>
#include <QtGui/QGuiApplication>
#include <QtQml/QJSValue>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlProperty>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <cstdio>
#include <algorithm>
#include <functional>
#include <map>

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

bool seen(QQuickItem* item)
{
    if (!item || item->width() <= 0 || item->height() <= 0)
        return false;
    QRectF box = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    for (auto* at = item; at; at = at->parentItem()) {
        if (!at->isVisible() || at->opacity() <= 0)
            return false;
        if (at != item && at->clip())
            box &= at->mapRectToScene(QRectF(0, 0, at->width(), at->height()));
    }
    return box.intersects(QRectF(0, 0, item->window()->width(), item->window()->height())) && !box.isEmpty();
}

QString typeOf(const QQuickItem* item)
{
    return QString::fromLatin1(item->metaObject()->className());
}

// The window a glyph is in, by the panel above it; the Batch's own item
// pane is an EndpointPanel inside the Batch.
QString windowOf(QQuickItem* item)
{
    QString found = QStringLiteral("elsewhere");
    for (auto* at = item; at; at = at->parentItem()) {
        const QString type = typeOf(at);
        const auto is = [&](const char* name) {
            return type == QLatin1String(name) || type.startsWith(QLatin1String(name) + QStringLiteral("_QML"));
        };
        if (is("BatchPanel"))
            return QStringLiteral("Batch");
        if (found != QStringLiteral("elsewhere"))
            continue;
        if (is("EndpointTreePanel"))
            found = QStringLiteral("Device tree");
        else if (is("WatchlistPanel"))
            found = QStringLiteral("Watchlist");
        else if (is("EndpointPanel"))
            found = QStringLiteral("Details");
        else if (is("FileViewer") || at->objectName() == QStringLiteral("fileViewer"))
            found = QStringLiteral("Viewer");
        else if (at->objectName() == QStringLiteral("logPanel"))
            found = QStringLiteral("Log");
    }
    return found;
}

// The words a kind may be said in.
QStringList wordsFor(const QString& kind)
{
    if (kind == QStringLiteral("group"))
        return {QStringLiteral("group")};
    if (kind == QStringLiteral("command"))
        return {QStringLiteral("Command")};
    if (kind == QStringLiteral("service"))
        return {QStringLiteral("Service")};
    return {QStringLiteral("Field"), QStringLiteral("member"), QStringLiteral("element")};
}

bool says(const QString& text, const QStringList& words)
{
    for (const auto& word : words)
        if (text.contains(QRegularExpression(QStringLiteral("\\b%1\\b").arg(QRegularExpression::escape(word)),
                                             QRegularExpression::CaseInsensitiveOption)))
            return true;
    return false;
}

// The row's own words: the nearest item above the glyph that a screen
// reader names, and the tooltip of the items on the way, where one is set.
struct RowWords {
    QString spoken, tip;
    QQuickItem* row = nullptr;
};

RowWords wordsOf(QQuickItem* glyph)
{
    RowWords words;
    int depth = 0;
    for (auto* at = glyph->parentItem(); at && depth < 10; at = at->parentItem(), ++depth) {
        if (words.tip.isEmpty()) {
            if (auto* context = qmlContext(at)) {
                QQmlProperty tip(at, QStringLiteral("ToolTip.text"), context);
                if (tip.isValid())
                    words.tip = tip.read().toString();
            }
        }
        auto* face = QAccessible::queryAccessibleInterface(at);
        const QString name = face ? face->text(QAccessible::Name) : QString();
        if (!name.trimmed().isEmpty()) {
            words.spoken = name + QLatin1Char('\n') + face->text(QAccessible::Description);
            words.row = at;
            return words;
        }
    }
    return words;
}
} // namespace

bool runKindWordsCheck(telemetry_client::App& app, QQuickWindow& window, const QString& screenshot)
{
    unsigned failed = 0;
    const auto check = [&](bool ok, const QString& description) {
        std::printf("kind words %s: %s\n", ok ? "PASS" : "FAIL", qPrintable(description));
        if (!ok)
            ++failed;
        return ok;
    };
    const bool wasActive = QAccessible::isActive();
    QAccessible::setActive(true);
    auto* root = app.root();
    auto* controller = root ? root->findChild<QObject*>(QStringLiteral("connectionController")) : nullptr;
    QMetaObject::invokeMethod(controller, "select", Q_ARG(QVariant, QStringLiteral("emulated")), Q_ARG(QVariant, QVariantMap{}));
    QMetaObject::invokeMethod(controller, "connectSelected");
    if (!check(controller && await([&] {
                   return app.connection().ready() && !app.connection().busy() && !app.deviceFiles().loading();
               }),
               QStringLiteral("the emulated device is connected and discovered")))
        return false;
    settle(300);

    // A Field, a Command and a Service in every window that lists them.
    auto& device = app.device();
    auto* endpoints = device.endpoints();
    const std::function<QModelIndex(const QModelIndex&, const QString&)> find =
        [&](const QModelIndex& parent, const QString& path) -> QModelIndex {
        for (int row = 0; endpoints && row < endpoints->rowCount(parent); ++row) {
            const auto index = endpoints->index(row, 0, parent);
            if (endpoints->data(index, telemetry::ux::EndpointModel::IsEndpointRole).toBool() &&
                endpoints->data(index, telemetry::ux::EndpointModel::PathRole).toString() == path)
                return index;
            if (const auto child = find(index, path); child.isValid())
                return child;
        }
        return {};
    };
    device.setAllowMutations(true);
    const bool selected = device.selectEndpoint(find({}, QStringLiteral("device/Config")));
    const auto watchedPaths = device.addWatchPaths({QStringLiteral("device/Config"), QStringLiteral("measure/Voltage")});
    const bool watched = watchedPaths.value(QStringLiteral("added")).toInt() >= 1;
    const auto added = device.addBatchPaths(
        {QStringLiteral("device/Config"), QStringLiteral("control/Reset"), QStringLiteral("control/Scale")});
    const bool read = device.refresh() && await([&] { return !device.busy(); });
    check(selected && watched && added.value(QStringLiteral("added")).toInt() == 3 && read,
          QStringLiteral("device/Config is in Details (%1) and the Watchlist (%2); it, control/Reset and control/Scale "
                         "in the Batch (%3); read (%4)")
              .arg(selected)
              .arg(watched)
              .arg(QString::fromUtf8(QJsonDocument::fromVariant(added).toJson(QJsonDocument::Compact)))
              .arg(read));
    auto* views = root->findChild<QObject*>(QStringLiteral("workspaceViews"));
    for (const auto& name : qml(views, "keys").toStringList())
        qml(views, "show", name);
    settle(300);
    // The Batch's list unfolded and the Watchlist as a tree: its list view
    // has no glyphs by design, every row there being a value.
    for (auto* toggle : root->findChildren<QObject*>(QStringLiteral("batchToggle")))
        toggle->setProperty("checked", true);
    for (auto* item : root->findChildren<QQuickItem*>())
        if (typeOf(item).startsWith(QStringLiteral("WatchlistPanel_QML")))
            QMetaObject::invokeMethod(item, "showTree", Q_ARG(QVariant, true));
    // Every group of the Device tree open, so its Commands and Services show.
    for (auto* tree : root->findChildren<QQuickItem*>(QStringLiteral("endpointTree")))
        QMetaObject::invokeMethod(tree, "expandRecursively", Q_ARG(int, -1), Q_ARG(int, -1));
    settle(300);

    // The glyphs on screen, in turn with each pane in front, and the Viewer
    // with the descriptor and then the values.
    std::map<QString, int> glyphs, tips;
    std::map<QString, QSet<QString>> kinds;
    QSet<QString> reported;
    const auto scan = [&](const QString& moment) {
        int all = 0, shown = 0;
        const std::function<void(QQuickItem*)> visit = [&](QQuickItem* item) {
            const bool isGlyph = item->objectName() == QStringLiteral("kindIcon") ||
                                 typeOf(item).startsWith(QStringLiteral("KindIcon_QML"));
            if (isGlyph) {
                ++all;
                if (seen(item))
                    ++shown;
            }
            if (!item->isVisible())
                return;
            const QString kind = item->property("kind").toString();
            if (isGlyph && !item->property("name").toString().isEmpty() && seen(item)) {
                const QString where = windowOf(item);
                const auto words = wordsOf(item);
                const auto wanted = wordsFor(kind);
                ++glyphs[where];
                kinds[where].insert(kind);
                const bool spoken = says(words.spoken, wanted);
                const bool tipOk = words.tip.isEmpty() || says(words.tip, wanted);
                if (!words.tip.isEmpty())
                    ++tips[where];
                const QString first = words.spoken.section(QLatin1Char('\n'), 0, 0);
                const QString key = where + kind + first + words.tip;
                if ((!spoken || !tipOk) && !reported.contains(key)) {
                    reported.insert(key);
                    check(false, QStringLiteral("%1 (%2): a %3 glyph on \"%4\"%5 does not say %6")
                                     .arg(where, moment, kind, first.isEmpty() ? QStringLiteral("(no words)") : first,
                                          words.tip.isEmpty() ? QString() : QStringLiteral(", tooltip \"%1\"").arg(words.tip),
                                          wanted.join(QStringLiteral(" or "))));
                }
            }
            for (auto* child : item->childItems())
                visit(child);
        };
        visit(window.contentItem());
        std::printf("  %s: %d kind glyphs made, %d on screen\n", qPrintable(moment), all, shown);
    };
    for (const auto& name : {QStringLiteral("tree"), QStringLiteral("watch"), QStringLiteral("batch"),
                             QStringLiteral("details"), QStringLiteral("log")}) {
        qml(views, "show", name);
        settle(250);
        scan(QStringLiteral("%1 in front").arg(name));
    }
    // The Device tree draws only the rows in view: scrolled through, a page
    // at a time, its Commands and Services at the end come into view too.
    qml(views, "show", QStringLiteral("tree"));
    settle(200);
    const auto sweep = [&](QQuickItem* tree, const QString& what) {
        if (!seen(tree))
            return;
        const qreal page = std::max<qreal>(tree->height() - 20, 40);
        const qreal end = tree->property("contentHeight").toReal() - tree->height();
        for (qreal y = page; y < end + page; y += page) {
            tree->setProperty("contentY", std::min(y, std::max<qreal>(end, 0)));
            settle(120);
            scan(QStringLiteral("%1 at %2 px").arg(what).arg(int(y)));
        }
        tree->setProperty("contentY", 0);
    };
    for (auto* tree : root->findChildren<QQuickItem*>(QStringLiteral("endpointTree")))
        sweep(tree, QStringLiteral("the Device tree"));
    auto& files = app.deviceFiles();
    for (const auto& path : {QStringLiteral("/telemetry/descriptor.bin"), QStringLiteral("/telemetry/values.bin")}) {
        QMetaObject::invokeMethod(root, "openDeviceFile", Q_ARG(QVariant, QVariant(files.fileAt(files.indexOfPath(path)))));
        qml(views, "show", QStringLiteral("viewer"));
        settle(800);
        // Its trees opened, so Fields, Commands, Services and members show.
        QList<QQuickItem*> trees;
        for (auto* item : root->findChildren<QQuickItem*>())
            if (item->inherits("QQuickTreeView") && windowOf(item) == QStringLiteral("Viewer") && seen(item))
                trees << item;
        for (auto* tree : trees)
            QMetaObject::invokeMethod(tree, "expandRecursively", Q_ARG(int, -1), Q_ARG(int, -1));
        settle(300);
        scan(path);
        for (auto* tree : trees)
            sweep(tree, path);
    }
    if (!screenshot.isEmpty())
        window.grabWindow().save(screenshot);

    for (const auto& [where, count] : glyphs)
        std::printf("  %-12s %4d glyphs, %d with a tooltip, kinds: %s\n", qPrintable(where), count, tips[where],
                    qPrintable(QStringList(kinds[where].values()).join(QStringLiteral(", "))));
    for (const auto& where : {QStringLiteral("Device tree"), QStringLiteral("Watchlist"), QStringLiteral("Batch"),
                              QStringLiteral("Details"), QStringLiteral("Viewer")})
        check(glyphs[where] > 0, QStringLiteral("%1 shows kind glyphs (%2), every one said in words").arg(where).arg(glyphs[where]));
    check(kinds[QStringLiteral("Device tree")].contains(QStringLiteral("command")) &&
              kinds[QStringLiteral("Device tree")].contains(QStringLiteral("service")) &&
              kinds[QStringLiteral("Device tree")].contains(QStringLiteral("group")),
          QStringLiteral("the Device tree shows a group, a Command and a Service glyph"));
    check(kinds[QStringLiteral("Batch")].contains(QStringLiteral("command")) &&
              kinds[QStringLiteral("Batch")].contains(QStringLiteral("service")),
          QStringLiteral("the Batch shows a Command and a Service glyph"));

    device.clearBatch();
    device.clearWatch();
    device.setAllowMutations(false);
    qml(root, "resetLayout");
    app.connection().disconnect();
    QAccessible::setActive(wasActive);
    std::printf("kind words: %u failed\n", failed);
    return failed == 0;
}
