// Exercise the real TCP peer through the public Session presentation API. MIT.
#include "SmokeTest.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <Telemetry/UX/UndoHistory.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDebug>
#include <QtCore/QElapsedTimer>
#include <QtCore/QThread>
#include <QtNetwork/QTcpSocket>
#include <cmath>
#include <cstdio>
#include <functional>

namespace ux = telemetry::ux;
namespace {
bool await(const std::function<bool()>& ready)
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (!ready() && elapsed.elapsed() < 10000) {
        QCoreApplication::processEvents();
        QThread::msleep(1);
    }
    return ready();
}
QModelIndex endpoint(QAbstractItemModel* model, const QString& name, const QModelIndex& parent = {})
{
    for (int row = 0; row < model->rowCount(parent); ++row) {
        const auto index = model->index(row, 0, parent);
        if (model->data(index, ux::EndpointModel::IsEndpointRole).toBool() &&
            model->data(index, ux::EndpointModel::NameRole).toString() == name)
            return index;
        const auto child = endpoint(model, name, index);
        if (child.isValid()) return child;
    }
    return {};
}
QModelIndex member(QAbstractItemModel* model, const QString& name)
{
    const auto root = model->index(0, 0);
    if (model->canFetchMore(root)) model->fetchMore(root);
    for (int row = 0; row < model->rowCount(root); ++row) {
        const auto index = model->index(row, 0, root);
        if (model->data(index, ux::ValueModel::NameRole).toString() == name) return index;
    }
    return {};
}
QString text(QAbstractItemModel* model, const QModelIndex& index)
{
    return model->data(index, ux::ValueModel::ValueRole).toString();
}
}

