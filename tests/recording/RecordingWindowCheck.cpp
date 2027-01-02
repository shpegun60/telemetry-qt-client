// Main.qml project gate, native Watch buttons and pre-close recording drain. MIT.
#include "RecordingWindowCheck.hpp"
#include "App.hpp"
#include "DemoDevice.hpp"
#include "DeviceServer.hpp"
#include "FailingDisk.hpp"
#include "KeptAnswer.hpp"
#include "device/HeldLink.hpp"
#include <Telemetry/UX/DynamicModels.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QLocale>
#include <QtCore/QScopeGuard>
#include <QtCore/QThread>
#include <QtCore/QUuid>
#include <QtGui/QFontMetricsF>
#include <QtGui/QImage>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>
#include <QtTest/QTest>
#include <algorithm>
#include <cstdio>
#include <functional>

namespace {
namespace ux = telemetry::ux;
bool await(const std::function<bool()>& ready)
{
    QElapsedTimer clock; clock.start();
    while (!ready() && clock.elapsed() < 15000) {
        QCoreApplication::processEvents();
        QThread::msleep(1);
    }
    return ready();
}
QVariant call(QObject* object, const char* method, const QVariant& first = {}, const QVariant& second = {})
{
    QVariant result;
    if (second.isValid()) QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result),
        Q_ARG(QVariant, first), Q_ARG(QVariant, second));
    else if (first.isValid()) QMetaObject::invokeMethod(object, method,
        Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, first));
    else QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result));
    return result;
}
QVariant expression(QObject* object, const QString& text)
{
    QQmlExpression code(qmlContext(object), object, text);
    return code.evaluate();
}
QQuickItem* item(QQuickItem* parent, const QString& name, const QString& text = {})
{
    if (!parent || !parent->isVisible()) return nullptr;
    if (parent->objectName() == name && (text.isEmpty() || parent->property("text").toString() == text)) return parent;
    for (auto* child : parent->childItems())
        if (auto* found = item(child, name, text)) return found;
    return nullptr;
}
QQuickItem* popupButton(QObject* popup, const QString& text)
{
    auto* content = popup ? popup->property("contentItem").value<QQuickItem*>() : nullptr;
    if (!content || !content->parentItem()) return nullptr;
    const std::function<QQuickItem*(QQuickItem*)> find = [&](QQuickItem* parent) -> QQuickItem* {
        if (parent->isVisible() && parent->property("text").toString().remove(QLatin1Char('&')) == text &&
            parent->property("enabled").toBool() && parent->width() > 0 && parent->height() > 0) return parent;
        for (auto* child : parent->childItems()) if (auto* found = find(child)) return found;
        return nullptr;
    };
    return find(content->parentItem());
}
bool click(QQuickItem* target)
{
    if (!target || !target->window() || !target->isVisible() || !target->isEnabled() ||
        target->width() <= 0 || target->height() <= 0) return false;
    QList<QQuickItem*> parents;
    for (auto* parent = target; parent; parent = parent->parentItem()) parents.prepend(parent);
    for (auto* parent : parents) parent->ensurePolished();
    auto* window = target->window();
    window->requestActivate();
    if (!QTest::qWaitForWindowActive(window)) return false;
    const auto scene = target->mapToScene({target->width() / 2, target->height() / 2});
    if (scene.x() < 0 || scene.y() < 0 || scene.x() >= window->width() || scene.y() >= window->height()) return false;
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, scene.toPoint());
    return true;
}
QModelIndex endpoint(QAbstractItemModel* model, const QString& name, const QModelIndex& parent = {})
{
    for (int row = 0; row != model->rowCount(parent); ++row) {
        const auto index = model->index(row, 0, parent);
        if (index.data(ux::EndpointModel::IsEndpointRole).toBool() && index.data(ux::EndpointModel::NameRole) == name) return index;
        if (const auto found = endpoint(model, name, index); found.isValid()) return found;
    }
    return {};
}
bool closedRuns(const QString& path, int wanted)
{
    const auto name = QUuid::createUuid().toString();
    bool good = false;
    {
        auto db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
        db.setDatabaseName(path);
        if (db.open()) {
            QSqlQuery query(db);
            good = query.exec(QStringLiteral("SELECT count(*) FROM runs WHERE state='closed'")) && query.next() && query.value(0).toInt() == wanted;
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(name);
    return good;
}
} // namespace

bool runRecordingWindowCheck(telemetry_client::App& app, QQuickWindow& window,
    const QString& artifactRoot, const QString& screenshot)
{
    unsigned checks = 0;
    const auto check = [&](bool good, const char* text) {
        std::printf("Recording UI %s %u: %s\n", good ? "PASS" : "FAIL", ++checks, text);
        std::fflush(stdout);
        return good;
    };
#define REQUIRE(condition, text) do { if (!check(bool(condition), text)) return false; } while (false)
    auto* root = app.root();
    auto& provider = app.device();
    auto& recording = app.watchRecording();
    REQUIRE(FailingDisk::install(), "a disk that can be full");
    auto& history = app.recordedTraces();
    // This check holds the order of polled reads against the recording's
    // metadata: the device's pushes (SUB-1) are off here.
    provider.setWatchPushAllowed(false);
    REQUIRE(root && !app.project().active() && !app.connection().ready() && !recording.busy(),
        "fresh native window has no implicit project or recording");
    demo::DemoDevice peer;
    demo::DemoDevice::Options options;
    options.paused = true;
    options.deviceId = QStringLiteral("RECORDING-WINDOW-CHECK");
    REQUIRE(peer.start(options) && app.connection().connectTcpReference(QStringLiteral("127.0.0.1"), peer.port()) &&
        await([&] { return app.connection().ready() && provider.connected() && !app.connection().busy() &&
            app.deviceFiles().available() && !app.deviceFiles().loading() &&
            app.connection().identityState() == telemetry::integration::qt::ConnectionSession::IdentityState::Known; }),
        "one real localhost peer completes admission, identity and ordinary device-file discovery");
    for (const auto& name : {QStringLiteral("Voltage"), QStringLiteral("Counter")}) {
        const auto field = endpoint(provider.endpoints(), name);
        REQUIRE(field.isValid() && provider.addWatchMany({QVariant::fromValue(field)}).value("added").toInt() == 1,
            "a real scalar is chosen without sending a read");
    }
    provider.setWatchIntervalMs(10);
    REQUIRE(call(root, "showPanelByName", QStringLiteral("watch")).toBool() &&
        await([&] { return item(window.contentItem(), QStringLiteral("startWatchButton")); }),
        "the real Watchlist is visible with its shared Start button");
    const auto watched = provider.watchCount();
    const auto requests = peer.requests();
    auto* required = root->findChild<QObject*>(QStringLiteral("projectRequiredDialog"));
    REQUIRE(click(item(window.contentItem(), QStringLiteral("startWatchButton"))) && required &&
        await([&] { return required->property("opened").toBool(); }),
        "native Watch Start requests a project before starting recording");
    auto* requiredText = root->findChild<QObject*>(QStringLiteral("projectRequiredText"));
    REQUIRE(requiredText && requiredText->property("text").toString() ==
        QStringLiteral("Polling records its values into a project. Open or create one, and polling starts."),
        "the question says polling waits for the project");
    REQUIRE(!recording.busy() && !provider.watchActive() && peer.requests() == requests && !app.project().active(),
        "the project decision sends zero TCP requests and creates no implicit project");
    REQUIRE(click(popupButton(required, QStringLiteral("Cancel"))) &&
        await([&] { return !required->property("visible").toBool(); }),
        "actual Cancel closes the project decision");
    REQUIRE(peer.requests() == requests && !recording.busy() && provider.watchCount() == watched &&
        expression(root, QStringLiteral("afterProjectOpened === null")).toBool(),
        "Cancel clears the pending continuation without changing chosen Fields or sending requests");

    bool startingHadNoReads = false, pendingAfterReady = true, finishedOnlyAfterDrain = true, previouslyPending = false;
    int startedRequests = 0, completions = 0, finishes = 0;
    QObject callbacks;
    QObject::connect(&recording, &telemetry_client::WatchRecording::changed, &callbacks, [&] {
        if (recording.starting() && !provider.watchActive() && peer.requests() == requests) startingHadNoReads = true;
    });
    QObject::connect(&provider, &ux::DynamicConfiguratorProvider::stateChanged, &callbacks, [&] {
        const bool pending = provider.watchPending();
        const bool accepted = pending && !previouslyPending;
        previouslyPending = pending;
        if (!accepted) return;
        ++startedRequests;
        pendingAfterReady = pendingAfterReady && recording.busy() &&
            recording.progress().state == telemetry_client::RecordingStore::State::Recording;
    });
    QObject::connect(&provider, &ux::DynamicConfiguratorProvider::watchCompleted, &callbacks,
        [&](const ux::WatchFrame&) { ++completions; });
    QObject::connect(&recording, &telemetry_client::WatchRecording::finished, &callbacks, [&](const QString&) {
        ++finishes;
        finishedOnlyAfterDrain = finishedOnlyAfterDrain && !provider.watchPending() && !provider.watchActive() &&
            (recording.progress().accepted == recording.progress().committed || FailingDisk::code != 0);
    });
    REQUIRE(click(item(window.contentItem(), QStringLiteral("startWatchButton"))) &&
        await([&] { return required->property("opened").toBool(); }), "a second explicit Start asks again");
    // The folder chooser calls activateProject after it closes this question.
    // Drive that actual QML entry without opening a platform-native file picker.
    QMetaObject::invokeMethod(required, "close");
    const auto project = QDir(artifactRoot).filePath(QStringLiteral("Recorded project"));
    const bool activatedProject = !QFileInfo::exists(project) &&
        call(root, "activateProject", project + QStringLiteral("/Recorded project.tproj"), true).toBool();
    const bool resumed = activatedProject && await([&] {
        return app.project().active() && !root->property("projectChanging").toBool() && recording.busy() && provider.watchActive();
    });
    if (!resumed) std::printf("Recording UI project diagnostic: activated=%d active=%d changing=%d fields=%d watch=%d recording=%d state=%d error=%s projectError=%s continuationNull=%d\n",
        activatedProject, app.project().active(), root->property("projectChanging").toBool(), provider.watchCount(),
        provider.watchActive(), recording.busy(), int(recording.progress().state), qPrintable(recording.error()),
        qPrintable(app.project().error()), expression(root, QStringLiteral("afterProjectOpened === null")).toBool());
    REQUIRE(resumed,
        "New project resumes the explicit Start only after project storage and recording metadata are ready");
    REQUIRE(provider.watchCount() == watched && app.project().rootPath() == QFileInfo(project).canonicalFilePath() &&
        startingHadNoReads && startedRequests > 0 && pendingAfterReady,
        "New project preserves the chosen Watchlist and no accepted read precedes committed recording metadata");
    REQUIRE(await([&] { return history.hasDatabase() && history.writing() && history.run().value(QStringLiteral("recording")).toBool(); }),
        "the Trend opens the run being written, and follows it");
    REQUIRE(await([&] { return completions > 0; }) && click(item(window.contentItem(), QStringLiteral("startWatchButton"), QStringLiteral("Stop"))) &&
        await([&] { return !recording.busy() && !provider.watchActive() && !provider.watchPending(); }),
        "actual Stop halts new polling, drains the accepted request and flushes the worker");
    REQUIRE(finishes == 1 && finishedOnlyAfterDrain && recording.progress().committed > 0 &&
        recording.progress().committed == recording.progress().accepted && !recording.hasUnsavedTerminal(),
        "recording publishes Finished only after all accepted results are saved");
    const auto database = recording.databasePath();
    REQUIRE(database.startsWith(app.project().deviceFilesRoot() + QLatin1Char('/')) && QFileInfo::exists(database) && closedRuns(database, 1),
        "real SQLite history is retained under the active project and its first run is closed");
    history.refresh();
    REQUIRE(await([&] { return history.hasDatabase() && !history.busy() && !history.writing() && history.values().size() == watched &&
                               !history.run().value(QStringLiteral("recording")).toBool(); }),
        "the actual app reads its committed recording through the independent history worker; the run is no longer written");
    REQUIRE(expression(root, QStringLiteral("workspaceViews.show('trend')")).toBool() &&
        await([&] { return item(window.contentItem(), QStringLiteral("trendPlot")) != nullptr; }),
        "the Trend dock presents the run on the Plot's component");
    const auto queriesAt = peer.requests();
    const auto path = history.values().first().toMap().value(QStringLiteral("path")).toString();
    REQUIRE(history.add(path).isEmpty() && await([&] { return !history.busy() && !history.loading() && history.watchTraces().count(path) > 0; }),
        "+ Value reads the recorded value's readings from the file");
    const auto* readings = history.watchTraces().readings(path);
    REQUIRE(readings && readings->front().ns >= history.watchTraces().anchor().monotonicNs && peer.requests() == queriesAt,
        "its readings are on the run's own clock, and reading them asks nothing of the device");
    REQUIRE(call(root, "saveProject").toBool(), "Save project includes the Trend's run and values");
    const auto recordedView = app.project().state().value(QStringLiteral("recordingView")).toMap();
    REQUIRE(recordedView.value(QStringLiteral("database")).toString() == app.project().relativePath(database) &&
        recordedView.value(QStringLiteral("session")).metaType().id() == QMetaType::QString &&
        !recordedView.value(QStringLiteral("runId")).toString().isEmpty() &&
        recordedView.value(QStringLiteral("plotted")).toStringList() == QStringList{path},
        "project metadata keeps a relative history path, the run and session, and the values plotted");
    REQUIRE(history.restore({}) && !history.hasDatabase(), "clearing a presentation does not remove the recording file");
    call(root, "restoreProject", false, false);
    REQUIRE(await([&] { return history.hasDatabase() && !history.busy() && !history.loading() &&
                               history.watchTraces().plotted() == QStringList{path} && history.watchTraces().count(path) > 0; }) &&
        !history.writing() && peer.requests() == queriesAt,
        "restoring the saved Trend reads the recording again, and does not poll the device");
    call(root, "openLocalFile", database);
    REQUIRE(await([&] { return history.hasDatabase() && !history.busy() && history.watchTraces().count(path) > 0; }) &&
        peer.requests() == queriesAt && app.openFiles().rowOf(database) < 0,
        "opening the project SQLite file reveals history without creating a binary editor or device request");
    if (!screenshot.isEmpty()) REQUIRE(window.grabWindow().save(screenshot), "native recorded-workspace screenshot is retained");

    // Clear recordings, as File > Clear recordings triggers it: it asks first,
    // saying what goes and how much; Cancel keeps every file.
    auto* clearAction = root->findChild<QObject*>(QStringLiteral("commandClearRecordings"));
    auto* clearDialog = root->findChild<QObject*>(QStringLiteral("clearRecordingsDialog"));
    auto* clearText = root->findChild<QObject*>(QStringLiteral("clearRecordingsText"));
    const auto clearSays = [&] { return clearText ? clearText->property("text").toString() : QString(); };
    const auto askClear = [&] {
        return clearAction && QMetaObject::invokeMethod(clearAction, "trigger") &&
            await([&] { return clearDialog->property("opened").toBool(); });
    };
    REQUIRE(clearAction && clearDialog && clearText && clearAction->property("enabled").toBool(),
        "Clear recordings is offered while a project is open");
    REQUIRE(askClear() && clearSays().startsWith(QStringLiteral("Deletes 1 run in 1 recording file, ")) &&
        clearSays().endsWith(QStringLiteral(" on disk.")) && popupButton(clearDialog, QStringLiteral("Clear recordings")),
        "the question says what goes and how much: runs, files and their size on disk");
    REQUIRE(click(popupButton(clearDialog, QStringLiteral("Cancel"))) &&
        await([&] { return !clearDialog->property("visible").toBool(); }) && QFileInfo::exists(database) && history.hasDatabase(),
        "Cancel keeps the recording and Trend's view of it");
    REQUIRE(askClear() && click(popupButton(clearDialog, QStringLiteral("Clear recordings"))) &&
        await([&] { return clearSays().startsWith(QStringLiteral("Cleared 1 run (")); }) &&
        clearDialog->property("visible").toBool() && popupButton(clearDialog, QStringLiteral("Close")),
        "the destructive button clears and the dialog stays to say what was cleared");
    REQUIRE(await([&] { return app.eventLog().newest() == clearSays(); }) &&
        app.eventLog().index(0).data(telemetry::ux::LogModel::SourceRole).toString() == QStringLiteral("History"),
        "and the Log keeps the same words");
    REQUIRE(!QFileInfo::exists(database) && !QFileInfo::exists(database + QStringLiteral("-wal")) &&
        !QFileInfo::exists(database + QStringLiteral("-shm")) && !QFileInfo::exists(database + QStringLiteral(".lock")),
        "the database, its sidecars and its lock are gone");
    REQUIRE(!history.hasDatabase() && history.runs().isEmpty() && app.historyReader().statistics().open == 0 &&
        recording.databasePath().isEmpty(),
        "Trend's earlier runs are empty; no connection, and no counter of the removed run, is left");
    REQUIRE(click(popupButton(clearDialog, QStringLiteral("Close"))) &&
        await([&] { return !clearDialog->property("visible").toBool(); }), "Close dismisses the result");

    // Start while the device's name is still on its way: nothing is recorded, and nothing says that something is.
    const int finishedSoFar = finishes;
    HeldLink slow;
    QObject held;
    QObject::connect(&app.connection(), &telemetry::integration::qt::ConnectionSession::stateChanged, &held, [&] { if (app.connection().ready()) slow.hold(); });
    app.connection().disconnect();
    REQUIRE(await([&] { return !app.connection().ready() && !app.connection().busy(); }) && slow.listen(peer.port()) &&
        app.connection().connectTcpReference(QStringLiteral("127.0.0.1"), slow.port()) && await([&] { return app.connection().ready() && provider.connected(); }) &&
        app.connection().identityState() == telemetry::integration::qt::ConnectionSession::IdentityState::Reading, "a device is connected that has not said its name yet");
    (void)call(root, "startRecordedWatch", true);
    auto* waitingTag = root->findChild<QObject*>(QStringLiteral("historyRecordingProgress"));
    const auto waitingSays = waitingTag ? waitingTag->property("text").toString() + QStringLiteral(" / ") + waitingTag->property("detail").toString() : QString();
    const auto projectSays = expression(root, QStringLiteral("projectOccupied()")).toString();
    const auto clearSaysNow = app.projectRecordings().survey().value(QStringLiteral("refusal")).toString();
    std::printf("Recording UI while the name is awaited: %s | %s | %s\n", qPrintable(waitingSays), qPrintable(projectSays), qPrintable(clearSaysNow));
    REQUIRE(recording.busy() && waitingSays == QStringLiteral("Waiting / Waiting for the device to say its name…"), "the Trend's tag says what is waited for, not that it records");
    REQUIRE(projectSays.startsWith(QStringLiteral("Waiting for the device to say its name…")) && !projectSays.contains(QStringLiteral("saved")) &&
        !clearSaysNow.contains(QStringLiteral("in progress")) && !clearSaysNow.isEmpty(), "so do the refusals to change the project and to clear the recordings");
    call(root, "stopRecordedWatch");
    REQUIRE(!recording.busy() && !provider.watchActive(), "Stop ends the waiting");
    QObject::disconnect(&app.connection(), nullptr, &held, nullptr);
    slow.letGo();
    REQUIRE(await([&] { return app.connection().identityState() == telemetry::integration::qt::ConnectionSession::IdentityState::Known && !app.connection().busy(); }) &&
        !recording.busy(), "the name comes, and nothing begins by itself");
    app.connection().disconnect();
    // The device takes one program at a time, and hears of the end through the link.
    REQUIRE(await([&] { return !app.connection().ready() && !app.connection().busy() && !peer.clientConnected(); }) &&
        app.connection().connectTcpReference(QStringLiteral("127.0.0.1"), peer.port()) &&
        await([&] { return app.connection().ready() && provider.connected() && !app.connection().busy() && app.deviceFiles().available() && !app.deviceFiles().loading() &&
            app.connection().identityState() == telemetry::integration::qt::ConnectionSession::IdentityState::Known; }), "the device is connected as before");
    finishes = finishedSoFar;
    REQUIRE(click(item(window.contentItem(), QStringLiteral("startWatchButton"), QStringLiteral("Start"))) &&
        await([&] { return recording.busy() && provider.watchActive(); }),
        "a new run requires another explicit native Start");
    REQUIRE(askClear() && clearSays() == QStringLiteral("Recording is in progress. Stop it first: clearing never stops a recording.") &&
        !popupButton(clearDialog, QStringLiteral("Clear recordings")) && click(popupButton(clearDialog, QStringLiteral("Close"))) &&
        await([&] { return !clearDialog->property("visible").toBool(); }) && recording.busy() && provider.watchActive() &&
        QFileInfo::exists(database),
        "while recording, Clear recordings refuses with the reason and never stops the recording");
    const auto other = QDir(artifactRoot).filePath(QStringLiteral("Forbidden while recording"));
    REQUIRE(!call(root, "activateProject", other + QStringLiteral("/Forbidden while recording.tproj"), true).toBool() && app.project().rootPath() == QFileInfo(project).canonicalFilePath() &&
        !QFileInfo::exists(other), "project change is refused while recording owns accepted work");
    auto* projectError = root->findChild<QObject*>(QStringLiteral("projectErrorDialog"));
    REQUIRE(projectError && await([&] { return projectError->property("opened").toBool(); }) &&
        click(popupButton(projectError, QStringLiteral("OK"))) &&
        await([&] { return !projectError->property("visible").toBool(); }),
        "project refusal is visible and its real OK button dismisses the explanation");
    // The device goes away while it is recorded: Problems and the Trend say that the recording stopped, why, and
    // up to when its values are saved; the next recording takes both back.
    const auto problem = [&] {
        return expression(root, QStringLiteral("problemsModel.has('recording.storage') ? watchRecording.error : ''")).toString();
    };
    auto* tag = root->findChild<QObject*>(QStringLiteral("historyRecordingProgress"));
    const auto tagSays = [&](const char* name) { return tag ? tag->property(name).toString() : QString(); };
    REQUIRE(tag && problem().isEmpty() && tagSays("text") == QStringLiteral("Recording"), "while recording, the Trend's tag says so and Problems holds nothing of it");
    REQUIRE(await([&] { return recording.progress().committed > 0; }), "values are saved");
    options.port = peer.port(); // the same address again: a lost request is settled with the device it was sent to
    peer.stop();
    REQUIRE(await([&] { return !recording.busy() && !app.connection().ready(); }), "the device goes away and the recording ends");
    std::printf("Recording UI says: %s\n", qPrintable(problem()));
    REQUIRE(problem().startsWith(QStringLiteral("Recording stopped: The connection to the device was lost. Saved up to ") +
                                 QLocale().toString(QDate::currentDate(), QStringLiteral("d MMM"))),
        "Problems says that the recording stopped, why, and up to when it is saved");
    const auto row = expression(root, QStringLiteral("problemsModel.text([...Array(problemsModel.count).keys()])")).toString();
    REQUIRE(row.contains(problem()), "in the words its list shows");
    REQUIRE(tagSays("text") == QStringLiteral("Recording stopped") && tagSays("detail").startsWith(problem()) &&
        !tagSays("detail").contains(QStringLiteral("History saved")), "the Trend's tag says the same, not that the history is saved");
    // The foot of the window says what the recording waits for, in one place; the same device is back, and it goes on.
    auto* foot = window.contentItem()->parentItem() ? window.contentItem()->parentItem() : window.contentItem();
    const auto footSays = [&] {
        auto* line = item(foot, QStringLiteral("statusRecordingText"));
        return line ? line->property("text").toString() : QString();
    };
    const auto link = [&](const char* name) { return item(foot, QString::fromLatin1(name)); };
    REQUIRE(await([&] { return footSays() == QStringLiteral("The recording goes on once you connect to the device again."); }) && !link("statusRecordingGoOn") &&
        link("statusRecordingLetGo") && link("statusRecordingLetGo")->property("text").toString() == QStringLiteral("Don't go on") &&
        !link("statusPassing"), "the status line says what makes it go on, and offers to end that");
    REQUIRE(problem().endsWith(QStringLiteral(" It goes on once you connect to the device again.")) &&
        await([&] { return history.run().value(QStringLiteral("detail")).toString().startsWith(QStringLiteral("Goes on once you connect to the device again")); }),
        "Problems and the Trend's list say the same");
    const auto broken = recording.runId();
    const auto savedBefore = recording.committed().toLongLong();
    const auto isBack = [&](auto identity) {
        return peer.start(options) && app.connection().connectTcpReference(QStringLiteral("127.0.0.1"), peer.port()) &&
            await([&] { return app.connection().ready() && provider.connected() && app.connection().identityState() == identity; });
    };
    using Identity = telemetry::integration::qt::ConnectionSession::IdentityState;
    REQUIRE(isBack(Identity::Known) && await([&] { return recording.busy() && provider.watchActive() && recording.committed().toLongLong() > savedBefore; }) &&
        recording.runId() == broken && problem().isEmpty() && footSays().isEmpty() && tagSays("text") == QStringLiteral("Recording"),
        "the same device is back: its recording goes on by itself, and nothing says any more that it stopped");
    REQUIRE(app.eventLog().newest().startsWith(QStringLiteral("The recording goes on: the device is back. Nothing was recorded from ")), "the Log says so, with the time without it");
    REQUIRE(await([&] { return !history.busy() && history.runs().size() == 1 && history.run().value(QStringLiteral("breaks")).toList().size() == 1; }),
        "the Trend has one run, with one break");
    // A device that does not say which one it is: the status line asks, and nothing is recorded before the answer.
    (void)call(root, "stopRecordedWatch");
    REQUIRE(await([&] { return !recording.busy(); }), "stopped by hand");
    app.connection().disconnect();
    REQUIRE(await([&] { return !app.connection().ready() && !app.connection().busy(); }), "and disconnected");
    peer.stop();
    options.withoutId = true;
    REQUIRE(isBack(Identity::Absent) && footSays().isEmpty() && !recording.busy(), "a device without an ID is connected, and nothing is asked");
    (void)call(root, "startRecordedWatch", true);
    REQUIRE(await([&] { return recording.committed().toLongLong() > 3; }), "it is recorded");
    const auto nameless = recording.runId();
    peer.stop();
    REQUIRE(await([&] { return !recording.busy() && !app.connection().ready() && !footSays().isEmpty(); }) && isBack(Identity::Absent) &&
        await([&] { return link("statusRecordingGoOn"); }), "it goes away and one is back");
    std::printf("Recording UI asks: %s [%s] [%s]\n", qPrintable(footSays()), qPrintable(link("statusRecordingGoOn")->property("text").toString()),
        qPrintable(link("statusRecordingLetGo")->property("text").toString()));
    REQUIRE(footSays().startsWith(QStringLiteral("Is this the device that was recorded until ")) &&
        footSays().endsWith(QStringLiteral("? It says no ID.")) &&
        !recording.busy() && !provider.watchActive(), "the status line asks whether it is the same one");
    // All of it is in sight, in a small window too.
    const auto size = window.size();
    const int least = std::max(900, window.minimumWidth()); // the docks that are open may want more than the window alone
    for (const int width : {size.width(), least}) {
        window.resize(width, size.height());
        REQUIRE(await([&] { return window.width() == width; }), "the window has its width");
        QTest::qWait(100);
        auto* line = item(foot, QStringLiteral("statusRecordingText"));
        auto* no = link("statusRecordingLetGo");
        const auto right = no->mapToItem(foot, {no->width(), 0}).x();
        std::printf("Recording UI at %d: the question %s, its last link ends at %.0f\n", width, line->property("truncated").toBool() ? "CUT SHORT" : "whole", right);
        REQUIRE(!line->property("truncated").toBool() && right <= width, "the question is whole and both answers are there");
        if (!screenshot.isEmpty())
            REQUIRE(window.grabWindow().save(QFileInfo(screenshot).absolutePath() + QStringLiteral("/asks-%1.png").arg(width)), "a picture of it");
    }
    window.resize(size);
    REQUIRE(await([&] { return window.size() == size; }) && click(link("statusRecordingGoOn")) && await([&] { return recording.busy() && recording.progress().committed > 0; }) &&
        recording.runId() == nameless && problem().isEmpty() && footSays().isEmpty(), "Yes: its recording goes on");
    // One that says a long name now: where the line is too narrow for all of it, the question is what stays.
    peer.stop();
    options.withoutId = false;
    options.deviceName = QStringLiteral("Feed pump 3, north hall, line B");
    REQUIRE(await([&] { return !recording.busy() && !app.connection().ready(); }) && isBack(Identity::Known) && await([&] { return link("statusRecordingGoOn"); }), "one with a name is back");
    for (const int width : {size.width(), least}) {
        window.resize(width, size.height());
        REQUIRE(await([&] { return window.width() == width; }), "the window has its width");
        QTest::qWait(100);
        auto* line = item(foot, QStringLiteral("statusRecordingText"));
        auto* no = link("statusRecordingLetGo");
        const auto question = footSays().left(footSays().indexOf(u'?') + 1);
        const auto needs = QFontMetricsF(line->property("font").value<QFont>()).horizontalAdvance(question + QStringLiteral(" …"));
        std::printf("Recording UI at %d: \"%s\", %s; the question needs %.0f of %.0f px\n", width, qPrintable(footSays()),
            line->property("truncated").toBool() ? "cut short" : "whole", needs, line->width());
        REQUIRE(footSays().contains(options.deviceName) && !question.contains(options.deviceName) && needs <= line->width() &&
            no->mapToItem(foot, {no->width(), 0}).x() <= width, "the question is in sight, and both answers");
        if (!screenshot.isEmpty())
            REQUIRE(window.grabWindow().save(QFileInfo(screenshot).absolutePath() + QStringLiteral("/asks-name-%1.png").arg(width)), "a picture of it");
    }
    window.resize(size);
    REQUIRE(await([&] { return window.size() == size; }), "the window is as it was");
    // The values are read once, to see whose they are: they are new, nothing of it is recorded, and the question stays.
    const auto question = footSays(), kept = recording.committed();
    const auto asksBefore = peer.requests();
    const bool onlyRecorded = pendingAfterReady; // of every other read
    REQUIRE(click(item(window.contentItem(), QStringLiteral("refreshWatchButton"))) &&
        await([&] { return peer.requests() > asksBefore && !provider.watchActive() && !provider.watchPending(); }) && !recording.busy(), "Read once, while it is asked");
    pendingAfterReady = onlyRecorded;
    REQUIRE(footSays() == question && link("statusRecordingGoOn") && recording.runId() == nameless && recording.committed() == kept && !problem().isEmpty(), "the question stays, and nothing was recorded");
    REQUIRE(app.eventLog().newest() == QStringLiteral("The values are read and not recorded: whether the recording goes on is not decided yet."), "the Log says so");
    REQUIRE(click(link("statusRecordingGoOn")) && await([&] { return recording.committed().toLongLong() > kept.toLongLong(); }) && recording.runId() == nameless, "Yes, after it");
    // The disk is full: the same place says since when nothing is recorded, why, and that it is tried again, and Problems what to do.
    FailingDisk::code = 13;
    REQUIRE(await([&] { return !recording.busy() && footSays().startsWith(QStringLiteral("Not recording since ")); }) &&
        footSays().endsWith(QStringLiteral(": the disk is full. Tried again every 10 s.")) && link("statusRecordingLetGo") && !link("statusRecordingGoOn") &&
        problem().contains(QStringLiteral(" Make room on ")) && tagSays("text") == QStringLiteral("Recording stopped"), "the disk is full, and it is said where one looks");
    std::printf("Recording UI says: %s\nRecording UI says: %s\n", qPrintable(footSays()), qPrintable(problem()));
    for (const int width : {size.width(), least}) {
        window.resize(width, size.height());
        REQUIRE(await([&] { return window.width() == width; }), "the window has its width");
        QTest::qWait(100);
        auto* line = item(foot, QStringLiteral("statusRecordingText"));
        auto* no = link("statusRecordingLetGo");
        // The longest of these sentences has room too.
        const auto longest = footSays().replace(QStringLiteral("the disk is full"), telemetry::ux::RecordingStop::slow().words);
        const auto needs = QFontMetricsF(line->property("font").value<QFont>()).horizontalAdvance(longest);
        const auto right = no->mapToItem(foot, {no->width(), 0}).x();
        std::printf("Recording UI at %d: %s, the link ends at %.0f, and with the longest at %.0f\n", width, line->property("truncated").toBool() ? "CUT SHORT" : "whole", right, right + needs - line->width());
        REQUIRE(!line->property("truncated").toBool() && right + needs - line->width() <= width, "all of it is in sight");
        if (!screenshot.isEmpty())
            REQUIRE(window.grabWindow().save(QFileInfo(screenshot).absolutePath() + QStringLiteral("/disk-%1.png").arg(width)), "a picture of it");
    }
    window.resize(size);
    FailingDisk::code = 0;
    REQUIRE(await([&] { return window.size() == size; }) && await([&] { return recording.busy() && footSays().isEmpty(); }) && recording.runId() == nameless &&
        await([&] { return problem().isEmpty() && tagSays("text") == QStringLiteral("Recording"); }), "it can be written again, and the same run goes on");
    options.withoutId = true;
    peer.stop();
    REQUIRE(await([&] { return !recording.busy() && !app.connection().ready(); }) && isBack(Identity::Absent) && await([&] { return link("statusRecordingGoOn"); }) &&
        click(link("statusRecordingLetGo")) && await([&] { return footSays().isEmpty(); }) && !recording.busy(), "No: nothing goes on, and nothing asks");
    app.connection().disconnect();
    REQUIRE(await([&] { return !app.connection().ready() && !app.connection().busy(); }), "the device is taken off");
    peer.stop();
    options.withoutId = false;
    REQUIRE(isBack(Identity::Known) && await([&] { return !app.connection().busy() && app.deviceFiles().available() && !app.deviceFiles().loading(); }) &&
        !recording.busy() && !provider.watchActive() &&
        click(item(window.contentItem(), QStringLiteral("startWatchButton"), QStringLiteral("Start"))) &&
        await([&] { return recording.busy() && provider.watchActive(); }) && problem().isEmpty() &&
        tagSays("text") == QStringLiteral("Recording"), "Start begins the next run and takes the problem back");
    REQUIRE(await([&] { return provider.watchPending(); }), "a real accepted Watch request is pending before native Close");
    REQUIRE(!window.close() && window.isVisible() && root->property("closingAfterRecording").toBool(),
        "native Close is vetoed while the accepted request and recording still need draining");
    REQUIRE(await([&] { return !window.isVisible(); }) && !recording.busy() && !provider.watchActive() && !provider.watchPending(),
        "the real window hides only after the final terminal result and worker flush complete");
    REQUIRE(finishes == 8 && pendingAfterReady && finishedOnlyAfterDrain && recording.progress().accepted == recording.progress().committed &&
        closedRuns(database, 2), "the runs after Clear recordings are durably closed, alone in a new file, before window teardown");
    const auto stoppedAt = peer.requests();
    QCoreApplication::processEvents();
    REQUIRE(peer.requests() == stoppedAt && !provider.watchActive(), "close does not replay or automatically restart Watch");
    REQUIRE(app.warnings() == 0, "the complete native recording workflow emits no QML warnings");
    std::printf("Recording UI: %u checks\n", checks);
    return true;
#undef REQUIRE
}

// The disk stops a recording in the moment in which an answer comes: that one is kept, and the run goes on by itself. The
// run is well then, and what is kept still has its words: closing the window says what is not in the file, when and why, and
// Discard puts it away while the run goes on, and closes the window, as was asked.
bool runKeptAnswerCheck(telemetry_client::App& app, QQuickWindow& window, const QString& artifactRoot, const QString& screenshot)
{
    unsigned checks = 0;
    const auto check = [&](bool good, const QString& text) {
        std::printf("Kept answer %s %u: %s\n", good ? "PASS" : "FAIL", ++checks, qPrintable(text));
        std::fflush(stdout);
        return good;
    };
#define REQUIRE(condition, text) do { if (!check(bool(condition), text)) return false; } while (false)
    REQUIRE(FailingDisk::install(), QStringLiteral("a disk that can be full"));
    const auto well = qScopeGuard([] { FailingDisk::code = 0; });
    auto* root = app.root();
    auto& provider = app.device();
    auto& recording = app.watchRecording();
    provider.setWatchPushAllowed(false);
    demo::DemoDevice peer;
    demo::DemoDevice::Options options;
    options.paused = true;
    options.deviceId = QStringLiteral("KEPT-ANSWER");
    REQUIRE(root && peer.start(options) && app.connection().connectTcpReference(QStringLiteral("127.0.0.1"), peer.port()) &&
        await([&] { return app.connection().ready() && provider.connected() && !app.connection().busy() &&
            app.deviceFiles().available() && !app.deviceFiles().loading() &&
            app.connection().identityState() == telemetry::integration::qt::ConnectionSession::IdentityState::Known; }), QStringLiteral("a device is connected"));
    REQUIRE(call(root, "activateProject", QDir(artifactRoot).filePath(QStringLiteral("Kept/Kept.tproj")), true).toBool() &&
        await([&] { return app.project().active() && !root->property("projectChanging").toBool(); }), QStringLiteral("a project is open"));
    const auto voltage = endpoint(provider.endpoints(), QStringLiteral("Voltage")), current = endpoint(provider.endpoints(), QStringLiteral("Current"));
    REQUIRE(voltage.isValid() && current.isValid() && provider.addWatchMany({QVariant::fromValue(voltage), QVariant::fromValue(current)}).value("added").toInt() == 2,
        QStringLiteral("two values are watched"));
    // A request for each: while the one's answer is still to be written, the other one is on its way.
    provider.setWatchIndividual(true);
    provider.setWatchIntervalMs(20);
    recording.setRetryMs(300);
    (void)call(root, "startRecordedWatch", true);
    REQUIRE(await([&] { return recording.progress().committed > 0; }), QStringLiteral("they are recorded"));
    const auto run = recording.runId();
    stopWithAnAnswer(provider, recording, await);
    REQUIRE(recording.hasUnsavedTerminal() && !recording.busy(), QStringLiteral("the disk is full, and an answer came in that moment"));
    FailingDisk::code = 0;
    const auto before = recording.committed().toLongLong();
    REQUIRE(await([&] { return recording.busy() && provider.watchActive() && recording.committed().toLongLong() > before; }) && recording.runId() == run &&
        recording.error().isEmpty() && recording.hasUnsavedTerminal(), QStringLiteral("the run goes on by itself, and the answer is still there"));
    auto* asked = root->findChild<QObject*>(QStringLiteral("unsavedRecordingDialog"));
    REQUIRE(asked && !window.close() && window.isVisible() && await([&] { return asked->property("opened").toBool(); }), QStringLiteral("closing the window asks about it"));
    auto* words = asked->findChild<QObject*>(QStringLiteral("unsavedRecordingWords"));
    const auto said = words ? words->property("text").toString() : QString();
    std::printf("The window says: %s: %s\n", qPrintable(asked->property("title").toString()), qPrintable(said));
    if (!screenshot.isEmpty()) {
        QTest::qWait(250);
        REQUIRE(window.grabWindow().save(screenshot), QStringLiteral("the screenshot is saved"));
    }
    REQUIRE(said.contains(QStringLiteral("with 1 reading,")) && said.contains(QStringLiteral("The disk is full.")) && said.contains(QStringLiteral("The recording went on at ")),
        QStringLiteral("what is not in the file, and why, and that the recording has gone on"));
    auto* discard = popupButton(asked, QStringLiteral("Discard and close"));
    REQUIRE(popupButton(asked, QStringLiteral("Copy")) && discard && recording.busy(), QStringLiteral("it can be copied, and put away while the recording goes on"));
    REQUIRE(QMetaObject::invokeMethod(discard, "clicked") && await([&] { return !window.isVisible(); }), QStringLiteral("put away, and the window closes, as was asked"));
    REQUIRE(!recording.hasUnsavedTerminal() && !recording.busy() && recording.error().isEmpty() && recording.progress().accepted == recording.progress().committed &&
        closedRuns(recording.databasePath(), 1), QStringLiteral("with every other answer in the file, in one run"));
    REQUIRE(app.warnings() == 0, QStringLiteral("no QML warnings"));
    std::printf("Kept answer: %u checks\n", checks);
    return true;
#undef REQUIRE
}

// The window is closed while another program holds the recording's file. It does not go dead: it says
// what is being saved, that the file is held and until when it is tried again, and it can be left at
// once. ending: "now", that way out; "lost", the file is not given back in time, which is said before the
// window closes; else it is, and the window closes by itself with every read saved.
bool runCloseWhileSavingCheck(telemetry_client::App& app, QQuickWindow& window, const QString& artifactRoot,
    const QString& screenshot, const QString& ending)
{
    if (ending == QStringLiteral("kept")) return runKeptAnswerCheck(app, window, artifactRoot, screenshot);
    const bool now = ending == QStringLiteral("now"), lost = ending == QStringLiteral("lost");
    unsigned checks = 0;
    const auto check = [&](bool good, const char* text) {
        std::printf("Close while saving %s %u: %s\n", good ? "PASS" : "FAIL", ++checks, text);
        std::fflush(stdout);
        return good;
    };
#define REQUIRE(condition, text) do { if (!check(bool(condition), text)) return false; } while (false)
    auto* root = app.root();
    auto& provider = app.device();
    auto& recording = app.watchRecording();
    provider.setWatchPushAllowed(false);
    demo::DemoDevice peer;
    demo::DemoDevice::Options options;
    options.paused = true;
    options.deviceId = QStringLiteral("CLOSE-WHILE-SAVING");
    REQUIRE(root && peer.start(options) && app.connection().connectTcpReference(QStringLiteral("127.0.0.1"), peer.port()) &&
        await([&] { return app.connection().ready() && provider.connected() && !app.connection().busy() &&
            app.deviceFiles().available() && !app.deviceFiles().loading() &&
            app.connection().identityState() == telemetry::integration::qt::ConnectionSession::IdentityState::Known; }), "a device is connected");
    REQUIRE(call(root, "activateProject", QDir(artifactRoot).filePath(QStringLiteral("Held/Held.tproj")), true).toBool() &&
        await([&] { return app.project().active() && !root->property("projectChanging").toBool(); }), "a project is open");
    const auto field = endpoint(provider.endpoints(), QStringLiteral("Voltage"));
    REQUIRE(field.isValid() && provider.addWatchMany({QVariant::fromValue(field)}).value("added").toInt() == 1, "a value is watched");
    provider.setWatchIntervalMs(10);
    if (lost) {
        telemetry_client::RecordingLimits brief; // the program waits 30 s
        brief.lockedMs = 5000;
        recording.setLimits(brief);
    }
    (void)call(root, "startRecordedWatch", true);
    REQUIRE(await([&] { return recording.progress().committed > 0; }), "it is recorded");
    const auto database = recording.databasePath();
    auto* asked = root->findChild<QObject*>(QStringLiteral("closeWhileSavingDialog"));
    REQUIRE(asked && !asked->property("visible").toBool(), "the question exists and is not asked");
    const auto says = [&](const char* name) {
        auto* label = asked->findChild<QObject*>(QString::fromLatin1(name));
        return label && label->property("visible").toBool() ? label->property("text").toString() : QString();
    };
    const auto choose = [&](const char* button) {
        return QMetaObject::invokeMethod(popupButton(asked, QString::fromLatin1(button)), "clicked");
    };
    const auto shown = [&] { return asked->property("opened").toBool(); };
    const auto hidden = [&] { return !asked->property("visible").toBool(); };
    auto* line = item(window.contentItem()->parentItem() ? window.contentItem()->parentItem() : window.contentItem(), QStringLiteral("statusPassing"));
    const auto name = QUuid::createUuid().toString();
    bool good = false;
    {
        auto other = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
        other.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=5000"));
        other.setDatabaseName(database);
        REQUIRE(other.open() && QSqlQuery(other).exec(QStringLiteral("BEGIN IMMEDIATE")), "another program holds the recording's file");
        good = [&]() -> bool {
            REQUIRE(await([&] { return !recording.held().isEmpty(); }) && provider.watchActive(), "polling goes on, and the recording says that its file is held");
            std::printf("The status line says: %s\n", line ? qPrintable(line->property("text").toString()) : "nothing");
            REQUIRE(line && line->property("text").toString() == recording.held() &&
                recording.held().startsWith(QStringLiteral("Another program holds the recording's file. It is tried again until ")),
                "so does the status line, with the time until when");
            if (!lost) {
                REQUIRE(!window.close() && !window.close() && asked->property("visible").toBool() && choose("Cancel") && await(hidden),
                    "closed twice in the first moment it asks at once; Cancel");
                QElapsedTimer quiet;
                quiet.start();
                REQUIRE(!await([&] { return !hidden() || quiet.elapsed() > 1500; }) || hidden(), "and it does not come back by itself");
            }
            REQUIRE(!window.close() && window.isVisible() && root->property("closingAfterRecording").toBool(), "closing the window waits for the recording");
            REQUIRE(await(shown), "and when that takes longer than a moment, says so");
            std::printf("The question says: %s %s\n", qPrintable(says("closeWhileSavingCount")), qPrintable(says("closeWhileSavingHeld")));
            REQUIRE(says("closeWhileSavingCount").contains(QStringLiteral(" reads are in the file.")) &&
                says("closeWhileSavingHeld") == recording.held(), "how much is saved, and what it waits for");
            REQUIRE(screenshot.isEmpty() || window.grabWindow().save(screenshot), "the screenshot is saved");
            auto* wait = popupButton(asked, QStringLiteral("Wait for it to end"));
            REQUIRE(wait && wait->property("accented").toBool() && wait->property("focus").toBool(), "to wait is what Enter does");
            auto* refused = root->findChild<QObject*>(QStringLiteral("projectErrorDialog"));
            REQUIRE(refused, "the project's refusals have a dialog");
            const auto said = [&] { return refused->property("message").toString(); };
            if (lost) {
                REQUIRE(await([&] { return refused->property("opened").toBool(); }) && hidden() && !recording.busy() && window.isVisible(),
                    "the file is not given back: the window stays open");
                std::printf("The window says: %s\n", qPrintable(said()));
                REQUIRE(said() == recording.error() && said().contains(QStringLiteral("Another program holds the file. ")) && !said().contains(QStringLiteral("locked")) &&
                    said().contains(QStringLiteral(" were not saved.")), "and says what was lost and why");
                QMetaObject::invokeMethod(refused, "close");
                REQUIRE(window.close() && !window.isVisible(), "closed again, it closes");
                return true;
            }
            REQUIRE(choose("Cancel") && await(hidden) && window.isVisible() && !root->property("closingAfterRecording").toBool(), "Cancel keeps the window open");
            (void)call(root, "closeProject", false, QVariant::fromValue(nullptr));
            REQUIRE(await([&] { return refused->property("opened").toBool(); }) && app.project().active() &&
                said().startsWith(QStringLiteral("The recording is still being saved.")) && said().contains(recording.held()),
                "the project can't be closed yet, and why is said");
            QMetaObject::invokeMethod(refused, "close");
            REQUIRE(await([&] { return !refused->property("visible").toBool(); }), "that is read");
            REQUIRE(!window.close() && await(shown), "closed again, the window asks again");
            REQUIRE(choose("Wait for it to end") && await(hidden) && window.isVisible(), "waiting leaves it open");
            REQUIRE(!window.close() && asked->property("visible").toBool(), "and a further close is answered at once");
            if (now) {
                QElapsedTimer clock;
                clock.start();
                REQUIRE(await(shown) && choose("Close now") && await([&] { return !window.isVisible(); }) && recording.busy(),
                    "Close now closes the window with the file still held");
                std::printf("closed after %lld ms\n", static_cast<long long>(clock.elapsed()));
            }
            return true;
        }();
        (void)QSqlQuery(other).exec(QStringLiteral("ROLLBACK"));
        other.close();
    }
    QSqlDatabase::removeDatabase(name);
    if (!good) return false;
    if (!now && !lost) {
        REQUIRE(await([&] { return !window.isVisible(); }) && !recording.busy(), "the file is free again: the window closes by itself");
        REQUIRE(recording.error().isEmpty() && recording.progress().accepted == recording.progress().committed && closedRuns(database, 1),
            "with every read saved");
    }
    REQUIRE(app.warnings() == 0, "no QML warnings");
    std::printf("Close while saving: %u checks\n", checks);
    return true;
#undef REQUIRE
}
