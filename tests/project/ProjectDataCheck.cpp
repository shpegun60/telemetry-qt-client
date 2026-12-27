// Nothing of the user's data is lost: a project that was not restored keeps what its file holds, Save as
// and Close project leave the right state behind, the Watchlist follows the project offline, the window
// can always be closed (saying what could not be written) and waits for a write to the device. MIT.
#include "ProjectDataCheck.hpp"
#include "App.hpp"
#include "DemoDevice.hpp"
#include "DeviceServer.hpp"
#include <Telemetry/UX/DeviceBytes.hpp>
#include <Telemetry/UX/DeviceFileTransfers.hpp>
#include <Telemetry/UX/DeviceFilesModel.hpp>
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <Telemetry/UX/UndoHistory.hpp>
#include <Telemetry/UX/WatchlistModel.hpp>
#include <Telemetry/UX/FileContent.hpp>
#include <kddockwidgets/core/DockWidget.h>
#include <QtCore/QCoreApplication>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QScopeGuard>
#include <QtCore/QSettings>
#include <QtCore/QThread>
#include <QtCore/QUrl>
#include <QtGui/QDesktopServices>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <cstdio>
#include <functional>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

// The system's place for a file handed to another program: nothing is started by a check.
class AnotherProgram final : public QObject {
    Q_OBJECT
public:
    AnotherProgram() { QDesktopServices::setUrlHandler(QStringLiteral("file"), this, "open"); }
    ~AnotherProgram() override { QDesktopServices::unsetUrlHandler(QStringLiteral("file")); }
    QStringList opened;
public Q_SLOTS:
    void open(const QUrl& url) { opened << url.toLocalFile(); }
};

namespace {
namespace ux = telemetry::ux;
bool await(const std::function<bool()>& ready)
{
    QElapsedTimer clock; clock.start();
    while (!ready() && clock.elapsed() < 20000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
    return ready();
}
void settle(int milliseconds = 150)
{
    QElapsedTimer clock; clock.start();
    while (clock.elapsed() < milliseconds) { QCoreApplication::processEvents(QEventLoop::AllEvents, 20); QThread::msleep(1); }
}
QVariant call(QObject* object, const char* method, const QVariant& first = {}, const QVariant& second = {})
{
    QVariant result;
    if (second.isValid()) QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result),
        Q_ARG(QVariant, first), Q_ARG(QVariant, second));
    else if (first.isValid()) QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, first));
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
QQuickItem* footerButton(QObject* popup, const QString& text)
{
    auto* footer = popup ? popup->property("footer").value<QQuickItem*>() : nullptr;
    if (!footer) return nullptr;
    const std::function<QQuickItem*(QQuickItem*)> find = [&](QQuickItem* parent) -> QQuickItem* {
        if (parent->isVisible() && parent->property("text").toString() == text) return parent;
        for (auto* child : parent->childItems()) if (auto* found = find(child)) return found;
        return nullptr;
    };
    return find(footer);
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
QByteArray read(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}
bool put(const QString& path, const QByteArray& bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}
QJsonObject stateOf(const QString& file)
{
    return QJsonDocument::fromJson(read(file)).object().value(QStringLiteral("state")).toObject();
}
bool editState(const QString& file, const std::function<void(QJsonObject&)>& change)
{
    auto document = QJsonDocument::fromJson(read(file)).object();
    auto state = document.value(QStringLiteral("state")).toObject();
    change(state);
    document[QStringLiteral("state")] = state;
    return put(file, QJsonDocument(document).toJson());
}
} // namespace

bool runProjectDataCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool good, const char* text) {
        if (!good) ++failed;
        std::printf("Project data %s %u: %s\n", good ? "PASS" : "FAIL", ++checks, text);
        std::fflush(stdout);
        return good;
    };
