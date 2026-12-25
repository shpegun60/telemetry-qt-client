// The start card and the connection panel with the keyboard alone: every row
// the mouse can choose is a Tab stop with a frame, in the order the eye reads,
// scrolled into sight; Enter acts on it. Then what the card marks: the device
// that failed, wherever its row has moved to, and no other. And the mouse in
// the panel's Recent: a click selects, a double click connects. MIT.
#include "StartKeys.hpp"
#include "App.hpp"
#include "DemoDevice.hpp"
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSettings>
#include <QtCore/QThread>
#include <QtGui/QGuiApplication>
#include <QtGui/QStyleHints>
#include <QtNetwork/QTcpServer>
#include <QtQml/QJSValue>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <cstdio>
#include <functional>

namespace {
void settle(int milliseconds = 60)
{
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < milliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
}
bool await(const std::function<bool()>& done, int milliseconds = 15000)
{
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < milliseconds)
        settle(5);
    return done();
}
QQuickItem* find(QQuickItem* from, const QString& name)
{
    if (!from || !from->isVisible())
        return nullptr;
    if (from->objectName() == name)
        return from;
    for (auto* child : from->childItems())
        if (auto* found = find(child, name))
            return found;
    return nullptr;
}
QVariantMap host(quint16 port)
{
    return {{QStringLiteral("host"), QStringLiteral("127.0.0.1")}, {QStringLiteral("port"), int(port)}};
}
// A port of this computer that nothing listens on.
quint16 closedPort()
{
    QTcpServer server;
    return server.listen(QHostAddress::LocalHost) ? server.serverPort() : 0;
}
} // namespace

// What is checked comes first: the words may tell what came of it.
#define CHECK(condition, words) [&] { const bool right = bool(condition); return check(right, words); }()

