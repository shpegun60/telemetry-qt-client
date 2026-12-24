// ReadMany and explicit Individual reads through one real Session/FIFO. MIT.
#include "Watchlist.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <Telemetry/UX/UndoHistory.hpp>
#include <Telemetry/UX/WatchlistModel.hpp>
#include <Telemetry/UX/WatchTraces.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QElapsedTimer>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QPersistentModelIndex>
#include <QtCore/QTextStream>
#include <QtCore/QThread>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <cmath>
#include <functional>

namespace ux = telemetry::ux;
namespace {
bool await(const std::function<bool()>& condition)
{
    QElapsedTimer timer; timer.start();
    while (!condition() && timer.elapsed() < 10000) {
        QCoreApplication::processEvents();
        QThread::msleep(1);
    }
    return condition();
}
QModelIndex endpoint(QAbstractItemModel& model, const QString& name, const QModelIndex& parent = {})
{
    for (int row = 0; row < model.rowCount(parent); ++row) {
        const auto index = model.index(row, 0, parent);
        if (model.data(index, ux::EndpointModel::IsEndpointRole).toBool() &&
            model.data(index, ux::EndpointModel::NameRole).toString() == name) return index;
        const auto child = endpoint(model, name, index);
        if (child.isValid()) return child;
    }
    return {};
}
QModelIndex gain(QAbstractItemModel& model)
{
    const auto root = model.index(0, 0);
    if (model.canFetchMore(root)) model.fetchMore(root);
    for (int row = 0; row < model.rowCount(root); ++row) {
        const auto child = model.index(row, 0, root);
        if (model.data(child, ux::ValueModel::NameRole).toString() == QStringLiteral("Gain")) return child;
    }
    return {};
}
QQuickItem* item(QQuickItem* root, const QString& name)
{
    if (root->objectName() == name) return root;
    for (auto* child : root->childItems()) if (auto* found = item(child, name)) return found;
    return nullptr;
}
void phase(const QString& name)
{
    QTextStream(stdout) << QJsonDocument(QJsonObject{{QStringLiteral("watchPhase"), name}})
        .toJson(QJsonDocument::Compact) << Qt::endl;
}
}