#define REQUIRE(condition, text) do { if (!check(bool(condition), text)) return false; } while (false)
    auto* root = app.root();
    auto& provider = app.device();
    auto& recording = app.watchRecording();
    auto& history = app.recordedTraces();
    auto& connection = app.connection();
    provider.setWatchPushAllowed(false);
    demo::DemoDevice peer;
    demo::DemoDevice::Options options;
    options.paused = true;
    options.deviceId = QStringLiteral("PROJECT-DATA-CHECK");
    const auto connect = [&] {
        return connection.connectTcpReference(QStringLiteral("127.0.0.1"), peer.port()) &&
            await([&] { return connection.ready() && provider.connected() && !connection.busy() && app.deviceFiles().available() &&
                !app.deviceFiles().loading() &&
                connection.identityState() == telemetry::integration::qt::ConnectionSession::IdentityState::Known; });
    };
    const auto disconnect = [&] {
        connection.disconnect();
        return await([&] { return !connection.ready(); });
    };
    REQUIRE(root && !app.project().active() && peer.start(options) && connect(), "a real localhost device is connected, no project open");
    const auto addRows = [&](const QStringList& names) {
        bool all = true;
        for (const auto& name : names) {
            const auto field = endpoint(provider.endpoints(), name);
            all = all && field.isValid() && provider.addWatchMany({QVariant::fromValue(field)}).value("added").toInt() == 1;
        }
        return all;
    };
    const auto closeProject = [&] {
        QVariant result;
        QMetaObject::invokeMethod(root, "closeProject", Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, QVariant(false)), Q_ARG(QVariant, QVariant()));
        return result;
    };
    const auto waitProject = [&] { return await([&] { return app.project().active() && !root->property("projectChanging").toBool(); }); };
    const auto dismissProblem = [&] {
        auto* dialog = root->findChild<QObject*>(QStringLiteral("projectErrorDialog"));
        if (!dialog || !await([&] { return dialog->property("visible").toBool(); })) return false;
        QMetaObject::invokeMethod(dialog, "close");
        return await([&] { return !dialog->property("visible").toBool(); });
    };
    const auto dir = [&](const char* name) { return QDir(folder).filePath(QString::fromLatin1(name)); };
    const auto file = [&](const char* name) { return dir(name) + QLatin1Char('/') + QString::fromLatin1(name) + QStringLiteral(".tproj"); };

    // Close project: a new undo history (the closed project's steps go).
    REQUIRE(addRows({QStringLiteral("Voltage"), QStringLiteral("Counter")}) && provider.watchCount() == 2, "two values are chosen");
    REQUIRE(call(root, "activateProject", file("Alpha"), true).toBool() && waitProject() && provider.watchCount() == 2,
            "a new project keeps the Watchlist chosen before it");
    REQUIRE(call(root, "saveProject").toBool() && stateOf(file("Alpha")).value("watchlist").toObject().value("fields").toArray().size() == 2,
            "Alpha saves its two values");
    REQUIRE(closeProject().toBool() && await([&] { return !app.project().active() && !root->property("projectChanging").toBool(); }),
            "Close project closes it");
    REQUIRE(provider.watchCount() == 0 && !app.workspaceHistory().canUndo(),
            "Close project starts a fresh undo history: nothing of the closed project can be undone");

    // A project that was not restored keeps what its file holds.
    REQUIRE(call(root, "activateProject", file("Beta"), true).toBool() && waitProject(), "Beta is made");
    REQUIRE(closeProject().toBool() && await([&] { return !app.project().active(); }), "and closed");
    const QJsonObject injectedWatch{{"version", 3}, {"intervalMs", 500}, {"mode", "readMany"},
        {"fields", QJsonArray{QJsonObject{{"group", "measure"}, {"name", "Voltage"}, {"extra", "key"}, {"more", 1}}}}};
    const QJsonArray injectedFiles{QJsonObject{{"path", "files/kept.txt"}, {"devicePath", ""}, {"viewMode", "text"}}};
    const QJsonObject injectedPlot{{"marker", 7}};
    REQUIRE(editState(file("Beta"), [&](QJsonObject& state) {
                state["watchlist"] = injectedWatch;
                state["openFiles"] = injectedFiles;
                state["livePlot"] = injectedPlot;
            }), "its file is written by a newer program: a Watchlist this one cannot read");
    REQUIRE(call(root, "activateProject", file("Beta"), false).toBool() && waitProject() && dismissProblem(),
            "opening it says once, in a dialog, that the restore failed");
    REQUIRE(addRows({QStringLiteral("Counter")}) && call(root, "saveProject").toBool(), "the Watchlist is then changed and the project saved");
    const auto kept = stateOf(file("Beta"));
    REQUIRE(kept.value("watchlist").toObject() == injectedWatch && kept.value("openFiles").toArray() == injectedFiles &&
            kept.value("livePlot").toObject() == injectedPlot,
            "its saved Watchlist, open documents and Plot are as its file held them");
    REQUIRE(closeProject().toBool() && await([&] { return !app.project().active(); }) &&
            stateOf(file("Beta")).value("watchlist").toObject() == injectedWatch &&
            stateOf(file("Beta")).value("openFiles").toArray() == injectedFiles,
            "closing it writes nothing over them either");

    // A new project made while disconnected keeps its Watchlist at the next connection.
    REQUIRE(provider.watchCount() == 0 && addRows({QStringLiteral("Voltage")}) && disconnect() && provider.watchCount() == 1,
            "one value is chosen and the device goes away; the Watchlist keeps its row");
    REQUIRE(call(root, "activateProject", file("Gamma"), true).toBool() && waitProject() && provider.watchCount() == 1,
            "a new project made without a device keeps the row");
    REQUIRE(connect(), "the device returns");
    settle(400);
    REQUIRE(provider.watchCount() == 1 && call(root, "saveProject").toBool() &&
            stateOf(file("Gamma")).value("watchlist").toObject().value("fields").toArray().size() == 1,
            "the Watchlist is not emptied at the first connection, and is what the project saves");

    // Watchlist edits made offline are saved.
    REQUIRE(disconnect() && provider.watchCount() == 1, "the device goes away again");
    provider.clearWatch();
    REQUIRE(call(root, "saveProject").toBool() &&
            stateOf(file("Gamma")).value("watchlist").toObject().value("fields").toArray().isEmpty(),
            "a row removed while disconnected is removed from the saved project");
    // Opening another project offline shows its values waiting, not the earlier project's rows.
    REQUIRE(closeProject().toBool() && await([&] { return !app.project().active(); }), "Gamma closes");
    REQUIRE(connect() && addRows({QStringLiteral("Voltage")}) && disconnect() && provider.watchCount() == 1,
            "one row stays in the window with no device");
    REQUIRE(call(root, "activateProject", file("Alpha"), false).toBool() && waitProject() && provider.watchCount() == 0,
            "opening Alpha offline does not show the row of the project before it under Alpha's waiting values");
    REQUIRE(closeProject().toBool() && await([&] { return !app.project().active(); }), "Alpha closes");

    // The window's layout alone could not be written: no project is named as what was not saved.
    const auto refusedClose = [&] {
        auto* dialog = root->findChild<QObject*>(QStringLiteral("closeWithoutSavingDialog"));
        expression(root, QStringLiteral("writeFailed('Could not save the Measure layout.', true)"));
        const auto title = dialog ? dialog->property("title").toString() : QString();
        if (dialog) QMetaObject::invokeMethod(dialog, "reject");
        settle();
        return title;
    };
    check(!app.project().active() && refusedClose() == QStringLiteral("The window's layout could not be saved"),
          "without a project the question at closing names the window's layout");

    // Fields chosen with no project open win over the saved Watchlist of the project then picked.
    REQUIRE(connect() && provider.watchCount() == 0 && addRows({QStringLiteral("Counter")}) && provider.watchCount() == 1,
            "one value is chosen with no project open");
    REQUIRE(expression(root, QStringLiteral("afterProjectOpened = function() {}; afterProjectKeepsWatch = true; true")).toBool() &&
            call(root, "activateProject", file("Alpha"), false).toBool() && waitProject(),
            "Start asks for a project and an existing one is picked");
    settle(300);
    REQUIRE(provider.watchCount() == 1 && provider.watchlist()->data(provider.watchlist()->index(0, 0), ux::WatchlistModel::NameRole)
                .toString().contains(QStringLiteral("Counter")),
            "the chosen value stays; the project's saved two do not replace it");
    REQUIRE(closeProject().toBool() && await([&] { return !app.project().active(); }), "Alpha closes");

    // Start asked for a project and none came of it: the next project opened, whenever that is, is
    // opened as it was saved, and nothing starts by itself.
    const auto named = [&](const char* name) { return root->findChild<QObject*>(QString::fromLatin1(name)); };
    const auto shown = [&](const char* name) {
        auto* dialog = named(name);
        return dialog && await([&] { return dialog->property("opened").toBool(); });
    };
    const auto press = [&](const char* name) { return named(name) && QMetaObject::invokeMethod(named(name), "clicked"); };
    // One chosen value, and Start: the question which project to record into.
    const auto start = [&] {
        if (!connection.ready() || app.project().active() || provider.watchCount() != 0 ||
            !addRows({QStringLiteral("Counter")})) return false;
        call(root, "startRecordedWatch", true);
        return shown("projectRequiredDialog");
    };
    const auto idle = [&] {
        if (recording.busy()) recording.stop();
        return await([&] { return !recording.busy() && !provider.watchActive() && !provider.watchPending(); });
    };
    const auto opensAsSaved = [&] {
        const bool opened = call(root, "activateProject", file("Alpha"), false).toBool() && waitProject();
        settle(300);
        const bool asSaved = provider.watchCount() == 2 && !provider.watchActive() && !recording.busy();
        if (!asSaved) std::printf("Alpha has %d watched values, %s\n", provider.watchCount(), recording.busy() ? "records" : "idle");
        // Its own two values again, whatever this check found.
        const bool rest = idle();
        if (rest && !asSaved) {
            provider.clearWatch();
            addRows({QStringLiteral("Voltage"), QStringLiteral("Counter")});
        }
        return closeProject().toBool() && await([&] { return !app.project().active(); }) && opened && asSaved && rest;
    };
    const auto older = [&](const char* name) {
        const QJsonObject manifest{{"format", "telemetry-project"}, {"version", 1}, {"state", QJsonObject{{"projectName", name}}}};
        return QDir().mkpath(dir(name) + QStringLiteral("/.telemetry")) &&
            put(dir(name) + QStringLiteral("/.telemetry/project.json"), QJsonDocument(manifest).toJson());
    };
    REQUIRE(call(root, "activateProject", file("Alpha"), false).toBool() && waitProject() && provider.watchCount() == 1 &&
            addRows({QStringLiteral("Voltage")}) && closeProject().toBool() && await([&] { return !app.project().active(); }),
            "Alpha is saved with two values again");
    REQUIRE(QDir().mkpath(dir("Broken")) && put(file("Broken"), "not a project") && older("Older") && older("Older too"),
            "a file that is no project and two older projects are made");
    REQUIRE(start() && !call(root, "openRecent", dir("no such.tproj")).toBool() && shown("projectNotFoundDialog") &&
            press("projectNotFoundRemove"), "Start, a recent project that is gone, Remove from the list");
    check(opensAsSaved(), "after a missing project's entry was removed, the next project opens as it was saved");
    REQUIRE(start() && !call(root, "openRecent", dir("no such.tproj")).toBool() && shown("projectNotFoundDialog") &&
            press("projectNotFoundCancel"), "Start, a recent project that is gone, Cancel");
    check(opensAsSaved(), "after Project not found was cancelled, the next project opens as it was saved");
    REQUIRE(start() && call(root, "openRecent", file("Broken")).toBool() && dismissProblem(),
            "Start, a project that cannot be opened");
    check(opensAsSaved(), "after a project that did not open, the next project opens as it was saved");
    REQUIRE(start(), "Start once more");
    provider.startWatch();
    const bool refused = provider.watchActive() && !call(root, "openRecent", file("Alpha")).toBool() && dismissProblem();
    provider.stopWatch();
    REQUIRE(refused && idle(), "a project is refused while values are read");
    check(opensAsSaved(), "after a refused project, the next project opens as it was saved");
    REQUIRE(start() && !call(root, "openRecent", dir("Older/.telemetry/project.json")).toBool() && shown("convertProjectDialog") &&
            press("convertProjectCancel"), "Start, an older project, its conversion declined");
    check(opensAsSaved(), "after a declined conversion, the next project opens as it was saved");
    REQUIRE(start() && call(root, "activateProject", file("Broken") + QStringLiteral("/N/N.tproj"), true).isValid() && dismissProblem(),
            "Start, a new project that cannot be made");
    QMetaObject::invokeMethod(named("projectRequiredDialog"), "close");
    check(opensAsSaved(), "after a new project that could not be made, the next project opens as it was saved");
    REQUIRE(start(), "Start once more");
    call(root, "chooseProject", true);
    REQUIRE(shown("newProjectDialog") && press("newProjectCancel"), "New project is cancelled");
    check(opensAsSaved(), "after New project was cancelled, the next project opens as it was saved");
    // The system's dialog is not shown by a check: its answer is.
    REQUIRE(start() && QMetaObject::invokeMethod(named("projectRequiredDialog"), "close") &&
            QMetaObject::invokeMethod(named("openProjectDialog"), "rejected"), "Open project is cancelled");
    check(opensAsSaved(), "after Open project was cancelled, the next project opens as it was saved");
    // Edits not saved, in a file open before any project: the question's Cancel keeps no project either.
    const auto loose = dir("loose.txt");
    const auto edited = [&] {
        if (!put(loose, "loose") || app.openFiles().open(loose, {}) < 0 ||
            !await([&] { auto* content = app.openFiles().contentFor(loose); return content && content->loaded(); })) return false;
        auto* content = app.openFiles().contentFor(loose);
        content->setEditing(true);
        return content->overwrite(0, QByteArray("X")) && content->modified();
    };
    REQUIRE(edited() && start(), "a document has edits not saved, and Start asks for a project");
    call(root, "openRecent", file("Alpha"));
    REQUIRE(shown("unsavedChangesDialog") && !app.project().active() &&
            QMetaObject::invokeMethod(named("unsavedChangesDialog"), "reject"), "opening one asks about the edits, and is cancelled");
    app.openFiles().discardAll();
    check(opensAsSaved(), "after the question about edits was cancelled, the next project opens as it was saved");
    // A project that opens after a question still goes on: the chosen value is polled and recorded.
    const auto goesOn = [&](int rows) {
        const bool polls = waitProject() && await([&] { return recording.busy() && provider.watchActive(); });
        const bool chosen = provider.watchCount() == rows;
        if (!polls || !chosen) std::printf("polls %d, %d watched values\n", int(polls), provider.watchCount());
        return idle() && polls && chosen;
    };
    REQUIRE(edited() && start(), "a document has edits not saved, and Start asks for a project");
    call(root, "openRecent", file("Alpha"));
    REQUIRE(shown("unsavedChangesDialog") && QMetaObject::invokeMethod(named("unsavedChangesDialog"), "discarded"),
            "opening one asks about the edits, and they are given up");
    check(goesOn(1), "the project opens and Start goes on with the chosen value");
    provider.clearWatch();
    REQUIRE(addRows({QStringLiteral("Voltage"), QStringLiteral("Counter")}) && closeProject().toBool() &&
            await([&] { return !app.project().active(); }), "Alpha keeps its two values and closes");
    REQUIRE(start() && !call(root, "openRecent", dir("Older too/.telemetry/project.json")).toBool() && shown("convertProjectDialog") &&
            press("convertProjectAccept"), "Start, an older project, converted");
    check(goesOn(1), "the converted project opens and Start goes on with the chosen value");
    REQUIRE(closeProject().toBool() && await([&] { return !app.project().active(); }), "it closes");

    // How a project shows its Watchlist, how it reads it and what its Plot draws are that project's:
    // one made after it, or from it, starts without them, and an existing one has its own again.
    auto* rows = provider.watchRows();
    const auto dress = [&] {
        provider.setWatchFormat(QStringLiteral("hex"));
        provider.setWatchIntervalMs(250);
        provider.setWatchIndividual(true);
        return provider.setWatchLimits({0}, 200.0, 210.0).value("status") == QStringLiteral("ok") &&
            provider.setWatchRowFormat({0}, QStringLiteral("dec")) &&
            rows->setProperty("columns", QStringList{QStringLiteral("minimum")}) && rows->setProperty("sorted", true) &&
            rows->setProperty("tree", true) && rows->setProperty("folded", QStringList{QStringLiteral("measure")});
    };
    const auto plain = [&] {
        QStringList left;
        if (!provider.watchLimits().isEmpty()) left << QStringLiteral("limits");
        if (!provider.watchRowFormats().isEmpty()) left << QStringLiteral("a row's format");
        if (provider.watchFormat() != QStringLiteral("original")) left << QStringLiteral("the format");
        if (!rows->property("columns").toStringList().isEmpty()) left << QStringLiteral("columns");
        if (rows->property("sorted").toBool()) left << QStringLiteral("the sort");
        if (rows->property("tree").toBool()) left << QStringLiteral("the tree");
        if (!rows->property("folded").toStringList().isEmpty()) left << QStringLiteral("folds");
        if (provider.watchIntervalMs() != 1000 || provider.watchIndividual()) left << QStringLiteral("the way it is read");
        if (!expression(root, QStringLiteral("device.plot.traces.plotted")).toStringList().isEmpty()) left << QStringLiteral("a curve");
        if (!left.isEmpty()) std::printf("left over: %s\n", qPrintable(left.join(QStringLiteral(", "))));
        return left.isEmpty();
    };
    const auto saved = [&](const char* name) { return stateOf(file(name)).value("watchlist").toObject(); };
    const auto makes = [&](const char* name) { return call(root, "activateProject", file(name), true).toBool() && waitProject(); };
    const auto opens = [&](const char* name) { return call(root, "activateProject", file(name), false).toBool() && waitProject(); };
    const auto closes = [&] { return closeProject().toBool() && await([&] { return !app.project().active(); }); };
    const QStringList both{QStringLiteral("Voltage"), QStringLiteral("Counter")};
    provider.setWatchIntervalMs(1000);
    REQUIRE(provider.watchCount() == 0 && plain() && makes("Dressed") && addRows(both) && dress(),
            "Dressed has two values, limits, number formats, a column, a sort, a tree with a fold and a pace of its own");
    REQUIRE(expression(root, QStringLiteral("device.plot.traces.plot('%1') === ''").arg(provider.watchLimits().firstKey())).toBool() &&
            call(root, "saveProject").toBool(), "and a curve, and is saved");
    const auto dressed = stateOf(file("Dressed"));
    REQUIRE(closes(), "Dressed closes");
    check(plain() && provider.watchCount() == 0, "a closed project leaves nothing of its view");
    REQUIRE(makes("Plain") && addRows(both) && call(root, "saveProject").toBool(), "a project made after it watches the same values");
    check(plain() && !saved("Plain").value("view").toObject().contains("limits") &&
              saved("Plain").value("view").toObject().value("format") == QStringLiteral("original") &&
              saved("Plain").value("intervalMs") == 1000, "it neither shows nor saves the closed project's view");
    REQUIRE(opens("Dressed") && await([&] { return provider.watchCount() == 2; }) && call(root, "saveProject").toBool(),
            "Dressed is opened again, from it");
    const auto shownIn = [](const QJsonObject& state) {
        return QJsonObject{{"watchlist", state.value("watchlist")}, {"livePlot", state.value("livePlot")}};
    };
    const auto asSaved = [&] {
        const auto was = shownIn(dressed), is = shownIn(stateOf(file("Dressed")));
        if (was != is) std::printf("was %s\nis  %s\n", QJsonDocument(was).toJson(QJsonDocument::Compact).constData(),
                                   QJsonDocument(is).toJson(QJsonDocument::Compact).constData());
        return was == is;
    };
    check(asSaved(), "an existing project has its own view, its folds too, and its curve again");
    REQUIRE(makes("Plain too") && call(root, "saveProject").toBool(), "a project is made while Dressed is open");
    check(plain() && provider.watchCount() == 0 && saved("Plain too").value("fields").toArray().isEmpty() &&
              !app.workspaceHistory().canUndo(), "it starts clean: no value, view or curve of Dressed, and nothing to undo");
    check(asSaved(), "and Dressed is as it was saved");
    REQUIRE(closes() && addRows(both) && dress() && makes("Chosen"),
            "two values are chosen, and shown so, with no project open, and a project is made for them");
    check(provider.watchCount() == 2 && provider.watchFormat() == QStringLiteral("hex") && provider.watchLimits().size() == 1 &&
              rows->property("tree").toBool() && provider.watchIntervalMs() == 250, "it keeps them as they were shown");
    // Start with a value chosen, and an existing project picked: the value is the user's, the view the project's.
    REQUIRE(closes() && start() && provider.setWatchLimits({0}, 1.0, 5.0).value("status") == QStringLiteral("ok"),
            "one value is chosen, with limits, and Start asks for a project");
    auto limits = dressed.value("watchlist").toObject().value("view").toObject().value("limits").toObject().toVariantMap();
    limits.insert(provider.watchLimits());
    call(root, "openRecent", file("Dressed"));
    REQUIRE(goesOn(1), "Dressed is opened, and Start goes on with the chosen value");
    check(limits.size() == 2 && provider.watchLimits() == limits && provider.watchFormat() == QStringLiteral("hex") &&
              rows->property("columns").toStringList() == QStringList{QStringLiteral("minimum")} && rows->property("tree").toBool(),
          "Dressed keeps its limits and its view, and the chosen value its limits");
    check(rows->property("folded").toStringList().isEmpty(), "but the branch of the chosen value is open: it was chosen just now");
    REQUIRE(closes() && plain(), "it closes");

    // The arrangement chosen in a project is the one it opens with, from the menu as from the command line.
    auto& arrangements = app.workspaceState();
    const auto files = QStringLiteral("files");
    REQUIRE(makes("Arranged") && arrangements.switchTo(files) && call(root, "saveProject").toBool() && closes() &&
            arrangements.currentKey() != files, "a project is saved in the Files arrangement and closed");
    REQUIRE(opens("Arranged"), "it is opened from the menu");
    check(arrangements.currentKey() == files, "in the Files arrangement");
    REQUIRE(closes(), "and closed");
    {
        // As it was kept before Client 1.0, under a name made of the layout file's path.
        const auto state = dir("Arranged") + QStringLiteral("/.telemetry/");
        const auto layoutPath = QDir::cleanPath(QFileInfo(QFileInfo(state).canonicalFilePath() + QStringLiteral("/layout.json")).absoluteFilePath());
        QSettings own(state + QStringLiteral("ui.ini"), QSettings::IniFormat);
        own.remove(QStringLiteral("workspace/perspective"));
        own.setValue(QStringLiteral("workspace/perspective/") +
                         QString::fromLatin1(QCryptographicHash::hash(layoutPath.toUtf8(), QCryptographicHash::Sha256).toHex()), files);
        own.sync();
        REQUIRE(own.status() == QSettings::NoError, "its arrangement is kept as before Client 1.0");
    }
    REQUIRE(opens("Arranged"), "opened from the menu again");
    std::printf("the arrangement is %s\n", qPrintable(arrangements.currentKey()));
    check(arrangements.currentKey() == files, "it is the Files arrangement still");
    REQUIRE(call(root, "saveProject").toBool() && closes(), "it is saved and closed");

    // Each document is shown again as it was saved: decoded, table, text or hex.
    REQUIRE(makes("Views"), "a project for documents");
    const auto document = [&](const char* name) { return app.project().filePath(QStringLiteral("files/") + QString::fromLatin1(name)); };
    const auto view = [&](const char* name) {
        return expression(root, QStringLiteral("viewerDock.pages.itemAt(openFiles.rowOf('%1'))").arg(document(name))).value<QObject*>();
    };
    const auto loaded = [&](const char* name) {
        return await([&] { auto* content = app.openFiles().contentFor(document(name)); return content && content->loaded(); });
    };
    bool allOpen = true;
    for (const auto* name : {"notes.txt", "table.csv", "plain.txt"})
        allOpen = allOpen && put(document(name), "a,b\n1,2\n3,4\n") && call(root, "openLocalFile", document(name)).toInt() >= 0 && loaded(name);
    REQUIRE(allOpen && view("notes.txt")->setProperty("mode", QStringLiteral("hex")) &&
            view("table.csv")->setProperty("mode", QStringLiteral("text")) && call(root, "saveProject").toBool(),
            "a text is shown as Hex, a table as Text, a third as it came");
    const auto openSaved = stateOf(file("Views")).value("openFiles").toArray();
    REQUIRE(openSaved.size() == 3 && openSaved.at(0).toObject().value("viewMode") == QStringLiteral("hex") && closes() && opens("Views") &&
            loaded("notes.txt") && loaded("table.csv") && loaded("plain.txt"), "saved so, closed and opened again");
    settle();
    std::printf("shown as [%s], [%s], [%s]\n", qPrintable(view("notes.txt")->property("shownMode").toString()),
                qPrintable(view("table.csv")->property("shownMode").toString()), qPrintable(view("plain.txt")->property("shownMode").toString()));
    check(view("notes.txt")->property("shownMode") == QStringLiteral("hex") &&
              view("table.csv")->property("shownMode") == QStringLiteral("text") && view("plain.txt")->property("mode").toString().isEmpty(),
          "each is shown as it was saved");
    check(call(root, "saveProject").toBool() && stateOf(file("Views")).value("openFiles").toArray() == openSaved, "and is saved so again");
    REQUIRE(closes(), "the project closes");

    // Save project as keeps the original project's Trend view.
    REQUIRE(connect() && call(root, "activateProject", file("Rec"), true).toBool() && waitProject(), "Rec is made with the device connected");
    REQUIRE(addRows({QStringLiteral("Voltage"), QStringLiteral("Counter")}), "values chosen");
    provider.setWatchIntervalMs(10);
    REQUIRE(call(root, "showPanelByName", QStringLiteral("watch")).toBool() &&
            await([&] { return item(window.contentItem(), QStringLiteral("startWatchButton")); }), "the Watchlist shows Start");
    int completions = 0;
    QObject callbacks;
    QObject::connect(&provider, &ux::DynamicConfiguratorProvider::watchCompleted, &callbacks, [&](const ux::WatchFrame&) { ++completions; });
    REQUIRE(click(item(window.contentItem(), QStringLiteral("startWatchButton"))) &&
            await([&] { return history.hasDatabase() && history.writing() && completions > 0; }), "Start records a run");
    REQUIRE(click(item(window.contentItem(), QStringLiteral("startWatchButton"), QStringLiteral("Stop"))) &&
            await([&] { return !recording.busy() && !provider.watchActive() && !provider.watchPending(); }), "Stop ends it");
    REQUIRE(call(root, "saveProject").toBool() && !stateOf(file("Rec")).value("recordingView").toObject().isEmpty(),
            "the project's Trend view names the recording");
    const auto trend = stateOf(file("Rec")).value("recordingView").toObject();
    const auto reconnects = [&] { return disconnect() && connect() && await([&] {
        return connection.modbusMapState() == telemetry::integration::qt::ConnectionSession::ModbusMapState::Known; }); };
    REQUIRE(reconnects(), "the device connects with the project open, which keeps its Modbus map");
    // Another device's Modbus map kept a month ago: without a device the newest one is exported.
    const auto models = [&] { return app.project().filePath(QStringLiteral(".telemetry/models")); };
    const auto newest = [&] {
        expression(root, QStringLiteral("deviceModelCopy.findLatest(project.rootPath)"));
        return expression(root, QStringLiteral("deviceModelCopy.map.deviceName")).toString();
    };
    const auto mine = newest();
    REQUIRE(!mine.isEmpty() && mine < QStringLiteral("Zeta"), "the connected device's Modbus map is kept in the project");
    const auto keptMap = [&](const QString& device) { return models() + QLatin1Char('/') + device + QStringLiteral("/telemetry/modbus.bin"); };
    {
        const auto zeta = keptMap(QStringLiteral("Zeta"));
        REQUIRE(QDir().mkpath(QFileInfo(zeta).absolutePath()) && QFile::copy(keptMap(mine), zeta), "and another device's");
        QFile old(zeta);
        REQUIRE(old.open(QIODevice::ReadWrite) &&
                old.setFileTime(QDateTime::currentDateTime().addDays(-30), QFileDevice::FileModificationTime), "a month old");
    }
    REQUIRE(newest() == mine, "the newest is the connected device's");
    const auto copy = file("RecCopy");
    REQUIRE(call(root, "copyProject", copy, false).toBool() &&
            await([&] { return app.project().file().endsWith(QStringLiteral("RecCopy.tproj")) && !root->property("projectChanging").toBool(); }),
            "Save project as makes the copy and opens it");
    settle(300);
    REQUIRE(stateOf(file("Rec")).value("recordingView").toObject() == trend,
            "the original project's Trend view is as it was, not emptied by the switch to the copy");
    std::printf("the newest map in the copy is %s\n", qPrintable(newest()));
    check(newest() == mine, "in the copy the newest Modbus map is the same device's");

    // A kept map that another program holds is not lost, and one that is not kept is said in the Log, once.
    const auto saidInLog = [&](const QString& words) { return int(app.eventLog().text().count(words)); };
    const auto notKept = QStringLiteral("The device's Modbus map is not kept in the project: ");
    REQUIRE(reconnects() && saidInLog(notKept) == 0, "a map that is kept needs no word");