bool runStartKeysCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder, const QString& screenshot)
{
    using telemetry_client::ProjectState;
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool right, const QString& what) {
        ++checks;
        failed += right ? 0 : 1;
        std::printf("start keys %s: %s\n", right ? "PASS" : "FAIL", qPrintable(what));
        std::fflush(stdout);
        return right;
    };
    auto* root = app.root();
    auto& connection = app.connection();
    auto* controller = root->findChild<QObject*>(QStringLiteral("connectionController"));
    if (!CHECK(controller != nullptr, QStringLiteral("the connection's controller is there")))
        return false;
    const auto call = [&](const char* method, const QVariantMap& settings) {
        QVariant done;
        QMetaObject::invokeMethod(controller, method, Q_RETURN_ARG(QVariant, done), Q_ARG(QVariant, QStringLiteral("tcp")),
                                  Q_ARG(QVariant, settings));
        return done.toBool();
    };
    const auto shown = [&](const QString& name) { return find(window.contentItem(), name); };
    const auto shot = [&](const char* suffix) {
        if (screenshot.isEmpty())
            return;
        const QFileInfo file(screenshot);
        settle(250);
        window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QString::fromLatin1(suffix)));
    };
    const auto key = [&](Qt::Key code, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        QTest::keyClick(&window, code, modifiers);
        settle();
    };
    const auto focused = [&] {
        auto* item = window.activeFocusItem();
        return item ? item->objectName() : QStringLiteral("(none)");
    };

    // Two projects, and eight devices used before, two of them days ago; only
    // the second listens now.
    for (const auto& name : {QStringLiteral("First"), QStringLiteral("Second")}) {
        ProjectState made;
        const auto file = QStringLiteral("%1/%2/%2.tproj").arg(folder, name);
        CHECK(made.create(file), QStringLiteral("project %1 for the list").arg(name));
        app.recentProjects().add(file);
    }
    demo::DemoDevice peer;
    demo::DemoDevice::Options options;
    options.paused = true;
    CHECK(peer.start(options), QStringLiteral("a device listens on this computer"));
    const auto stored = QDir(folder).filePath(QStringLiteral("start-keys.ini"));
    {
        QJsonArray recent;
        const auto now = QDateTime::currentDateTime();
        for (int i = 0; i < 8; ++i) {
            const auto port = i == 1 ? peer.port() : closedPort();
            recent.append(QJsonObject{{QStringLiteral("method"), QStringLiteral("tcp")},
                                      {QStringLiteral("settings"), QJsonObject::fromVariantMap(host(port))},
                                      {QStringLiteral("label"), QStringLiteral("127.0.0.1:%1").arg(port)},
                                      {QStringLiteral("time"), now.addDays(i < 6 ? 0 : i == 6 ? -2 : -3).toString(Qt::ISODate)}});
        }
        QSettings file(stored, QSettings::IniFormat);
        file.setValue(QStringLiteral("connections/recent"), QJsonDocument(recent).toJson(QJsonDocument::Compact));
    }
    app.history().setStorage(stored);
    window.resize(1280, 640);
    window.requestActivate();
    (void)QTest::qWaitForWindowActive(&window);
    auto* card = shown(QStringLiteral("startCard"));
    if (!CHECK(card && await([&] { return shown(QStringLiteral("startRecent_7")) && shown(QStringLiteral("recentProject_1")); }),
               QStringLiteral("the start card shows two projects and eight devices")))
        return false;
    CHECK(shown(QStringLiteral("startRecent_7"))->property("detail").toString() == QStringLiteral("3 days ago") &&
              shown(QStringLiteral("startRecent_6"))->property("detail").toString() == QStringLiteral("2 days ago"),
          QStringLiteral("days are said in words: \"%1\"").arg(shown(QStringLiteral("startRecent_7"))->property("detail").toString()));
    shot("-card.png");

    // Tab from the header through the card: every stop with a frame, in sight.
    QStringList methods;
    for (const auto& name : {QStringLiteral("startMethod_emulated"), QStringLiteral("startMethod_tcp"), QStringLiteral("startMethod_serial")})
        if (shown(name))
            methods << name;
    const auto walk = [&](QQuickItem* inside, QStringList& unseen, const std::function<void(const QString&)>& atStop = {}) {
        QList<QQuickItem*> stops;
        QStringList names;
        for (int i = 0; i < 60; ++i) {
            key(Qt::Key_Tab);
            auto* at = window.activeFocusItem();
            if (!at || !inside->isAncestorOf(at)) {
                if (stops.isEmpty())
                    continue; // still in the header
                break;
            }
            if (stops.contains(at))
                break;
            stops << at;
            // Each × has the name of the one before.
            if (!names.contains(at->objectName()))
                names << at->objectName();
            const auto box = at->mapRectToItem(inside, QRectF(0, 0, at->width(), at->height()));
            const bool framed = at->property("framed").isValid() ? at->property("framed").toBool()
                              : at->property("visualFocus").isValid() ? at->property("visualFocus").toBool() : true;
            if (!framed || !QRectF(0, 0, inside->width(), inside->height()).contains(box))
                unseen << at->objectName();
            if (atStop)
                atStop(at->objectName());
        }
        return names;
    };
    const auto focusHeader = [&] {
        auto* selector = shown(QStringLiteral("connectionSelector"));
        if (selector)
            selector->forceActiveFocus(Qt::TabFocusReason);
        settle();
    };
    QStringList expected{QStringLiteral("recentProject_0"), QStringLiteral("recentProjectRemove"), QStringLiteral("recentProject_1"),
                         QStringLiteral("startNewProject"), QStringLiteral("startOpenProject")};
    for (int i = 0; i < 8; ++i)
        expected << QStringLiteral("startRecent_%1").arg(i);
    expected += methods;
    focusHeader();
    QStringList unseen;
    auto stops = walk(card, unseen, [&](const QString& at) {
        if (at == methods.last())
            shot("-card-last.png");
    });
    CHECK(stops == expected, QStringLiteral("Tab goes through the whole card in the order it is read: %1").arg(stops.join(QStringLiteral(", "))));
    CHECK(unseen.isEmpty() && !stops.isEmpty(), QStringLiteral("each stop has a frame and is scrolled into sight: %1").arg(unseen.join(QStringLiteral(", "))));

    // A device chosen in its row; then the link drops.
    const auto toRow = [&](const QString& name) {
        focusHeader();
        for (int i = 0; i < 60 && focused() != name; ++i)
            key(Qt::Key_Tab);
        return focused() == name;
    };
    const auto marked = [&] {
        QStringList rows;
        const std::function<void(QQuickItem*)> look = [&](QQuickItem* item) {
            if (!item->isVisible())
                return;
            if (item->property("caption").isValid() && item->property("highlighted").toBool())
                rows << item->property("caption").toString();
            for (auto* child : item->childItems())
                look(child);
        };
        look(card);
        return rows.join(QStringLiteral(", "));
    };
    const auto settled = [&] { return await([&] { return !connection.connecting() && !connection.ready(); }); };
    const auto name = [&](int row) {
        auto* item = shown(QStringLiteral("startRecent_%1").arg(row));
        return item ? item->property("caption").toString() : QString();
    };
    const auto online = QStringLiteral("TCP · 127.0.0.1:%1").arg(peer.port());
    const auto portOf = [&](int row) { return name(row).section(QLatin1Char(':'), -1).toInt(); };
    const auto lastTried = [&] {
        return controller->property("lastAttempt").value<QJSValue>().toVariant().toMap().value(QStringLiteral("settings"))
            .toMap().value(QStringLiteral("port")).toInt();
    };
    const auto middle = [&](const QString& row) {
        auto* item = shown(row);
        return item ? item->mapToScene({item->width() / 2, item->height() / 2}).toPoint() : QPoint(-1, -1);
    };
    for (auto* child : card->childItems())
        if (child->inherits("QQuickFlickable"))
            child->setProperty("contentY", 0);
    settle();
    CHECK(name(1) == online, QStringLiteral("the second device is the one that listens: %1").arg(name(1)));
    QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, middle(QStringLiteral("startRecent_1")));
    CHECK(await([&] { return connection.ready() && !connection.busy() && !app.deviceFiles().loading(); }),
          QStringLiteral("a click on its row connects: %1").arg(connection.lastError()));
    peer.stop();
    CHECK(settled() && !connection.lastError().isEmpty() && await([&] { return name(0) == online; }),
          QStringLiteral("the device goes away; it is now the first of Recent: %1").arg(name(0)));
    CHECK(await([&] { return marked() == online; }, 1000),
          QStringLiteral("the card marks the device that was lost, and no other: \"%1\"").arg(marked()));
    shot("-lost.png");
    // From the header, to one with no row on the card.
    const auto stranger = closedPort();
    CHECK(call("select", host(stranger)) && QMetaObject::invokeMethod(controller, "connectSelected") && settled() &&
              connection.lastError().size() > 0,
          QStringLiteral("a device of no row does not answer: %1").arg(connection.lastError()));
    settle();
    CHECK(marked().isEmpty(), QStringLiteral("then no row is marked: \"%1\"").arg(marked()));
    // From the header, to the fourth one.
    const auto fourth = name(3);
    CHECK(call("select", host(fourth.section(QLatin1Char(':'), -1).toUShort())) &&
              QMetaObject::invokeMethod(controller, "connectSelected") && settled(),
          QStringLiteral("the fourth device, chosen in the header, does not answer"));
    settle();
    CHECK(marked() == fourth, QStringLiteral("then its row is marked: \"%1\", %2").arg(marked(), fourth));
    // Enter on a row connects; it fails, and the keys and the frame are on it again.
    CHECK(toRow(QStringLiteral("startRecent_2")), QStringLiteral("Tab reaches the third device"));
    key(Qt::Key_Return);
    CHECK(connection.connecting() && lastTried() == portOf(2) && settled(), QStringLiteral("Enter connects to it, and it does not answer (%1)").arg(lastTried()));
    settle();
    auto* third = shown(QStringLiteral("startRecent_2"));
    CHECK(focused() == QStringLiteral("startRecent_2") && third && third->property("framed").toBool(),
          QStringLiteral("the keyboard is still on its row, framed: %1").arg(focused()));

    // × with the keyboard: it goes on at the × of the project that is left.
    CHECK(toRow(QStringLiteral("recentProjectRemove")), QStringLiteral("Tab reaches the × of the first project"));
    key(Qt::Key_Return);
    settle(200);
    CHECK(app.recentProjects().entries().size() == 1 && focused() == QStringLiteral("recentProjectRemove") && !app.project().active(),
          QStringLiteral("Enter removes it, and the keyboard is on the next one's ×: %1").arg(focused()));

    // The panel: opened with the keyboard, its first device has it.
    auto* panel = root->findChild<QObject*>(QStringLiteral("connectionPanel"));
    const auto panelOpen = [&] { return panel && panel->property("opened").toBool(); };
    const auto openPanel = [&] {
        focusHeader();
        key(Qt::Key_Space);
        return await(panelOpen, 3000);
    };
    CHECK(openPanel() && focused() == QStringLiteral("panelRecent_0"), QStringLiteral("Space opens the panel on its first device: %1").arg(focused()));
    auto* content = panel ? panel->property("contentItem").value<QQuickItem*>() : nullptr;
    if (!CHECK(content != nullptr, QStringLiteral("the panel's contents")))
        return false;
    shot("-panel.png");
    QStringList inPanel;
    for (int i = 0; i < 8; ++i)
        inPanel << QStringLiteral("panelRecent_%1").arg(i);
    for (const auto& method : std::as_const(methods))
        inPanel << QString(method).replace(QStringLiteral("startMethod"), QStringLiteral("panelMethod"));
    // From the first row round to it: the walk names the stops after it.
    unseen.clear();
    stops = walk(content, unseen);
    stops.prepend(stops.isEmpty() ? QString() : stops.takeLast());
    inPanel << QStringLiteral("tcpHost") << QStringLiteral("tcpPort");
    CHECK(stops == inPanel,
          QStringLiteral("Tab goes through the devices, the methods and the form: %1").arg(stops.join(QStringLiteral(", "))));
    CHECK(unseen.isEmpty(), QStringLiteral("each with a frame: %1").arg(unseen.join(QStringLiteral(", "))));
    // Enter on a method: into its form. Escape: back to the header.
    for (int i = 0; i < 20 && focused() != QStringLiteral("panelMethod_tcp"); ++i)
        key(Qt::Key_Tab);
    key(Qt::Key_Return);
    CHECK(focused() == QStringLiteral("tcpHost") && panelOpen(), QStringLiteral("Enter on TCP goes to its first field: %1").arg(focused()));
    key(Qt::Key_Escape);
    CHECK(await([&] { return !panelOpen(); }, 3000) && focused() == QStringLiteral("connectionSelector"),
          QStringLiteral("Escape closes the panel, the keyboard back in the header: %1").arg(focused()));
    // Enter on a recent device connects.
    CHECK(openPanel(), QStringLiteral("the panel opens again"));
    for (int i = 0; i < 20 && focused() != QStringLiteral("panelRecent_4"); ++i)
        key(Qt::Key_Tab);
    key(Qt::Key_Return);
    CHECK(!panelOpen() && lastTried() == portOf(4), QStringLiteral("Enter on the fifth device connects to it (%1, %2)").arg(lastTried()).arg(portOf(4)));
    (void)settled();

    // The mouse: a click selects, and the panel goes; a double click connects.
    const auto openWithMouse = [&] {
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, middle(QStringLiteral("connectionSelector")));
        const bool open = await([&] { return panelOpen() && shown(QStringLiteral("panelRecent_5")); }, 3000);
        settle(200);
        return open;
    };
    CHECK(openWithMouse(), QStringLiteral("a click on the header opens the panel"));
    QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, middle(QStringLiteral("panelRecent_5")));
    settle();
    CHECK(root->property("selectionText").toString() == name(5), QStringLiteral("a click selects at once: %1").arg(root->property("selectionText").toString()));
    CHECK(await([&] { return !panelOpen(); }, 2000) && !connection.connecting() && lastTried() == portOf(4),
          QStringLiteral("and the panel closes, nothing connected"));
    settle(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 100);
    CHECK(openWithMouse(), QStringLiteral("the panel opens once more"));
    QTest::mouseDClick(&window, Qt::LeftButton, Qt::NoModifier, middle(QStringLiteral("panelRecent_6")));
    settle();
    CHECK(lastTried() == portOf(6) && !panelOpen(), QStringLiteral("a double click connects (%1, %2)").arg(lastTried()).arg(portOf(6)));
    (void)settled();
    app.history().setStorage({});
    std::printf("start keys: %u checks, %u failed\n", checks, failed);
    return failed == 0;
}
#undef CHECK