bool runEmulatorSmoke(telemetry::integration::qt::ConnectionSession& connection,
                      ux::DynamicConfiguratorProvider& provider,
                      const QString& host, unsigned short port)
{
    unsigned checks = 0;
    QObject callbacks;
    const auto check = [&](bool condition, const char* description) {
        ++checks;
        if (!condition) {
            qCritical().noquote() << "Client smoke failure:" << description << connection.lastError();
            std::fprintf(stderr, "Client smoke failure: %s; %s\n", description,
                         qPrintable(connection.lastError()));
            std::fflush(stderr);
        }
        return condition;
    };
#define REQUIRE(condition, description) do { if (!check(bool(condition), description)) return false; } while (false)
    REQUIRE(connection.connectTcpReference(host, port), "connect accepted");
    REQUIRE(await([&] { return connection.ready() || (!connection.connecting() && !connection.lastError().isEmpty()); }), "connection completes");
    REQUIRE(connection.ready() && provider.connected(), "Descriptor admitted and provider follows Session");
    {
        QTcpSocket second;
        bool opened = false, finished = false;
        QObject::connect(&second, &QTcpSocket::connected, &callbacks, [&] { opened = true; });
        QObject::connect(&second, &QTcpSocket::errorOccurred, &callbacks,
            [&](QAbstractSocket::SocketError) { finished = true; });
        QObject::connect(&second, &QTcpSocket::disconnected, &callbacks, [&] { finished = true; });
        second.connectToHost(host, port);
        REQUIRE(await([&] { return finished && second.state() == QAbstractSocket::UnconnectedState; }),
                "Second TCP client is refused while the admitted owner remains connected");
        REQUIRE(opened && connection.ready() && provider.connected(),
                "Exclusive refusal comes from the listening server and preserves the first Session");
    }
    REQUIRE(provider.selectEndpoint(endpoint(provider.endpoints(), QStringLiteral("Config"))), "Config discovered from Descriptor");
    REQUIRE(provider.refresh(), "Config read accepted");
    REQUIRE(await([&] { return !provider.busy(); }), "Config read completed");
    const auto gain = member(provider.values(), QStringLiteral("Gain"));
    const auto enabled = member(provider.values(), QStringLiteral("Enabled"));
    REQUIRE(gain.isValid() && enabled.isValid(), "Config member navigation");
    const auto originalGain = text(provider.values(), gain);
    const auto originalEnabled = text(provider.values(), enabled);
    provider.setAllowMutations(true);
    REQUIRE(provider.beginEdit(), "Edit begins");
    REQUIRE(provider.setScalarText(member(provider.values(), QStringLiteral("Gain")), QStringLiteral("4.25")), "Gain draft accepted");
    unsigned applied = 0;
    bool confirmed = false;
    auto appliedConnection = QObject::connect(&provider, &ux::DynamicConfiguratorProvider::applyFinished,
        &callbacks, [&](bool value) { ++applied; confirmed = value; });
    const int steps = provider.history() ? provider.history()->count() : -1;
    REQUIRE(provider.apply(), "Write submitted");
    // Never a step (UR-1): the steps stay, and the first Ctrl+Z will say so.
    REQUIRE(provider.history() && provider.history()->count() == steps &&
            provider.history()->irreversibleNote() ==
                QStringLiteral("The write to %1 is not undone; apply the old value to go back.").arg(provider.selection()),
            "Apply is no step of the workspace's history and leaves its words for Ctrl+Z");
    provider.history()->acknowledgeIrreversible();
    REQUIRE(await([&] { return applied == 1; }) && confirmed, "Write and independent readback confirmed");
    REQUIRE(text(provider.values(), member(provider.values(), QStringLiteral("Gain"))) == QStringLiteral("4.25"), "readback is edited value");
    connection.disconnect();
    REQUIRE(!connection.ready() && !provider.connected(), "Disconnect invalidates the first admission");
    REQUIRE(connection.connectTcpReference(host, port), "Explicit reconnect accepted");
    REQUIRE(await([&] { return connection.ready() || (!connection.connecting() && !connection.lastError().isEmpty()); }), "Reconnect completes");
    REQUIRE(connection.ready() && provider.connected(), "New Session admitted");
    // The Config picked before is picked again and read once (telemetry-ux DE-5), when the
    // device has said which one it is: a moment after the connection (UX 1.10.0).
    REQUIRE(await([&] { return !provider.busy() && !provider.detailsRetained() &&
                               text(provider.values(), member(provider.values(), QStringLiteral("Gain"))) == QStringLiteral("4.25"); }),
            "The Config on show is read again by itself");
    REQUIRE(provider.selectEndpoint(endpoint(provider.endpoints(), QStringLiteral("Config"))), "Config rediscovered after reconnect");
    REQUIRE(provider.refresh(), "Explicit Config read after reconnect");
    REQUIRE(await([&] { return !provider.busy(); }), "Read after reconnect completes");
    REQUIRE(text(provider.values(), member(provider.values(), QStringLiteral("Gain"))) == QStringLiteral("4.25"), "Device preserves changed Gain across reconnect");
    REQUIRE(applied == 1, "Reconnect does not publish or replay another Apply");
    provider.setAllowMutations(true);
    REQUIRE(provider.beginEdit(), "Restore draft begins");
    REQUIRE(provider.setScalarText(member(provider.values(), QStringLiteral("Gain")), originalGain), "Restore original Gain");
    REQUIRE(provider.apply(), "Restore submitted");
    REQUIRE(await([&] { return applied == 2; }) && confirmed, "Restore confirmed by readback");
    QObject::disconnect(appliedConnection);
    REQUIRE(provider.selectEndpoint(endpoint(provider.endpoints(), QStringLiteral("SetEnabled"))), "Command discovered");
    const auto request = member(provider.values(), QStringLiteral("enabled"));
    REQUIRE(provider.setScalarText(request, originalEnabled), "Command bool request edited");
    unsigned commands = 0;
    bool executed = false;
    auto commandConnection = QObject::connect(&provider, &ux::DynamicConfiguratorProvider::commandFinished,
        &callbacks, [&](bool didExecute, bool) { ++commands; executed = didExecute; });
    REQUIRE(provider.executeCommand(), "Command submitted once");
    REQUIRE(await([&] { return commands == 1; }) && executed, "Command execution confirmed");
    QObject::disconnect(commandConnection);
    REQUIRE(provider.selectEndpoint(endpoint(provider.endpoints(), QStringLiteral("Scale"))), "Service discovered");
    REQUIRE(provider.setScalarText(member(provider.values(), QStringLiteral("value")), QStringLiteral("3")), "Service value request edited");
    REQUIRE(provider.setScalarText(member(provider.values(), QStringLiteral("factor")), QStringLiteral("2.5")), "Service factor request edited");
    unsigned services = 0;
    bool serviceOk = false;
    auto serviceConnection = QObject::connect(&provider, &ux::DynamicConfiguratorProvider::serviceFinished,
        &callbacks, [&](bool succeeded, bool published) { ++services; serviceOk = succeeded && published; });
    REQUIRE(provider.callService(), "Service submitted once");
    REQUIRE(await([&] { return services == 1; }) && serviceOk, "Service response owned and published");
    REQUIRE(text(provider.responses(), member(provider.responses(), QStringLiteral("result"))) == QStringLiteral("7.5"), "Service returns 7.5");
    QObject::disconnect(serviceConnection);
    REQUIRE(provider.selectEndpoint(endpoint(provider.endpoints(), QStringLiteral("Counter"))), "U64 Field discovered");
    REQUIRE(provider.refresh(), "U64 read submitted");
    REQUIRE(await([&] { return !provider.busy(); }), "U64 read completed");
    REQUIRE(!text(provider.values(), provider.values()->index(0, 0)).isEmpty(), "U64 is preserved as text");
    REQUIRE(applied == 2 && commands == 1 && services == 1, "No duplicate completion");
    std::printf("Client smoke passed: %u checks; real TCP Descriptor, Read/Edit/Write/Refresh, Command and Service\n", checks);
    std::fflush(stdout);
    return true;
#undef REQUIRE
}
