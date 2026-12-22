// Actual native Close events test cancellation, failure and pre-teardown save. MIT.
#include "ProjectCloseCheck.hpp"
#include "App.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/FileContent.hpp>
#include <kddockwidgets/LayoutSaver.h>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QThread>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQuick/QQuickWindow>
#include <cstdio>
#include <functional>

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
void settle()
{
    QElapsedTimer time;
    time.start();
    while (time.elapsed() < 100) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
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
QString placements(QObject* root)
{
    QQmlExpression expression(qmlContext(root), root, QStringLiteral(
        "JSON.stringify(workspaceViews.entries.map(function(e) { return [e.key,e.dock.isOpen,e.dock.isFloating]; }))"));
    return expression.evaluate().toString();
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
} // namespace

bool runProjectCloseCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder)
{
    unsigned checks = 0, failures = 0;
    const auto check = [&](bool ok, const char* message) {
        ++checks;
        if (!ok) ++failures;
        std::printf("project close %s: %s\n", ok ? "PASS" : "FAIL", message);
        return ok;
    };
    auto* root = app.root();
    if (!check(!app.project().active() && app.workspaceState().savedPath(QStringLiteral("measure")).isEmpty(),
               "startup has no project or implicit saved layout path")) return false;
    const auto projectFile = QDir(folder).filePath(QStringLiteral("close-project/close-project.tproj"));
    if (!check(call(root, "activateProject", projectFile, true).toBool() &&
               await([&] { return app.project().active() && !root->property("projectChanging").toBool(); }),
               "create project after startup through the real QML workflow")) return false;
    const auto note = app.project().filePath(QStringLiteral("files/note.txt"));
    if (!check(put(note, QByteArray("original")) && call(root, "openLocalFile", note).toInt() >= 0 &&
               await([&] { auto* file = app.openFiles().contentFor(note); return file && file->loaded(); }),
               "open a local project document")) return false;
    auto* content = app.openFiles().contentFor(note);
    content->setEditing(true);
    if (!check(content->overwrite(0, QByteArray("X")) && content->modified(), "prepare an unsaved editor change")) return false;
    settle();
    const auto beforeCancel = placements(root);
    auto* unsaved = root->findChild<QObject*>(QStringLiteral("unsavedChangesDialog"));
    check(!window.close() && window.isVisible() && unsaved &&
          await([&] { return unsaved->property("visible").toBool(); }), "native Close is vetoed before showing the unsaved decision");
    check(!beforeCancel.isEmpty() && placements(root) == beforeCancel,
          "no dock is closed or floated by the pending unsaved decision");
    if (unsaved) QMetaObject::invokeMethod(unsaved, "reject");
    settle();
    check(window.isVisible() && content->modified() && read(note) == QByteArray("original") &&
          placements(root) == beforeCancel && !root->property("quitting").toBool(),
          "Cancel preserves the document, disk bytes and every dock placement");
    if (!check(content->save().isEmpty(), "save the editor copy before testing metadata failure")) return false;

    const auto manifest = app.project().file();
    const auto backup = app.project().filePath(QStringLiteral(".telemetry/close-backup.json"));
    const auto priorManifest = read(manifest);
    if (!check(QFile::rename(manifest, backup) && QDir().mkpath(manifest), "prepare actual project file refusal: a folder where the file was")) return false;
    const auto beforeFailure = placements(root);
    auto* error = root->findChild<QObject*>(QStringLiteral("projectMissingDialog"));
    check(!window.close() && window.isVisible() && error &&
          await([&] { return error->property("visible").toBool(); }) && !root->property("quitting").toBool(),
          "a project file gone refuses native Close and asks Project file missing");
    check(placements(root) == beforeFailure && app.openFiles().count() == 1,
          "failed metadata save does not tear down docks or local documents");
    if (!check(QDir().rmdir(manifest) && QFile::rename(backup, manifest) && read(manifest) == priorManifest,
               "previous durable manifest survives refusal")) return false;
    if (error) QMetaObject::invokeMethod(error, "reject");
    settle();

    const auto beforeClose = QJsonDocument::fromJson(KDDockWidgets::LayoutSaver{}.serializeLayout()).object();
    const auto layoutFile = app.workspaceState().savedPath(app.workspaceState().currentKey());
    check(window.close() && !window.isVisible() && root->property("quitting").toBool(),
          "an accepted close reaches KDDW only after project publication succeeds");
    const auto savedLayout = QJsonDocument::fromJson(read(layoutFile)).object();
    check(!savedLayout.isEmpty() &&
          savedLayout.value(QStringLiteral("mainWindows")) == beforeClose.value(QStringLiteral("mainWindows")) &&
          savedLayout.value(QStringLiteral("floatingWindows")) == beforeClose.value(QStringLiteral("floatingWindows")) &&
          savedLayout.value(QStringLiteral("closedDockWidgets")) == beforeClose.value(QStringLiteral("closedDockWidgets")),
          "saved layout contains the arrangement before native dock teardown");
    check(QJsonDocument::fromJson(read(manifest)).object().value(QStringLiteral("state")).toObject()
              .value(QStringLiteral("openFiles")).toArray().size() == 1 && read(note) == QByteArray("Xriginal"),
          "accepted close retains the document entry and saved editor bytes");
    check(app.warnings() == 0, "close lifecycle emits no QML warnings");
    std::printf("Project close: %u checks, %u failures\n", checks, failures);
    return failures == 0;
}
