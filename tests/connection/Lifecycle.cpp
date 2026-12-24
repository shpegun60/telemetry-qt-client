// Real application lifecycle checks; normal startup never enters this path. MIT.
#include "Lifecycle.hpp"
#include <Telemetry/UX/DeviceFilesModel.hpp>
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <Telemetry/UX/QtConnectionBinding.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QPersistentModelIndex>
#include <QtCore/QTextStream>
#include <QtCore/QThread>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <functional>

namespace ux = telemetry::ux;
namespace cl = telemetry::client;
namespace {
bool await(const std::function<bool()>& ready)
{
    QElapsedTimer deadline;
    deadline.start();
    while (!ready() && deadline.elapsed() < 10000) {
        QCoreApplication::processEvents();
        QThread::msleep(1);
    }
    return ready();
}
void phase(const QString& name, QJsonObject details = {})
{
    details.insert(QStringLiteral("lifecycle"), name);
    QTextStream(stdout) << QJsonDocument(details).toJson(QJsonDocument::Compact) << Qt::endl;
}
QModelIndex endpoint(QAbstractItemModel& model, const QString& name,
                     const QModelIndex& parent = {})
{
    for (int row = 0; row < model.rowCount(parent); ++row) {
        const auto index = model.index(row, 0, parent);
        if (model.data(index, ux::EndpointModel::IsEndpointRole).toBool() &&
            model.data(index, ux::EndpointModel::NameRole).toString() == name)
            return index;
        const auto child = endpoint(model, name, index);
        if (child.isValid()) return child;
    }
    return {};
}
QModelIndex member(QAbstractItemModel& model, const QString& name)
{
    const auto root = model.index(0, 0);
    if (model.canFetchMore(root)) model.fetchMore(root);
    for (int row = 0; row < model.rowCount(root); ++row) {
        const auto index = model.index(row, 0, root);
        if (model.data(index, ux::ValueModel::NameRole).toString() == name)
            return index;
    }
    return {};
}
QObject* control(QQuickItem* item, const QString& name)
{
    if (item->objectName() == name) return item;
    for (auto* child : item->childItems())
        if (auto* found = control(child, name)) return found;
    return nullptr;
}
}

