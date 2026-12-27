// Two devices of one kind with one firmware: they differ by their IDs alone. What was
// typed for the first is nothing for the second, whichever way of the client leads
// there - the form, Recent, the connection a project keeps - and is in the Log. The
// library decides it (telemetry-ux, tests/qml_session: two-of-one-kind); here it is
// held that no way of the client goes past it. And a write that the first never
// answered: the second is connected at once, the first being offered before it, and
// the write stands in Problems as the first one's until that is back. MIT.
#include "OneKind.hpp"
#include "App.hpp"
#include "DemoDevice.hpp"
#include <Telemetry/UX/DynamicModels.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QThread>
#include <QtQml/QJSValue>
#include <cstdio>
#include <functional>

namespace ux = telemetry::ux;
using Identity = telemetry::integration::qt::ConnectionSession::IdentityState;

namespace {
bool await(const std::function<bool()>& done, int milliseconds = 15000)
{
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < milliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return done();
}
QModelIndex endpoint(const QAbstractItemModel& model, const QString& path, const QModelIndex& parent = {})
{
    for (int row = 0; row < model.rowCount(parent); ++row) {
        const auto index = model.index(row, 0, parent);
        if (index.data(ux::EndpointModel::IsEndpointRole).toBool() && index.data(ux::EndpointModel::PathRole).toString() == path)
            return index;
        if (const auto child = endpoint(model, path, index); child.isValid())
            return child;
    }
    return {};
}
} // namespace