#ifdef Q_OS_WIN
    {
        const auto kept = keptMap(mine);
        const auto hold = [&](DWORD share) {
            return CreateFileW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(kept).utf16()), GENERIC_READ, share, nullptr,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        };
        // While the device's own map is not read there is nothing to put in the place of the kept one.
        auto held = hold(FILE_SHARE_DELETE);
        REQUIRE(held != INVALID_HANDLE_VALUE && !QFile(kept).open(QIODevice::ReadOnly), "the kept map can't be read now");
        {
            QObject context;
            int looks = 0;
            bool there = true;
            QString why;
            QObject::connect(&connection, &telemetry::integration::qt::ConnectionSession::stateChanged, &context, [&] {
                if (looks || !connection.ready() ||
                    connection.modbusMapState() != telemetry::integration::qt::ConnectionSession::ModbusMapState::Reading) return;
                ++looks;
                why = expression(root, QStringLiteral("deviceModelCopy.keep(project.rootPath, '%1')").arg(mine)).toString();
                there = QFileInfo::exists(kept);
            });
            REQUIRE(reconnects() && looks == 1, "the device is connected again, and a copy asked for while its map is being read");
            std::printf("the kept map is %s; said: %s\n", there ? "there" : "gone", qPrintable(why));
            check(there && why.startsWith(QStringLiteral("the earlier copy can't be read and is left as it is: ") + QDir::toNativeSeparators(kept)),
                  "the kept one is not deleted, and why it was not renewed is told");
        }
        CloseHandle(held);
        REQUIRE(reconnects() && QFileInfo::exists(kept), "free again, the map is there");
        app.eventLog().clear();
        held = hold(0);
        REQUIRE(held != INVALID_HANDLE_VALUE && reconnects(), "held against any change, and connected again");
        settle();
        check(saidInLog(notKept + QDir::toNativeSeparators(kept) + QStringLiteral(" cannot be written: ")) == 1, "the Log says that the map was not kept, and why");
        CloseHandle(held);
        const auto told = saidInLog(notKept);
        REQUIRE(reconnects() && saidInLog(notKept) == told && QFileInfo::exists(kept), "free again, it is kept and nothing more is said");
    }
