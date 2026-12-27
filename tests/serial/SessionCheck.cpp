// A device on a serial line used as a person would, in the real window at the
// pace of 115,200 baud: the tree, Details, the Watchlist, a file, Batch, the
// cable pulled out and put back, Recent and the project. MIT.
#include "Checks.hpp"
#include "Device.hpp"
#include "SerialBench.hpp"
#include "App.hpp"
#include "connection/serial/SerialMethod.hpp"

#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <integration/qt/SerialLink.hpp>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QProcess>
#include <QtCore/QTemporaryDir>
#include <QtGui/QGuiApplication>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlProperty>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>

namespace telemetry_client::checks {
namespace {
namespace ux = telemetry::ux;

QModelIndex member(QAbstractItemModel* model, const QString& name)
{
    const auto root = model->index(0, 0);
    if (model->canFetchMore(root))
        model->fetchMore(root);
    for (int row = 0; row < model->rowCount(root); ++row)
        if (const auto index = model->index(row, 0, root); index.data(ux::ValueModel::NameRole).toString() == name)
            return index;
    return {};
}

// The window on a bench of ports, with files of its own that go with it.
class Window {
public:
    Window(const SerialBench& bench, const QString& home, const QString& project, const QVariantMap& start)
    {
        Options options;
        options.saveLayoutOnClose = false;
        options.recentProjectsFile = home + QStringLiteral("/recent.ini");
        options.settingsFile = home + QStringLiteral("/settings.ini");
        options.project = project;
        if (!start.isEmpty()) {
            options.startMethod = QStringLiteral("serial");
            options.startSettings = start;
        }
        app = std::make_unique<App>(options);
        if (auto* method = qobject_cast<SerialMethod*>(app->method(QStringLiteral("serial"))))
            method->setSystem(bench.system());
        if (!app->load())
            return;
        app->window()->resize(1500, 860);
        app->window()->show();
        settle(500);
    }

    QString value(const QString& name) const
    {
        auto* values = app->device().values();
        return member(values, name).data(ux::ValueModel::ValueRole).toString();
    }
    bool read(const QString& name) const
    {
        auto& device = app->device();
        if (!device.selectEndpoint(endpoint(device.endpoints(), name)))
            return false;
        // Details reads what it shows; ask only when it does not.
        settle(50);
        return (device.busy() || device.refresh()) && await([&] { return !device.busy(); }, 20000);
    }
    bool quiet(int milliseconds = 60000) const
    {
        return await([&] { return app->connection().ready() && !app->connection().busy() && !app->device().busy() &&
                                  app->deviceFiles().available() && !app->deviceFiles().loading(); }, milliseconds);
    }
    void picture(const QString& path) const
    {
        settle(250);
        (void)app->window()->grabWindow().save(path);
    }

