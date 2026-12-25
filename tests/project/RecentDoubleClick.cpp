// A double click on a recent project of the start card. The first click opens
// the project and the card is laid out again under the pointer, so the second
// one would land on what has come there: a device, which it would connect to.
// It opens the project and nothing else, whichever row it is on; a press
// beside works at once; and a question or a refusal of the opening stays on
// the screen. MIT.
#include "RecentDoubleClick.hpp"
#include "App.hpp"
#include "DemoDevice.hpp"
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QThread>
#include <QtGui/QGuiApplication>
#include <QtGui/QMouseEvent>
#include <QtGui/QStyleHints>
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
} // namespace

// What is checked comes first: the words may tell what came of it.
#define CHECK(condition, words) [&] { const bool right = bool(condition); return check(right, words); }()

bool runRecentDoubleClickCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool right, const QString& what) {
        ++checks;
        failed += right ? 0 : 1;
        std::printf("recent double click %s: %s\n", right ? "PASS" : "FAIL", qPrintable(what));
        std::fflush(stdout);
        return right;
    };
    using telemetry::integration::qt::ConnectionSession;
    auto* root = app.root();
    auto& connection = app.connection();
    const auto evaluate = [&](const QString& text) {
        QQmlExpression expression(qmlContext(root), root, text);
        return expression.evaluate();
    };
    const auto shown = [&](const QString& name) { return find(window.contentItem(), name); };
    int attempts = 0;
    bool trying = false;
    const auto counting = QObject::connect(&connection, &ConnectionSession::stateChanged, &window, [&] {
        if (connection.connecting() && !trying)
            ++attempts;
        trying = connection.connecting();
    });
    const auto atRest = [&] { return await([&] { return !connection.connecting() && !connection.busy() && !app.deviceFiles().loading(); }); };
    const auto disconnect = [&] {
        (void)atRest();
        connection.disconnect();
        return await([&] { return !connection.ready(); });
    };
    const auto projectOpen = [&] { return app.project().active() && !root->property("projectChanging").toBool(); };
    const auto closeProject = [&] {
        evaluate(QStringLiteral("workspaceActions.closeProjectAction.trigger()"));
        const bool closed = await([&] { return !app.project().active() && !root->property("projectChanging").toBool(); });
        settle(150);
        return closed;
    };
    const auto openProject = [&](const QString& file) {
        QVariant done;
        QMetaObject::invokeMethod(root, "activateProject", Q_RETURN_ARG(QVariant, done), Q_ARG(QVariant, file), Q_ARG(QVariant, false));
        return await(projectOpen);
    };

    // Five projects, each used with a device of this computer once.
    demo::DemoDevice peer;
    demo::DemoDevice::Options options;
    options.paused = true;
    CHECK(peer.start(options), QStringLiteral("a device listens on this computer"));
    auto* controller = root->findChild<QObject*>(QStringLiteral("connectionController"));
    QStringList files;
    bool used = controller != nullptr;
    for (const auto& name : {QStringLiteral("One"), QStringLiteral("Two"), QStringLiteral("Three"), QStringLiteral("Four"), QStringLiteral("Five")}) {
        files << QStringLiteral("%1/%2/%2.tproj").arg(folder, name);
        telemetry_client::ProjectState made;
        used = used && made.create(files.last());
        made.close();
        used = used && openProject(files.last());
        QVariant done;
        QMetaObject::invokeMethod(controller, "select", Q_RETURN_ARG(QVariant, done), Q_ARG(QVariant, QStringLiteral("tcp")),
                                  Q_ARG(QVariant, QVariantMap({{QStringLiteral("host"), QStringLiteral("127.0.0.1")},
                                                               {QStringLiteral("port"), int(peer.port())}})));
        QMetaObject::invokeMethod(controller, "connectSelected", Q_RETURN_ARG(QVariant, done));
        used = used && await([&] { return connection.ready(); }) && disconnect() && closeProject();
    }
    if (!CHECK(used, QStringLiteral("five projects, each used with it once: %1 attempts").arg(attempts)))
        return false;
    const auto inOrder = [&] {
        for (const auto& file : files)
            app.recentProjects().add(file);
        settle(150);
    };
    // A place inside the row, on its left as a name is.
    const auto placeOf = [&](const QString& name) {
        auto* item = shown(name);
        return item ? item->mapToScene({item->width() / 4, item->height() / 2}).toPoint() : QPoint(-1, -1);
    };
    // The device's row that lies at a place of the card, if one does.
    const auto deviceAt = [&](const QPoint& place) {
        QStringList names{QStringLiteral("startProjectConnection"), QStringLiteral("startRecent_0"), QStringLiteral("startMethod_emulated"),
                          QStringLiteral("startMethod_tcp"), QStringLiteral("startMethod_serial")};
        for (const auto& name : names)
            if (auto* item = shown(name); item && item->contains(item->mapFromScene(QPointF(place))))
                return name;
        return QString();
    };
    const auto click = [&](const QPoint& at) { QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, at); };
    const int tooLate = QGuiApplication::styleHints()->mouseDoubleClickInterval() + 200;
    window.requestActivate();
    (void)QTest::qWaitForWindowActive(&window);

    // A double click as Windows sends one: the second press comes a moment
    // later, and is told again as a double click. Says which device's row had
    // come under the pointer by then.
    const auto doubleClick = [&](const QPoint& at) {
        click(at);
        settle(120);
        const auto under = deviceAt(at);
        const QPointF place(at + QPoint(2, 1)), global = window.mapToGlobal(place);
        for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonDblClick, QEvent::MouseButtonRelease}) {
            QMouseEvent event(type, place, place, global, Qt::LeftButton,
                              type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
            QGuiApplication::sendEvent(&window, &event);
        }
        return under;
    };

    // Each of the five rows.
    int overDevices = 0;
    QPoint overDevice;
    QString deviceRow, projectOver;
    for (const int height : {860, 720, 640}) {
        window.resize(1360, height);
        for (int row = 0; row < 5; ++row) {
            inOrder();
            const auto name = QStringLiteral("recentProject_%1").arg(row);
            const auto place = placeOf(name);
            const auto wanted = files[4 - row];
            const int before = attempts;
            const auto under = doubleClick(place);
            const bool opened = await(projectOpen, 5000) && app.project().file() == wanted;
            settle(100);
            if (!under.isEmpty()) {
                ++overDevices;
                overDevice = QPoint(1360, height);
                deviceRow = under;
                projectOver = name;
            }
            CHECK(opened && attempts == before && !connection.ready(),
                  QStringLiteral("%1 high, row %2: its project is open and nothing is connected (then under the pointer: %3; attempts %4)")
                      .arg(height).arg(row + 1).arg(under.isEmpty() ? QStringLiteral("no device") : under).arg(attempts - before));
            if (attempts != before)
                (void)disconnect();
            settle(tooLate);
            (void)closeProject();
        }
    }
    if (!CHECK(overDevices > 0, QStringLiteral("a device's row did come under the pointer, %1 times").arg(overDevices)))
        return false;

    // A press beside works at once, and the place itself once it is too late
    // for a double click.
    window.resize(overDevice.x(), overDevice.y());
    inOrder();
    auto place = placeOf(projectOver);
    click(place);
    (void)await(projectOpen, 5000);
    settle(60);
    auto* device = shown(deviceRow);
    int before = attempts;
    if (device)
        click(device->mapToScene({device->width() - 40, device->height() / 2}).toPoint());
    CHECK(await([&] { return attempts == before + 1; }, 400), QStringLiteral("a click elsewhere on that device's row, at once, connects to it"));
    CHECK(disconnect() && (settle(tooLate), closeProject()), QStringLiteral("disconnected and closed"));
    inOrder();
    place = placeOf(projectOver);
    click(place);
    (void)await(projectOpen, 5000);
    settle(tooLate);
    before = attempts;
    click(place);
    CHECK(await([&] { return attempts == before + 1; }, 400), QStringLiteral("a click at the place itself, too late for a double click, connects too"));
    CHECK(disconnect() && closeProject(), QStringLiteral("disconnected and closed again"));

    // A project that is gone, and one that cannot be read.
    const auto refused = [&](const QString& file, const char* dialogName, const QString& what) {
        app.recentProjects().add(file);
        settle(300);
        auto* dialog = root->findChild<QObject*>(QString::fromLatin1(dialogName));
        const int tried = attempts;
        doubleClick(placeOf(QStringLiteral("recentProject_0")));
        settle(300);
        CHECK(dialog && dialog->property("opened").toBool() && attempts == tried && !app.project().active(),
              QStringLiteral("%1: the window says so, and goes on saying it").arg(what));
        if (dialog)
            QMetaObject::invokeMethod(dialog, "close");
        settle(tooLate);
    };
    CHECK(QFile::remove(files[0]), QStringLiteral("a project's file is gone"));
    refused(files[0], "projectNotFoundDialog", QStringLiteral("a double click on it"));
    {
        QFile broken(files[1]);
        CHECK(broken.open(QIODevice::WriteOnly) && broken.write("no project") > 0, QStringLiteral("another one's is damaged"));
    }
    refused(files[1], "projectErrorDialog", QStringLiteral("a double click on that one"));
    QObject::disconnect(counting);
    std::printf("recent double click: %u checks, %u failed\n", checks, failed);
    return failed == 0;
}
#undef CHECK
