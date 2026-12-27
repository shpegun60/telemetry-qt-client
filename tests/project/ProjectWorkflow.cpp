// Exercise the actual shared actions, local import, Viewer and project changes. MIT.
#include "ProjectWorkflow.hpp"
#include "files/ProjectFiles.hpp"
#include "App.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/FileContent.hpp>
#include <Telemetry/UX/UndoHistory.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QThread>
#include <QtCore/QItemSelectionModel>
#include <QtCore/QScopeGuard>
#include <QtCore/QSemaphore>
#include <QtCore/QPointer>
#include <QtCore/QPersistentModelIndex>
#include <QtGui/QGuiApplication>
#include <QtGui/QClipboard>
#include <QtGui/QKeyEvent>
#include <QtGui/QKeySequence>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQml/QQmlEngine>
#include <QtQml/QJSValue>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <atomic>
#include <cstdio>
#include <functional>
#include <memory>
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
QString native(const QString& path) { return QDir::toNativeSeparators(path); }
QString canonical(const QString& path) { return QFileInfo(path).canonicalFilePath(); }
// The button's own click, as a press and release would give it.
bool press(QObject* button)
{
    return button && button->property("visible").toBool() && button->property("enabled").toBool() &&
           QMetaObject::invokeMethod(button, "click");
}
// Replaces a text field's words with typed keys, as the user would.
void typeInto(QQuickWindow& window, QObject* field, const QString& text)
{
    auto* item = qobject_cast<QQuickItem*>(field);
    if (!item) return;
    // A document opened just before takes the keyboard on a later turn of
    // the event loop; let it, then click into the field as a user would, and
    // once more if the keys went elsewhere.
    for (int attempt = 0; attempt < 3; ++attempt) {
        QElapsedTimer settle;
        settle.start();
        while (settle.elapsed() < 250) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            QThread::msleep(1);
        }
        window.requestActivate();
        item->forceActiveFocus(Qt::MouseFocusReason);
        QMetaObject::invokeMethod(item, "selectAll");
        QTest::keyClick(&window, Qt::Key_Backspace);
        for (const auto character : text.toLatin1()) QTest::keyClick(&window, character);
        QCoreApplication::processEvents();
        if (item->property("text").toString() == text) return;
    }
}
// An older project, as an earlier version left it: .telemetry/project.json.
bool olderProject(const QString& folder, const QString& alias)
{
    const QJsonObject state{{QStringLiteral("projectName"), alias},
        {QStringLiteral("openFiles"), QJsonArray{QJsonObject{{QStringLiteral("path"), QStringLiteral("files/old.txt")},
                                                             {QStringLiteral("viewMode"), QStringLiteral("text")}}}}};
    const QJsonObject manifest{{QStringLiteral("format"), QStringLiteral("telemetry-project")},
                               {QStringLiteral("version"), 1}, {QStringLiteral("state"), state}};
    return QDir().mkpath(folder + QStringLiteral("/.telemetry")) && QDir().mkpath(folder + QStringLiteral("/files")) &&
           put(folder + QStringLiteral("/files/old.txt"), "older notes\n") &&
           put(folder + QStringLiteral("/.telemetry/project.json"), QJsonDocument(manifest).toJson());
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
    const auto firstFile = first + QStringLiteral("/Bench A.tproj");
    const auto renamedFile = first + QStringLiteral("/Voltage bench.tproj");
    const auto second = folder + QStringLiteral("/Bench B");
    const auto secondFile = second + QStringLiteral("/Bench B.tproj");
    const auto outside = folder + QStringLiteral("/outside.txt");
    if (!check(!app.project().active() && !app.connection().ready() && put(outside, QByteArray("source\n")),
               "startup needs neither a connection nor an implicit disk project")) return false;
    call(root, "openLocalFile", outside);
    auto* required = named(root, "projectRequiredDialog");
    check(required && required->property("visible").toBool() && !app.projectImport().active() && app.openFiles().count() == 0,
          "opening an external file asks for a project before creating any copy");
    check(required && required->property("title").toString() == QStringLiteral("Open a project first") &&
          named(root, "projectRequiredText")->property("text").toString() ==
              QStringLiteral("Files you open or download are kept in a project. Open or create one, and the file opens."),
          "the question names what waits for the project");
    if (required) QMetaObject::invokeMethod(required, "reject");

    // New project: the in-app dialog, driven with typed keys.
    auto* newDialog = named(root, "newProjectDialog");
    auto* nameField = named(root, "newProjectName");
    auto* locationField = named(root, "newProjectLocation");
    auto* folderBox = named(root, "newProjectFolder");
    auto* preview = named(root, "newProjectPreview");
    auto* problem = named(root, "newProjectProblem");
    auto* create = named(root, "newProjectCreate");
    auto* openExisting = named(root, "newProjectOpenExisting");
    const auto problemText = [&] {
        return problem && problem->property("visible").toBool() ? problem->property("text").toString() : QString();
    };
    // What the disk says to the words comes after them, off the window's thread.
    const auto answered = [&] { return await([&] { return !app.projectPlan().waiting(); }); };
    if (auto* action = named(root, "commandNewProject")) QMetaObject::invokeMethod(action, "trigger");
    if (!check(newDialog && nameField && locationField && folderBox && preview && problem && create && openExisting &&
               await([&] { return newDialog->property("opened").toBool(); }) &&
               nameField->property("text").toString().isEmpty() && problemText().isEmpty() &&
               !create->property("enabled").toBool() && folderBox->property("checked").toBool(),
               "New project opens its own dialog: an empty name, no complaint yet, a folder of its own")) return false;
    // Every location in a check is its own temporary folder, never the user's.
    locationField->setProperty("text", native(folder));
    typeInto(window, nameField, QStringLiteral("a/b"));
    check(problemText() == QStringLiteral("Use a name without \\ / : * ? \" < > |.") && !create->property("enabled").toBool(),
          "a name a file cannot carry is named, and Create waits");
    typeInto(window, nameField, QString());
    check(problemText() == QStringLiteral("Enter a name.") && !create->property("enabled").toBool(),
          "an emptied name asks for one");
    typeInto(window, nameField, QStringLiteral("Bench A"));
    check(problemText().isEmpty() && create->property("enabled").toBool() &&
          preview->property("text").toString() == QStringLiteral("Creates ") + native(firstFile),
          "the preview names the file the name and location make");
    check(answered() && problemText().isEmpty() && create->property("enabled").toBool() &&
          preview->property("text").toString() == QStringLiteral("Creates ") + native(firstFile), "and still does once the disk has answered");
    if (!screenshot.isEmpty()) {
        const QFileInfo shot(screenshot);
        check(window.grabWindow().save(shot.dir().filePath(shot.completeBaseName() + QStringLiteral("-new.png"))),
              "capture New project with its preview");
    }
    const auto generationBefore = app.project().generation();
    // Enter with the last letter, before the disk is even asked: the project is made all the same.
    typeInto(window, nameField, QStringLiteral("Bench"));
    for (const char letter : {' ', 'A'}) QTest::keyClick(&window, letter);
    const bool early = app.projectPlan().waiting();
    QTest::keyClick(&window, Qt::Key_Return);
    if (!check(early && await([&] { return app.project().active() && !root->property("projectChanging").toBool(); }) &&
               !newDialog->property("visible").toBool(),
               "Enter makes the project through the real window, as soon as it is typed")) return false;
    check(app.project().rootPath() == canonical(first) && app.project().file() == canonical(firstFile) &&
          app.project().name() == QStringLiteral("Bench A") && window.title() == QStringLiteral("Bench A — Telemetry Client") &&
          app.project().generation() == generationBefore + 1,
          "the project is its file inside its folder, named after it, in the title; another generation");
    check(app.workspaceState().savedPath(QStringLiteral("measure")).startsWith(app.project().stateRoot() + QLatin1Char('/')) &&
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
    check(settings && name && await([&] { return settings->property("opened").toBool(); }),
          "the shared Project settings action opens the real dialog");
    auto* renames = named(root, "projectSettingsRenames");
    auto* fileField = named(root, "projectSettingsFile");
    check(fileField && fileField->property("text").toString() == native(canonical(firstFile)) && renames &&
          !renames->property("visible").toBool(), "Project settings shows the project file, read only");
    if (name) typeInto(window, name, QStringLiteral("Voltage bench"));
    check(renames && renames->property("visible").toBool() &&
          renames->property("text").toString() == QStringLiteral("Renames the file to Voltage bench.tproj. Its folder keeps its name."),
          "a new name says what it does to the file");
    const auto generationNamed = app.project().generation();
    if (settings) QMetaObject::invokeMethod(settings, "saveName");
    check(app.project().name() == QStringLiteral("Voltage bench") && app.project().rootPath() == canonical(first) &&
          app.project().file() == canonical(renamedFile) && !QFileInfo::exists(firstFile) &&
          window.title() == QStringLiteral("Voltage bench — Telemetry Client") && settings && !settings->property("visible").toBool() &&
          app.project().generation() == generationNamed,
          "Save renames the file, and with it the project and the title; the folder and the generation stay");

    content->setEditing(true);
    if (!check(content->overwrite(0, QByteArray("X")) && content->modified(), "the editor has deliberate unsaved changes")) return false;
    check(call(root, "openLocalFile", note).toInt() == app.openFiles().rowOf(note) && content->modified() &&
          app.openFiles().contentFor(note) == content && read(note) == QByteArray("alpha\nbeta\n"),
          "reopening an existing local file focuses its draft without reloading disk bytes");
    call(root, "activateProject", secondFile, true);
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
    check(expression(root, QStringLiteral("treeDock.panel.previewInterval = 5000; treeDock.panel.previewValues = true; true")).toBool(),
          "the Device tree's values can be turned on every 5 s");
    check(call(root, "saveProject").toBool() && app.project().state().value(QStringLiteral("openFiles")).toList().size() == 2,
          "Save project captures both local documents using project-relative paths");
    const auto previews = app.project().state().value(QStringLiteral("devicePreviews")).toMap();
    check(previews.value(QStringLiteral("values")).toBool() && previews.value(QStringLiteral("intervalMs")).toInt() == 5000,
          "the project keeps the Device tree's values and their interval");
    check(expression(root, QStringLiteral("treeDock.panel.previewValues = false; treeDock.panel.previewInterval = 2000; true")).toBool(),
          "the values are turned off again");
    call(root, "restoreDevicePreviews", previews);
    check(expression(root, QStringLiteral("treeDock.panel.previewValues && treeDock.panel.previewInterval === 5000")).toBool(),
          "a saved project turns the values back on at its interval");
    call(root, "restoreDevicePreviews", QVariantMap{{QStringLiteral("values"), true}, {QStringLiteral("intervalMs"), 50}});
    check(expression(root, QStringLiteral("treeDock.panel.previewValues && treeDock.panel.previewInterval === 5000")).toBool(),
          "an interval outside 1 to 10 s is not taken");
    call(root, "restoreDevicePreviews", QVariantMap{});
    check(expression(root, QStringLiteral("!treeDock.panel.previewValues")).toBool(), "a project that saved none keeps them off");
    // The live Plot (LP-1f): the curves chosen and their looks are saved
    // with the project, and plotted again in their order.
    check(expression(root, QStringLiteral(
              "device.plot.traces.plot('device/A') === '' && device.plot.traces.plot('device/B') === '' && "
              "device.plot.traces.setAppearance('device/B', '#ff7e8f', 100, 0.5)")).toBool(),
          "two curves are plotted, one scaled and coloured");
    check(call(root, "saveProject").toBool(), "Save project keeps the Plot");
    const auto livePlot = app.project().state().value(QStringLiteral("livePlot")).toMap();
    check(livePlot.value(QStringLiteral("plotted")).toStringList() == QStringList({QStringLiteral("device/A"), QStringLiteral("device/B")}),
          "the project keeps the chosen curves in order");
    check(expression(root, QStringLiteral(
              "device.plot.traces.unplot('device/A'); device.plot.traces.unplot('device/B'); "
              "device.plot.traces.setAppearance('device/B', '', 1, 0)")).toBool(),
          "the Plot is emptied");
    check(call(root, "restoreLivePlot", livePlot).toBool() &&
              expression(root, QStringLiteral(
                  "device.plot.traces.plotted.join(',') === 'device/A,device/B' && "
                  "device.plot.traces.multiplier('device/B') === 100 && device.plot.traces.color('device/B') === '#ff7e8f'")).toBool(),
          "a saved project plots its curves again, with their looks");
    check(call(root, "restoreLivePlot", QVariantMap{}).toBool() &&
              expression(root, QStringLiteral("device.plot.traces.plotted.length === 0")).toBool(),
          "a project that saved no Plot starts with an empty one");
    // LP-2: Plot 2 to Plot 5 keep their own curves in the project.
    check(expression(root, QStringLiteral("plotDock2.plotTraces.plot('device/C') === '' && "
                                          "device.plot.traces.plotted.indexOf('device/C') < 0")).toBool(),
          "Plot 2 plots a curve of its own");
    check(call(root, "saveProject").toBool(), "Save project keeps Plot 2");
    const auto extras = app.project().state().value(QStringLiteral("livePlots")).toList();
    QStringList secondKept;
    for (const auto& entry : extras)
        if (entry.toMap().value(QStringLiteral("number")).toInt() == 2)
            secondKept = entry.toMap().value(QStringLiteral("plot")).toMap().value(QStringLiteral("plotted")).toStringList();
    check(extras.size() == 4 && secondKept == QStringList{QStringLiteral("device/C")}, "the project keeps each Plot's curves");
    check(expression(root, QStringLiteral("plotDock2.plotTraces.unplot('device/C'); plotDock2.plotTraces.plotted.length === 0")).toBool() &&
              call(root, "restoreExtraPlots", QVariant(extras)).toBool() &&
              expression(root, QStringLiteral("plotDock2.plotTraces.plotted.join(',') === 'device/C'")).toBool(),
          "a saved project gives Plot 2 its curve again");
    check(call(root, "restoreExtraPlots", QVariant(QVariantList{})).toBool() &&
              expression(root, QStringLiteral("plotDock2.plotTraces.plotted.length === 0")).toBool(),
          "a project that saved no Plot 2 gives it none");
    const auto saved = read(app.project().file());
    check(!saved.contains(first.toUtf8()) && !saved.contains(outside.toUtf8()) &&
          QJsonDocument::fromJson(saved).object().value(QStringLiteral("format")) == QStringLiteral("telemetry-project") &&
          QJsonDocument::fromJson(saved).object().value(QStringLiteral("version")).toInt() == 2 &&
          !QFileInfo::exists(app.project().stateRoot() + QStringLiteral("/project.json")),
          "the project file has a versioned format and no absolute document paths; .telemetry holds no project.json");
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
            collectItems(window.contentItem(), QStringLiteral("fileTabsViewer"), viewers);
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
    check(call(root, "activateProject", secondFile, true).toBool() &&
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
    // Open takes the folder as well as the file in it.
    check(call(root, "activateProject", first, false).toBool() &&
          await([&] { return !root->property("projectChanging").toBool() && app.openFiles().count() == 2; }) &&
          app.project().name() == QStringLiteral("Voltage bench"), "Open project restores name and local documents");
    check(stepBefore && app.workspaceHistory().count() == 0 &&
          said() == QStringLiteral("Opened Voltage bench. Earlier changes can no longer be undone."),
          "the other project's steps go with it, said once in the status line");
    check(!app.connection().ready() && !app.device().watchActive(), "restoring a workspace never starts a device or polling");
    call(root, "showPanelByName", QStringLiteral("files"));
    auto* localTree = qobject_cast<QQuickItem*>(named(root, "projectFilesTree"));
    const bool treeShown = check(await([&] { return localTree && rowNamed(localTree, QStringLiteral("files")); }),
                                 "a visible Project folder delegate has real geometry and a readable name");
    if (!treeShown && localTree)
        std::printf("project tree: visible=%d size=%.0fx%.0f rows=%d ready=%d root=%s %s\n", localTree->isVisible(),
                    localTree->width(), localTree->height(), localTree->property("rows").toInt(), app.projectFiles().ready(),
                    qPrintable(app.projectFiles().rootPath()),
                    qPrintable(expression(root, QStringLiteral("'files dock=' + filesDock.isOpen + ' explorer=' + "
                                                               "filesDock.explorer.width + 'x' + filesDock.explorer.height + ' visible=' + "
                                                               "filesDock.explorer.visible + ' perspective=' + workspaceState.currentKey")).toString()));
    check(treeShown && rowNamed(localTree, QStringLiteral("devices")) && !rowNamed(localTree, QStringLiteral("Voltage bench.tproj")) &&
          !rowNamed(localTree, QStringLiteral(".telemetry")),
          "the tree hides the project's own file and .telemetry beside its folders");
    auto* section = named(root, "projectFilesSection");
    auto* reveal = named(root, "projectFilesReveal");
    check(section && section->property("subtitle").toString() == QStringLiteral("Voltage bench") &&
          section->property("subtitleTip").toString() == QStringLiteral("Voltage bench.tproj in ") + native(canonical(first)) &&
          reveal && reveal->property("text").toString() == QStringLiteral("Show the project file in its folder"),
          "the Files header names the project; its tooltip, the file and its folder");
    if (treeShown) {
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
        if (resetMenu) model.setProjectRoot(second, secondFile);
        check(resetMenu && resets > before && cleared() && disabled() && !menu->property("visible").toBool(),
              "replacing the local-files root clears an open menu before resetting proxy indexes");
        model.setProjectRoot(first, app.project().file());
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

    // New refuses where a project already is, says why, and offers it.
    const auto home = canonical(folder);
    const auto changed = [&] { return !root->property("projectChanging").toBool(); };
    if (auto* action = named(root, "commandNewProject")) QMetaObject::invokeMethod(action, "trigger");
    if (check(await([&] { return newDialog->property("opened").toBool(); }) &&
              locationField->property("text").toString() == native(home) && nameField->property("text").toString().isEmpty(),
              "New opens beside the project in use, with an empty name")) {
        typeInto(window, nameField, QStringLiteral("Bench A"));
        QTest::keyClick(&window, Qt::Key_Return);
        check(answered() && newDialog->property("visible").toBool() && problemText() == native(home + QStringLiteral("/Bench A")) + QStringLiteral(" already holds a project.") &&
              openExisting->property("visible").toBool() && !create->property("enabled").toBool(),
              "a folder that holds a project is refused, and Open it is offered");
        press(folderBox);
        locationField->setProperty("text", native(home + QStringLiteral("/Bench A")));
        check(answered() && !folderBox->property("checked").toBool() &&
              problemText() == native(home + QStringLiteral("/Bench A")) +
                  QStringLiteral(" already holds the project Voltage bench. Choose another location."),
              "without a folder of its own, a location that holds a project names it");
        press(folderBox);
        locationField->setProperty("text", native(home + QStringLiteral("/Bench A/files")));
        check(answered() && problemText() == QStringLiteral("This location is inside the project Voltage bench. Choose one outside it."),
              "a location inside a project is refused");
        locationField->setProperty("text", native(home));
        const auto generationOpen = app.project().generation();
        check(answered() && press(openExisting) && await([&] { return changed() && app.project().generation() == generationOpen + 1; }) &&
              !newDialog->property("visible").toBool() && app.project().file() == canonical(renamedFile),
              "Open it opens the project in the way, here the one in use, again");
    }

    // A disk that is slow to answer, as a share out of reach is: the keys are not held up, it is
    // asked once for a whole name, the dialog says what it waits for, and Create waits with it.
    {
        struct Disk { std::atomic<int> asked{0}; QSemaphore gate; };
        const auto disk = std::make_shared<Disk>();
        telemetry_client::ProjectPlan slow(nullptr, [disk](const telemetry_client::ProjectPlan::Question& question) {
            ++disk->asked;
            disk->gate.acquire();
            auto answer = telemetry_client::ProjectState::namedPlan(question.name, question.location, question.newFolder);
            answer.insert(QStringLiteral("problem"), QStringLiteral("Not there."));
            return answer;
        });
        if (auto* action = named(root, "commandNewProject")) QMetaObject::invokeMethod(action, "trigger");
        check(await([&] { return newDialog->property("opened").toBool(); }) && newDialog->setProperty("planner", QVariant::fromValue<QObject*>(&slow)),
              "New project on a slow disk");
        qint64 longest = 0;
        const auto name = QStringLiteral("Slow share");
        for (int letters = 1; letters <= name.size(); ++letters) {
            QElapsedTimer key;
            key.start();
            nameField->setProperty("text", name.left(letters));
            QCoreApplication::processEvents();
            longest = qMax(longest, key.elapsed());
            QThread::msleep(20);
        }
        check(disk->asked == 0 && preview->property("text").toString().endsWith(QStringLiteral("Slow share.tproj")),
              "nothing is asked while the name is typed, and it is shown where it leads");
        check(await([&] { return disk->asked == 1; }) && await([&] { return preview->property("text").toString() ==
                  QStringLiteral("Checking the location\u2026"); }) && preview->property("visible").toBool(),
              "it is asked once the typing rests, and when that takes long the dialog says so");
        std::printf("project dialog on a slow disk: %d question(s) for ten letters, the slowest letter %lld ms\n", disk->asked.load(),
                    static_cast<long long>(longest));
        if (!screenshot.isEmpty()) {
            const QFileInfo shot(screenshot);
            check(window.grabWindow().save(shot.dir().filePath(shot.completeBaseName() + QStringLiteral("-slow.png"))), "captured");
        }
        const auto generationSlow = app.project().generation();
        check(press(create) && newDialog->property("visible").toBool() && app.project().generation() == generationSlow,
              "Create waits for the answer");
        disk->gate.release(8);
        check(await([&] { return problemText() == QStringLiteral("Not there."); }) && newDialog->property("visible").toBool() &&
                  app.project().generation() == generationSlow && !create->property("enabled").toBool(),
              "a refusal that comes then makes nothing, and is said");
        newDialog->setProperty("planner", QVariant::fromValue<QObject*>(&app.projectPlan()));
        QMetaObject::invokeMethod(newDialog, "reject");
        check(await([&] { return !newDialog->property("visible").toBool(); }), "cancelled");
    }

    // An older project asks once, and converts only when told to.
    const auto older = folder + QStringLiteral("/Older");
    const auto olderFile = home + QStringLiteral("/Older/Older bench.tproj");
    auto* convert = named(root, "convertProjectDialog");
    auto* convertText = named(root, "convertProjectText");
    check(olderProject(older, QStringLiteral("Older bench")) && convert && convertText, "a project as an earlier version left it");
    call(root, "openProject", older);
    check(await([&] { return convert && convert->property("opened").toBool(); }) &&
          convertText->property("text").toString() ==
              QStringLiteral("Older bench was made by an earlier version. Opening it adds Older bench.tproj to its folder; "
                             "open the project from that file from now on. Earlier versions can no longer open it. "
                             "Recordings and files stay where they are.") &&
          app.project().file() == canonical(renamedFile),
          "Open asks before converting an older project, in the designer's words");
    check(press(named(root, "convertProjectCancel")) && await([&] { return !convert->property("visible").toBool(); }) &&
          QFileInfo::exists(older + QStringLiteral("/.telemetry/project.json")) && !QFileInfo::exists(olderFile) &&
          app.project().file() == canonical(renamedFile),
          "Cancel converts nothing and keeps the project in use");
    call(root, "openProject", older + QStringLiteral("/.telemetry/project.json"));
    check(await([&] { return convert->property("opened").toBool(); }), "its project.json, chosen in Open, asks the same");
    check(press(named(root, "convertProjectAccept")) &&
          await([&] { return changed() && app.project().file() == olderFile; }) &&
          app.project().name() == QStringLiteral("Older bench") &&
          !QFileInfo::exists(older + QStringLiteral("/.telemetry/project.json")) &&
          await([&] { return app.openFiles().rowOf(canonical(older) + QStringLiteral("/files/old.txt")) >= 0; }) &&
          app.eventLog().text().contains(QStringLiteral("Converted Older bench to ") + native(olderFile) + QLatin1Char('.')),
          "Convert and open: the .tproj, no project.json, its documents back, one line in the Log");

    // A .tproj taken away from its folder: one problem says so.
    const auto lone = folder + QStringLiteral("/Lone");
    check(QDir().mkpath(lone) && QFile::copy(canonical(renamedFile), lone + QStringLiteral("/Voltage bench.tproj")),
          "the project file copied alone");
    call(root, "openProject", lone + QStringLiteral("/Voltage bench.tproj"));
    check(await([&] { return changed() && app.project().rootPath() == canonical(lone); }) && app.project().alone() &&
          app.problems().has(QStringLiteral("project.alone")) &&
          app.problems().text().contains(
              QStringLiteral("Voltage bench.tproj has no files beside it: its recordings and files were not copied with it.")),
          "a file without its folder opens, and raises one problem");
    check(call(root, "activateProject", canonical(renamedFile), false).toBool() &&
          await([&] { return changed() && app.project().file() == canonical(renamedFile); }) &&
          !app.problems().has(QStringLiteral("project.alone")), "the project back in its folder clears it");

    // Recent: every project created or opened, newest first; a rename follows its file.
    auto& recent = app.recentProjects();
    const auto recentPaths = [&] {
        QStringList paths;
        for (const auto& entry : recent.entries()) paths.append(entry.toMap().value(QStringLiteral("path")).toString());
        return paths;
    };
    const auto loneFile = canonical(lone) + QStringLiteral("/Voltage bench.tproj");
    check(recentPaths().value(0) == canonical(renamedFile) && recentPaths().contains(olderFile) &&
          recentPaths().contains(loneFile) && recentPaths().contains(canonical(secondFile)) &&
          !recentPaths().contains(canonical(firstFile)) && recentPaths().size() == 4,
          "Recent holds each project once, the last opened first; the renamed file in place of its old name");
    check(call(root, "menuTexts").toStringList().contains(
              QStringLiteral("Voltage bench — ") + native(canonical(first))),
          "File > Recent projects names each as bench-a — its folder");

    // Close project: the window as without one, the lock released.
    const auto generationClose = app.project().generation();
    const auto lockFile = canonical(first) + QStringLiteral("/.telemetry/project.lock");
    if (auto* action = named(root, "commandCloseProject")) QMetaObject::invokeMethod(action, "trigger");
    check(await([&] { return changed() && !app.project().active(); }) && app.openFiles().count() == 0 &&
          app.device().watchCount() == 0 && app.project().generation() == generationClose + 1 &&
          window.title() == QStringLiteral("Telemetry Client") && !QFileInfo::exists(lockFile) &&
          QJsonDocument::fromJson(read(renamedFile)).object().value(QStringLiteral("state")).toObject()
              .value(QStringLiteral("openFiles")).toArray().size() == 2,
          "Close project saves, closes its documents and releases its lock; another generation");
    // The Start card and Files offer the recent projects.
    call(root, "showPanelByName", QStringLiteral("watch"));
    auto* startHeading = named(root, "startProjectHeading");
    auto* startRecent = named(root, "startRecentProjects");
    auto* filesRecent = named(root, "projectExplorerRecent");
    check(startHeading && startRecent && filesRecent &&
          await([&] { return startHeading->property("visible").toBool(); }) &&
          startHeading->property("text").toString() == QStringLiteral("Open a project") &&
          startRecent->property("count").toInt() == 4 && filesRecent->property("count").toInt() == 3,
          "without a project the Start card offers five recent projects and Files three");
    if (!screenshot.isEmpty()) {
        const QFileInfo shot(screenshot);
        check(window.grabWindow().save(shot.dir().filePath(shot.completeBaseName() + QStringLiteral("-start.png"))),
              "capture the Start card and Files without a project");
    }
    const auto rowIn = [](QObject* holder, const QString& name) -> QQuickItem* {
        std::vector<QPointer<QQuickItem>> found;
        collectItems(qobject_cast<QQuickItem*>(holder), name, found);
        return found.empty() ? nullptr : found.front().data();
    };
    // Not found: asked about, removed from the list.
    const auto gone = home + QStringLiteral("/gone/gone.tproj");
    recent.add(gone);
    recent.check();
    check(await([&] {
              for (const auto& entry : recent.entries())
                  if (entry.toMap().value(QStringLiteral("path")) == gone)
                      return entry.toMap().value(QStringLiteral("found")) == QVariant(false);
              return false;
          }), "a recent project whose file is gone is found out off the GUI thread");
    auto* notFound = named(root, "projectNotFoundDialog");
    check(notFound && press(rowIn(startRecent, QStringLiteral("recentProject_0"))) &&
          await([&] { return notFound->property("opened").toBool(); }) &&
          named(root, "projectNotFoundText")->property("text").toString() ==
              QStringLiteral("gone.tproj is not in %1. It may have been moved or renamed, or be on a drive that is not connected.")
                  .arg(native(home + QStringLiteral("/gone"))) && !app.project().active(),
          "choosing it asks Project not found, in the designer's words");
    check(press(named(root, "projectNotFoundRemove")) && await([&] { return !notFound->property("visible").toBool(); }) &&
          !recentPaths().contains(gone), "Remove from the list takes it off");
    check(press(rowIn(rowIn(startRecent, QStringLiteral("recentProject_3")), QStringLiteral("recentProjectRemove"))) &&
          recentPaths().size() == 3, "the row's own × takes a project off the list");
    // The same with the keyboard: Enter on the × is the ×, not the row.
    const auto settle = [] {
        QElapsedTimer clock;
        clock.start();
        while (clock.elapsed() < 120) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            QThread::msleep(1);
        }
    };
    window.requestActivate();
    (void)await([&] { return window.isActive(); });
    for (const auto key : {Qt::Key_Return, Qt::Key_Enter, Qt::Key_Space}) {
        const auto extra = home + QStringLiteral("/gone/extra.tproj");
        recent.add(extra);
        check(await([&] { return recentPaths().value(0) == extra && rowIn(startRecent, QStringLiteral("recentProject_0")); }),
              "one more recent project");
        settle();
        auto* remove = rowIn(rowIn(startRecent, QStringLiteral("recentProject_0")), QStringLiteral("recentProjectRemove"));
        if (remove) remove->forceActiveFocus(Qt::TabFocusReason);
        const bool focused = remove && remove->hasActiveFocus();
        QTest::keyClick(&window, key);
        settle();
        check(focused && !recentPaths().contains(extra) && recentPaths().size() == 3 && !notFound->property("visible").toBool() &&
              !app.project().active(),
              qPrintable(QStringLiteral("%1 on the × of a recent project removes the entry and opens nothing")
                             .arg(QKeySequence(key).toString())));
        // As it was, for the next key and the checks below.
        QMetaObject::invokeMethod(notFound, "close");
        recent.remove(extra);
        settle();
    }
    // A click on a recent row opens it.
    check(press(rowIn(startRecent, QStringLiteral("recentProject_0"))) &&
          await([&] { return changed() && app.project().file() == canonical(renamedFile); }) &&
          await([&] { return app.openFiles().count() == 2; }),
          "a recent row opens its project with its documents");

    // The file gone while open: Project file missing, and Close without saving.
    const auto aside = home + QStringLiteral("/Voltage bench aside.tproj");
    auto* missing = named(root, "projectMissingDialog");
    check(QFile::rename(canonical(renamedFile), aside) && missing, "the project file moved away while open");
    if (auto* action = named(root, "commandSaveProject")) QMetaObject::invokeMethod(action, "trigger");
    check(await([&] { return missing->property("opened").toBool(); }) &&
          named(root, "projectMissingText")->property("text").toString() ==
              QStringLiteral("Voltage bench.tproj is no longer in %1, so the project cannot be saved there. If you renamed or "
                             "moved it, close the project and open the file from its new place.").arg(native(canonical(first))) &&
          !QFileInfo::exists(renamedFile), "Save asks Project file missing and writes nothing");
    check(press(named(root, "projectMissingClose")) && await([&] { return changed() && !app.project().active(); }) &&
          !QFileInfo::exists(renamedFile) && QFileInfo::exists(aside) && !QFileInfo::exists(lockFile),
          "Close without saving closes it and makes no file");
    check(QFile::rename(aside, renamedFile), "the file put back");

    // The project remembers its connection, and selects it on open without connecting.
    check(call(root, "openRecent", canonical(renamedFile)).toBool() &&
          await([&] { return changed() && app.project().active(); }), "the project open again");
    check(expression(root, QStringLiteral("connectionController.startWith(connectionController.methodById('emulated'))")).toBool() &&
          await([&] { return app.connection().ready(); }), "a connection to the emulated device");
    check(call(root, "saveProject").toBool() &&
          app.project().state().value(QStringLiteral("connection")).toMap().value(QStringLiteral("method")) == QStringLiteral("emulated"),
          "the project keeps the connection it was used with");
    // Disconnect once the first reads are answered: a request in flight would
    // leave a reconnection owed, which hides every other choice.
    check(await([&] { return !app.connection().busy() && !app.device().busy(); }), "the first reads answered");
    app.connection().disconnect();
    check(await([&] { return !app.connection().ready() && !app.connection().connecting(); }) &&
          expression(root, QStringLiteral("connectionController.select('tcp', null)")).toBool(),
          "disconnected, another method selected");
    if (auto* action = named(root, "commandCloseProject")) QMetaObject::invokeMethod(action, "trigger");
    check(await([&] { return changed() && !app.project().active(); }) &&
          call(root, "openRecent", canonical(renamedFile)).toBool() &&
          await([&] { return changed() && app.project().active(); }), "closed and opened again");
    // The project's own arrangement came back with it: bring the Watchlist's
    // dock, which holds the Start card, forward.
    call(root, "showPanelByName", QStringLiteral("watch"));
    auto* usedWith = named(root, "startUsedWith");
    auto* usedRow = named(root, "startProjectConnection");
    const bool usedShown = usedWith && usedRow && await([&] {
        return expression(root, QStringLiteral("connectionController.selectedId")).toString() == QStringLiteral("emulated") &&
               usedWith->property("visible").toBool() && usedRow->property("visible").toBool() &&
               usedWith->property("text").toString() == QStringLiteral("Used with Voltage bench");
    });
    if (!usedShown)
        std::printf("project used-with: %s selected=%s heading=%d [%s] row=%d watched=%d ready=%d\n",
                    qPrintable(expression(root, QStringLiteral(
                        "'kept=' + (projectConnection ? projectConnection.method : 'none') + ' recovery=' + "
                        "connectionController.recoveryPending + ' card=' + (watchDock.isOpen)")).toString()),
                    qPrintable(expression(root, QStringLiteral("connectionController.selectedId")).toString()),
                    usedWith && usedWith->property("visible").toBool(),
                    usedWith ? qPrintable(usedWith->property("text").toString()) : "",
                    usedRow && usedRow->property("visible").toBool(), app.device().watchCount(), app.connection().ready());
    check(usedShown && !app.connection().ready() && !app.connection().connecting(),
          "opening selects it, first on the Start card as Used with Voltage bench, and connects nothing");
    // A method without a target is named alone, with no separator after it.
    check(usedRow && usedRow->property("caption").toString() == QStringLiteral("Emulated device"),
          "its row says the emulated device by its name alone");

    // Save project as: the same dialog, a new folder always, the copy opened.
    auto* recordingsBox = named(root, "saveAsLeaveRecordings");
    auto* progress = named(root, "copyProgressDialog");
    const auto copyFile = home + QStringLiteral("/Voltage bench copy/Voltage bench copy.tproj");
    const auto originalBytes = read(renamedFile);
    if (auto* action = named(root, "commandSaveProjectAs")) QMetaObject::invokeMethod(action, "trigger");
    check(recordingsBox && progress && await([&] { return newDialog->property("opened").toBool(); }) &&
          newDialog->property("title").toString() == QStringLiteral("Save project as") &&
          nameField->property("text").toString() == QStringLiteral("Voltage bench copy") &&
          locationField->property("text").toString() == native(home) && !folderBox->property("visible").toBool() &&
          recordingsBox->property("visible").toBool() && !recordingsBox->property("checked").toBool() &&
          create->property("text").toString() == QStringLiteral("Save"),
          "Save project as proposes \"Voltage bench copy\" beside it, recordings in");
    check(await([&] { return create->property("enabled").toBool(); }) &&
          preview->property("text").toString().startsWith(QStringLiteral("Copies ")) &&
          preview->property("text").toString().endsWith(QStringLiteral(" to %1 and opens the copy. Voltage bench stays as it is.")
                                                            .arg(native(copyFile))),
          "its preview says what it copies, where, and that the project stays as it is");
    check(press(create) && await([&] { return changed() && app.project().file() == canonical(copyFile); }) &&
          !app.projectCopy().active() && read(renamedFile) == originalBytes && recentPaths().value(0) == canonical(copyFile),
          "Save copies the project and the window opens the copy; the project is unchanged");
    // Cancel: nothing left, the copy still the project in use.
    const auto big = app.project().filePath(QStringLiteral("files/big.bin"));
    check(put(big, QByteArray(256 * 1024 * 1024, '\x22')), "a large file in the project");
    if (auto* action = named(root, "commandSaveProjectAs")) QMetaObject::invokeMethod(action, "trigger");
    check(await([&] { return newDialog->property("opened").toBool(); }), "Save project as, again");
    typeInto(window, nameField, QStringLiteral("Cancelled copy"));
    check(await([&] { return create->property("enabled").toBool(); }) && press(create) &&
          await([&] { return progress->property("opened").toBool(); }) &&
          press(named(root, "copyProgressCancel")) &&
          await([&] { return !app.projectCopy().active() && !progress->property("visible").toBool(); }) &&
          !QFileInfo::exists(home + QStringLiteral("/Cancelled copy")) && app.project().file() == canonical(copyFile) &&
          app.eventLog().text().contains(QStringLiteral("Save as cancelled. Nothing was left in %1.")
                                             .arg(native(home + QStringLiteral("/Cancelled copy")))),
          "Cancel stops the copy, leaves nothing, and the Log says so");
    check(QFile::remove(big), "the large file gone again");
    // The file gone: Project file missing offers Save project as.
    // Moved into a folder of its own: in home it would make home a project's folder.
    const auto copyAside = home + QStringLiteral("/aside/copy aside.tproj");
    const auto rescued = home + QStringLiteral("/Voltage bench copy copy/Voltage bench copy copy.tproj");
    check(QDir().mkpath(home + QStringLiteral("/aside")) && QFile::rename(canonical(copyFile), copyAside),
          "the copy's file moved away while open");
    if (auto* action = named(root, "commandSaveProject")) QMetaObject::invokeMethod(action, "trigger");
    const bool askedMissing = await([&] { return missing->property("opened").toBool(); }) &&
                              press(named(root, "projectMissingSaveAs"));
    const bool proposed = askedMissing && await([&] { return newDialog->property("opened").toBool(); }) &&
                          await([&] { return create->property("enabled").toBool(); });
    const bool rescuedOpen = proposed && press(create) &&
                             await([&] { return changed() && app.project().file() == canonical(rescued); });
    if (!rescuedOpen)
        std::printf("project rescue: asked=%d proposed=%d name=[%s] problem=[%s] file=[%s] error=[%s] copy=[%s]\n",
                    askedMissing, proposed, qPrintable(nameField->property("text").toString()), qPrintable(problemText()),
                    qPrintable(app.project().file()), qPrintable(app.project().error()), qPrintable(app.projectCopy().error()));
    check(rescuedOpen && !QFileInfo::exists(copyFile) && QFileInfo::exists(copyAside),
          "Save project as from Project file missing saves the work elsewhere and opens it; the gone file is not made again");
    check(runProjectFilesModelCheck(folder + QStringLiteral("/model-check")), "local model rejects deleted and linked paths");
    std::printf("Project workflow: %u checks, %u failures\n", checks, failed);
    return failed == 0;
}

bool runProjectStartCheck(telemetry_client::Options options, const QString& folder)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool ok, const char* message) {
        ++checks;
        std::printf("project start %s: %s\n", ok ? "PASS" : "FAIL", message);
        if (!ok) ++failed;
        return ok;
    };
    const auto file = folder + QStringLiteral("/held/held.tproj");
    const auto refusal = QStringLiteral("held is already open in another Telemetry Client window. Switch to that window to work with it.");
    telemetry_client::ProjectState holder;
    if (!check(holder.create(file), "another window holds a project")) return false;
    options.project = file;
    options.saveLayoutOnClose = false;
    telemetry_client::App app(options);
    check(!app.load() && !app.window() && app.errors().contains(refusal),
          "the project given at start is refused before any main window, with the designer's words");
    check(app.showStartProblem(), "the refusal gets a window of its own");
    auto* shown = qobject_cast<QQuickWindow*>(app.root());
    auto* text = shown ? shown->findChild<QObject*>(QStringLiteral("startProblemText")) : nullptr;
    check(shown && shown->objectName() == QStringLiteral("startProblemWindow") &&
          await([&] { return shown->isVisible(); }) && text && text->property("text").toString() == refusal,
          "it says which project and where to find it");
    check(press(shown ? shown->findChild<QObject*>(QStringLiteral("startProblemOk")) : nullptr) &&
          await([&] { return !shown->isVisible(); }), "OK closes it, and with it the program");
    check(!app.project().active() && holder.active() && QFileInfo::exists(file) && app.warnings() == 0,
          "the project stays with the window that has it; no QML warning");
    std::printf("Project start: %u checks, %u failures\n", checks, failed);
    return failed == 0;
}