    std::unique_ptr<App> app;
};

serial::PortEntry board()
{
    return {ownNamed("COM6", "/dev/ttyACM0"), QStringLiteral("STMicroelectronics STLink Virtual COM Port"), true};
}
QString boardLabel() { return QStringLiteral("%1 at 115,200 baud").arg(board().name); }
QString seconds(qint64 milliseconds) { return QStringLiteral("%1 s").arg(double(milliseconds) / 1000, 0, 'f', 1); }
} // namespace

bool checkSession(Tally& check, const QString& pictures, bool pushes)
{
    const auto stlink = board();
    const auto port = stlink.name, label = boardLabel();
    const BenchPort behind{.peer = {.pushes = pushes}};
    QTemporaryDir home;
    const auto project = home.filePath(QStringLiteral("bench/bench.tproj"));
    {
        ProjectState made;
        if (!check(made.create(project)).says(QStringLiteral("a project to work in")))
            return false;
    }
    SerialBench bench;
    bench.plug(stlink, behind);
    const auto picture = [&](const Window& window, const char* name) {
        if (!pictures.isEmpty())
            window.picture(QDir(pictures).filePath(QString::fromLatin1(name) + QStringLiteral(".png")));
    };
    {
        Window window(bench, home.path(), project, {{QStringLiteral("port"), port}, {QStringLiteral("baud"), 115200}});
        if (!check(window.app && window.app->window()).says(QStringLiteral("the window opens")))
            return false;
        auto& app = *window.app;
        auto& connection = app.connection();
        auto& device = app.device();

        // Connected from the header.
        QElapsedTimer clock;
        clock.start();
        check(textOf(QStringLiteral("selectionText")) == QStringLiteral("Serial · ") + label && click(QStringLiteral("connectButton")))
              .says(QStringLiteral("the header has the port: %1").arg(textOf(QStringLiteral("selectionText"))));
        if (!check(await([&] { return connection.ready() || !connection.connecting(); }, 30000) && connection.ready())
                   .says(QStringLiteral("connects in %1 %2").arg(seconds(clock.elapsed()), connection.lastError())))
            return false;
        check(await([&] { return textOf(QStringLiteral("connectionState")) == QStringLiteral("Connected · Serial device"); }, 15000))
              .says(QStringLiteral("the header names the device: %1").arg(textOf(QStringLiteral("connectionState"))));
        check(window.quiet()).says(QStringLiteral("the first reads end in %1").arg(seconds(clock.elapsed())));

        // The tree and Details.
        auto* endpoints = device.endpoints();
        check(endpoint(endpoints, QStringLiteral("Voltage")).isValid() && endpoint(endpoints, QStringLiteral("Scale")).isValid())
              .says(QStringLiteral("the tree has the device's Fields and Services"));
        check(window.read(QStringLiteral("Config")) && !window.value(QStringLiteral("Gain")).isEmpty())
              .says(QStringLiteral("Details reads a value: Gain %1").arg(window.value(QStringLiteral("Gain"))));
        const auto gain = window.value(QStringLiteral("Gain"));
        const auto write = [&](const QString& to, const std::function<void()>& sentThen = {}) {
            bool confirmed = false, ended = false;
            const auto told = QObject::connect(&device, &ux::DynamicConfiguratorProvider::applyFinished, app.window(),
                                               [&](bool right) { confirmed = right; ended = true; });
            const bool sent = device.beginEdit() &&
                              device.setScalarText(member(device.values(), QStringLiteral("Gain")), to) && device.apply();
            if (sent && sentThen)
                sentThen();
            (void)await([&] { return ended; }, sent ? 20000 : 0);
            QObject::disconnect(told);
            return confirmed && window.value(QStringLiteral("Gain")) == to;
        };
        device.setAllowMutations(true);
        check(write(QStringLiteral("4.25"))).says(QStringLiteral("a value written and read back"));
        check(write(gain)).says(QStringLiteral("and put back"));
        // A setter that takes a second, and the cable out while it does.
        bench.setReplyAfter(port, 1000);
        check(write(QStringLiteral("2.5"))).says(QStringLiteral("a device that takes a second to answer has time for it"));
        check(window.quiet() && !write(gain, [&] {
                  settle(300);
                  bench.unplug(port);
              }) && connection.recoveryRequired())
              .says(QStringLiteral("the cable out before the answer: the write is not said to be done: \"%1\"").arg(connection.lastError()));
        bench.plug(stlink, behind);
        check(click(QStringLiteral("connectButton")) && await([&] { return connection.ready(); }, 30000) && window.quiet() &&
              window.read(QStringLiteral("Config")) && window.value(QStringLiteral("Gain")) == gain)
              .says(QStringLiteral("connected again, Details has what the device holds: Gain %1").arg(window.value(QStringLiteral("Gain"))));

        // The Watchlist: four numbers every 100 ms.
        const QStringList paths{QStringLiteral("measure/Voltage"), QStringLiteral("measure/Current"),
                                QStringLiteral("measure/Power"), QStringLiteral("measure/Counter")};
        check(device.addWatchPaths(paths).value(QStringLiteral("status")) == QStringLiteral("ok") && device.watchCount() == 4)
              .says(QStringLiteral("four Fields in the Watchlist"));
        device.setWatchIntervalMs(100);
        device.startWatch();
        const auto polled = [&] { return device.watchPace().value(QStringLiteral("cycles")).toInt(); };
        check(await([&] { return polled() >= 5 || bench.pushes(port) >= 5; }, 10000)).says(QStringLiteral("the Watchlist runs"));
        settle(1500);
        const auto pace = device.watchPace();
        check(!pace.value(QStringLiteral("behind")).toBool() && (pace.value(QStringLiteral("pushed")).toInt() > 0) == pushes)
              .says(QStringLiteral("%1, and keeps to 100 ms: \"%2\"")
                  .arg(pushes ? QStringLiteral("pushed by the device") : QStringLiteral("polled"),
                       textOf(QStringLiteral("watchStatusLabel"))));
        picture(window, pushes ? "ua1-session-pushes" : "ua1-session");

        // A file while it runs, and Batch.
        const auto readme = app.deviceFiles().fileAt(app.deviceFiles().indexOfPath(QStringLiteral("/readme.txt")));
        const auto local = home.filePath(QStringLiteral("readme.txt"));
        auto& transfers = app.fileTransfers();
        const auto row = transfers.download(QStringLiteral("/readme.txt"), readme.value(QStringLiteral("fileIndex")).toInt(),
                                            readme.value(QStringLiteral("size")).toULongLong(), local);
        check(row >= 0 && await([&] { return transfers.activeCount() == 0; }, 30000) && transfers.stateAt(row) == 2 &&
                  QFileInfo(local).size() == readme.value(QStringLiteral("size")).toLongLong() && QFileInfo(local).size() > 0)
              .says(QStringLiteral("a file read while the Watchlist runs (%1 bytes)").arg(QFileInfo(local).size()));
        bool batched = false;
        QObject::connect(&device, &ux::DynamicConfiguratorProvider::batchFinished, app.window(), [&] { batched = true; });
        check(device.addBatchPaths(paths).value(QStringLiteral("added")).toInt() == 4 && device.executeBatch() &&
                  await([&] { return batched && !device.batchPending(); }, 20000))
              .says(QStringLiteral("a Batch of four reads: %1").arg(device.batchStatus()));
        auto* items = device.batchItems();
        const auto result = items->roleNames().key("result", -1);
        for (int item = 0; item < items->rowCount(); ++item)
            check(items->index(item, 0).data(result).toMap().value(QStringLiteral("succeeded")).toBool())
                  .says(QStringLiteral("item %1 of the Batch succeeded").arg(item + 1));

        // Recent has it.
        const auto recent = app.history().recent();
        check(recent.size() == 1 && recent.first().toMap().value(QStringLiteral("label")) == label).says(QStringLiteral("Recent has the port"));

        // The cable comes out while the Watchlist runs.
        bench.unplug(port);
        clock.restart();
        const auto gone = QStringLiteral("%1 is gone. Was the cable pulled out, or the device switched off?").arg(port);
        check(await([&] { return !connection.ready(); }, 5000) && connection.lastError() == gone)
              .says(QStringLiteral("a pulled cable is said in %1: \"%2\"").arg(seconds(clock.elapsed()), connection.lastError()));
        settle(200);
        const auto state = textOf(QStringLiteral("connectionState")), button = textOf(QStringLiteral("connectButton"));
        check(state == QStringLiteral("Connection dropped") || state.startsWith(QStringLiteral("Not connected: ") + port))
              .says(QStringLiteral("the header: \"%1\", \"%2\"").arg(state, button));
        auto* chip = findItem(QStringLiteral("connectionChip"));
        const auto tip = QQmlProperty(chip, QStringLiteral("ToolTip.text"), qmlContext(chip)).read().toString();
        // With pushed values no request may be in flight then, and nothing to settle.
        check(tip.startsWith(gone) && tip.contains(QStringLiteral("Reconnect to check")) == connection.recoveryRequired())
              .says(QStringLiteral("on hover the header says why and what to do: \"%1\"").arg(tip));
        picture(window, pushes ? "ua1-dropped-pushes" : "ua1-dropped");
        // Reconnect with the cable still out, then with it in.
        check(click(QStringLiteral("connectButton")) &&
                  await([&] { return connection.lastError().startsWith(QStringLiteral("There is no port %1 now").arg(port)); }, 5000))
              .says(QStringLiteral("the cable still out: \"%1\"").arg(connection.lastError()));
        bench.plug(stlink, behind);
        check(click(QStringLiteral("connectButton")) && await([&] { return connection.ready(); }, 30000))
              .says(QStringLiteral("\"%1\" connects when the cable is back: %2").arg(button, connection.lastError()));
        check(device.watchCount() == 4 && window.quiet()).says(QStringLiteral("the Watchlist kept its rows"));
        const auto before = bench.requests(port) + bench.pushes(port);
        device.startWatch();
        check(await([&] { return bench.requests(port) + bench.pushes(port) >= before + 5; }, 10000)).says(QStringLiteral("and runs again"));
        // Stopped, then the operator's own Disconnect.
        device.stopWatch();
        check(await([&] { return !device.watchPending() && !connection.busy(); }, 10000) && click(QStringLiteral("connectButton")) &&
                  await([&] { return !connection.ready() && !connection.connecting(); }, 10000) && connection.lastError().isEmpty())
              .says(QStringLiteral("Disconnect ends it with no error: \"%1\"").arg(connection.lastError()));
        QVariant saved;
        QMetaObject::invokeMethod(app.root(), "saveProject", Q_RETURN_ARG(QVariant, saved));
        const auto kept = app.project().state().value(QStringLiteral("connection")).toMap();
        check(saved.toBool() && kept.value(QStringLiteral("method")) == QStringLiteral("serial") &&
                  kept.value(QStringLiteral("settings")).toMap().value(QStringLiteral("port")) == port)
              .says(QStringLiteral("the project keeps the port"));
        check(app.warnings() == 0).says(QStringLiteral("no QML warning: %1").arg(app.errors().join(QLatin1Char('\n'))));
    }
    check(telemetry::integration::qt::SerialLink::waitUntilClosed(3000) && bench.openCount() == 0).says(QStringLiteral("the port is let go with the window"));
    // A restart of the program is another process.
    QProcess again;
    again.setProcessChannelMode(QProcess::ForwardedChannels);
    std::fflush(stdout);
    again.start(QCoreApplication::applicationFilePath(), {QStringLiteral("reopen"), QStringLiteral("--home"), home.path(),
                                                       QStringLiteral("-platform"), QGuiApplication::platformName()});
    check(await([&] { return again.state() == QProcess::NotRunning; }, 60000) && again.exitStatus() == QProcess::NormalExit &&
              again.exitCode() == 0)
          .says(QStringLiteral("the program started again passes its own checks"));
    return true;
}

void checkReopened(Tally& check, const QString& home)
{
    SerialBench bench;
    bench.plug(board());
    {
        // The project opened again offers its device; one click connects.
        Window window(bench, home, QDir(home).filePath(QStringLiteral("bench/bench.tproj")), {});
        if (!check(window.app && window.app->window()).says(QStringLiteral("the project opens again")))
            return;
        window.app->device().clearWatch();
        settle(200);
        const auto* row = findItem(QStringLiteral("startProjectConnection"));
        const auto caption = row ? row->property("caption").toString() : QString();
        check(caption == QStringLiteral("Serial · ") + boardLabel() && bench.openCount() == 0)
              .says(QStringLiteral("the start card offers the project's device and connects nothing: %1").arg(caption));
        check(click(QStringLiteral("startProjectConnection")) && await([&] { return window.app->connection().ready(); }, 30000))
              .says(QStringLiteral("one click connects: %1").arg(window.app->connection().lastError()));
        check(window.app->history().recent().size() == 1).says(QStringLiteral("Recent still has one entry"));
        check(window.quiet()).says(QStringLiteral("the first reads end"));
        check(window.app->warnings() == 0)
              .says(QStringLiteral("no QML warning: %1").arg(window.app->errors().join(QLatin1Char('\n'))));
    }
    check(telemetry::integration::qt::SerialLink::waitUntilClosed(3000) && bench.openCount() == 0)
          .says(QStringLiteral("a window closed while connected lets the port go"));
}
} // namespace telemetry_client::checks
