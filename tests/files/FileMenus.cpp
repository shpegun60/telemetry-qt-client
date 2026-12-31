// A menu of this program is a window of its own. Opened on an item that is destroyed while it is open, it took
// every shortcut of the window with it, until the same menu was opened again (SC-1). Here the two menus that
// this client opens on a tab and on a row: the tab, or the row, is taken away under each. MIT.
#include "FileMenus.hpp"
#include "App.hpp"
#include <Telemetry/UX/FileContent.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QPointer>
#include <QtCore/QThread>
#include <QtGui/QGuiApplication>
#include <QtQml/QQmlComponent>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlEngine>
#include <QtQml/QQmlExpression>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <cstdio>
#include <functional>
#include <memory>

namespace {
bool await(const std::function<bool()>& done, int limit = 5000)
{
    QElapsedTimer time;
    time.start();
    while (!done() && time.elapsed() < limit) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QThread::msleep(1);
    }
    return done();
}
void settle(int milliseconds = 150) { (void)await([] { return false; }, milliseconds); }
QVariant evaluate(QObject* object, const QString& text)
{
    QQmlExpression code(qmlContext(object), object, text);
    return code.evaluate();
}
// The shown item of that name whose `name` is the file's.
QQuickItem* named(QQuickItem* from, const QString& objectName, const QString& name)
{
    if (!from || !from->isVisible())
        return nullptr;
    if (from->property("name").toString() == name && (objectName.isEmpty() || from->objectName() == objectName))
        return from;
    for (auto* child : from->childItems())
        if (auto* found = named(child, objectName, name))
            return found;
    return nullptr;
}
// The shown item of that object name.
QQuickItem* shownItem(QQuickItem* from, const QString& objectName)
{
    if (!from || !from->isVisible() || from->objectName() == objectName)
        return from && from->isVisible() ? from : nullptr;
    for (auto* child : from->childItems())
        if (auto* found = shownItem(child, objectName))
            return found;
    return nullptr;
}
} // namespace

