// Real TCP/QML workflow, using only the reusable public Session/provider API. MIT.
#include "Batch.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTextStream>
#include <QtCore/QThread>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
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
        if (index.data(ux::EndpointModel::IsEndpointRole).toBool() &&
            index.data(ux::EndpointModel::NameRole).toString() == name) return index;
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
        if (index.data(ux::ValueModel::NameRole).toString() == name) return index;
    }
    return {};
}
QQuickItem* item(QQuickItem* root, const QString& name)
{
    if (root->objectName() == name) return root;
    for (auto* child : root->childItems()) if (auto* found = item(child, name)) return found;
    return nullptr;
}
}

bool runBatchCheck(telemetry::integration::qt::ConnectionSession& connection,
                   ux::DynamicConfiguratorProvider& provider, QQuickWindow& window,
                   const QString& host, unsigned short port, bool expectUnsupported)
{
    unsigned checks = 0, completions = 0, reads = 0;
    QObject callbacks;
    QObject::connect(&provider, &ux::DynamicConfiguratorProvider::batchFinished, &callbacks,
                     [&] { ++completions; });
    QObject::connect(&provider, &ux::DynamicConfiguratorProvider::readFinished, &callbacks,
                     [&](bool ok) { if (ok) ++reads; });
    const auto check = [&](bool ok, const char* text) {
        ++checks;
        if (!ok) QTextStream(stderr) << "Batch check failed: " << text << "; "
            << provider.batchStatus() << "; " << connection.lastError() << Qt::endl;
        return ok;
    };
#define REQUIRE(condition, text) do { if (!check(bool(condition), text)) return false; } while (false)
    REQUIRE(connection.connectTcpReference(host, port), "Connect accepted");
    REQUIRE(await([&] { return connection.ready() && provider.connected(); }), "Peer admits");
    REQUIRE(provider.batchSupported() == !expectUnsupported &&
            connection.batchSupported() == !expectUnsupported, "Independent Batch capability discovered");
    if (expectUnsupported) {
        REQUIRE(!provider.executeBatch() && !provider.batchPending() && completions == 0,
                "Unsupported Batch is rejected locally without completion");
        QTextStream(stdout) << "Batch passed: " << checks << " checks; mode=unsupported" << Qt::endl;
        return true;
    }
    const auto session = connection.workbench()->session();
    REQUIRE(connection.batchCapability()->session == session, "TBM1 belongs to this session");
    auto* rows = provider.batchItems();
    const auto roles = rows->roleNames();
    REQUIRE(roles.values().contains("result") && roles.values().contains("historical") &&
            roles.values().contains("hasValue"), "Public result roles present");
    const auto facts = [&](int row) { return rows->index(row, 0).data(roles.key("result", -1)).toMap(); };
    const auto hasValue = [&](int row) { return rows->index(row, 0).data(roles.key("hasValue", -1)).toBool(); };
    const auto choose = [&](const char* name) {
        return provider.selectEndpoint(endpoint(*provider.endpoints(), QString::fromLatin1(name)));
    };
    const auto set = [&](const char* name, const char* value) {
        return provider.setScalarText(member(*provider.values(), QString::fromLatin1(name)), QString::fromLatin1(value));
    };
    const auto readConfig = [&] {
        const auto wanted = reads + 1;
        return choose("Config") && provider.refresh() &&
            await([&] { return reads == wanted && !provider.busy(); });
    };
    provider.setAllowMutations(true);
    auto* chosen = qobject_cast<ux::BatchItemDetails*>(provider.batchItem());
    REQUIRE(chosen, "The Batch's selected item is shown as Details");
    // An item is added by name at its initial values and its values are set
    // on the item, as Details sets them (BA-4b): the Batch takes nothing
    // from Details' draft.
    const auto add = [&](const char* name) {
        const auto at = provider.batchCount();
        return provider.addBatchPaths({QString::fromLatin1(name)}).value(QStringLiteral("added")).toInt() == 1 &&
            provider.selectBatch(at);
    };
    const auto put = [&](const char* name, const char* value) {
        return chosen->setScalarText(member(*chosen->values(), QString::fromLatin1(name)), QString::fromLatin1(value));
    };
    REQUIRE(readConfig() && provider.beginEdit() && set("Gain", "3.5"), "Config read, and a draft left open in Details");
    REQUIRE(add("device/Config") && chosen->setOperation(QStringLiteral("write")) && put("Gain", "2.5") && put("Enabled", "true") &&
            put("SamplePeriodMs", "100") && provider.editing(), "A Config write set on its item, Details' draft left alone");
    provider.cancelEdit(); // The draft in Details is never the item's.
    REQUIRE(add("SetEnabled") && put("enabled", "false"), "Command added, its argument set on the item");
    REQUIRE(add("Power"), "FieldRead added");
    REQUIRE(add("Scale") && put("value", "2") && put("factor", "3"), "Service added, its request set on the item");
    REQUIRE(provider.batchCount() == 4 && completions == 0 && !provider.batchPending(), "Building list performs no I/O");
    REQUIRE(provider.moveBatch(2, -1) && provider.moveBatch(1, 1), "Steps can be reordered before submission");
    provider.setAllowMutations(false);
    REQUIRE(!provider.executeBatch() && provider.batchCount() == 4 && completions == 0, "Explicit mutation permission is required");
    provider.setAllowMutations(true);
    REQUIRE(provider.executeBatch() && provider.batchPending(), "Four-step Batch accepted");
    REQUIRE(!provider.executeBatch() && !provider.removeBatch(0) && !provider.moveBatch(0, 1), "Pending list is immutable and not resubmitted");
    REQUIRE(await([&] { return completions == 1 && !provider.batchPending(); }), "One Batch completion published");
    REQUIRE(facts(0).value("succeeded").toBool() && facts(1).value("executed").toBool() &&
            !facts(1).value("accepted").toBool() && facts(2).value("succeeded").toBool() &&
            facts(3).value("succeeded").toBool(), "Each operation has its own checked result");
    REQUIRE(hasValue(2) && hasValue(3) && !hasValue(0) && !hasValue(1), "Only read and Service publish a value");
    // With TELEMETRY_BATCH_SHOTS set: the Batch pane with each kind of item
    // selected, for review (BA-4).
    if (const auto shots = qEnvironmentVariable("TELEMETRY_BATCH_SHOTS"); !shots.isEmpty()) {
        if (auto* toggle = item(window.contentItem(), QStringLiteral("batchToggle"))) toggle->setProperty("checked", true);
        QDir().mkpath(shots);
        const char* names[] = {"batch-item-field-write", "batch-item-command", "batch-item-field-read", "batch-item-service"};
        for (int at = 0; at < 4; ++at) {
            provider.selectBatch(at);
            QElapsedTimer settle; settle.start();
            while (settle.elapsed() < 400) { QCoreApplication::processEvents(); QThread::msleep(5); }
            window.grabWindow().save(QDir(shots).filePath(QString::fromLatin1(names[at]) + QStringLiteral(".png")));
        }
    }
    REQUIRE(provider.selectBatch(2) && chosen->values()->index(0, 0).data(ux::ValueModel::ValueRole).toString() == "0", "Read sees Command-disabled power");
    REQUIRE(provider.selectBatch(3) &&
            member(*chosen->responses(), QStringLiteral("result")).data(ux::ValueModel::ValueRole).toString() == "6", "Structured Service result is copied and navigable");
    // A value set on the item, then the Batch executed again: the device
    // takes the item as it stands now (BA-4a).
    const auto factor = member(*chosen->values(), QStringLiteral("factor"));
    REQUIRE(chosen->canEdit() && chosen->setScalarText(factor, QStringLiteral("4")) && chosen->line() == QStringLiteral("value=2 factor=4"),
            "The Service item's factor is set on the item, its line follows");
    REQUIRE(provider.executeBatch() && await([&] { return completions == 2 && !provider.batchPending(); }),
            "The edited Batch runs once more");
    REQUIRE(provider.selectBatch(3) &&
            member(*chosen->responses(), QStringLiteral("result")).data(ux::ValueModel::ValueRole).toString() == "8",
            "The Service ran with the item's new factor");
    REQUIRE(provider.clearBatch() && readConfig(), "Next list starts from an explicit actual read");
    REQUIRE(member(*provider.values(), QStringLiteral("Gain")).data(ux::ValueModel::ValueRole).toString() == "2.5", "The item's Gain2.5 reached the device, not Details' draft3.5");
    REQUIRE(add("device/Config") && chosen->setOperation(QStringLiteral("write")) && put("Gain", "11") && put("Enabled", "true") &&
            put("SamplePeriodMs", "100"), "Endpoint-refused Write set on its item");
    REQUIRE(add("SetEnabled") && put("enabled", "true"), "Following Command added");
    REQUIRE(add("Scale") && put("value", "3.4028234663852886e38") && put("factor", "2"), "Endpoint-refused Service set on its item");
    REQUIRE(add("Power") && add("device/Config"), "Following scalar and Struct reads added");
    REQUIRE(provider.executeBatch() && await([&] { return completions == 3 && !provider.batchPending(); }), "Second Batch completes once");
    REQUIRE(!facts(0).value("succeeded").toBool() && facts(1).value("executed").toBool() &&
            !facts(2).value("succeeded").toBool() && facts(3).value("succeeded").toBool() &&
            facts(4).value("succeeded").toBool(), "Endpoint refusal does not skip following steps");
    REQUIRE(provider.selectBatch(3) && chosen->values()->index(0, 0).data(ux::ValueModel::ValueRole).toString() == "1150", "Read observes retained Config and following successful Command");
    REQUIRE(provider.selectBatch(4) &&
            member(*chosen->values(), QStringLiteral("Gain")).data(ux::ValueModel::ValueRole).toString() == "2.5", "Refused Write made no partial Config change");
    // Preserve final results through a genuine transport retirement and new admission.
    connection.disconnect();
    REQUIRE(!provider.connected() && chosen->values()->rowCount() == 0 && chosen->responses()->rowCount() == 0 &&
            facts(1).value("executed").toBool(), "Disconnect clears values but preserves confirmed execution facts");
    REQUIRE(rows->index(1, 0).data(roles.key("historical", -1)).toBool(), "Old result is explicitly historical");
    REQUIRE(connection.connectTcpReference(host, port) &&
            await([&] { return connection.ready() && provider.connected(); }), "Explicit reconnect completes");
    REQUIRE(connection.workbench()->session() > session && completions == 3 &&
            chosen->values()->rowCount() == 0 && chosen->responses()->rowCount() == 0, "New session does not replay Batch or restore stale values");
    provider.setAllowMutations(false);
    REQUIRE(readConfig() && member(*provider.values(), QStringLiteral("Gain")).data(ux::ValueModel::ValueRole).toString() == "2.5", "Explicit readback after reconnect observes actual device");
    // By name or path (BA-1): reads go in from what is typed, every line of a
    // paste or none.
    REQUIRE(provider.clearBatch() && provider.batchCount() == 0, "Batch emptied before adding by path");
    const auto power = provider.checkBatchPath(QStringLiteral("Power"));
    // Config is named twice on the emulator (device/Config, demo/adc/Config),
    // so it is given by its path; Power, named once, by its name.
    const auto config = provider.checkBatchPath(QStringLiteral("device/Config"));
    REQUIRE(power.value(QStringLiteral("status")) == QStringLiteral("adds") &&
            config.value(QStringLiteral("status")) == QStringLiteral("adds"), "A Field's name or path resolves to its read");
    const auto off = provider.checkBatchPath(QStringLiteral("SetEnabled"));
    REQUIRE(off.value(QStringLiteral("status")) == QStringLiteral("permission") &&
                off.value(QStringLiteral("message")) == QStringLiteral("Changes are off. Allow changes to add a Command or a Service."),
            "With changes off a Command is refused at once, before its values");
    const QStringList byPath{power.value(QStringLiteral("path")).toString(), config.value(QStringLiteral("path")).toString()};
    REQUIRE(provider.addBatchPaths({byPath[0], QStringLiteral("nope/Missing")}).value(QStringLiteral("status")) ==
                QStringLiteral("refused") && provider.batchCount() == 0, "A paste with a missing path adds nothing");
    const auto added = provider.addBatchPaths(byPath);
    REQUIRE(added.value(QStringLiteral("status")) == QStringLiteral("ok") && added.value(QStringLiteral("added")).toInt() == 2 &&
            provider.batchCount() == 2 && completions == 3, "Both paths added at once, nothing sent");
    REQUIRE(provider.executeBatch() && await([&] { return completions == 4 && !provider.batchPending(); }),
            "The Batch built by path runs");
    REQUIRE(facts(0).value("succeeded").toBool() && facts(1).value("succeeded").toBool() && hasValue(0) && hasValue(1),
            "Each read added by path has its value");
    REQUIRE(provider.selectBatch(1) &&
            member(*chosen->values(), QStringLiteral("Gain")).data(ux::ValueModel::ValueRole).toString() == "2.5",
            "The Struct read by path shows the device's Config");
    // A Command and a Service added by name at their initial values, and
    // their values set on the items (BA-4b); values typed after a path in the
    // item's own form are taken too (WL-10b).
    provider.setAllowMutations(true);
    const auto enabled = provider.checkBatchPath(QStringLiteral("SetEnabled"));
    REQUIRE(enabled.value(QStringLiteral("status")) == QStringLiteral("adds") &&
                enabled.value(QStringLiteral("message")).toString().contains(QStringLiteral("with enabled false")),
            "A Command that takes a value is added at its initial value, said on the line");
    REQUIRE(provider.checkBatchPath(QStringLiteral("control/SetEnabled enabled=false")).value(QStringLiteral("status")) ==
                    QStringLiteral("adds") &&
                provider.checkBatchPath(QStringLiteral("control/SetEnabled enabled=false"))
                    .value(QStringLiteral("message")).toString().contains(QStringLiteral("with enabled false")),
            "A value typed after the path in the item's own form is taken (WL-10b)");
    REQUIRE(provider.checkBatchPath(QStringLiteral("control/SetEnabled gain=1")).value(QStringLiteral("status")) ==
                QStringLiteral("error"),
            "A value the Command does not take is refused in words");
    REQUIRE(provider.clearBatch() && add("SetEnabled") && add("Power") && add("Scale") && put("value", "2.5") &&
                put("factor", "3") && add("device/Config") && provider.batchCount() == 4 && completions == 4,
            "A Command and a Service added, their values set on the items, nothing sent");
    REQUIRE(provider.selectBatch(0) && chosen->line().contains(QStringLiteral("false")) && provider.selectBatch(2) &&
                chosen->line() == QStringLiteral("value=2.5 factor=3"),
            "Each item's line shows its values");
    provider.setAllowMutations(false);
    REQUIRE(!provider.executeBatch() && completions == 4, "The typed Command still needs changes allowed to run");
    provider.setAllowMutations(true);
    REQUIRE(provider.executeBatch() && await([&] { return completions == 5 && !provider.batchPending(); }),
            "The typed Batch runs");
    REQUIRE(facts(0).value("executed").toBool() && facts(1).value("succeeded").toBool() &&
                facts(2).value("succeeded").toBool() && facts(3).value("succeeded").toBool(),
            "Each typed step succeeded");
    REQUIRE(provider.selectBatch(1) && chosen->values()->index(0, 0).data(ux::ValueModel::ValueRole).toString() == "0",
            "The typed false reached the device: power reads 0");
    REQUIRE(provider.selectBatch(2) &&
                member(*chosen->responses(), QStringLiteral("result")).data(ux::ValueModel::ValueRole).toString() == "7.5",
            "The typed 2.5 and 3 reached the Service");
    provider.setAllowMutations(false);
    if (auto* toggle = item(window.contentItem(), QStringLiteral("batchToggle"))) toggle->setProperty("checked", true);
    QCoreApplication::processEvents();
    QTextStream(stdout) << "Batch passed: " << checks << " checks; mode=mixed" << Qt::endl;
    return true;
#undef REQUIRE
}
