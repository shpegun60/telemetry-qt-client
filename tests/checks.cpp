// Check drivers for the Telemetry Client program, kept out of the program itself.
// They run the real program window (App + Main.qml) against disposable emulators. MIT.
#include "App.hpp"
#include "SmokeTest.hpp"
#include "Batch.hpp"
#include "Lifecycle.hpp"
#include "Watchlist.hpp"

#include <QtCore/QCommandLineParser>
#include <QtCore/QElapsedTimer>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtGui/QGuiApplication>
#include <QtGui/QImage>
#include <QtGui/QMouseEvent>
#include <QtQuick/QQuickItem>
#include <cstdio>
#include <functional>

namespace {
void wait(int milliseconds)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < milliseconds)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
}

// A real press and release delivered to the item's window, as a mouse would.
bool click(QQuickItem* item)
{
    if (!item || !item->window() || !item->isVisible())
        return false;
    auto* window = item->window();
    const QPointF scene = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
    const QPointF global = window->mapToGlobal(scene);
    QMouseEvent press(QEvent::MouseButtonPress, scene, scene, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QGuiApplication::sendEvent(window, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, scene, scene, global, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QGuiApplication::sendEvent(window, &release);
    wait(400);
    return true;
}

// KDDockWidgets title bars are visual children: follow childItems().
QQuickItem* findTitleBar(QQuickItem* item, const QString& title)
{
    if (!item || !item->isVisible())
        return nullptr;
    if (item->property("floatButton").isValid() && item->property("title").toString() == title)
        return item;
    for (auto* child : item->childItems())
        if (auto* found = findTitleBar(child, title))
            return found;
    return nullptr;
}

QQuickItem* titleBar(const QString& title)
{
    for (auto* window : QGuiApplication::allWindows())
        if (auto* quick = qobject_cast<QQuickWindow*>(window); quick && quick->isVisible())
            if (auto* found = findTitleBar(quick->contentItem(), title))
                return found;
    return nullptr;
}

QObject* dock(QObject* root, const QString& uniqueName)
{
    for (auto* object : root->findChildren<QObject*>())
        if (object->property("uniqueName").toString() == uniqueName && object->property("isOpen").isValid())
            return object;
    return nullptr;
}

bool layoutMatches(QObject* root, const QString& expected)
{
    QVariant state;
    QMetaObject::invokeMethod(root, "layoutState", Q_RETURN_ARG(QVariant, state));
    const auto s = state.toMap();
    QStringList shown;
    for (auto i = s.cbegin(); i != s.cend(); ++i)
        shown << i.key() + QLatin1Char('=') + (i.value().toBool() ? QStringLiteral("1") : QStringLiteral("0"));
    std::printf("layout %s\n", qPrintable(shown.join(QLatin1Char(' '))));
    if (expected == QStringLiteral("restored"))
        return s["restored"].toBool() && s["compare"].toBool() && s["tree"].toBool() &&
               s["treeFloating"].toBool() && s["trend"].toBool() && s["trendFloating"].toBool() &&
               !s["endpoint"].toBool();
    return !s["restored"].toBool() && !s["compare"].toBool() && s["tree"].toBool() &&
           !s["treeFloating"].toBool() && s["trend"].toBool() && !s["trendFloating"].toBool() &&
           s["endpoint"].toBool() && s["watch"].toBool();
}
} // namespace

int main(int argc, char** argv)
{
    QGuiApplication application(argc, argv);
    application.setOrganizationName(QStringLiteral("Telemetry"));
    application.setApplicationName(QStringLiteral("Telemetry Client Checks"));
    QCommandLineParser arguments;
    arguments.setApplicationDescription(QStringLiteral("Checks of the Telemetry Client program against disposable emulators"));
    arguments.addHelpOption();
    arguments.addOption({QStringLiteral("host"), QStringLiteral("Reference TCP server host"), QStringLiteral("host"), QStringLiteral("127.0.0.1")});
    arguments.addOption({QStringLiteral("port"), QStringLiteral("Reference TCP server port"), QStringLiteral("port"), QStringLiteral("5577")});
    arguments.addOption({QStringLiteral("smoke-test"), QStringLiteral("Run read/edit/write/command/service checks against the disposable emulator; changes device state")});
    arguments.addOption({QStringLiteral("lifecycle-test"), QStringLiteral("Run the controlled peer-exit check with its disposable test relay")});
    arguments.addOption({QStringLiteral("batch-lifecycle-test"), QStringLiteral("Run the controlled peer-exit check with a Mixed Batch")});
    arguments.addOption({QStringLiteral("lifecycle-control"), QStringLiteral("External control directory owned by the lifecycle runner"), QStringLiteral("directory")});
    arguments.addOption({QStringLiteral("watch-test"), QStringLiteral("Check 65-Field Watchlist, Stop, Individual reads and reconnect against a paused disposable emulator")});
    arguments.addOption({QStringLiteral("batch-test"), QStringLiteral("Check ordered Mixed Batch and independent operation results against a disposable emulator")});
    arguments.addOption({QStringLiteral("expect-no-batch"), QStringLiteral("For batch-test: require a peer without Batch and verify local refusal")});
    arguments.addOption({QStringLiteral("layout-file"), QStringLiteral("Layout checks: save and restore the layout in this file"), QStringLiteral("path")});
    arguments.addOption({QStringLiteral("prepare-layout"), QStringLiteral("Layout check: move docks away from the default, save, exit")});
    arguments.addOption({QStringLiteral("expect-layout"), QStringLiteral("Layout check: the restored layout must be 'restored' or 'default'"), QStringLiteral("which")});
    arguments.addOption({QStringLiteral("title-bar-check"), QStringLiteral("Float the Device tree with its title-bar button and dock it back")});
    arguments.addOption({QStringLiteral("demo-device-check"), QStringLiteral("Pick the emulated device in the window, connect, open its settings window, disconnect")});
    arguments.addOption({QStringLiteral("screenshot"), QStringLiteral("Save the program window before exiting"), QStringLiteral("file")});
    arguments.process(application);
    const bool smoke = arguments.isSet(QStringLiteral("smoke-test"));
    const bool batchLifecycle = arguments.isSet(QStringLiteral("batch-lifecycle-test"));
    const bool lifecycle = arguments.isSet(QStringLiteral("lifecycle-test")) || batchLifecycle;
    const bool watch = arguments.isSet(QStringLiteral("watch-test"));
    const bool batch = arguments.isSet(QStringLiteral("batch-test"));
    const bool prepare = arguments.isSet(QStringLiteral("prepare-layout"));
    const QString expected = arguments.value(QStringLiteral("expect-layout"));
    const bool titleBarCheck = arguments.isSet(QStringLiteral("title-bar-check"));
    const bool demoCheck = arguments.isSet(QStringLiteral("demo-device-check"));
    const int modes = int(smoke) + int(lifecycle) + int(watch) + int(batch) + int(prepare) +
                      int(!expected.isEmpty()) + int(titleBarCheck) + int(demoCheck);
    if (modes != 1 || (batchLifecycle && arguments.isSet(QStringLiteral("lifecycle-test"))) ||
        (arguments.isSet(QStringLiteral("expect-no-batch")) && !batch) ||
        (lifecycle != arguments.isSet(QStringLiteral("lifecycle-control"))) ||
        (!expected.isEmpty() && expected != QStringLiteral("restored") && expected != QStringLiteral("default"))) {
        std::fprintf(stderr, "Choose exactly one check; --expect-no-batch needs --batch-test, a lifecycle check "
                             "needs --lifecycle-control, --expect-layout takes 'restored' or 'default'\n");
        return 2;
    }
    bool portOk = false;
    const auto port = arguments.value(QStringLiteral("port")).toUInt(&portOk);
    if (!portOk || port == 0 || port > 65535) {
        std::fprintf(stderr, "Port must be between 1 and 65535\n");
        return 2;
    }

    telemetry_client::prepareApplication();
    // Checks never touch the user's own layout: a given file or a temporary one.
    QTemporaryDir temporary;
    telemetry_client::Options options;
    options.host = arguments.value(QStringLiteral("host"));
    options.port = static_cast<quint16>(port);
    options.layoutFile = arguments.isSet(QStringLiteral("layout-file"))
        ? arguments.value(QStringLiteral("layout-file"))
        : temporary.filePath(QStringLiteral("layout.json"));
    options.saveLayoutOnClose = false;
    telemetry_client::App app(options);
    if (!temporary.isValid() || !app.load()) {
        for (const auto& error : app.errors())
            std::fprintf(stderr, "%s\n", qPrintable(error));
        return 1;
    }
    auto& connection = app.connection();
    auto& device = app.device();
    auto& window = *app.window();
    auto* root = app.root();
    const auto host = options.host;
    const auto capture = [&] {
        const auto path = arguments.value(QStringLiteral("screenshot"));
        if (path.isEmpty())
            return true;
        if (window.grabWindow().save(path))
            return true;
        std::fprintf(stderr, "Could not save screenshot: %s\n", qPrintable(path));
        return false;
    };
    const std::function<bool()> check = [&]() -> bool {
        // Batch is a developer panel, closed in the default layout: open it as a
        // user would (View > Advanced > Batch) before driving it.
        if (batch || batchLifecycle) {
            QVariant shown;
            QMetaObject::invokeMethod(root, "showPanelByName", Q_RETURN_ARG(QVariant, shown),
                                      Q_ARG(QVariant, QStringLiteral("batch")));
            wait(200);
            if (!shown.toBool())
                return false;
        }
        if (batch)
            return runBatchCheck(connection, device, window, host, options.port,
                                 arguments.isSet(QStringLiteral("expect-no-batch")));
        if (watch)
            return runWatchlistCheck(connection, device, window, host, options.port);
        if (lifecycle)
            return runPeerLifecycle(connection, app.binding(), device, window, host, options.port,
                                    arguments.value(QStringLiteral("lifecycle-control")), batchLifecycle);
        if (smoke)
            return runEmulatorSmoke(connection, device, host, options.port);
        if (prepare) {
            QVariant prepared, saved;
            QMetaObject::invokeMethod(root, "prepareNonDefaultLayout", Q_RETURN_ARG(QVariant, prepared));
            wait(300);
            QMetaObject::invokeMethod(root, "saveLayoutBeforeClose", Q_RETURN_ARG(QVariant, saved));
            std::printf("prepared=%d saved=%d\n", prepared.toBool(), saved.toBool());
            return prepared.toBool() && saved.toBool();
        }
        if (!expected.isEmpty())
            return layoutMatches(root, expected);
        if (demoCheck) {
            // The first-run path, as the user takes it: pick "Emulated device"
            // in the device list and press Connect. The program starts the
            // device itself; Disconnect closes it again.
            auto* address = root->findChild<QObject*>(QStringLiteral("addressInput"));
            if (!address || !address->setProperty("editText", QStringLiteral("Emulated device")))
                return false;
            QMetaObject::invokeMethod(root, "connectOrDisconnect");
            QElapsedTimer timer;
            timer.start();
            while (!connection.ready() && timer.elapsed() < 15000)
                wait(50);
            const auto active = root->property("activeAddress").toString();
            QVariant newest;
            QMetaObject::invokeMethod(root, "newestLogEntry", Q_RETURN_ARG(QVariant, newest));
            auto* emulated = qvariant_cast<QObject*>(root->property("demoDeviceObject"));
            const bool connected = connection.ready() && active == QStringLiteral("Emulated device") &&
                                   newest.toString() == QStringLiteral("Connected to Emulated device") &&
                                   root->property("errorCount").toInt() == 0 && emulated &&
                                   emulated->property("running").toBool();
            std::printf("log: %s; errors %d\n", qPrintable(newest.toString()), root->property("errorCount").toInt());
            // Its settings window opens from the Device menu while connected,
            // and a changed input reaches the device.
            const auto settingsWindow = [] {
                for (auto* candidate : QGuiApplication::allWindows())
                    if (candidate->title() == QStringLiteral("Emulated device settings"))
                        return candidate;
                return static_cast<QWindow*>(nullptr);
            };
            QVariant shown;
            QMetaObject::invokeMethod(root, "showEmulatedSettings", Q_RETURN_ARG(QVariant, shown));
            wait(100);
            const bool settingsOpen = shown.toBool() && settingsWindow() && settingsWindow()->isVisible();
            const bool inputReaches = emulated && emulated->setProperty("voltage", 100.0) &&
                qAbs(emulated->property("power").toDouble() - 100.0 * emulated->property("current").toDouble() *
                     emulated->property("gain").toDouble()) < 1e-3;
            std::printf("settings window: open=%d input reaches the device=%d\n", settingsOpen, inputReaches);
            QMetaObject::invokeMethod(root, "connectOrDisconnect");
            timer.restart();
            while ((connection.ready() || (emulated && emulated->property("running").toBool())) &&
                   timer.elapsed() < 5000)
                wait(50);
            const bool closed = !connection.ready() && emulated && !emulated->property("running").toBool() &&
                                !(settingsWindow() && settingsWindow()->isVisible());
            std::printf("emulated device: connected=%d closed on disconnect=%d\n", connected, closed);
            return connected && settingsOpen && inputReaches && closed;
        }
        auto* tree = dock(root, QStringLiteral("telemetry.tree"));
        auto* bar = titleBar(QStringLiteral("Device tree"));
        auto* floatButton = bar ? qobject_cast<QQuickItem*>(bar->property("floatButton").value<QObject*>()) : nullptr;
        const bool floated = tree && click(floatButton) && tree->property("isFloating").toBool();
        auto* floatingBar = floated ? titleBar(QStringLiteral("Device tree")) : nullptr;
        const bool docked = floatingBar &&
            click(qobject_cast<QQuickItem*>(floatingBar->property("floatButton").value<QObject*>())) &&
            !tree->property("isFloating").toBool() && tree->property("isOpen").toBool();
        std::printf("title bar: floated=%d docked=%d\n", floated, docked);
        return floated && docked;
    };

    QTimer timer;
    int attempts = 0;
    QObject::connect(&timer, &QTimer::timeout, &application, [&] {
        if (!root->property("layoutReady").toBool() && ++attempts < 200)
            return;
        timer.stop();
        const bool passed = check();
        QCoreApplication::processEvents();
        const bool captured = capture();
        connection.disconnect();
        std::printf("QML warnings: %u\n", app.warnings());
        std::fflush(stdout);
        application.exit(passed && captured && app.warnings() == 0 ? 0 : 1);
    });
    timer.start(25);
    return application.exec();
}
