// A row of a decoded file asks the program for its endpoint (DV-2, MV-1): the
// emulated device's own descriptor in the Viewer, each place its menu names -
// Details, the Device tree, the Watchlist, the Plot - reached with the path
// the view sends, a path the device does not have said in words, and the
// request greyed with its reason once the device is away. MIT.
#include "EndpointRequests.hpp"
#include "App.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <Telemetry/UX/WatchTraces.hpp>
#include <Telemetry/UX/WatchValues.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QItemSelectionModel>
#include <QtCore/QThread>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <cstdio>
#include <functional>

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

// The item of this name that is on the screen, itself and all above it.
QQuickItem* onScreen(QQuickItem* from, const QString& name)
{
    if (!from || !from->isVisible())
        return nullptr;
    if (from->objectName() == name)
        return from;
    for (auto* child : from->childItems())
        if (auto* found = onScreen(child, name))
            return found;
    return nullptr;
}
} // namespace

bool runEndpointRequestsCheck(telemetry_client::App& app, QQuickWindow& window)
{
    using telemetry::ux::EndpointModel;
    unsigned failed = 0;
    const auto check = [&](bool ok, const QString& description) {
        std::printf("endpoint requests %s: %s\n", ok ? "PASS" : "FAIL", qPrintable(description));
        if (!ok)
            ++failed;
        return ok;
    };
    auto* root = app.root();
    auto& device = app.device();
    auto* controller = root ? root->findChild<QObject*>(QStringLiteral("connectionController")) : nullptr;
    QMetaObject::invokeMethod(controller, "select", Q_ARG(QVariant, QStringLiteral("emulated")), Q_ARG(QVariant, QVariantMap{}));
    QMetaObject::invokeMethod(controller, "connectSelected");
    if (!check(controller && await([&] {
                   return app.connection().ready() && !app.connection().busy() && !app.deviceFiles().loading();
               }),
               QStringLiteral("the emulated device is connected and discovered")))
        return false;

    const auto show = [&](const char* panel) {
        QMetaObject::invokeMethod(root->findChild<QObject*>(QStringLiteral("workspaceViews")), "show",
                                  Q_ARG(QVariant, QString::fromLatin1(panel)));
        settle(100);
    };
    const auto item = [&](const char* name) { return onScreen(window.contentItem(), QString::fromLatin1(name)); };
    QMetaObject::invokeMethod(root, "openDeviceFile",
                              Q_ARG(QVariant, app.deviceFiles().fileAt(app.deviceFiles().indexOfPath(
                                                  QStringLiteral("/telemetry/descriptor.bin")))));
    if (!check(await([&] { return item("descriptorView") != nullptr; }), QStringLiteral("the descriptor is open in the Viewer")))
        return false;
    auto* view = item("descriptorView");
    check(view->property("endpointsShown").toBool() && view->property("endpointsAway").toString().isEmpty(),
          QStringLiteral("its rows offer the connected device's endpoints"));
    const auto request = [&](const char* path, const char* place) {
        QMetaObject::invokeMethod(view, "endpointRequested", Q_ARG(QString, QString::fromLatin1(path)),
                                  Q_ARG(QString, QString::fromLatin1(place)));
        settle(150);
    };
    const auto said = [&] {
        auto* line = item("statusPassing");
        return line ? line->property("text").toString() : QString();
    };
    const auto treeRow = [&] {
        auto* tree = item("endpointTree");
        auto* selection = tree ? qvariant_cast<QItemSelectionModel*>(tree->property("selectionModel")) : nullptr;
        return selection ? selection->currentIndex() : QModelIndex();
    };

    show("batch");
    request("control/Scale", "details");
    check(await([&] { return device.selectedEndpointIndex().data(EndpointModel::PathRole).toString() == QStringLiteral("control/Scale"); }, 3000) &&
              item("detailsPanel") != nullptr,
          QStringLiteral("Show details selects control/Scale and brings Details up"));

    show("files");
    request("device/Config", "tree");
    check(treeRow().data(EndpointModel::PathRole).toString() == QStringLiteral("device/Config"),
          QStringLiteral("Show in the Device tree brings the tree up with device/Config current"));
    show("files");
    request("demo/adc", "tree");
    check(treeRow().data().toString() == QStringLiteral("adc"),
          QStringLiteral("a nested group is shown there too (\"%1\")").arg(treeRow().data().toString()));

    // The Watchlist takes the row's own value: the member, not its struct.
    const auto member = QStringLiteral("device/Config.SamplePeriodMs");
    auto* watch = device.watch();
    show("watch");
    const auto before = watch->paths();
    request("device/Config.SamplePeriodMs", "watchlist");
    check(watch->paths().size() == before.size() + 1 && watch->paths().contains(member),
          QStringLiteral("Add to the Watchlist adds one row, the member's (%1)").arg(watch->paths().join(QStringLiteral(", "))));
    // Behind another tab the panel's own line is not seen: the status line says it.
    show("problems");
    const auto saidBefore = said();
    request("measure/Power", "watchlist");
    check(watch->paths().contains(QStringLiteral("measure/Power")) && !said().isEmpty() && said() != saidBefore,
          QStringLiteral("with the Watchlist behind another tab the status line says it: \"%1\"").arg(said()));

    request("device/Config.Gain", "plot");
    check(device.plot()->traces()->isPlotted(QStringLiteral("device/Config.Gain")) && item("descriptorView") != nullptr,
          QStringLiteral("Add to the Plot plots the member and leaves the Viewer in front"));
    check(said().contains(QStringLiteral("Gain")) || said().contains(QStringLiteral("Plot")),
          QStringLiteral("and the status line says so: \"%1\"").arg(said()));

    // A copy of an older descriptor may name what the device no longer has.
    const auto selected = device.selectedEndpointIndex();
    request("no/Such", "details");
    check(device.selectedEndpointIndex() == selected && said() == QStringLiteral("The connected device has no no/Such."),
          QStringLiteral("a path the device does not have is said: \"%1\"").arg(said()));

    QMetaObject::invokeMethod(controller, "closeConnection");
    const bool left = await([&] { return !app.connection().ready() && !app.connection().busy(); });
    check(left && await([&] { return view->property("endpointsAway").toString() == QStringLiteral("not connected"); }, 3000),
          QStringLiteral("once the device is away the rows say why: \"%1\"").arg(view->property("endpointsAway").toString()));
    std::printf("endpoint requests: %u failures\n", failed);
    return failed == 0;
}
