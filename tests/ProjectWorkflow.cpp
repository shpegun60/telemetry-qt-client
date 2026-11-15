// Exercise the actual shared actions, local import, Viewer and project changes. MIT.
#include "ProjectWorkflow.hpp"
#include "ProjectFiles.hpp"
#include "App.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/FileContent.hpp>
#include <Telemetry/UX/UndoHistory.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QThread>
#include <QtCore/QItemSelectionModel>
#include <QtCore/QScopeGuard>
#include <QtCore/QPointer>
#include <QtCore/QPersistentModelIndex>
#include <QtGui/QGuiApplication>
#include <QtGui/QClipboard>
#include <QtGui/QKeyEvent>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQml/QQmlEngine>
#include <QtQml/QJSValue>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <cstdio>
#include <functional>
#include <vector>
#include <utility>

namespace {
bool await(const std::function<bool()>& done)
{
    QElapsedTimer time;
    time.start();
    while (!done() && time.elapsed() < 15000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
    return done();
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
bool put(const QString& path, const QByteArray& bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}
QByteArray read(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}
QObject* named(QObject* root, const char* name) { return root->findChild<QObject*>(QLatin1String(name)); }
QQuickItem* rowNamed(QQuickItem* item, const QString& name)
{
    if (!item || !item->isVisible()) return nullptr;
    if (item->objectName() == QStringLiteral("projectFileRow") && item->property("name").toString() == name &&
        item->width() > 0 && item->height() > 0) return item;
    for (auto* child : item->childItems())
        if (auto* found = rowNamed(child, name)) return found;
    return nullptr;
}
void collectItems(QQuickItem* item, const QString& name, std::vector<QPointer<QQuickItem>>& found)
{
    if (!item) return;
    if (item->objectName() == name) found.push_back(item);
    for (auto* child : item->childItems()) collectItems(child, name, found);
}
QVariant expression(QObject* object, const QString& source)
{
    QQmlExpression code(qmlContext(object), object, source);
    return code.evaluate();
}
} // namespace

bool runProjectWorkflowCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder,
                             const QString& screenshot)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool ok, const char* message) {
        ++checks;
        std::printf("project workflow %s: %s\n", ok ? "PASS" : "FAIL", message);
        if (!ok) ++failed;
        return ok;
    };
    auto* root = app.root();
    const auto first = folder + QStringLiteral("/Bench A");
    const auto second = folder + QStringLiteral("/Bench B");
    const auto outside = folder + QStringLiteral("/outside.txt");
    if (!check(!app.project().active() && !app.connection().ready() && put(outside, QByteArray("source\n")),
               "startup needs neither a connection nor an implicit disk project")) return false;
    call(root, "openLocalFile", outside);
    auto* required = named(root, "projectRequiredDialog");
    check(required && required->property("visible").toBool() && !app.projectImport().active() && app.openFiles().count() == 0,
          "opening an external file asks for a project before creating any copy");
    if (required) QMetaObject::invokeMethod(required, "reject");
    if (!check(call(root, "activateProject", first, true).toBool() &&
               await([&] { return app.project().active() && !root->property("projectChanging").toBool(); }),
               "New project activates checked storage through the real window")) return false;
    check(app.project().rootPath() == QFileInfo(first).canonicalFilePath() &&
          app.workspaceState().savedPath(QStringLiteral("measure")).startsWith(app.project().stateRoot() + QLatin1Char('/')) &&
          !app.connection().ready(), "layout is inside the project and creating it never connects");
    check(app.openFiles().count() == 0, "cancelling the earlier Open does not resume it after New project");
    const auto note = app.project().filePath(QStringLiteral("files/notes.txt"));
    if (!check(put(note, QByteArray("alpha\nbeta\n")) && call(root, "openLocalFile", note).toInt() >= 0 &&
               await([&] { auto* content = app.openFiles().contentFor(note); return content && content->loaded(); }),
               "a project file opens in the existing Viewer")) return false;
    auto* content = app.openFiles().contentFor(note);
    auto* settingsAction = named(root, "commandProjectSettings");
    if (settingsAction) QMetaObject::invokeMethod(settingsAction, "trigger");
    auto* settings = named(root, "projectSettingsDialog");
    auto* name = named(root, "projectSettingsName");
    check(settings && name && await([&] { return settings->property("visible").toBool(); }),
          "the shared Project settings action opens the real dialog");
    if (name) name->setProperty("text", QStringLiteral("Voltage bench"));
    if (settings) QMetaObject::invokeMethod(settings, "saveName");
    check(app.project().name() == QStringLiteral("Voltage bench") && app.project().rootPath() == QFileInfo(first).canonicalFilePath() &&
          window.title().contains(QStringLiteral("Voltage bench")) && settings && !settings->property("visible").toBool(),
          "Save changes the display name and title without moving the folder");

    content->setEditing(true);
    if (!check(content->overwrite(0, QByteArray("X")) && content->modified(), "the editor has deliberate unsaved changes")) return false;
    check(call(root, "openLocalFile", note).toInt() == app.openFiles().rowOf(note) && content->modified() &&
          app.openFiles().contentFor(note) == content && read(note) == QByteArray("alpha\nbeta\n"),
          "reopening an existing local file focuses its draft without reloading disk bytes");
    call(root, "activateProject", second, true);
    auto* unsaved = named(root, "unsavedChangesDialog");
    check(unsaved && unsaved->property("visible").toBool() && app.project().rootPath() == QFileInfo(first).canonicalFilePath() &&
          !QFileInfo::exists(second), "project switching asks before losing an edited document");
    if (unsaved) QMetaObject::invokeMethod(unsaved, "reject");
    check(content->modified() && read(note) == QByteArray("alpha\nbeta\n") && app.openFiles().count() == 1,
          "Cancel keeps the old project, document and disk bytes");
    check(content->save().isEmpty() && read(note) == QByteArray("Xlpha\nbeta\n"), "Save writes only the project copy");
    call(root, "openLocalFile", outside);
    if (!check(await([&] { return !app.projectImport().active() && app.openFiles().count() == 2; }),
               "external Open imports asynchronously and opens its project copy once")) return false;
    const auto imported = app.project().filePath(QStringLiteral("imports/outside.txt"));
    check(app.openFiles().rowOf(imported) >= 0 && read(imported) == read(outside) && read(outside) == QByteArray("source\n"),
          "the source is unchanged and the editable copy lives under imports");
    auto* explorer = named(root, "filesExplorer");
    check(explorer && app.projectFiles().rootPath() == app.project().rootPath() &&
          expression(explorer, QStringLiteral("project.active && projectFiles.ready")).toBool(),
          "Files contains the real local project model alongside the independent device source");
    // The Device tree's values (PV-2) are saved with the project, and put back.
    check(expression(root, QStringLiteral("treePanel.previewIntervalMs = 5000; treePanel.previewValues = true; true")).toBool(),
          "the Device tree's values can be turned on every 5 s");
    check(call(root, "saveProject").toBool() && app.project().state().value(QStringLiteral("openFiles")).toList().size() == 2,
          "Save project captures both local documents using project-relative paths");
    const auto previews = app.project().state().value(QStringLiteral("devicePreviews")).toMap();
    check(previews.value(QStringLiteral("values")).toBool() && previews.value(QStringLiteral("intervalMs")).toInt() == 5000,
          "the project keeps the Device tree's values and their interval");
    check(expression(root, QStringLiteral("treePanel.previewValues = false; treePanel.previewIntervalMs = 2000; true")).toBool(),
          "the values are turned off again");
    call(root, "restoreDevicePreviews", previews);
    check(expression(root, QStringLiteral("treePanel.previewValues && treePanel.previewIntervalMs === 5000")).toBool(),
          "a saved project turns the values back on at its interval");
    call(root, "restoreDevicePreviews", QVariantMap{{QStringLiteral("values"), true}, {QStringLiteral("intervalMs"), 50}});
    check(expression(root, QStringLiteral("treePanel.previewValues && treePanel.previewIntervalMs === 5000")).toBool(),
          "an interval outside 1 to 10 s is not taken");
    call(root, "restoreDevicePreviews", QVariantMap{});
    check(expression(root, QStringLiteral("!treePanel.previewValues")).toBool(), "a project that saved none keeps them off");
    // The live Plot (LP-1f): the curves chosen and their looks are saved
    // with the project, and plotted again in their order.
    check(expression(root, QStringLiteral(
              "device.watchTraces.plot('device.A') === '' && device.watchTraces.plot('device.B') === '' && "
              "device.watchTraces.setAppearance('device.B', '#ff7e8f', 100, 0.5)")).toBool(),
          "two curves are plotted, one scaled and coloured");
    check(call(root, "saveProject").toBool(), "Save project keeps the Plot");
    const auto livePlot = app.project().state().value(QStringLiteral("livePlot")).toMap();
    check(livePlot.value(QStringLiteral("plotted")).toStringList() == QStringList({QStringLiteral("device.A"), QStringLiteral("device.B")}),
          "the project keeps the chosen curves in order");
    check(expression(root, QStringLiteral(
              "device.watchTraces.unplot('device.A'); device.watchTraces.unplot('device.B'); "
              "device.watchTraces.setAppearance('device.B', '', 1, 0)")).toBool(),
          "the Plot is emptied");
    check(call(root, "restoreLivePlot", livePlot).toBool() &&
              expression(root, QStringLiteral(
                  "device.watchTraces.plotted.join(',') === 'device.A,device.B' && "
                  "device.watchTraces.multiplier('device.B') === 100 && device.watchTraces.color('device.B') === '#ff7e8f'")).toBool(),
          "a saved project plots its curves again, with their looks");
    check(call(root, "restoreLivePlot", QVariantMap{}).toBool() &&
              expression(root, QStringLiteral("device.watchTraces.plotted.length === 0")).toBool(),
          "a project that saved no Plot starts with an empty one");
    const auto saved = read(app.project().filePath(QStringLiteral(".telemetry/project.json")));
    check(!saved.contains(first.toUtf8()) && !saved.contains(outside.toUtf8()) &&
          QJsonDocument::fromJson(saved).object().value(QStringLiteral("format")) == QStringLiteral("telemetry-project"),
          "the manifest has a versioned format and no absolute document paths");
    // Capture the actual nested views, including hidden Hex mode, before the
    // owner closes its documents. This verifies ordering, not just final idle.
    struct ClosingPresentation {
        QString localFile;
        QPointer<telemetry::ux::FileContent> content;
        QPointer<QQuickItem> viewer;
        std::vector<QPointer<QQuickItem>> inspectors;
    };
    std::vector<ClosingPresentation> closing;
    const auto documentsBeforeClose = app.openFiles().count();
    if (!check(await([&] {
            closing.clear();
            std::vector<QPointer<QQuickItem>> viewers;
            collectItems(window.contentItem(), QStringLiteral("fileViewer"), viewers);
            for (const auto& viewer : viewers) {
                const auto local = expression(viewer, QStringLiteral("content ? content.localFile : ''")).toString();
                auto* file = app.openFiles().contentFor(local);
                if (!file || file->retiring()) continue;
                ClosingPresentation held{local, file, viewer, {}};
                collectItems(viewer, QStringLiteral("hexInspectorRows"), held.inspectors);
                if (held.inspectors.empty()) return false;
                for (const auto& rows : held.inspectors)
                    if (!rows || rows->property("count").toInt() <= 0 ||
                        expression(rows, QStringLiteral("model === null || typeof model === 'undefined'")).toBool()) return false;
                closing.push_back(std::move(held));
            }
            return documentsBeforeClose == 2 && int(closing.size()) == documentsBeforeClose;
        }), "both real Viewer delegates have populated inspector models before project close")) return false;
    int observedRetirements = 0;
    bool retiredBeforeRows = true;
    const auto retirementObserver = QObject::connect(&app.openFiles(), &QAbstractItemModel::rowsAboutToBeRemoved,
        root, [&](const QModelIndex&, int firstRow, int lastRow) {
            for (const auto& held : closing) {
                const int row = app.openFiles().rowOf(held.localFile);
                if (row < firstRow || row > lastRow) continue;
                ++observedRetirements;
                bool ready = held.content && held.content->retiring() && held.viewer &&
                             held.viewer->property("retiring").toBool();
                for (const auto& rows : held.inspectors)
                    ready = ready && rows && rows->property("count").toInt() == 0 &&
                        expression(rows, QStringLiteral("model === null || typeof model === 'undefined'")).toBool();
                retiredBeforeRows = retiredBeforeRows && ready;
            }
        });
    const auto releaseRetirementObserver = qScopeGuard([&] { QObject::disconnect(retirementObserver); });
    // The workspace's steps are a project's (UR-1): a switch with none to
    // lose says nothing of them.
    auto* statusBar = named(root, "statusPassing");
    const auto said = [&] { return statusBar ? statusBar->property("text").toString() : QString(); };
    app.workspaceHistory().clear();
    check(call(root, "activateProject", second, true).toBool() &&
          await([&] { return !root->property("projectChanging").toBool() && app.project().rootPath() == QFileInfo(second).canonicalFilePath(); }) &&
          app.openFiles().count() == 0, "a second project has its own files and layout without reconnecting");
    check(statusBar && !said().contains(QStringLiteral("Earlier changes")),
          "a project switch with no steps to lose says nothing of Undo");
    check(observedRetirements == documentsBeforeClose && retiredBeforeRows,
          "content, Viewer and nested inspector models retire synchronously before each row removal");
    QObject::disconnect(retirementObserver);
    // A step of this project's: the switch drops it, and says so once.
    telemetry::ux::UndoHistory::declareKind(QStringLiteral("check.project"));
    telemetry::ux::UndoFunctions target([](const QString&, const QVariantMap&, const QStringList&) {
        return telemetry::ux::UndoOutcome{};
    }, [] { return QString(); });
    app.workspaceHistory().record(QStringLiteral("Add device.Voltage to the Watchlist"),
                                  {telemetry::ux::UndoPart{&target, QStringLiteral("check.project"),
                                                           {{QStringLiteral("k"), 0}}, {{QStringLiteral("k"), 1}}}});
    const bool stepBefore = app.workspaceHistory().canUndo();
    check(call(root, "activateProject", first, false).toBool() &&
          await([&] { return !root->property("projectChanging").toBool() && app.openFiles().count() == 2; }) &&
          app.project().name() == QStringLiteral("Voltage bench"), "Open project restores name and local documents");
    check(stepBefore && app.workspaceHistory().count() == 0 &&
          said() == QStringLiteral("Opened Voltage bench. Earlier changes can no longer be undone."),
          "the other project's steps go with it, said once in the status line");
    check(!app.connection().ready() && !app.device().watchActive(), "restoring a workspace never starts a device or polling");
    call(root, "showPanelByName", QStringLiteral("files"));
    auto* localTree = qobject_cast<QQuickItem*>(named(root, "projectFilesTree"));
    if (check(await([&] { return localTree && rowNamed(localTree, QStringLiteral("files")); }),
              "a visible Project folder delegate has real geometry and a readable name")) {
        auto* directoryRow = rowNamed(localTree, QStringLiteral("files"));
        QMetaObject::invokeMethod(localTree, "expand", Q_ARG(int, directoryRow->property("row").toInt()));
        if (check(await([&] { return rowNamed(localTree, QStringLiteral("notes.txt")); }),
                  "expanding Project files shows the actual local filename and type icon")) {
            auto* localRow = rowNamed(localTree, QStringLiteral("notes.txt"));
            const auto modelIndex = expression(localRow, QStringLiteral("treeView.modelIndex(Qt.point(0,row))")).value<QModelIndex>();
            auto* selected = qvariant_cast<QItemSelectionModel*>(localTree->property("selectionModel"));
            if (selected) selected->setCurrentIndex(modelIndex, QItemSelectionModel::ClearAndSelect);
            localTree->forceActiveFocus();
            QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QGuiApplication::sendEvent(&window, &enter);
            check(modelIndex.isValid() && app.openFiles().rowOf(note) >= 0 && app.openFiles().count() == 2,
                  "Enter opens the selected Project file through the existing Viewer without a duplicate tab");
        }
    }
    // A context menu borrows a plain proxy index. It must release that index
    // synchronously before a watcher/model structural change invalidates it.
    {
        auto* panel = named(root, "projectExplorer");
        auto* menu = named(root, "projectFileMenu");
        auto* draft = app.openFiles().contentFor(note);
        const auto target = app.project().filePath(QStringLiteral("files/context-target.txt"));
        const auto sibling = app.project().filePath(QStringLiteral("files/context-sibling.txt"));
        const auto inserted = app.project().filePath(QStringLiteral("files/000-context-added.txt"));
        const auto originalClipboard = QGuiApplication::clipboard()->text();
        const auto clipboardMarker = QStringLiteral("Project context lifetime sentinel");
        QGuiApplication::clipboard()->setText(clipboardMarker);
        const auto restoreClipboard = qScopeGuard([&] { QGuiApplication::clipboard()->setText(originalClipboard); });
        if (!check(panel && menu && draft && put(target, "target\n") && put(sibling, "sibling\n") &&
                   await([&] { return rowNamed(localTree, QStringLiteral("context-target.txt")) &&
                                      rowNamed(localTree, QStringLiteral("context-sibling.txt")); }),
                   "context lifecycle fixture has two real watched project files")) return false;
        draft->setEditing(true);
        const auto cleanBytes = draft->bytes();
        if (!check(draft->overwrite(0, "Z") && draft->modified(),
                   "an unrelated Viewer draft remains active during context-menu changes")) return false;
        const auto draftBytes = draft->bytes();
        const auto restoreDraft = qScopeGuard([&] { draft->discard(); });
        const auto openCount = app.openFiles().count();
        const auto transferCount = app.fileTransfers().rowCount();
        const auto warningCount = app.warnings();
        QJSValue observations = app.engine().newObject();
        observations.setProperty(QStringLiteral("opens"), 0);
        observations.setProperty(QStringLiteral("reveals"), 0);
        observations.setProperty(QStringLiteral("closedClear"), true);
        auto attach = app.engine().evaluate(QStringLiteral(R"JS((function(panel, menu, state) {
            function opened() { ++state.opens }
            function revealed() { ++state.reveals }
            function closing() {
                state.closedClear = state.closedClear && panel.contextIndex === null &&
                                    panel.contextPath.length === 0 && !panel.contextDirectory
            }
            panel.localFileRequested.connect(opened)
            panel.showInFolderRequested.connect(revealed)
            menu.aboutToHide.connect(closing)
            return function() {
                panel.localFileRequested.disconnect(opened)
                panel.showInFolderRequested.disconnect(revealed)
                menu.aboutToHide.disconnect(closing)
            }
        }))JS"));
        auto detach = attach.call({app.engine().newQObject(panel), app.engine().newQObject(menu), observations});
        if (!check(detach.isCallable(), "real menu signals are observed without changing the production API")) return false;
        const auto releaseSignals = qScopeGuard([&] { detach.call(); });
        const auto cleared = [&] {
            return expression(panel, QStringLiteral("contextIndex === null && contextPath.length === 0 && !contextDirectory")).toBool();
        };
        int removing = 0, inserting = 0, layouts = 0, resets = 0;
        bool clearedBeforeChange = true, safeAfterChange = true;
        std::vector<QMetaObject::Connection> subscriptions;
        const auto observeBefore = [&](int& count) {
            ++count;
            clearedBeforeChange = clearedBeforeChange && cleared();
        };
        const auto observeAfter = [&] {
            safeAfterChange = safeAfterChange && cleared() &&
                expression(panel, QStringLiteral("checkedContextPath()")).toString().isEmpty();
        };
        auto& model = app.projectFiles();
        subscriptions.push_back(QObject::connect(&model, &QAbstractItemModel::rowsAboutToBeRemoved, panel,
            [&] { observeBefore(removing); }));
        subscriptions.push_back(QObject::connect(&model, &QAbstractItemModel::rowsAboutToBeInserted, panel,
            [&] { observeBefore(inserting); }));
        subscriptions.push_back(QObject::connect(&model, &QAbstractItemModel::layoutAboutToBeChanged, panel,
            [&] { observeBefore(layouts); }));
        subscriptions.push_back(QObject::connect(&model, &QAbstractItemModel::modelAboutToBeReset, panel,
            [&] { observeBefore(resets); }));
        subscriptions.push_back(QObject::connect(&model, &QAbstractItemModel::rowsRemoved, panel, observeAfter));
        subscriptions.push_back(QObject::connect(&model, &QAbstractItemModel::rowsInserted, panel, observeAfter));
        subscriptions.push_back(QObject::connect(&model, &QAbstractItemModel::layoutChanged, panel, observeAfter));
        subscriptions.push_back(QObject::connect(&model, &QAbstractItemModel::modelReset, panel, observeAfter));
        const auto releaseModel = qScopeGuard([&] {
            for (const auto& connection : subscriptions) QObject::disconnect(connection);
        });
        const auto openMenu = [&](const QString& filename) {
            if (!await([&] { return rowNamed(localTree, filename); })) return false;
            auto* row = rowNamed(localTree, filename);
            const auto index = expression(row, QStringLiteral("treeView.modelIndex(Qt.point(0,row))")).value<QModelIndex>();
            auto* selection = qvariant_cast<QItemSelectionModel*>(localTree->property("selectionModel"));
            if (!index.isValid() || !selection) return false;
            selection->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect);
            window.requestActivate();
            localTree->forceActiveFocus();
            QKeyEvent press(QEvent::KeyPress, Qt::Key_F10, Qt::ShiftModifier);
            QKeyEvent release(QEvent::KeyRelease, Qt::Key_F10, Qt::ShiftModifier);
            QGuiApplication::sendEvent(&window, &press);
            QGuiApplication::sendEvent(&window, &release);
            return await([&] { return menu->property("visible").toBool(); }) &&
                !expression(panel, QStringLiteral("checkedContextPath()")).toString().isEmpty();
        };
        const auto disabled = [&] {
            for (const char* name : {"projectFileMenuOpen", "projectFileMenuCopyPath", "projectFileMenuReveal"}) {
                auto* action = named(root, name);
                if (!action || action->property("enabled").toBool()) return false;
            }
            return true;
        };
        const bool removeMenu = openMenu(QStringLiteral("context-target.txt"));
        const QPersistentModelIndex removedIndex(expression(panel, QStringLiteral("contextIndex")).value<QModelIndex>());
        auto before = removing;
        const auto removeLayouts = layouts, removeResets = resets;
        const bool removedTarget = removeMenu && QFile::remove(target);
        // QFileSystemModel's asynchronous update can reach this sorted proxy
        // as either a row removal or a layout invalidation. Both invalidate a
        // borrowed plain QModelIndex, and the before-change observers above
        // must see it released in either case. File disappearance alone is not
        // sufficient: wait for that real model notification and the new tree.
        const bool removalObserved = removedTarget &&
            await([&] { return (removing > before || layouts > removeLayouts || resets > removeResets) &&
                               !menu->property("visible").toBool() &&
                               model.pathAt(removedIndex).isEmpty(); });
        std::printf("project context removal: menu=%d removed=%d signal=%d removing=%d layouts=%d resets=%d visible=%d cleared=%d disabled=%d identityActionable=%d\n",
                    removeMenu, removedTarget, removalObserved, removing - before,
                    layouts - removeLayouts, resets - removeResets,
                    menu->property("visible").toBool(), cleared(), disabled(),
                    !model.pathAt(removedIndex).isEmpty());
        check(removeMenu && removedTarget && removalObserved && cleared() && disabled(),
              "removing the menu target releases it before model invalidation and disables file actions");
        const bool insertMenu = openMenu(QStringLiteral("context-sibling.txt"));
        const QPersistentModelIndex insertionParent(expression(panel, QStringLiteral("contextIndex")).value<QModelIndex>().parent());
        before = inserting;
        const auto insertLayouts = layouts, insertResets = resets;
        const bool insertedSibling = insertMenu && put(inserted, "inserted\n");
        const auto insertedInModel = [&] {
            for (int row = 0; row < model.rowCount(insertionParent); ++row) {
                const auto index = model.index(row, 0, insertionParent);
                if (model.data(index, telemetry_client::ProjectFilesModel::NameRole) == QStringLiteral("000-context-added.txt") &&
                    model.filePathAt(index) == inserted) return true;
            }
            return false;
        };
        const bool insertionObserved = insertedSibling &&
            await([&] { return (inserting > before || layouts > insertLayouts || resets > insertResets) &&
                               !menu->property("visible").toBool() &&
                               insertedInModel(); });
        std::printf("project context insertion: menu=%d inserted=%d signal=%d inserting=%d layouts=%d resets=%d visible=%d cleared=%d disabled=%d\n",
                    insertMenu, insertedSibling, insertionObserved, inserting - before,
                    layouts - insertLayouts, resets - insertResets,
                    menu->property("visible").toBool(), cleared(), disabled());
        check(insertMenu && insertedSibling && insertionObserved && cleared() && disabled(),
              "inserting an earlier sibling releases the plain index before row identity changes");
        before = layouts;
        const bool sortMenu = openMenu(QStringLiteral("context-sibling.txt"));
        if (sortMenu) model.sort(0, Qt::DescendingOrder);
        check(sortMenu && await([&] { return layouts > before && !menu->property("visible").toBool(); }) && cleared() && disabled(),
              "a real proxy sort clears the context target before layout invalidation");
        model.sort(0, Qt::AscendingOrder);
        before = resets;
        const bool resetMenu = openMenu(QStringLiteral("context-sibling.txt"));
        // Isolate the model boundary without asking the host to discard the live draft.
        if (resetMenu) model.setProjectRoot(second);
        check(resetMenu && resets > before && cleared() && disabled() && !menu->property("visible").toBool(),
              "replacing the local-files root clears an open menu before resetting proxy indexes");
        model.setProjectRoot(first);
        check(await([&] { return rowNamed(localTree, QStringLiteral("files")); }), "the original project tree returns after the isolated root reset");
        if (auto* row = rowNamed(localTree, QStringLiteral("files")))
            QMetaObject::invokeMethod(localTree, "expand", Q_ARG(int, row->property("row").toInt()));
        check(openMenu(QStringLiteral("context-sibling.txt")), "reopening after a reset resolves a fresh current-model target");
        call(panel, "clearContext");
        check(clearedBeforeChange && safeAfterChange && observations.property(QStringLiteral("closedClear")).toBool(),
              "about-to observers, late bindings and popup-close observers always see a released target");
        check(observations.property(QStringLiteral("opens")).toInt() == 0 && observations.property(QStringLiteral("reveals")).toInt() == 0 &&
              QGuiApplication::clipboard()->text() == clipboardMarker && app.openFiles().count() == openCount &&
              app.fileTransfers().rowCount() == transferCount && !app.connection().ready() && !app.device().watchActive(),
              "model changes dispatch no file action, transfer, connection or polling operation");
        check(app.openFiles().contentFor(note) == draft && draft->modified() && draft->bytes() == draftBytes && read(note) == cleanBytes &&
              app.warnings() == warningCount, "the current document draft and disk bytes survive with no QML warnings");
        QFile::remove(sibling);
        QFile::remove(inserted);
    }
    if (!screenshot.isEmpty()) {
        window.resize(1360, 860);
        check(await([&] { return localTree && localTree->isVisible() && localTree->width() > 0 &&
                                localTree->height() > 0 && localTree->property("rows").toInt() > 0; }),
              "the real project TreeView has visible rows before visual acceptance");
        if (localTree) std::printf("Project tree: visible=%d size=%.0fx%.0f rows=%d root=%d\n", localTree->isVisible(),
            localTree->width(), localTree->height(), localTree->property("rows").toInt(),
            localTree->property("rootIndex").value<QModelIndex>().isValid());
        QElapsedTimer polish;
        polish.start();
        while (polish.elapsed() < 300) { QCoreApplication::processEvents(); QThread::msleep(1); }
        check(window.grabWindow().save(screenshot), "capture the integrated project/Viewer window");
        if (settingsAction) QMetaObject::invokeMethod(settingsAction, "trigger");
        await([&] { return settings && settings->property("visible").toBool(); });
        QCoreApplication::processEvents();
        const QFileInfo file(screenshot);
        check(window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QStringLiteral("-settings.png"))),
              "capture Project settings with real controls");
        if (settings) QMetaObject::invokeMethod(settings, "reject");
    }
    check(runProjectFilesModelCheck(folder + QStringLiteral("/model-check")), "local model rejects deleted and linked paths");
    std::printf("Project workflow: %u checks, %u failures\n", checks, failed);
    return failed == 0;
}