bool runOneKindCheck(telemetry_client::App& app)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool right, const QString& what) {
        ++checks;
        failed += right ? 0 : 1;
        std::printf("one kind %s: %s\n", right ? "PASS" : "FAIL", qPrintable(what));
        std::fflush(stdout);
        return right;
    };
    auto& device = app.device();
    auto& connection = app.connection();
    auto* controller = app.root()->findChild<QObject*>(QStringLiteral("connectionController"));
    if (!check(controller != nullptr, QStringLiteral("the connection's controller is there")))
        return false;
    demo::DemoDevice first, second;
    demo::DemoDevice::Options one, other;
    one.paused = other.paused = true;
    one.deviceId = QStringLiteral("PUMP-3");
    one.deviceName = QStringLiteral("Pump 3");
    other.deviceId = QStringLiteral("PUMP-4");
    other.deviceName = QStringLiteral("Pump 4");
    if (!check(first.start(one) && second.start(other), QStringLiteral("two devices of one kind listen")))
        return false;
    const auto at = [](const demo::DemoDevice& peer) {
        return QVariantMap{{QStringLiteral("host"), QStringLiteral("127.0.0.1")}, {QStringLiteral("port"), int(peer.port())}};
    };
    // Every way of the client selects a method with its settings and connects.
    const auto connectTo = [&](const QString& method, const QVariantMap& settings) {
        QVariant done;
        QMetaObject::invokeMethod(controller, "select", Q_RETURN_ARG(QVariant, done), Q_ARG(QVariant, method), Q_ARG(QVariant, settings));
        QMetaObject::invokeMethod(controller, "connectSelected", Q_RETURN_ARG(QVariant, done));
        return done.toBool() && await([&] {
            return connection.ready() && device.connected() && connection.identityState() != Identity::Reading && !device.busy() &&
                   !connection.busy() && !app.deviceFiles().loading();
        });
    };
    const auto close = [&] { QMetaObject::invokeMethod(controller, "closeConnection"); };
    const auto tcp = QStringLiteral("tcp"), config = QStringLiteral("device/Config"), gain = QStringLiteral("device/Config.Gain");
    const auto part = [&](const char* path) {
        QModelIndex index;
        QMetaObject::invokeMethod(device.values(), "indexOfPath", Q_RETURN_ARG(QModelIndex, index), Q_ARG(QString, QLatin1String(path)));
        return index;
    };
    const auto away = [&] { return await([&] { return !connection.ready() && !connection.connecting() && !device.connected(); }); };

    // Both are in Recent, as after a day of work with them.
    check(connectTo(tcp, at(second)), QStringLiteral("connected to Pump 4"));
    close();
    check(away() && connectTo(tcp, at(first)), QStringLiteral("connected to Pump 3 %1").arg(connection.lastError()));
    const auto secondPort = second.port();
    const auto recent = [&]() -> QVariantMap {
        for (const auto entries = app.history().recent(); const auto& entry : entries)
            if (entry.toMap().value(QStringLiteral("settings")).toMap().value(QStringLiteral("port")).toInt() == int(secondPort))
                return entry.toMap();
        return {};
    };
    struct Way {
        const char* words;
        std::function<bool()> go;
    };
    const Way ways[]{
        {"the form", [&] { return connectTo(tcp, at(second)); }},
        {"Recent", [&] {
             const auto entry = recent();
             return connectTo(entry.value(QStringLiteral("method")).toString(), entry.value(QStringLiteral("settings")).toMap());
         }},
        // What a project keeps is a method with its settings: opening it selects them (Main.qml, restoreProjectConnection).
        {"a project's connection", [&] {
             QMetaObject::invokeMethod(app.root(), "restoreProjectConnection",
                                       Q_ARG(QVariant, QVariantMap({{QStringLiteral("method"), tcp}, {QStringLiteral("settings"), at(second)}})));
             const auto kept = controller->property("selectedSettings").value<QJSValue>().toVariant().toMap();
             return kept.value(QStringLiteral("port")).toInt() == int(secondPort) && connectTo(tcp, kept);
         }},
    };
    for (const auto& way : ways) {
        const auto words = QString::fromLatin1(way.words);
        if (!connection.ready() || connection.deviceName() != one.deviceName) {
            close();
            (void)away();
            if (!check(connectTo(tcp, at(first)), words + QStringLiteral(": back at Pump 3")))
                return false;
        }
        device.setAllowMutations(true);
        // A number typed and not applied, and one that its row in the Watchlist holds.
        if (device.watchCount() == 0)
            check(device.addWatchPaths({gain}).value(QStringLiteral("status")) == QStringLiteral("ok"), QStringLiteral("a value in the Watchlist"));
        check(device.selectEndpoint(endpoint(*device.endpoints(), config)) && await([&] { return !device.busy(); }) &&
                  device.refresh() && await([&] { return !device.busy() && device.canEdit(); }) &&
                  device.setScalarText(part("Gain"), QStringLiteral("4.25")) && device.editing(),
              words + QStringLiteral(": a value typed for Pump 3, not applied"));
        check(device.holdWatchText(0, QStringLiteral("5.5"), QStringLiteral("not sent")), QStringLiteral("and another one held in its row"));
        const auto lines = app.eventLog().rowCount();
        first.stop();
        check(away() && device.editing(), QStringLiteral("Pump 3 goes, and what was typed waits"));
        const auto had = second.writes();
        check(way.go() && connection.deviceName() == other.deviceName, words + QStringLiteral(" leads to Pump 4"));
        device.setAllowMutations(true);
        check(device.selection().isEmpty() && !device.editing() && !device.canApply() && !device.apply() &&
                  device.watchlist()->index(0, 0).data(ux::WatchlistModel::HeldTextRole).toString().isEmpty() && second.writes() == had,
              QStringLiteral("nothing of it is there, and nothing can be written with one press"));
        QStringList said;
        for (int row = 0; row < app.eventLog().rowCount() - lines; ++row)
            said << app.eventLog().index(row, 0).data(ux::LogModel::LineRole).toString();
        said = said.filter(QStringLiteral("typed for Pump 3 and not sent; this is Pump 4"));
        check(said.size() == 2 && said.join(QChar::LineFeed).contains(QStringLiteral("4.25")) && said.join(QChar::LineFeed).contains(QStringLiteral("5.5")),
              QStringLiteral("the Log names both values, once: %1").arg(said.join(QStringLiteral(" | "))));
        one.port = 0;
        if (!check(first.start(one), QStringLiteral("Pump 3 listens again")))
            return false;
    }
    // Pump 3 goes in the middle of a write.
    close();
    if (!check(away() && connectTo(tcp, at(first)), QStringLiteral("a write unanswered: back at Pump 3")))
        return false;
    device.setAllowMutations(true);
    const auto standing = [&] {
        QStringList out;
        auto& problems = app.problems();
        for (int row = 0; row < problems.count(); ++row)
            if (problems.index(row).data(ux::ProblemsModel::KeyRole).toString().startsWith(QStringLiteral("lost:")))
                out << problems.index(row).data(ux::ProblemsModel::TextRole).toString();
        return out;
    };
    const auto header = [&] {
        auto* button = app.root()->findChild<QObject*>(QStringLiteral("connectButton"));
        return button ? button->property("text").toString() : QString();
    };
    const auto place = QStringLiteral("Pump 3 (127.0.0.1:%1), ").arg(first.port());
    check(device.selectEndpoint(endpoint(*device.endpoints(), config)) && await([&] { return !device.busy(); }) &&
              device.refresh() && await([&] { return !device.busy() && device.canEdit(); }) &&
              device.setScalarText(part("Gain"), QStringLiteral("6.5")) && device.apply(),
          QStringLiteral("a value applied to Pump 3"));
    connection.process();
    first.stop();
    const bool gone = away() && connection.recoveryRequired();
    check(gone && standing().size() == 1 && standing().first().startsWith(place) &&
              standing().first().endsWith(QStringLiteral(": device/Config.Gain = 6.5, the reply was lost; it may have been written")),
          QStringLiteral("it stands in Problems: %1").arg(standing().join(QStringLiteral(" | "))));
    check(await([&] { return header() == QStringLiteral("Reconnect"); }, 2000) && controller->property("reconnects").toBool(),
          QStringLiteral("the way back is offered first: \"%1\"").arg(header()));
    const auto had = second.writes();
    const bool there = connectTo(tcp, at(second));
    check(there && connection.deviceName() == other.deviceName && standing().size() == 1 && second.writes() == had,
          QStringLiteral("and Pump 4 is connected at once, the write still Pump 3's %1").arg(connection.lastError()));
    const auto names = [&] {
        QStringList out;
        for (const auto entries = app.history().recent(); const auto& entry : entries)
            out << entry.toMap().value(QStringLiteral("name")).toString();
        return out;
    };
    // Pump 3 has listened at five addresses here: it is there once, where it was last.
    const bool named = await([&] { return names() == QStringList({other.deviceName, one.deviceName}); }, 2000);
    check(named, QStringLiteral("Recent says whose each was, and has each once: %1").arg(names().join(QStringLiteral(", "))));
    close();
    one.port = 0;
    check(away() && first.start(one) && connectTo(tcp, at(first)) && await([&] { return standing().isEmpty(); }, 5000),
          QStringLiteral("Pump 3 is back: its value is read again, and it leaves Problems"));
    QString last;
    for (int row = 0; row < app.eventLog().rowCount() && last.isEmpty(); ++row)
        if (const auto line = app.eventLog().index(row, 0).data(ux::LogModel::LineRole).toString(); line.contains(QStringLiteral("device/Config.Gain is ")))
            last = line;
    check(last.contains(QStringLiteral(" now; 6.5 was sent at ")) && first.writes() == 0, QStringLiteral("the Log says what it holds: %1").arg(last));
    close();
    (void)away();
    std::printf("One kind: %u checks, %u failures\n", checks, failed);
    return failed == 0;
}
