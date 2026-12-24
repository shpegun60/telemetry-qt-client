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
            put("SamplePeriodMs", "100"), "Out-of-range Write set on its item");
    REQUIRE(add("SetEnabled") && put("enabled", "true"), "Following Command added");
    REQUIRE(add("Scale") && put("value", "3.4028234663852886e38") && put("factor", "2"), "Endpoint-refused Service set on its item");
    REQUIRE(add("Power") && add("device/Config"), "Following scalar and Struct reads added");
    // A value outside the range its device declares refuses the whole run
    // before anything is sent, naming the item (VL-3b X1, the owner's answer
    // of 12 December 2026): nothing executes, nothing is half done.
    REQUIRE(!provider.executeBatch() && !provider.batchPending() && completions == 2 &&
                provider.batchStatus().contains(QStringLiteral("Nothing was sent: item 1, device/Config.Gain = 11.")),
            "An out-of-range item refuses the whole Batch before sending");
    REQUIRE(provider.selectBatch(0) && put("Gain", "2.5"), "The item's Gain brought into its range");
    REQUIRE(provider.executeBatch() && await([&] { return completions == 3 && !provider.batchPending(); }), "Second Batch completes once");
    REQUIRE(facts(0).value("succeeded").toBool() && facts(1).value("executed").toBool() &&
            !facts(2).value("succeeded").toBool() && facts(3).value("succeeded").toBool() &&
            facts(4).value("succeeded").toBool(), "Endpoint refusal does not skip following steps");
    REQUIRE(provider.selectBatch(3) && chosen->values()->index(0, 0).data(ux::ValueModel::ValueRole).toString() == "1150", "Read observes the written Config and following successful Command");
    REQUIRE(provider.selectBatch(4) &&
            member(*chosen->values(), QStringLiteral("Gain")).data(ux::ValueModel::ValueRole).toString() == "2.5", "The in-range Write is what Config holds");
    // Preserve final results through a genuine transport retirement and new admission.
    const auto readsBefore = reads;
    connection.disconnect();
    // The picked item keeps what its run brought, marked as old (telemetry-ux
    // DE-5), before and after a new connection.
    const auto asLastRead = [&] {
        return chosen->historical() && chosen->values()->property("stale").toBool() && !chosen->canEdit() &&
               member(*chosen->values(), QStringLiteral("Gain")).data(ux::ValueModel::ValueRole).toString() == "2.5" &&
               chosen->responses()->rowCount() == 0;
    };
    REQUIRE(!provider.connected() && asLastRead() && facts(1).value("executed").toBool(),
            "Disconnect keeps the item's value as last read, and confirmed execution facts");
    REQUIRE(rows->index(1, 0).data(roles.key("historical", -1)).toBool(), "Old result is explicitly historical");
    REQUIRE(connection.connectTcpReference(host, port) &&
            await([&] { return connection.ready() && provider.connected(); }), "Explicit reconnect completes");
    REQUIRE(connection.workbench()->session() > session && completions == 3 && asLastRead(),
            "New session does not replay Batch, and an old value stays marked old");
    REQUIRE(await([&] { return reads == readsBefore + 1 && !provider.busy(); }), "The Config picked in Details is read once by itself");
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
    // DT-1's fold memory in the Batch pane: what the user folds in one item's
    // values stays folded when another item is shown and this one comes
    // back, and the other item keeps its own folds. Two reads of the same
    // Config, so the rows match and only the item tells them apart.
    {
        const auto configPath = config.value(QStringLiteral("path")).toString();
        REQUIRE(provider.clearBatch() && provider.addBatchPaths({configPath}).value(QStringLiteral("added")).toInt() == 1 &&
                    provider.addBatchPaths({configPath}).value(QStringLiteral("added")).toInt() == 1 &&
                    provider.executeBatch() && await([&] { return completions == 6 && !provider.batchPending(); }),
                "Two reads of Config run");
        auto* toggle = item(window.contentItem(), QStringLiteral("batchToggle"));
        const bool wasShown = toggle && toggle->property("checked").toBool();
        if (toggle) toggle->setProperty("checked", true);
        auto* pane = item(window.contentItem(), QStringLiteral("batchItemPane"));
        REQUIRE(pane, "The Batch pane shows its item");
        const auto tree = [&] { return item(pane, QStringLiteral("valueTree")); };
        const auto rootOpen = [&](bool open) {
            return await([&] {
                auto* view = tree();
                if (!view || !view->isVisible() || view->property("rows").toInt() < 1) return false;
                bool expanded = false;
                QMetaObject::invokeMethod(view, "isExpanded", Q_RETURN_ARG(bool, expanded), Q_ARG(int, 0));
                return expanded == open && view->property("rows").toInt() == (open ? 4 : 1);
            });
        };
        REQUIRE(provider.selectBatch(0) && rootOpen(true), "Item 1 shows Config open, the default");
        REQUIRE(QMetaObject::invokeMethod(tree(), "collapse", Q_ARG(int, 0)) && rootOpen(false), "Config folded in item 1");
        REQUIRE(provider.selectBatch(1) && rootOpen(true), "Item 2 keeps its own folds: Config open");
        REQUIRE(provider.selectBatch(0) && rootOpen(false), "Back on item 1, Config is still folded");
        REQUIRE(provider.moveBatch(0, 1) && provider.selectBatch(1) && rootOpen(false) && provider.selectBatch(0) &&
                    rootOpen(true),
                "The folds follow the item when it moves, not its place in the list");
        if (toggle) toggle->setProperty("checked", wasShown);
    }
    // BA-5: a Batch longer than one transfer. The emulator takes 32 items and
    // 4,096 request and reply bytes in one transfer, so 70 reads run as the
    // transfers 1-32, 33-64 and 65-70, one after another, each with its own
    // reply time, and the run ends once.
    const auto shots = qEnvironmentVariable("TELEMETRY_BATCH_SHOTS");
    const auto shoot = [&](const char* name) {
        if (shots.isEmpty()) return;
        if (auto* toggle = item(window.contentItem(), QStringLiteral("batchToggle"))) toggle->setProperty("checked", true);
        QDir().mkpath(shots);
        QElapsedTimer settle; settle.start();
        while (settle.elapsed() < 500) { QCoreApplication::processEvents(); QThread::msleep(5); }
        window.grabWindow().save(QDir(shots).filePath(QString::fromLatin1(name) + QStringLiteral(".png")));
    };
    const auto role = [&](int row, const char* name) { return rows->index(row, 0).data(roles.key(name, -1)); };
    const auto transfer = [&](int at) { return provider.batchTransfers().value(at).toMap(); };
    const auto powerPath = power.value(QStringLiteral("path")).toString();
    // One paste reads a Field once; a recipe may read it again, item by item.
    const auto addReads = [&](int count) {
        int added = 0;
        for (int at = 0; at < count; ++at)
            added += provider.addBatchPaths({powerPath}).value(QStringLiteral("added")).toInt();
        return added;
    };
    REQUIRE(provider.clearBatch() && addReads(70) == 70,
            "Seventy reads added at once");
    REQUIRE(provider.batchTransfers().size() == 3 && transfer(0).value("last").toInt() == 32 &&
                transfer(1).value("first").toInt() == 33 && transfer(2).value("last").toInt() == 70 &&
                transfer(0).value("state").toString() == QStringLiteral("draft"),
            "The device's limits split them into transfers of 32, 32 and 6");
    REQUIRE(provider.executeBatch() && await([&] { return completions == 7 && !provider.batchPending(); }),
            "Seventy items run as three transfers, one completion");
    bool allRead = true;
    for (int at = 0; at < 70; ++at)
        allRead = allRead && facts(at).value("succeeded").toBool() && hasValue(at);
    REQUIRE(allRead && transfer(0).value("state").toString() == QStringLiteral("done") &&
                transfer(2).value("state").toString() == QStringLiteral("done") &&
                transfer(1).value("at").toString().size() == 12 && !provider.batchAttention() &&
                provider.batchStatus().contains(QStringLiteral(" in 3 transfers over ")) &&
                provider.batchStatus().contains(QStringLiteral(" · 70 of 70 done")),
            "Every item read, each transfer done with its time to the ms");
    shoot("batch-70-transfers");
    // An item the device refuses in transfer 2 (item 40) stops the run before
    // transfer 3, whose items - a Command among them - are not sent;
    // "Execute again from item 40" goes on from the refused item in transfers made
    // afresh. A Service whose result overflows: a written value outside its
    // declared range never leaves the client since VL-3b, so the device's own
    // refusal is the one a range cannot say.
    REQUIRE(provider.clearBatch() && addReads(39) == 39,
            "Thirty-nine reads before the refused item");
    REQUIRE(add("Scale") && put("value", "3.4028234663852886e38") && put("factor", "2"),
            "Item 40, a Service the device refuses");
    REQUIRE(addReads(25) == 25 &&
                add("SetEnabled") && put("enabled", "true") &&
                addReads(4) == 4 &&
                provider.batchCount() == 70,
            "Item 66, a Command in transfer 3");
    REQUIRE(provider.executeBatch() && await([&] { return completions == 8 && !provider.batchPending(); }),
            "The run stops once, after transfer 2");
    REQUIRE(role(39, "failed").toBool() && facts(40).value("succeeded").toBool() && role(64, "notSent").toBool() &&
                role(65, "notSent").toBool() && facts(65).isEmpty() && provider.batchAttention() &&
                transfer(1).value("state").toString() == QStringLiteral("stopped") &&
                transfer(2).value("state").toString() == QStringLiteral("notSent") && provider.batchResumeFrom() == 40 &&
                await([&] { return provider.batchSelection() == 39; }),
            "Item 40 refused, the rest of transfer 2 ran, transfer 3 not sent, the refused item current");
    REQUIRE(provider.batchStatus().startsWith(QStringLiteral("Item 40, control/Scale, was refused: ")) &&
                provider.batchStatus().endsWith(
                    QStringLiteral(". The run stopped after transfer 2 of 3; items 65-70 were not sent.")),
            "The status line says what was refused, where the run stopped and what was not sent");
    shoot("batch-refusal-transfer-2");
    REQUIRE(provider.selectBatch(39) && put("value", "2"), "Item 40 set to a request the device takes");
    REQUIRE(provider.executeBatchFrom(provider.batchResumeFrom() - 1) &&
                await([&] { return completions == 9 && !provider.batchPending(); }),
            "Execute again from item 40 runs items 40-70");
    REQUIRE(facts(39).value("succeeded").toBool() && facts(65).value("executed").toBool() && facts(0).value("succeeded").toBool() &&
                provider.batchTransfers().size() == 3 && transfer(1).value("last").toInt() == 39 &&
                transfer(2).value("first").toInt() == 40 && transfer(2).value("state").toString() == QStringLiteral("done") &&
                provider.batchResumeFrom() == 0 && provider.batchStatus().contains(QStringLiteral(" in 1 transfer over ")) &&
                provider.batchStatus().contains(QStringLiteral(" · 70 of 70 done")),
            "Items 40-70 ran in one fresh transfer, the items before kept");
    shoot("batch-executed-from-40");
    provider.setAllowMutations(false);
    if (auto* toggle = item(window.contentItem(), QStringLiteral("batchToggle"))) toggle->setProperty("checked", true);
    QCoreApplication::processEvents();
    QTextStream(stdout) << "Batch passed: " << checks << " checks; mode=mixed" << Qt::endl;
    return true;
#undef REQUIRE
}