bool runPeerLifecycle(telemetry::integration::qt::ConnectionSession& connection,
                      ux::QtConnectionBinding& presentation,
                      ux::DynamicConfiguratorProvider& provider,
                      ux::DeviceFilesModel& files,
                      QQuickWindow& window, const QString& host,
                      unsigned short port, const QString& controlDirectory, bool mixedBatch)
{
    const QDir controls(controlDirectory);
    unsigned checks = 0, commandCallbacks = 0, commandFacts = 0;
    unsigned applyCallbacks = 0, readCallbacks = 0;
    bool executed = false, accepted = false, applied = false, readPublished = false;
    QVariantMap commandFact;
    QObject callbacks;
    const auto check = [&](bool condition, const char* description) {
        ++checks;
        if (!condition) {
            phase(QStringLiteral("failed"), {{QStringLiteral("description"), QString::fromUtf8(description)},
                  {QStringLiteral("checks"), int(checks)},
                  {QStringLiteral("error"), connection.lastError()}});
        }
        return condition;
    };
#define REQUIRE(condition, description) do { if (!check(bool(condition), description)) return false; } while (false)
    const auto marker = [&](const char* name) {
        return await([&] { return QFile::exists(controls.filePath(QString::fromUtf8(name))); });
    };
    // Admitted and quiet: the relay starts parsing Encoded frames at the phase
    // it is told, so no Resource exchange may be on the wire then - the
    // identity read and the files list a new connection starts are done.
    using Identity = telemetry::integration::qt::ConnectionSession::IdentityState;
    const auto admittedAndQuiet = [&] {
        return connection.ready() && provider.connected() &&
               connection.identityState() != Identity::Reading && !files.loading();
    };
    const auto unknown = [&] {
        // The Batch's status line says it in words (BA-4c).
        return mixedBatch ? provider.batchStatus().startsWith(QStringLiteral("The reply was lost"))
                          : provider.commandOutcome().startsWith(QStringLiteral("No answer"));
    };
    QObject::connect(&provider, &ux::DynamicConfiguratorProvider::commandFinished, &callbacks,
        [&](bool didExecute, bool wasAccepted) {
            ++commandCallbacks; executed |= didExecute; accepted |= wasAccepted;
        });
    if (mixedBatch)
        QObject::connect(&provider, &ux::DynamicConfiguratorProvider::batchFinished, &callbacks,
                         [&] { ++commandCallbacks; });
    QObject::connect(&provider, &ux::DynamicConfiguratorProvider::applyFinished, &callbacks,
        [&](bool confirmed) { ++applyCallbacks; applied = confirmed; });
    QObject::connect(&provider, &ux::DynamicConfiguratorProvider::readFinished, &callbacks,
        [&](bool published) { ++readCallbacks; readPublished = published; });
    QObject::connect(&presentation, &ux::QtConnectionBinding::operationFinished, &callbacks,
        [&](const QVariantMap& facts) {
            if (facts.value(QStringLiteral("operation")).toUInt() == unsigned(cl::Operation::Command)) {
                ++commandFacts; commandFact = facts;
            }
        });
    REQUIRE(controls.exists(), "Test control directory exists");
    REQUIRE(connection.connectTcpReference(host, port), "Initial connection accepted");
    REQUIRE(await(admittedAndQuiet), "Initial admission completes");
    REQUIRE(!mixedBatch || provider.batchSupported(), "Batch capability admitted for the controlled Batch test");
    const auto oldSession = connection.workbench()->session();
    phase(QStringLiteral("admitted"));
    REQUIRE(marker("encoded-ready.json"), "Relay acknowledges first Encoded boundary");
    REQUIRE(provider.selectEndpoint(endpoint(*provider.endpoints(), QStringLiteral("Config"))), "Config selected");
    REQUIRE(provider.refresh(), "Initial Config read submitted");
    REQUIRE(await([&] { return readCallbacks == 1 && !provider.busy(); }) && readPublished, "Initial Config read published");
    provider.setAllowMutations(true);
    REQUIRE(provider.beginEdit(), "Setup edit begins");
    REQUIRE(provider.setScalarText(member(*provider.values(), QStringLiteral("Gain")), QStringLiteral("4.25")), "Setup gain edited");
    REQUIRE(provider.apply(), "Setup Write submitted");
    REQUIRE(await([&] { return applyCallbacks == 1 && !provider.busy(); }) && applied, "Setup Write confirmed by readback");
    const QPersistentModelIndex oldGain(member(*provider.values(), QStringLiteral("Gain")));
    REQUIRE(oldGain.data(ux::ValueModel::ValueRole).toString() == QStringLiteral("4.25"), "Old snapshot has distinct Gain4.25");
    REQUIRE(provider.selectEndpoint(endpoint(*provider.endpoints(), QStringLiteral("SetEnabled"))), "Command selected");
    REQUIRE(provider.setScalarText(member(*provider.values(), QStringLiteral("enabled")), QStringLiteral("false")), "Command argument edited");
    if (mixedBatch) {
        REQUIRE(provider.addBatchPaths({QStringLiteral("SetEnabled")}).value(QStringLiteral("added")).toInt() == 1 &&
                    provider.batchCount() == 1,
                "Batch adds one Command, at enabled false, without sending");
        REQUIRE(provider.executeBatch(), "Batch submitted once");
    } else {
        REQUIRE(provider.executeCommand(), "Command submitted once");
    }
    phase(QStringLiteral("command-submitted"));
    REQUIRE(marker("reply-held.json"), "Real complete reply retained by relay");
    REQUIRE((mixedBatch ? provider.batchPending() : provider.busy()) && commandCallbacks == 0 && commandFacts == 0, "Executed reply was not published to client");
    REQUIRE(!(mixedBatch ? provider.batchStatus() : provider.commandOutcome()).contains(QStringLiteral("Executed")), "Client does not show unconfirmed execution");
    phase(QStringLiteral("reply-withheld"));
    REQUIRE(await([&] { return commandCallbacks == 1 && (mixedBatch || commandFacts == 1) && !provider.busy(); }), "Peer exit delivers exactly one completion");
    REQUIRE(!connection.ready() && !provider.connected() && connection.recoveryRequired(), "Peer exit retires admission and requires recovery");
    REQUIRE(unknown() && !executed && !accepted, "Unconfirmed command retains OutcomeUnknown");
    if (mixedBatch) {
        const auto roles = provider.batchItems()->roleNames();
        const auto row = provider.batchItems()->index(0, 0);
        REQUIRE(commandFacts == 0 && row.isValid() &&
                row.data(roles.key("result", -1)).toMap().isEmpty(),
                "Lost outer reply does not invent per-item execution facts");
    } else {
        REQUIRE(commandFact.value(QStringLiteral("status")).toUInt() == unsigned(cl::Status::OutcomeUnknown) &&
                !commandFact.value(QStringLiteral("succeeded")).toBool() &&
                !commandFact.value(QStringLiteral("accepted")).toBool() &&
                !commandFact.value(QStringLiteral("executed")).toBool(), "Durable operation facts do not claim success");
        REQUIRE(commandFact.value(QStringLiteral("session")).toUInt() == oldSession, "Outcome belongs to original session");
    }
    // The picked Command stays on show with its argument (telemetry-ux DE-5):
    // nothing the device sent, and nothing sent again. A Batch that changes the
    // device asks for the arguments anew, as it always did.
    const auto onlyTheArgument = [&] {
        const auto argument = member(*provider.values(), QStringLiteral("enabled"));
        return argument.isValid() &&
               (mixedBatch || argument.data(ux::ValueModel::ValueRole).toString() == QStringLiteral("false")) &&
               !member(*provider.values(), QStringLiteral("Gain")).isValid() && provider.responses()->rowCount() == 0;
    };
    REQUIRE(provider.detailsRetained() && onlyTheArgument(), "The Command stays with its argument as typed, no value of the device");
    REQUIRE(!oldGain.isValid() || !oldGain.data(ux::ValueModel::ValueRole).isValid(), "Old snapshot handle cannot publish a value");
    REQUIRE(await([&] {
        // Details keeps its outcome on its status line (BA-4·0b).
        const auto* label = control(window.contentItem(), mixedBatch ? QStringLiteral("batchOutcomeLabel") : QStringLiteral("endpointStatusLine"));
        return label && label->property("text").toString().contains(
            mixedBatch ? QStringLiteral("The reply was lost") : QStringLiteral("no answer"));
    }), "Actual QML outcome label says there was no answer");
    phase(QStringLiteral("outcome-unknown"), {{QStringLiteral("facts"), QJsonObject::fromVariantMap(commandFact)}});
    REQUIRE(marker("restart-ready.json"), "Fresh peer is ready before explicit reconnect");
    QFile restart(controls.filePath(QStringLiteral("restart-ready.json")));
    REQUIRE(restart.open(QIODevice::ReadOnly) && restart.size() <= 1024, "Restart marker is bounded");
    QJsonParseError parse;
    const auto info = QJsonDocument::fromJson(restart.readAll(), &parse);
    const auto retainedReadId = info.object().value(QStringLiteral("retainedReadId")).toInt();
    REQUIRE(parse.error == QJsonParseError::NoError && retainedReadId >= 1, "Retained reply identity is usable");
    REQUIRE(connection.connectTcpReference(host, port), "Explicit reconnect accepted for same peer");
    REQUIRE(await(admittedAndQuiet), "Fresh session admission completes");
    REQUIRE(connection.workbench()->session() > oldSession && !connection.recoveryRequired(), "Session advances and recovery completes");
    REQUIRE(!provider.detailsRetained() && onlyTheArgument(), "The same device picks the Command again and publishes no cached value");
    REQUIRE(unknown() && commandCallbacks == 1 && (mixedBatch ? commandFacts == 0 : commandFacts == 1), "Reconnect retains unknown result without replay completion");
    phase(QStringLiteral("readmitted"));
    REQUIRE(marker("readmitted-encoded-ready.json"), "Relay acknowledges new Encoded boundary");
    REQUIRE(provider.selectEndpoint(endpoint(*provider.endpoints(), QStringLiteral("Config"))), "Fresh Config selected");
    // The relay puts both old replies in front of the first fresh read, with
    // that read's request ID: only the session tells them apart. Two more reads
    // show that nothing of the old session arrives later.
    for (int round = 0; round < 3; ++round) {
        const auto expectedReads = readCallbacks + 1;
        REQUIRE(provider.refresh(), "Explicit fresh FieldRead submitted");
        REQUIRE(await([&] { return readCallbacks == expectedReads && !provider.busy(); }) && readPublished, "Fresh FieldRead completes once");
        REQUIRE(member(*provider.values(), QStringLiteral("Gain")).data(ux::ValueModel::ValueRole).toString() == QStringLiteral("1"), "Stale4.25 reply never replaces fresh Gain1");
        REQUIRE(unknown() && commandCallbacks == 1 && (mixedBatch ? commandFacts == 0 : commandFacts == 1) && !executed && !accepted, "Late old reply cannot change command outcome");
    }
    connection.close();
    REQUIRE(commandCallbacks == 1 && (mixedBatch ? commandFacts == 0 : commandFacts == 1) && unknown(), "Read-only FIFO fence and close add no command completion");
    phase(QStringLiteral("passed"), {{QStringLiteral("checks"), int(checks)}});
    return true;
#undef REQUIRE
}
