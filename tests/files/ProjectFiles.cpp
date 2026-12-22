// Actual filesystem fixtures exercise the host's read-only project explorer. MIT.
#include "ProjectFiles.hpp"
#include "files/ProjectFilesModel.hpp"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QItemSelectionModel>
#include <QtCore/QPersistentModelIndex>
#include <QtCore/QProcess>
#include <QtCore/QThread>
#include <QtGui/QStandardItemModel>
#include <cstdio>
#include <atomic>
#include <functional>

namespace {
std::atomic<unsigned> nativeWarnings{0};
QtMessageHandler previousHandler = nullptr;
void recordWarnings(QtMsgType type, const QMessageLogContext& context, const QString& message)
{
    if (type == QtWarningMsg) ++nativeWarnings;
    if (previousHandler) previousHandler(type, context, message);
    else std::fprintf(stderr, "%s\n", qPrintable(message));
}
struct WarningCapture {
    WarningCapture() { nativeWarnings = 0; previousHandler = qInstallMessageHandler(recordWarnings); }
    ~WarningCapture() { qInstallMessageHandler(previousHandler); previousHandler = nullptr; }
};
bool await(const std::function<bool()>& done)
{
    QElapsedTimer time;
    time.start();
    while (!done() && time.elapsed() < 10000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
    return done();
}

bool write(const QString& path, const QByteArray& bytes = "sample")
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return false;
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

QModelIndex child(telemetry_client::ProjectFilesModel& model, const QModelIndex& parent,
                  const QString& name)
{
    if (model.canFetchMore(parent))
        model.fetchMore(parent);
    for (int row = 0; row < model.rowCount(parent); ++row) {
        const auto index = model.index(row, 0, parent);
        if (model.data(index, telemetry_client::ProjectFilesModel::NameRole).toString() == name)
            return index;
    }
    return {};
}

bool directoryLink(const QString& target, const QString& link)
{
#ifdef Q_OS_WIN
    // NTFS junctions need no developer-mode or symbolic-link privilege. The
    // generated fixture paths are quoted, and shell expansion bytes refused.
    const auto paths = target + link;
    if (paths.contains(QLatin1Char('"')) || paths.contains(QLatin1Char('%')) ||
        paths.contains(QLatin1Char('\r')) || paths.contains(QLatin1Char('\n')))
        return false;
    QProcess process;
    process.setProgram(QStringLiteral("cmd.exe"));
    process.setNativeArguments(QStringLiteral("/d /c mklink /J \"") + QDir::toNativeSeparators(link) +
                               QStringLiteral("\" \"") + QDir::toNativeSeparators(target) + QLatin1Char('"'));
    process.start();
    return process.waitForFinished(10000) && process.exitCode() == 0 && QFileInfo(link).isJunction();
#else
    return QFile::link(target, link) && QFileInfo(link).isSymbolicLink();
#endif
}
}

bool runProjectFilesModelCheck(const QString& folder)
{
    using Model = telemetry_client::ProjectFilesModel;
    WarningCapture messages;
    unsigned checks = 0, failures = 0;
    const auto check = [&](bool ok, const char* label) {
        ++checks;
        if (!ok) ++failures;
        std::printf("project files %s: %s\n", ok ? "PASS" : "FAIL", label);
        return ok;
    };
    const QDir fixture(QDir(folder).filePath(QStringLiteral("project-files-model")));
    const auto first = fixture.filePath(QStringLiteral("first"));
    const auto second = fixture.filePath(QStringLiteral("second"));
    const auto outside = fixture.filePath(QStringLiteral("outside"));
    if (!check(!QFileInfo::exists(fixture.path()) &&
                   write(first + QStringLiteral("/alpha/same.txt")) &&
                   write(first + QStringLiteral("/beta/same.txt")) &&
                   write(first + QStringLiteral("/.env")) &&
                   write(first + QStringLiteral("/.telemetry/project.lock"), "internal") &&
                   write(first + QStringLiteral("/first.tproj"), "internal") &&
                   write(first + QStringLiteral("/alpha/nested.tproj"), "a user's file") &&
                   write(first + QStringLiteral("/alpha/.telemetry/user.txt")) &&
                   QDir().mkpath(first + QStringLiteral("/empty")) &&
                   write(first + QStringLiteral("/root.txt")) &&
                   write(second + QStringLiteral("/second.txt")) &&
                   write(outside + QStringLiteral("/same.txt"), "outside"),
               "fresh project fixtures exist without device I/O")) return false;

    Model model;
    unsigned resetObservers = 0;
    bool invalidDetachedState = false;
    QObject::connect(&model, &QAbstractItemModel::modelReset, &model, [&] {
        ++resetObservers;
        // Exactly the synchronous property read made by QML during detachment.
        const auto root = model.rootIndex();
        if (!model.sourceModel() && (model.ready() || root.isValid())) invalidDetachedState = true;
    });
    check(!model.ready() && !model.rootIndex().isValid() && model.rowCount() == 0,
          "no project means an empty non-actionable model");
    model.setProjectRoot(first, first + QStringLiteral("/first.tproj"));
    check(model.ready() && model.rootPath() == QFileInfo(first).canonicalFilePath() &&
              await([&] { return model.rootIndex().isValid() && model.rowCount(model.rootIndex()) == 5; }),
          "project contents load lazily at a checked canonical root");
    const QPersistentModelIndex root(model.rootIndex());
    check(model.columnCount(root) == 1 && model.data(model.index(0, 0, root), Model::DirectoryRole).toBool(),
          "the tree has one column and directories before files");
    bool extraColumnsRejected = true;
    const auto sourceRoot = model.mapToSource(root);
    for (int column = 1; column < model.sourceModel()->columnCount(sourceRoot); ++column) {
        extraColumnsRejected = extraColumnsRejected && !model.hasIndex(0, column, root) &&
            !model.index(0, column, root).isValid() &&
            !model.mapFromSource(model.sourceModel()->index(0, column, sourceRoot)).isValid();
    }
    check(extraColumnsRejected,
          "indexes and source mappings reject every column beyond the single visible column");
    check(!child(model, root, QStringLiteral(".telemetry")).isValid() &&
              !child(model, root, QStringLiteral("first.tproj")).isValid() &&
              child(model, root, QStringLiteral(".env")).isValid(),
          "only root metadata and the project's own file are hidden; user dotfiles remain visible");
    // The project file renamed: the old name shows, the new one hides.
    model.setProjectRoot(first, first + QStringLiteral("/renamed.tproj"));
    check(await([&] { return child(model, root, QStringLiteral("first.tproj")).isValid(); }) &&
              model.rowCount(root) == 6 && root.isValid(),
          "a renamed project file hides by its new name, in the same tree");
    model.setProjectRoot(first, first + QStringLiteral("/first.tproj"));
    check(await([&] { return !child(model, root, QStringLiteral("first.tproj")).isValid(); }) && model.rowCount(root) == 5,
          "and back");
    const QPersistentModelIndex alpha(child(model, root, QStringLiteral("alpha")));
    const QPersistentModelIndex beta(child(model, root, QStringLiteral("beta")));
    QPersistentModelIndex a, b;
    check(await([&] {
              a = child(model, alpha, QStringLiteral("same.txt"));
              b = child(model, beta, QStringLiteral("same.txt"));
              return a.isValid() && b.isValid();
          }) && model.data(a, Model::RelativePathRole).toString() == QStringLiteral("alpha/same.txt") &&
              model.data(b, Model::RelativePathRole).toString() == QStringLiteral("beta/same.txt") &&
              model.filePathAt(a) != model.filePathAt(b),
          "duplicate labels keep distinct stable relative paths");
    QPersistentModelIndex nestedMetadata;
    check(await([&] {
              nestedMetadata = child(model, alpha, QStringLiteral(".telemetry"));
              return nestedMetadata.isValid() &&
                     child(model, nestedMetadata, QStringLiteral("user.txt")).isValid();
          }), "a user's nested .telemetry folder is not root metadata");
    check(await([&] { return child(model, alpha, QStringLiteral("nested.tproj")).isValid(); }),
          "a .tproj below the root is a user's file");
    check(model.filePathAt(alpha).isEmpty() && model.data(a, Model::SizeRole).toLongLong() == 6 &&
              !model.setData(a, QStringLiteral("rename")) &&
              !(model.flags(a) & (Qt::ItemIsEditable | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled)) &&
              model.supportedDragActions() == Qt::IgnoreAction && model.supportedDropActions() == Qt::IgnoreAction,
          "only regular files are actionable and the model has no mutations or drag/drop");
    check(model.isDirectory(child(model, root, QStringLiteral("empty"))) &&
              model.isDirectory(alpha) && !model.isDirectory(a) &&
              model.pathAt(alpha) == QFileInfo(first + QStringLiteral("/alpha")).canonicalFilePath() &&
              model.pathAt(a) == model.filePathAt(a),
          "empty directories and files have checked paths for keyboard and context actions");
    QStandardItemModel foreign;
    foreign.appendRow(new QStandardItem(QStringLiteral("foreign")));
    check(model.filePathAt(foreign.index(0, 0)).isEmpty() && model.filePathAt({}).isEmpty() &&
              model.pathAt(foreign.index(0, 0)).isEmpty() && model.pathAt({}).isEmpty(),
          "foreign and invalid indexes cannot resolve a project path");

    QItemSelectionModel selection(&model);
    selection.setCurrentIndex(a, QItemSelectionModel::ClearAndSelect);
    const QPersistentModelIndex stale(a);
    model.setProjectRoot(second);
    check(!stale.isValid() && !selection.currentIndex().isValid() &&
              model.filePathAt(stale).isEmpty() &&
              await([&] { return child(model, model.rootIndex(), QStringLiteral("second.txt")).isValid(); }),
          "changing projects invalidates persistent indexes and selection");
    model.setProjectRoot(first + QStringLiteral("/missing"));
    check(!model.ready() && model.rowCount() == 0 && !QFileInfo::exists(first + QStringLiteral("/missing")),
          "an invalid root clears the tree without creating a directory");
    model.setProjectRoot(first + QStringLiteral("/root.txt"));
    check(!model.ready(), "a file cannot be a project root");

    const auto escape = first + QStringLiteral("/escape");
    const auto rootLink = fixture.filePath(QStringLiteral("linked-root"));
    check(directoryLink(outside, escape) && directoryLink(first, rootLink),
          "real directory-link escape controls were created");
    model.setProjectRoot(rootLink);
    check(!model.ready(), "a linked project root is refused");
    model.setProjectRoot(rootLink + QStringLiteral("/alpha"));
    check(!model.ready(), "a linked ancestor cannot hide inside the project root path");
    model.setProjectRoot(first);
    check(await([&] { return model.rootIndex().isValid() &&
              child(model, model.rootIndex(), QStringLiteral("root.txt")).isValid(); }) &&
              !child(model, model.rootIndex(), QStringLiteral("escape")).isValid(),
          "a directory link outside the project is never published");

    const auto leaf = child(model, model.rootIndex(), QStringLiteral("root.txt"));
    const QPersistentModelIndex removed(leaf);
    check(QFile::remove(first + QStringLiteral("/root.txt")) && model.filePathAt(removed).isEmpty(),
          "a removed file is refused before delayed filesystem notifications");
    const QPersistentModelIndex currentAlpha(child(model, model.rootIndex(), QStringLiteral("alpha")));
    QPersistentModelIndex currentLeaf;
    check(await([&] {
              currentLeaf = child(model, currentAlpha, QStringLiteral("same.txt"));
              return currentLeaf.isValid();
          }), "an existing nested file is selected before a path replacement");
    const QPersistentModelIndex replaced(currentLeaf);
    // Windows directory watchers keep a handle that prevents this adversarial
    // rename. Disable that standard Qt source option only for this control:
    // cached indexes stay alive, and our path guard must work before any new
    // filesystem notification. No production inspection hook is required.
    auto* source = qobject_cast<QFileSystemModel*>(model.sourceModel());
    if (source)
        source->setOption(QFileSystemModel::DontWatchForChanges);
    const bool renamed = source && QDir().rename(first + QStringLiteral("/alpha"), first + QStringLiteral("/original-alpha"));
    const bool relinked = renamed && directoryLink(outside, first + QStringLiteral("/alpha"));
    const auto resolvedAfterReplacement = model.filePathAt(replaced);
    std::printf("project files replacement: renamed=%d link=%d resolved=%s\n", renamed, relinked,
                qPrintable(resolvedAfterReplacement));
    check(renamed && relinked && resolvedAfterReplacement.isEmpty(),
          "revalidation refuses a parent replaced by an outside junction or symlink");
    model.refresh();
    check(!child(model, model.rootIndex(), QStringLiteral("alpha")).isValid(),
          "Refresh revalidates the filter without following the replacement link");
    model.setProjectRoot({});
    check(!model.ready() && !model.rootIndex().isValid() && model.rowCount() == 0,
          "closing the project leaves no actionable filesystem rows");
    {
        Model activeAtDestruction;
        activeAtDestruction.setProjectRoot(second);
        check(activeAtDestruction.ready() && activeAtDestruction.rootIndex().isValid(),
              "an active owned filesystem source also shuts down safely");
    }
    check(resetObservers >= 3 && !invalidDetachedState,
          "synchronous reset observers cannot map a detached source or publish a ready root");
    check(nativeWarnings.load() == 0, "root changes, reset observers and teardown emit no native Qt warnings");
    std::printf("project files: %u checks, %u failed\n", checks, failures);
    return failures == 0;
}