bool runFileMenusCheck(telemetry_client::App& app, QQuickWindow& window)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool right, const QString& what) {
        ++checks;
        failed += right ? 0 : 1;
        std::printf("file menus %s: %s\n", right ? "PASS" : "FAIL", qPrintable(what));
        std::fflush(stdout);
        return right;
    };
    auto* root = app.root();
    window.resize(1000, 760);
    settle();
    // A shortcut of the window that nothing else has.
    QQmlComponent component(qmlEngine(root));
    component.setData("import QtQuick\nShortcut { property int heard: 0; sequence: \"Ctrl+Alt+J\"; onActivated: ++heard }", QUrl());
    std::unique_ptr<QObject> shortcut(component.create(qmlContext(root)));
    if (!check(shortcut && app.project().active(), QStringLiteral("a project is open")))
        return false;
    shortcut->setParent(root);
    const auto hears = [&] {
        window.requestActivate();
        (void)await([&] { return window.isActive(); }, 1000);
        const int before = shortcut->property("heard").toInt();
        QTest::keyClick(&window, Qt::Key_J, Qt::ControlModifier | Qt::AltModifier);
        return await([&] { return shortcut->property("heard").toInt() == before + 1; }, 500);
    };
    const auto rightClick = [&](QQuickItem* item) {
        const auto at = item->mapToScene(QPointF(std::min(item->width() / 2, 30.0), item->height() / 2)).toPoint();
        QTest::mouseClick(item->window(), Qt::RightButton, {}, at);
    };
    const auto shown = [](QObject* menu) { return menu && menu->property("visible").toBool(); };
    const auto closed = [&](QObject* menu) {
        if (shown(menu))
            QMetaObject::invokeMethod(menu, "close");
        return await([&] { return !shown(menu); }, 1000);
    };
    check(hears(), QStringLiteral("a shortcut of the window works"));

    const QDir folder(app.project().documentsRoot());
    const auto open = [&](const QString& name) {
        QFile file(folder.filePath(name));
        const bool made = file.open(QIODevice::WriteOnly) && file.write("text\n") == 5;
        file.close();
        evaluate(root, QStringLiteral("openLocalFile('%1')").arg(folder.filePath(name)));
        return made && await([&] { return app.openFiles().rowOf(folder.filePath(name)) >= 0; });
    };
    QQuickItem* tabs = nullptr;
    QObject* tabMenu = nullptr;
    check(open(QStringLiteral("one.txt")) && open(QStringLiteral("two.txt")) && open(QStringLiteral("three.txt")) &&
              await([&] { return (tabs = shownItem(window.contentItem(), QStringLiteral("fileTabs"))) != nullptr; }) &&
              (tabMenu = tabs->findChild<QObject*>(QStringLiteral("fileTabMenu"))) != nullptr,
          QStringLiteral("three files are open in the Viewer"));
    settle();
    const auto tabOf = [&](const QString& name) { return named(tabs, QStringLiteral("fileTab"), name); };
    QPointer<QQuickItem> tab = tabOf(QStringLiteral("two.txt"));
    if (tab)
        rightClick(tab);
    check(tab && await([&] { return shown(tabMenu); }, 1000), QStringLiteral("a right click on a tab opens its menu"));
    app.openFiles().close(app.openFiles().rowOf(folder.filePath(QStringLiteral("two.txt"))));
    check(await([&] { return !tab; }, 2000), QStringLiteral("the tab goes while the menu is open"));
    check(closed(tabMenu) && hears(), QStringLiteral("the menu closed, a shortcut of the window works still"));
    tab = tabOf(QStringLiteral("one.txt"));
    if (tab)
        rightClick(tab);
    check(tab && await([&] { return shown(tabMenu); }, 1000), QStringLiteral("the menu opens on another tab"));
    if (auto* item = root->findChild<QObject*>(QStringLiteral("fileTabMenuClose")))
        QMetaObject::invokeMethod(item, "triggered");
    check(closed(tabMenu) && await([&] { return !tab; }, 2000) && hears(), QStringLiteral("so it does after a tab closed from its own menu"));

    // The project's tree: the file is deleted by another program.
    QFile note(app.project().filePath(QStringLiteral("note.txt")));
    check(note.open(QIODevice::WriteOnly) && note.write("text\n") == 5, QStringLiteral("a file lies in the project's folder"));
    note.close();
    evaluate(root, QStringLiteral("showPanelByName('files')"));
    if (auto* section = root->findChild<QObject*>(QStringLiteral("projectFilesSection")))
        section->setProperty("expanded", true);
    app.projectFiles().refresh();
    settle(300);
    auto* tree = shownItem(window.contentItem(), QStringLiteral("projectFilesTree"));
    auto* fileMenu = root->findChild<QObject*>(QStringLiteral("projectFileMenu"));
    QQuickItem* row = nullptr;
    check(tree && await([&] { return (row = named(tree, QStringLiteral("projectFileRow"), QStringLiteral("note.txt"))) != nullptr; }), QStringLiteral("its row is in the project's tree"));
    settle(300);
    row = named(tree, QStringLiteral("projectFileRow"), QStringLiteral("note.txt"));
    const int rows = tree ? tree->property("rows").toInt() : 0;
    if (row)
        rightClick(row);
    check(row && await([&] { return shown(fileMenu); }, 1000), QStringLiteral("a right click on it opens its menu"));
    check(note.remove(), QStringLiteral("the file is deleted meanwhile"));
    app.projectFiles().refresh();
    // The table keeps the row's item for another row, out of sight.
    check(await([&] { return tree->property("rows").toInt() == rows - 1; }), QStringLiteral("and its row goes"));
    check(closed(fileMenu) && hears(), QStringLiteral("a shortcut of the window works still"));
    check(app.warnings() == 0, QStringLiteral("no QML warnings"));
    std::printf("file menus: %u checks, %u failed\n", checks, failed);
    return failed == 0;
}