#endif
    app.eventLog().clear();
    const auto aside = models() + QStringLiteral(" aside");
    // A scanner may hold a folder just written for a moment. await() asks once more after a yes.
    bool away = false;
    REQUIRE(await([&] { return away || (away = QFile::rename(models(), aside)); }) && put(models(), "in the way") && reconnects(), "nothing can be kept there at all");
    settle();
    check(saidInLog(notKept) == 1, "that is said too, once for a connection");
    const auto told = saidInLog(notKept);
    bool moved = false;
    REQUIRE(QFile::remove(models()) && await([&] { return moved || (moved = QFile::rename(aside, models())); }), "the folder is back in its place");
    const bool back = reconnects();
    settle();
    std::printf("connected %d, said %d times, before %d\n", int(back), saidInLog(notKept), told);
    REQUIRE(back && saidInLog(notKept) == told, "it is kept again");

    // Open with another program goes with its tab: a later Open is one in the Viewer.
    {
        AnotherProgram another;
        const auto listed = [&] { return app.deviceFiles().fileAt(app.deviceFiles().indexOfPath(QStringLiteral("/data/capture.bin"))); };
        const auto copy = app.fileTransfers().localPathFor(call(root, "deviceFolder").toString(), QStringLiteral("/data/capture.bin"));
        const auto whole = [&] { return await([&] {
            auto* content = app.openFiles().contentFor(copy);
            return content && content->loaded() && app.fileTransfers().activeCount() == 0; }); };
        const int tabs = app.openFiles().count();
        QMetaObject::invokeMethod(root, "openDeviceFileAs", Q_ARG(QVariant, QVariant(listed())), Q_ARG(QVariant, QStringLiteral("external")),
                                  Q_ARG(QVariant, QVariant()));
        const int row = app.openFiles().rowOf(copy);
        REQUIRE(row >= 0 && !app.openFiles().contentFor(copy)->loaded(), "a device file is being read, for another program");
        call(root, "closeViewerTab", row);
        REQUIRE(app.openFiles().count() == tabs && await([&] { return app.fileTransfers().activeCount() == 0; }), "its tab is closed meanwhile");
        QMetaObject::invokeMethod(root, "openDeviceFile", Q_ARG(QVariant, QVariant(listed())));
        REQUIRE(whole(), "the file is opened again, in the Viewer");
        settle();
        check(another.opened.isEmpty(), "and no other program is started");
        QMetaObject::invokeMethod(root, "openDeviceFileAs", Q_ARG(QVariant, QVariant(listed())), Q_ARG(QVariant, QStringLiteral("external")),
                                  Q_ARG(QVariant, QVariant()));
        REQUIRE(await([&] { return another.opened.size() == 1; }) && whole() && QFileInfo(another.opened.first()) == QFileInfo(copy),
                "asked for, it is handed to the other program, once");
        call(root, "closeViewerTab", app.openFiles().rowOf(copy));
    }

    // The project's copy of the device's model is kept under a name Windows accepts.
    for (const auto* device : {"COM3", "Pump.", "NUL", "Line\\x01Two"}) {
        const auto name = QString::fromUtf8(device).replace(QStringLiteral("\\x01"), QString(QChar(1)));
        const auto result = expression(root, QStringLiteral("deviceModelCopy.keep(project.rootPath, %1)")
            .arg(QString::fromUtf8(QJsonDocument(QJsonArray{name}).toJson(QJsonDocument::Compact)).mid(1).chopped(1))).toString();
        bool reserved = false;
        for (const auto& made : QDir(app.project().filePath(QStringLiteral(".telemetry/models"))).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const auto stem = made.section(QLatin1Char('.'), 0, 0).toUpper();
            reserved = reserved || stem == QStringLiteral("COM3") || stem == QStringLiteral("NUL") || made.endsWith(QLatin1Char('.')) ||
                made.contains(QChar(1));
        }
        check(result.isEmpty() && !reserved, "a device name Windows refuses is kept under a name it accepts");
    }
    // A saved layout that lacks a panel added since it was saved is kept.
    auto& workspace = app.workspaceState();
    const auto key = workspace.currentKey();
    REQUIRE(workspace.switchTo(key == QStringLiteral("files") ? QStringLiteral("measure") : QStringLiteral("files")) &&
            !workspace.savedPath(key).isEmpty() && QFileInfo::exists(workspace.savedPath(key)), "the layout is saved on leaving it");
    auto layout = QJsonDocument::fromJson(read(workspace.savedPath(key))).object();
    QString lacking;
    auto closed = layout.value("closedDockWidgets").toArray();
    if (!closed.isEmpty()) {
        lacking = closed.first().toString();
        closed.removeAt(0);
        layout["closedDockWidgets"] = closed;
        QJsonArray all;
        for (const auto& dock : layout.value("allDockWidgets").toArray())
            if (dock.toObject().value("uniqueName").toString() != lacking) all.append(dock);
        layout["allDockWidgets"] = all;
    }
    REQUIRE(!lacking.isEmpty() && put(workspace.savedPath(key), QJsonDocument(layout).toJson(QJsonDocument::Compact)),
            "the saved layout is made as an earlier version's, without one panel");
    REQUIRE(workspace.switchTo(key) && workspace.error().isEmpty() && workspace.currentKey() == key,
            "returning to it restores the arrangement without a warning");
    auto* dock = KDDockWidgets::Core::DockWidget::byName(lacking);
    REQUIRE(dock && !dock->isOpen(), "the panel it does not know is left closed");

    // The window can always be closed: a project that cannot be written asks.
    REQUIRE(call(root, "saveProject").toBool(), "the copy saves");
    const auto manifest = app.project().file();
    REQUIRE(QFile::setPermissions(manifest, QFile::ReadOwner), "the project file is made read-only");
    const auto before = read(manifest);
    auto* asked = root->findChild<QObject*>(QStringLiteral("closeWithoutSavingDialog"));
    check(!window.close() && window.isVisible(), "closing is refused while the file cannot be written");
    REQUIRE(asked && await([&] { return asked->property("visible").toBool(); }),
            "and it asks, rather than only refusing again every time");
    auto* text = root->findChild<QObject*>(QStringLiteral("closeWithoutSavingText"));
    REQUIRE(text && text->property("text").toString().contains(QStringLiteral("Close without saving")) &&
            text->property("text").toString().size() > 60, "the question says what could not be written, and the way out");
    REQUIRE(click(popupButton(asked, QStringLiteral("Cancel"))) && await([&] { return !asked->property("visible").toBool(); }) &&
            window.isVisible(), "Cancel keeps the window");
    REQUIRE(!window.close() && await([&] { return asked->property("visible").toBool(); }), "closing again asks again");
    REQUIRE(click(popupButton(asked, QStringLiteral("Close without saving"))) &&
            await([&] { return !window.isVisible(); }) && root->property("quitting").toBool() && read(manifest) == before,
            "Close without saving closes the window and writes nothing");
    QFile::setPermissions(manifest, QFile::ReadOwner | QFile::WriteOwner);
    std::printf("Project data: %u checks, %u failed\n", checks, failed);
    return failed == 0;
