// The start card and the connection panel with the keyboard alone: every row
// the mouse can choose is a Tab stop with a frame, in the order the eye reads,
// scrolled into sight; Enter acts on it. Then what the card marks: the device
// that failed, wherever its row has moved to, and no other. And the mouse in
// the panel's Recent: a click selects and closes it at once, a second one at the
// same place connects, and any other press goes where it is aimed. MIT.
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
#include <QtGui/QDesktopServices>
#include <QtGui/QGuiApplication>
#include <QtGui/QKeyEvent>
#include <QtGui/QStyleHints>
#include <QtNetwork/QTcpServer>
#include <QtQml/QJSValue>
#include <QtQml/QQmlComponent>
#include <QtQml/QQmlEngine>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <cstdio>
#include <functional>
#include <memory>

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
// Stands in the place of the browser.
class Pages : public QObject {
    Q_OBJECT
public:
    Pages() { QDesktopServices::setUrlHandler(QStringLiteral("https"), this, "open"); }
    ~Pages() override { QDesktopServices::unsetUrlHandler(QStringLiteral("https")); }
    QStringList opened;
public Q_SLOTS:
    void open(const QUrl& url) { opened << url.toString(); }
};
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

    // Held down as Windows tells it: every repeat a release and a press, both
    // marked, until the key is let go. Goes on while `more` says so.
    const auto hold = [&](Qt::Key code, const std::function<bool(int)>& more) {
        const auto text = code == Qt::Key_Space ? QStringLiteral(" ") : QStringLiteral("\r");
        const auto send = [&](QEvent::Type type, bool again) {
            QKeyEvent event(type, code, Qt::NoModifier, text, again);
            QGuiApplication::sendEvent(&window, &event);
        };
        send(QEvent::KeyPress, false);
        settle(100);
        for (int i = 0; more(i); ++i) {
            send(QEvent::KeyRelease, true);
            send(QEvent::KeyPress, true);
            settle(30);
        }
        send(QEvent::KeyRelease, false);
        settle(200);
    };

    // Five projects, and eight devices used before, two of them days ago; only
    // the second listens now.
    for (const auto& name : {QStringLiteral("First"), QStringLiteral("Second"), QStringLiteral("Third"), QStringLiteral("Fourth"), QStringLiteral("Fifth")}) {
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
    if (!CHECK(card && await([&] { return shown(QStringLiteral("startRecent_7")) && shown(QStringLiteral("recentProject_4")); }),
               QStringLiteral("the start card shows five projects and eight devices")))
        return false;
    CHECK(shown(QStringLiteral("startRecent_7"))->property("detail").toString() == QStringLiteral("3 days ago") &&
              shown(QStringLiteral("startRecent_6"))->property("detail").toString() == QStringLiteral("2 days ago"),
          QStringLiteral("days are said in words: \"%1\"").arg(shown(QStringLiteral("startRecent_7"))->property("detail").toString()));
    shot("-card.png");

    // Tab from the header through the card: every stop with a frame, in sight,
    // and none on the way there that lies under the card.
    QStringList methods;
    for (const auto& name : {QStringLiteral("startMethod_emulated"), QStringLiteral("startMethod_tcp"), QStringLiteral("startMethod_serial")})
        if (shown(name))
            methods << name;
    QStringList hidden;
    const auto walk = [&](QQuickItem* inside, QStringList& unseen, const std::function<void(const QString&)>& atStop = {}) {
        QList<QQuickItem*> stops;
        QStringList names;
        const auto cover = inside->mapRectToScene(QRectF(0, 0, inside->width(), inside->height()));
        for (int i = 0; i < 80; ++i) {
            key(Qt::Key_Tab);
            auto* at = window.activeFocusItem();
            if (!at || !inside->isAncestorOf(at)) {
                if (at && cover.intersects(at->mapRectToScene(QRectF(0, 0, at->width(), at->height()))))
                    hidden << (at->objectName().isEmpty() ? QString::fromLatin1(at->metaObject()->className()) : at->objectName());
                if (stops.isEmpty())
                    continue; // still on the way there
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
        if (selector) {
            selector->forceActiveFocus(Qt::TabFocusReason);
            // One that a click gave the focus before keeps that reason.
            selector->setProperty("focusReason", Qt::TabFocusReason);
        }
        settle();
    };
    QStringList expected{QStringLiteral("recentProject_0"), QStringLiteral("recentProjectRemove"), QStringLiteral("recentProject_1"),
                         QStringLiteral("recentProject_2"), QStringLiteral("recentProject_3"), QStringLiteral("recentProject_4"),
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
    CHECK(hidden.isEmpty(), QStringLiteral("no stop lies hidden under the card: %1").arg(hidden.join(QStringLiteral(", "))));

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
            // A device is told by where it is: its own name is not one device's alone.
            if (item->property("caption").isValid() && item->property("highlighted").toBool())
                rows << (item->property("place").isValid() ? item->property("place") : item->property("caption")).toString();
            for (auto* child : item->childItems())
                look(child);
        };
        look(card);
        return rows.join(QStringLiteral(", "));
    };
    const auto settled = [&] { return await([&] { return !connection.connecting() && !connection.ready(); }); };
    const auto name = [&](int row) {
        auto* item = shown(QStringLiteral("startRecent_%1").arg(row));
        return item ? item->property("place").toString() : QString();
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
    QQuickItem* scroller = nullptr;
    for (auto* child : card->childItems())
        if (child->inherits("QQuickFlickable"))
            scroller = child;
    if (!CHECK(scroller != nullptr, QStringLiteral("the card scrolls")))
        return false;
    // A click on a button cut by the card's edge: the press gives it the
    // focus, and the card must not move from under the pointer for that.
    {
        auto* fresh = shown(QStringLiteral("startNewProject"));
        auto* dialog = root->findChild<QObject*>(QStringLiteral("newProjectDialog"));
        focusHeader();
        const double top = fresh->mapToItem(scroller->property("contentItem").value<QQuickItem*>(), QPointF()).y();
        scroller->setProperty("contentY", top + fresh->height() / 2);
        settle();
        const double before = scroller->property("contentY").toDouble();
        const auto at = fresh->mapToScene({fresh->width() / 2, fresh->height() * 0.75}).toPoint();
        QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, at);
        settle(80);
        const double pressed = scroller->property("contentY").toDouble();
        // A hand moves a little between the two.
        QTest::mouseMove(&window, at + QPoint(1, 0));
        QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, at + QPoint(1, 0));
        CHECK(pressed == before, QStringLiteral("a press on New project…, cut by the card's edge, moves nothing (%1, %2)").arg(before).arg(pressed));
        CHECK(dialog && await([&] { return dialog->property("opened").toBool(); }, 1000), QStringLiteral("and its click opens the dialog"));
        if (dialog)
            QMetaObject::invokeMethod(dialog, "close");
        settle(300);
    }
    if (auto* row = shown(QStringLiteral("startRecent_1")))
        scroller->setProperty("contentY", row->mapToItem(scroller->property("contentItem").value<QQuickItem*>(), QPointF()).y() - 60);
    settle();
    CHECK(name(1) == online, QStringLiteral("the second device is the one that listens: %1").arg(name(1)));
    QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, middle(QStringLiteral("startRecent_1")));
    CHECK(await([&] { return connection.ready() && !connection.busy() && !app.deviceFiles().loading(); }),
          QStringLiteral("a click on its row connects: %1").arg(connection.lastError()));
    peer.stop();
    CHECK(settled() && !connection.lastError().isEmpty() && await([&] { return name(0) == online; }),
          QStringLiteral("the device goes away; it is now the first of Recent: %1").arg(name(0)));
    const auto words = [&](const char* of) { return shown(QStringLiteral("startRecent_0"))->property(of).toString(); };
    CHECK(words("caption") == QStringLiteral("Emulated device") && words("detail").startsWith(online + QStringLiteral(", ")),
          QStringLiteral("by the name it said, and where: \"%1\", \"%2\"").arg(words("caption"), words("detail")));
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
    // On Linux a port where nobody listens says so before the key is done.
    CHECK((connection.connecting() || !connection.lastError().isEmpty()) && lastTried() == portOf(2) && settled(), QStringLiteral("Enter connects to it, and it does not answer (%1)").arg(lastTried()));
    settle();
    auto* third = shown(QStringLiteral("startRecent_2"));
    CHECK(focused() == QStringLiteral("startRecent_2") && third && third->property("framed").toBool(),
          QStringLiteral("the keyboard is still on its row, framed: %1").arg(focused()));

    // Held there, it tries once.
    int tries = 0;
    bool trying = false;
    const auto counting = QObject::connect(&connection, &telemetry::integration::qt::ConnectionSession::stateChanged, &window, [&] {
        if (connection.connecting() && !trying)
            ++tries;
        trying = connection.connecting();
    });
    QElapsedTimer ended;
    hold(Qt::Key_Return, [&](int repeat) {
        if (connection.connecting())
            ended.invalidate();
        else if (!ended.isValid())
            ended.start();
        return repeat < 300 && (!ended.isValid() || ended.elapsed() < 600);
    });
    CHECK(tries == 1, QStringLiteral("Enter held on the row tries the device once, also after it failed: %1").arg(tries));
    (void)settled();
    QObject::disconnect(counting);

    // × with the keyboard: it goes on at the × of the project that took the
    // place, and a key held down removes one project.
    const auto left = [&] { return int(app.recentProjects().entries().size()); };
    CHECK(toRow(QStringLiteral("recentProjectRemove")), QStringLiteral("Tab reaches the × of the first project"));
    key(Qt::Key_Return);
    settle(200);
    CHECK(left() == 4 && focused() == QStringLiteral("recentProjectRemove") && !app.project().active(),
          QStringLiteral("Enter removes it, and the keyboard is on the next one's ×: %1").arg(focused()));
    for (const auto code : {Qt::Key_Return, Qt::Key_Space}) {
        const int before = left();
        hold(code, [](int repeat) { return repeat < 8; });
        CHECK(left() == before - 1 && focused() == QStringLiteral("recentProjectRemove"),
              QStringLiteral("%1 held there removes one project, not every one: %2 of %3 left, the keyboard on %4")
                  .arg(code == Qt::Key_Space ? QStringLiteral("Space") : QStringLiteral("Enter")).arg(left()).arg(before).arg(focused()));
    }
    while (left() > 1)
        app.recentProjects().remove(app.recentProjects().entries().last().toMap().value(QStringLiteral("path")).toString());
    settle(200);
    CHECK(left() == 1 && toRow(QStringLiteral("recentProjectRemove")), QStringLiteral("one project is left, the keyboard on its ×"));
    key(Qt::Key_Return);
    settle(200);
    CHECK(left() == 0 && focused() == QStringLiteral("startNewProject"),
          QStringLiteral("the last one removed, the keyboard goes to New project…: %1").arg(focused()));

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
    inPanel << QStringLiteral("tcpHost") << QStringLiteral("tcpPort") << QStringLiteral("tcpOwnDevicePage");
    CHECK(stops == inPanel,
          QStringLiteral("Tab goes through the devices, the methods and the form: %1").arg(stops.join(QStringLiteral(", "))));
    CHECK(unseen.isEmpty(), QStringLiteral("each with a frame: %1").arg(unseen.join(QStringLiteral(", "))));
    // Enter on a method: into its form. Escape: back to the header.
    for (int i = 0; i < 20 && focused() != QStringLiteral("panelMethod_tcp"); ++i)
        key(Qt::Key_Tab);
    key(Qt::Key_Return);
    CHECK(focused() == QStringLiteral("tcpHost") && panelOpen(), QStringLiteral("Enter on TCP goes to its first field: %1").arg(focused()));
    // Under the address: where a device of one's own on this computer is, and the page that says how to make one.
    {
        auto* words = find(content, QStringLiteral("tcpOwnDevice"));
        const auto text = words ? words->property("text").toString() : QString();
        const auto right = words ? words->mapToItem(content, QPointF(words->width(), 0)).x() : 1e9;
        CHECK(text.contains(QStringLiteral("127.0.0.1")) && text.contains(QStringLiteral("a port each")) && !words->property("truncated").toBool() && right <= content->width() + 0.5,
              QStringLiteral("the line of a device of one's own stands whole: %1").arg(text));
        shot("-own-device.png");
        for (int i = 0; i < 3 && focused() != QStringLiteral("tcpOwnDevicePage"); ++i)
            key(Qt::Key_Tab);
        Pages pages;
        key(Qt::Key_Space);
        const auto page = pages.opened.value(0);
        const auto inUx = QStringLiteral("https://github.com/shpegun60/telemetry-ux/blob/main/");
        CHECK(pages.opened.size() == 1 && page.startsWith(inUx) && QFileInfo::exists(QStringLiteral(CLIENT_UX_SOURCE "/") + page.mid(inUx.size())) && panelOpen(),
              QStringLiteral("its link opens a page that is there, and the panel stays: %1").arg(page));
        // What is wrong with the address is said right under it, and not under that link.
        auto* host = find(content, QStringLiteral("tcpHost"));
        auto* port = find(content, QStringLiteral("tcpPort"));
        if (host)
            host->forceActiveFocus();
        QTest::keyClick(&window, Qt::Key_A, Qt::ControlModifier);
        key(Qt::Key_Delete);
        auto* problem = find(content, QStringLiteral("selectionProblem"));
        const bool said = problem && await([&] { return problem->isVisible() && problem->property("text") == QStringLiteral("Enter a host"); }, 1000);
        const auto under = [&](QQuickItem* item) { return item ? item->mapToItem(content, QPointF(0, item->height())).y() : -1e9; };
        const auto top = [&](QQuickItem* item) { return item ? item->mapToItem(content, QPointF(0, 0)).y() : -1e9; };
        const auto gap = top(problem) - under(port);
        shot("-wrong-address.png");
        CHECK(said && gap >= 0 && gap < port->height() / 2 && top(find(content, QStringLiteral("tcpOwnDevice"))) >= under(problem),
              QStringLiteral("\"Enter a host\" stands %1 px under the port, and the line of a device of one's own after it").arg(gap));
    }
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

    // The mouse. A click selects and the panel is gone at once. What lies
    // beneath it is stood for by an item that counts what reaches it: a second
    // press at the click's place connects and does not reach it, any other does.
    QQmlComponent stand(&app.engine());
    stand.setData(R"(import QtQuick
MouseArea {
    property int presses: 0
    property int others: 0
    width: 700; height: 500; z: 1000
    onPressed: ++presses
    onReleased: ++others
    onDoubleClicked: ++others
})", {});
    std::unique_ptr<QObject> standing(stand.create());
    auto* beneath = qobject_cast<QQuickItem*>(standing.get());
    auto* below = root->property("contentItem").value<QQuickItem*>();
    if (!CHECK(beneath && below, QStringLiteral("an item stands beneath the panel %1").arg(stand.errorString())))
        return false;
    beneath->setParentItem(below);
    const auto reached = [&] { return beneath->property("presses").toInt(); };
    const auto untouched = [&](int presses, int others) {
        return reached() == presses && beneath->property("others").toInt() == others;
    };
    const auto openWithMouse = [&] {
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, middle(QStringLiteral("connectionSelector")));
        const bool open = await([&] { return panelOpen() && shown(QStringLiteral("panelRecent_7")); }, 3000);
        settle(200);
        return open;
    };
    const auto press = [&](const QPoint& at) { QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, at); };
    const int tooLate = QGuiApplication::styleHints()->mouseDoubleClickInterval() + 200;

    CHECK(openWithMouse(), QStringLiteral("a click on the header opens the panel"));
    const auto fifth = middle(QStringLiteral("panelRecent_5"));
    press(fifth);
    CHECK(!panelOpen(), QStringLiteral("a click on a device closes the panel at once, with no wait of its own"));
    CHECK(root->property("selectionText").toString() == name(5) && !connection.connecting() && lastTried() == portOf(4),
          QStringLiteral("it is selected, and nothing connects: %1").arg(root->property("selectionText").toString()));
    press(fifth + QPoint(60, 0));
    CHECK(reached() == 1, QStringLiteral("a press beside that place, at once, goes to what lies there (%1)").arg(reached()));
    press(fifth + QPoint(0, 26));
    CHECK(reached() == 2 && !connection.connecting() && lastTried() == portOf(4),
          QStringLiteral("so does one a row lower (%1), and neither connects").arg(reached()));
    settle(tooLate);
    press(fifth);
    CHECK(reached() == 3 && !connection.connecting() && lastTried() == portOf(4),
          QStringLiteral("and one at the place itself, once it can no longer be a second click (%1)").arg(reached()));

    CHECK(openWithMouse(), QStringLiteral("the panel opens once more"));
    const auto sixth = middle(QStringLiteral("panelRecent_6"));
    int others = beneath->property("others").toInt();
    press(sixth);
    settle(120);
    press(sixth + QPoint(5, -3));
    CHECK(lastTried() == portOf(6) && !panelOpen(), QStringLiteral("a second click at the same place connects (%1, %2)").arg(lastTried()).arg(portOf(6)));
    CHECK(untouched(3, others), QStringLiteral("and touches nothing beneath"));
    (void)settled();
    settle(tooLate);
    press(sixth);
    CHECK(reached() == 4 && lastTried() == portOf(6), QStringLiteral("after which the place is free again"));
    // The same as the system sends it, the second press marked as a double click.
    CHECK(openWithMouse(), QStringLiteral("the panel opens for a double click"));
    others = beneath->property("others").toInt();
    QTest::mouseDClick(&window, Qt::LeftButton, Qt::NoModifier, middle(QStringLiteral("panelRecent_7")));
    settle();
    CHECK(lastTried() == portOf(7) && untouched(4, others), QStringLiteral("a double click connects, and touches nothing beneath (%1, %2)").arg(lastTried()).arg(portOf(7)));
    (void)settled();
    // Space selects too, and nothing is kept for the mouse.
    settle(tooLate);
    CHECK(openPanel() && focused() == QStringLiteral("panelRecent_0"), QStringLiteral("the panel opens with the keyboard: %1").arg(focused()));
    key(Qt::Key_Space);
    CHECK(!panelOpen() && root->property("selectionText").toString() == name(0) && lastTried() == portOf(7),
          QStringLiteral("Space selects the first device and connects nothing: %1, %2").arg(root->property("selectionText").toString(), name(0)));
    beneath->setParentItem(nullptr);
    standing.reset();
    app.history().setStorage({});
    std::printf("start keys: %u checks, %u failed\n", checks, failed);
    return failed == 0;
}
#undef CHECK
#include "StartKeys.moc"