bool runWatchlistCheck(telemetry::integration::qt::ConnectionSession& connection,
    ux::DynamicConfiguratorProvider& provider, QQuickWindow& window,
    const QString& host, unsigned short port)
{
    unsigned checks = 0, reads = 0;
    QObject callbacks;
    QObject::connect(&provider, &ux::DynamicConfiguratorProvider::readFinished, &callbacks,
                     [&](bool ok) { if (ok) ++reads; });
    const auto check = [&](bool ok, const char* text) {
        ++checks;
        if (!ok) QTextStream(stderr) << "Watchlist check failed: " << text << "; "
            << provider.watchStatus() << "; " << connection.lastError() << Qt::endl;
        return ok;
    };
#define REQUIRE(condition, text) do { if (!check(bool(condition), text)) return false; } while (false)
    REQUIRE(connection.connectTcpReference(host, port), "Connect accepted");
    REQUIRE(await([&] { return connection.ready() && provider.connected(); }), "ReadMany profile admits");
    REQUIRE(connection.readManySupported() && provider.watchReadManySupported(), "Negotiated ReadMany support exposed");
    REQUIRE(connection.readManyCapability()->session == connection.workbench()->session(), "Capability bound to this session");
    const auto firstSession = connection.workbench()->session();
    const auto populate = [&] {
        provider.clearWatch();
        for (const auto* name : {"Voltage", "Current", "Power", "Counter"}) {
            if (!provider.selectEndpoint(endpoint(*provider.endpoints(), QString::fromLatin1(name))) ||
                !provider.addWatch()) return false;
        }
        for (int i = 1; i <= 61; ++i) {
            const auto name = QStringLiteral("Signal%1").arg(i, 2, 10, QLatin1Char('0'));
            if (!provider.selectEndpoint(endpoint(*provider.endpoints(), name)) || !provider.addWatch()) return false;
        }
        return provider.watchCount() == 65;
    };
    REQUIRE(populate(), "65 Fields from separate catalogs added");
    REQUIRE(!provider.addWatch() && provider.watchCount() == 65, "Duplicate Field rejected");
    REQUIRE(provider.selectEndpoint(endpoint(*provider.endpoints(), QStringLiteral("Config"))) &&
            !provider.canAddWatch() && !provider.addWatch(), "Struct excluded from scalar Watchlist");
    provider.setWatchIntervalMs(1); REQUIRE(provider.watchIntervalMs() == 1, "One millisecond interval accepted");
    provider.setWatchIntervalMs(60000); REQUIRE(provider.watchIntervalMs() == 60000, "60000 millisecond interval accepted");
    provider.setWatchIntervalMs(60001); REQUIRE(provider.watchIntervalMs() == 60000, "Interval above 60000 rejected");
    provider.setWatchIntervalMs(-1); REQUIRE(provider.watchIntervalMs() == 60000, "Negative interval rejected");
    provider.setWatchIntervalMs(0); REQUIRE(provider.watchIntervalMs() == 0, "Zero accepted: continuous at low priority");
    provider.setWatchIntervalMs(500);
    REQUIRE(provider.refresh(), "Selected Config read submitted");
    REQUIRE(await([&] { return reads == 1 && !provider.busy(); }), "Config snapshot published");
    const QPersistentModelIndex selectedGain(gain(*provider.values()));
    REQUIRE(selectedGain.data(ux::ValueModel::ValueRole).toString() == QStringLiteral("1"), "Selected snapshot distinct from watch values");
    const auto valuesOk = [&] {
        auto* model = provider.watchlist();
        if (!model || model->rowCount() != 65) return false;
        for (int row = 0; row < 65; ++row) {
            const auto index = model->index(row, 0);
            const auto expected = row == 0 ? QStringLiteral("230") : row == 1 ? QStringLiteral("2") :
                row == 2 ? QStringLiteral("460") : row == 3 ? QStringLiteral("0") : QString::number(230 + row - 4);
            if (index.data(ux::WatchlistModel::TextRole).toString() != expected ||
                index.data(ux::WatchlistModel::StatusRole).toString() != QStringLiteral("Ok")) return false;
        }
        return true;
    };
    phase(QStringLiteral("read-many"));
    provider.refreshWatch();
    REQUIRE(provider.watchActive(), "65-row read begins");
    REQUIRE(await([&] { return !provider.watchActive(); }) && valuesOk(), "All 65 results copied and published");
    REQUIRE(selectedGain.isValid() && selectedGain.data(ux::ValueModel::ValueRole).toString() == QStringLiteral("1"), "ReadMany preserves selected snapshot");
    auto* panel = item(window.contentItem(), QStringLiteral("watchlistExpanded"));
    REQUIRE(panel && panel->setProperty("checked", true), "Actual QML Watchlist expanded");
    REQUIRE(item(window.contentItem(), QStringLiteral("watchlistView")), "Actual QML Watchlist view instantiated");
    // The live Plot (LP-1): every value just read is kept for it; one put on
    // the Plot is drawn in the window's Plot dock, its right edge at now.
    {
        auto* traces = qobject_cast<ux::WatchTraces*>(provider.watchTraces());
        const auto path = provider.watchlist()->index(0, 0).data(ux::WatchlistModel::NameRole).toString();
        REQUIRE(traces && !path.isEmpty() && traces->count(path) >= 1, "Each value read is kept for the Plot");
        REQUIRE(traces->plot(path).isEmpty() && traces->isPlotted(path), "A value is put on the Plot");
        auto* view = item(window.contentItem(), QStringLiteral("plotView"));
        REQUIRE(view && await([&] { return view->property("drawnCurves").toInt() == 1; }), "The Plot dock draws it");
        REQUIRE(std::abs(view->property("rightUtcMs").toDouble() - double(QDateTime::currentMSecsSinceEpoch())) < 2000,
                "Following, the Plot's right edge is now");
        traces->unplot(path);
    }

    phase(QStringLiteral("stop-drain"));
    // These phases hold polled reads: the device's pushes (SUB-1) are off
    // until the push phase at the end.
    provider.setWatchPushAllowed(false);
    REQUIRE(!provider.watchPushAllowed(), "Pushes switched off for the polling phases");
    provider.setWatchIntervalMs(1);
    provider.startWatch();
    REQUIRE(provider.watchPending(), "First polling read accepted");
    connection.process(); // Explicit owner progress authorizes its first physical handoff.
    REQUIRE(connection.busy(), "Accepted request remains in the shared FIFO");
    provider.stopWatch();
    REQUIRE(provider.watchActive() && provider.watchPending(), "Stop retains accepted backing until drain");
    // While the read drains the mode and the interval stay as they are; the
    // list itself takes changes between two reads (telemetry-ux Fix 8), a
    // removal and its Undo here.
    provider.setWatchIndividual(true); provider.setWatchIntervalMs(12);
    REQUIRE(provider.watchCount() == 65 && !provider.watchIndividual() && provider.watchIntervalMs() == 1,
            "Mode and interval remain frozen during drain");
    // The removal is a step of the window's history (UR-1): undone and done
    // again while the read drains.
    auto* history = provider.history();
    REQUIRE(history && provider.removeWatchRows({0}).value(QStringLiteral("status")) == QStringLiteral("ok") &&
            provider.watchCount() == 64 && history->undoText().startsWith(QStringLiteral("Remove ")) &&
            history->undoText().endsWith(QStringLiteral(" from the Watchlist")) && history->undo() &&
            provider.watchCount() == 65 && provider.watchPending() &&
            history->redo() && provider.watchCount() == 64 && history->undo() && provider.watchCount() == 65,
            "The list takes a removal, its Undo and its Redo while the read drains");
    REQUIRE(await([&] { return !provider.watchActive(); }) && !provider.watchPending(), "Stop drains one read");
    REQUIRE(selectedGain.isValid(), "Stop preserves selected snapshot handle");

    phase(QStringLiteral("individual"));
    provider.setWatchIndividual(true);
    provider.setWatchIntervalMs(500);
    provider.refreshWatch();
    REQUIRE(await([&] { return !provider.watchActive(); }) && valuesOk(), "Explicit Individual cycle completes 65 Fields");
    REQUIRE(selectedGain.data(ux::ValueModel::ValueRole).toString() == QStringLiteral("1"), "Individual reads preserve selection snapshot");

    phase(QStringLiteral("disconnect"));
    provider.setWatchIndividual(false);
    provider.refreshWatch();
    REQUIRE(provider.watchPending(), "Read accepted before explicit disconnect");
    connection.process();
    connection.disconnect();
    REQUIRE(!connection.ready() && !provider.connected(), "Admission retired");
    REQUIRE(!provider.watchPending() && !provider.watchActive(), "Disconnect drains old Watchlist");
    REQUIRE(!selectedGain.isValid() || !selectedGain.data(ux::ValueModel::ValueRole).isValid(), "Old selected value inaccessible");
    // Details keeps it on show as last read (telemetry-ux DE-5).
    const auto stale = [&] { return provider.values()->property("stale").toBool(); };
    REQUIRE(provider.detailsRetained() && stale() &&
            gain(*provider.values()).data(ux::ValueModel::ValueRole).toString() == QStringLiteral("1"),
            "The selected value stays, marked as not the device's now");
    const auto readsBefore = reads;
    // The Watchlist outlives a disconnect (telemetry-ux WL-4c): every row is
    // kept, its last value no longer live.
    if (auto* model = provider.watchlist()) {
        REQUIRE(model->rowCount() == 65, "Watchlist rows kept across the disconnect");
        bool live = false;
        for (int row = 0; row < model->rowCount(); ++row)
            live = live || model->index(row, 0).data(ux::WatchlistModel::StatusRole).toString() == QStringLiteral("Ok");
        REQUIRE(!live, "Old watch values are no longer live");
    }
    REQUIRE(connection.connectTcpReference(host, port), "Explicit reconnect accepted");
    REQUIRE(await([&] { return connection.ready() && provider.connected(); }), "Reconnect handshake completes");
    REQUIRE(connection.workbench()->session() > firstSession && connection.readManySupported(), "Fresh capability uses a newer session");
    REQUIRE(await([&] { return reads == readsBefore + 1 && !provider.busy(); }) && !provider.detailsRetained() && !stale() &&
            gain(*provider.values()).data(ux::ValueModel::ValueRole).toString() == QStringLiteral("1"),
            "Reconnect reads the selected Field once, and does not pass the old value for it");
    REQUIRE(populate(), "Fresh watch bindings created");
    phase(QStringLiteral("read-many-new-session"));
    provider.refreshWatch();
    REQUIRE(await([&] { return !provider.watchActive(); }) && valuesOk(), "Fresh session publishes only explicit new reads");
    // The device pushes every scalar Field it can (SUB-1): all 65 here, so
    // polling sends no read; each row is marked as pushed; Stop ends it.
    phase(QStringLiteral("push"));
    provider.setWatchPushAllowed(true);
    provider.setWatchIntervalMs(50);
    REQUIRE(provider.watchPushOffered(), "The emulated device pushes");
    provider.startWatch();
    REQUIRE(provider.watchActive(), "Polling starts with every row pushed");
    REQUIRE(await([&] { return provider.watchPace().value(QStringLiteral("pushed")).toInt() == 65; }),
            "The device pushes all 65 Fields");
    const auto pushedRows = [&] {
        auto* model = provider.watchlist();
        if (!model || model->rowCount() != 65) return false;
        for (int row = 0; row < 65; ++row)
            if (model->index(row, 0).data(ux::WatchlistModel::PushedRole).toInt() != 1) return false;
        return true;
    };
    REQUIRE(await([&] { return pushedRows() && valuesOk(); }), "Every row pushed and holding the device's value");
    REQUIRE(provider.watchPace().value(QStringLiteral("values")).toInt() == 0 && !provider.watchPending(),
            "Nothing is polled while every row is pushed");
    provider.stopWatch();
    REQUIRE(await([&] { return !provider.watchActive(); }), "Stop ends the pushes");
    REQUIRE(provider.watchPace().value(QStringLiteral("pushed")).toInt() == 0, "No row pushed after Stop");
    phase(QStringLiteral("passed"));
    QTextStream(stdout) << "Watchlist passed: " << checks << " checks; fields=65" << Qt::endl;
    return true;
#undef REQUIRE
}