#undef REQUIRE
}

bool runCloseDuringWriteCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder)
{
    unsigned checks = 0;
    const auto check = [&](bool good, const char* text) {
        std::printf("Close during write %s %u: %s\n", good ? "PASS" : "FAIL", ++checks, text);
        std::fflush(stdout);
        return good;
    };
#define REQUIRE(condition, text) do { if (!check(bool(condition), text)) return false; } while (false)
    auto* root = app.root();
    auto& connection = app.connection();
    auto& transfers = app.fileTransfers();
    demo::DemoDevice peer;
    demo::DemoDevice::Options options;
    options.paused = true;
    options.deviceId = QStringLiteral("CLOSE-DURING-WRITE");
    const auto connects = [&] {
        const bool there = connection.connectTcpReference(QStringLiteral("127.0.0.1"), peer.port()) &&
               await([&] { return connection.ready() && !connection.busy() && app.deviceFiles().available() && !app.deviceFiles().loading() &&
                   connection.identityState() == telemetry::integration::qt::ConnectionSession::IdentityState::Known; });
        // Every connection begins at Read-only.
        app.device().setAllowMutations(true);
        return there && app.device().allowMutations();
    };
    REQUIRE(peer.start(options) && connects(), "a real localhost device with files is connected");
    REQUIRE(call(root, "activateProject", QDir(folder).filePath(QStringLiteral("W/W.tproj")), true).toBool() &&
            await([&] { return app.project().active() && !root->property("projectChanging").toBool(); }), "a project is open");
    const auto listed = app.deviceFiles().fileAt(app.deviceFiles().indexOfPath(QStringLiteral("/config/settings.csv")));
    const auto path = listed.value(QStringLiteral("path")).toString();
    const auto deviceFolder = call(root, "deviceFolder").toString();
    const auto local = transfers.localPathFor(deviceFolder, path);
    REQUIRE(!path.isEmpty() && !deviceFolder.isEmpty() &&
            transfers.download(path, listed.value(QStringLiteral("fileIndex")).toInt(), listed.value(QStringLiteral("size")).toULongLong(), local) >= 0 &&
            await([&] { return transfers.activeCount() == 0 && QFileInfo::exists(local); }), "a file of the device is copied into the project");
    // The question itself, opened by hand: its default is to wait.
    auto* asked = root->findChild<QObject*>(QStringLiteral("closeDuringWriteDialog"));
    REQUIRE(asked, "the question exists");
    QMetaObject::invokeMethod(asked, "open");
    REQUIRE(await([&] { return asked->property("opened").toBool(); }), "the question opens");
    auto* wait = footerButton(asked, QStringLiteral("Wait for it to end"));
    REQUIRE(wait && wait->property("accented").toBool() && wait->property("focus").toBool(),
            "its default, the one with the focus and the accent, is to wait for the write to end");
    REQUIRE(footerButton(asked, QStringLiteral("Close now")) && footerButton(asked, QStringLiteral("Cancel")),
            "closing now and cancelling are explicit choices");
    QMetaObject::invokeMethod(asked, "reject");
    REQUIRE(await([&] { return !asked->property("visible").toBool(); }), "it closes");
    // The user waits, and the write is not written: the window stays, with
    // what happened on the screen, and closes only when asked again.
    const auto prepares = [&](const QString& devicePath, bool changedOnDevice) {
        const auto copy = transfers.localPathFor(deviceFolder, devicePath);
        const auto file = app.deviceFiles().fileAt(app.deviceFiles().indexOfPath(devicePath));
        QMetaObject::invokeMethod(root, "openDeviceFileAs", Q_ARG(QVariant, QVariant(file)), Q_ARG(QVariant, QString()), Q_ARG(QVariant, QVariant()));
        // A copy changed by an earlier write here is asked about: replaced.
        expression(root, QStringLiteral("if (replaceCopy.visible) { replaceCopy.close(); replaceCopy.replaceRequested(replaceCopy.question) }"));
        if (!await([&] { auto* opened = app.openFiles().contentFor(copy); return opened && opened->loaded() && transfers.activeCount() == 0; }))
            return false;
        auto* opened = app.openFiles().contentFor(copy);
        auto known = read(copy);
        opened->setEditing(true);
        // Other than what the device has, which an earlier write here may have left: the same bytes are not written.
        if (!opened->overwrite(0, QByteArray(known.startsWith('Z') ? "Y" : "Z")) || !opened->save().isEmpty()) return false;
        if (changedOnDevice) {
            known[1] = char(known[1] ^ 0x20);
            (void)ux::DeviceBytes::keepBytes(deviceFolder, copy, devicePath, known, QDateTime::currentDateTime());
        }
        return true;
    };
    const auto starts = [&](const QString& devicePath) {
        const auto copy = transfers.localPathFor(deviceFolder, devicePath);
        expression(root, QStringLiteral("deviceWriter.start(viewerDock.pages.itemAt(openFiles.rowOf('%1')))").arg(copy));
        return transfers.uploading(copy);
    };
    const auto writes = [&](const QString& devicePath, bool changedOnDevice) { return prepares(devicePath, changedOnDevice) && starts(devicePath); };
    const auto choose = [&](const char* button) {
        return QMetaObject::invokeMethod(footerButton(asked, QString::fromLatin1(button)), "clicked");
    };
    REQUIRE(writes(QStringLiteral("/data/capture.bin"), false) && !window.close() && asked->property("visible").toBool() &&
            choose("Wait for it to end") && root->property("closingAfterWrite").toBool(), "a large file is being written, and the user waits");
    {
        QObject context;
        bool dropped = false;
        QObject::connect(&connection, &telemetry::integration::qt::ConnectionSession::progressed, &context, [&] {
            const auto last = transfers.index(transfers.rowCount() - 1);
            if (dropped || transfers.data(last, ux::DeviceFileTransfers::StepRole).toInt() != int(ux::DeviceFileTransfers::Step::Write) ||
                transfers.data(last, ux::DeviceFileTransfers::ReceivedRole).toULongLong() == 0) return;
            dropped = true;
            QMetaObject::invokeMethod(&connection, [&] { connection.disconnect(); }, Qt::QueuedConnection);
        });
        REQUIRE(await([&] { return dropped && transfers.activeCount() == 0; }), "the connection is lost part way");
    }
    settle(400);
    auto* partial = root->findChild<QObject*>(QStringLiteral("writeToDevicePartial"));
    check(transfers.outcomeAt(transfers.rowCount() - 1) == int(ux::DeviceFileTransfers::Outcome::Partial) && window.isVisible() &&
          !root->property("quitting").toBool(), "a write that stopped part way does not close the window");
    REQUIRE(window.isVisible() && partial && partial->property("visible").toBool() &&
            partial->property("title").toString() == QStringLiteral("Writing capture.bin stopped part way"), "what happened is on the screen");
    check(!root->property("closingAfterWrite").toBool(), "and the wish to close is forgotten");
    QMetaObject::invokeMethod(partial, "reject");
    REQUIRE(connects(), "connected again");
    // Every byte is written, and the connection ends before the device has kept them: nobody knows whether it did.
    REQUIRE(writes(QStringLiteral("/data/capture.bin"), false) && !window.close() && asked->property("visible").toBool() &&
            choose("Wait for it to end") && root->property("closingAfterWrite").toBool(), "the large file again, and the user waits");
    {
        QObject context;
        bool dropped = false;
        QObject::connect(&transfers, &QAbstractItemModel::dataChanged, &context, [&] {
            const auto last = transfers.index(transfers.rowCount() - 1);
            if (dropped || transfers.data(last, ux::DeviceFileTransfers::StepRole).toInt() != int(ux::DeviceFileTransfers::Step::Save)) return;
            dropped = true;
            QMetaObject::invokeMethod(&connection, [&] { connection.disconnect(); }, Qt::QueuedConnection);
        });
        REQUIRE(await([&] { return dropped && transfers.activeCount() == 0; }), "the connection ends before the device has kept the file");
    }
    settle(400);
    check(transfers.outcomeAt(transfers.rowCount() - 1) == int(ux::DeviceFileTransfers::Outcome::NotChecked) && window.isVisible() &&
          !root->property("quitting").toBool(), "a write that was not checked does not close the window");
    check(!root->property("closingAfterWrite").toBool() && KDDockWidgets::Core::DockWidget::byName(QStringLiteral("telemetry.transfers"))->isCurrentTab(),
          "Transfers says what is known of it");
    REQUIRE(connects(), "connected again");
    // The second of two writes is cancelled before its turn: it was never written.
    REQUIRE(prepares(path, false) && writes(QStringLiteral("/data/capture.bin"), false) && starts(path) && !window.close() && asked->property("visible").toBool() &&
            choose("Wait for it to end") && root->property("closingAfterWrite").toBool(), "two writes, and the user waits for both");
    transfers.cancel(transfers.rowCount() - 1);
    check(!root->property("closingAfterWrite").toBool(), "one of them is cancelled in Transfers: the wish to close is forgotten");
    REQUIRE(await([&] { return transfers.activeCount() == 0; }), "the other one is written");
    settle(400);
    check(window.isVisible() && !root->property("quitting").toBool(), "and does not close the window");
    // It ends otherwise while the question about closing still stands.
    REQUIRE(writes(path, true) && !window.close() && asked->property("visible").toBool(), "another write, and the window is closed again");
    auto* conflict = root->findChild<QObject*>(QStringLiteral("writeToDeviceConflict"));
    REQUIRE(await([&] { return transfers.activeCount() == 0; }) && await([&] { return conflict && conflict->property("visible").toBool(); }),
            "the device's file had changed: nothing was written, and that is asked");
    settle();
    check(!asked->property("visible").toBool(), "nothing is being written any more, so the question about closing goes");
    if (auto* late = footerButton(asked, QStringLiteral("Wait for it to end"))) QMetaObject::invokeMethod(late, "clicked");
    settle(300);
    REQUIRE(window.isVisible() && conflict->property("visible").toBool(), "the window stays open with that question");
    QMetaObject::invokeMethod(conflict, "reject");
    settle();
    root->setProperty("closingAfterWrite", false);
    // An unsaved editor, so a close that is approved to cut the write goes on to ask about it.
    const auto note = app.project().filePath(QStringLiteral("files/note.txt"));
    REQUIRE(put(note, QByteArray("original")) && call(root, "openLocalFile", note).toInt() >= 0 &&
            await([&] { auto* opened = app.openFiles().contentFor(note); return opened && opened->loaded(); }), "a local document is open");
    auto* content = app.openFiles().contentFor(note);
    content->setEditing(true);
    REQUIRE(content->overwrite(0, QByteArray("X")) && content->modified(), "with a change not saved");
    // The write runs on the event loop: from here to the choice nothing is processed.
    const auto row = transfers.upload(path, listed.value(QStringLiteral("fileIndex")).toInt(), local, deviceFolder, true, nullptr);
    REQUIRE(row >= 0 && transfers.uploading(local), "writing it back to the device is in progress");
    const bool refused = !window.close();
    const bool asks = asked->property("visible").toBool();
    QMetaObject::invokeMethod(asked, "reject");
    const bool cancelled = window.isVisible() && !root->property("quitting").toBool();
    const bool refusedAgain = !window.close() && asked->property("visible").toBool();
    check(refused && window.isVisible() && asks, "closing the window during the write is refused, and asks");
    check(cancelled, "Cancel closes nothing");
    check(refusedAgain, "closing again asks again");
    // "Close now" approves one close only: Cancel at the unsaved question takes the approval away.
    QMetaObject::invokeMethod(footerButton(asked, QStringLiteral("Close now")), "clicked");
    const auto approval = [&] { return expression(root, QStringLiteral("closeApprovals.length > 0")).toBool(); };
    const bool approved = approval();
    const bool goesOn = !window.close();
    auto* unsaved = root->findChild<QObject*>(QStringLiteral("unsavedChangesDialog"));
    const bool unsavedAsked = unsaved && unsaved->property("visible").toBool();
    if (unsaved) QMetaObject::invokeMethod(unsaved, "reject");
    check(approved && goesOn && unsavedAsked, "Close now goes on to the unsaved question");
    check(!approval() && window.isVisible(), "Cancelling it takes the approval away");
    const bool asksAgain = !window.close() && asked->property("visible").toBool();
    check(asksAgain && transfers.uploading(local), "the next close asks about the write again");
    app.openFiles().discardAll();
    REQUIRE(app.openFiles().modifiedNames().isEmpty(), "the change is given up, so the last close has nothing else to ask");
    QMetaObject::invokeMethod(footerButton(asked, QStringLiteral("Wait for it to end")), "clicked");
    const bool stillOpen = window.isVisible() && transfers.uploading(local);
    check(stillOpen && root->property("closingAfterWrite").toBool(), "Wait keeps the window open while the write runs");
    bool whileWriting = false;
    const auto watcher = QObject::connect(&window, &QQuickWindow::visibleChanged, &window, [&] {
        if (!window.isVisible()) whileWriting = transfers.activeCount() > 0;
    });
    REQUIRE(await([&] { return !window.isVisible(); }), "the window closes once the write has ended");
    QObject::disconnect(watcher);
    REQUIRE(!whileWriting && transfers.activeCount() == 0 && transfers.stateAt(row) == int(ux::DeviceFileTransfers::State::Written),
            "and not before: nothing was cut, and the file is written");
    std::printf("Close during write: %u checks\n", checks);
    return true;
#undef REQUIRE
}

#include "ProjectDataCheck.moc"
