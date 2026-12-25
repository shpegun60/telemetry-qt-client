// Project-root filtering over Qt's existing lazy, read-only filesystem model. MIT.
#include "ProjectFilesModel.hpp"

#include <Telemetry/Recording/LocalPath.hpp>
#include <Telemetry/UX/DeviceBytes.hpp>
#include <QtCore/QDir>
#include <QtCore/QDateTime>
#include <QtCore/QFileInfo>
#include <functional>

namespace telemetry_client {
namespace {
using telemetry::recording::linkedComponent;

#ifdef Q_OS_WIN
constexpr auto pathCase = Qt::CaseInsensitive;
#else
constexpr auto pathCase = Qt::CaseSensitive;
#endif
}

ProjectFilesModel::ProjectFilesModel(QObject* parent)
    : QSortFilterProxyModel(parent)
{
    files_.setReadOnly(true);
    files_.setOptions(QFileSystemModel::DontResolveSymlinks |
                      QFileSystemModel::DontUseCustomDirectoryIcons);
    files_.setFilter(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden |
                     QDir::System | QDir::NoSymLinks);
    setDynamicSortFilter(true);
    setSortCaseSensitivity(pathCase);
    sort(0);
    connect(&files_, &QFileSystemModel::directoryLoaded, this, [this](const QString& folder) {
        forgetUnder(folder);
        Q_EMIT changed();
    });
    // A file added, removed, renamed or replaced may now be a link or gone:
    // its folder is checked again, the rest of the tree is kept.
    connect(&files_, &QAbstractItemModel::rowsInserted, this,
            [this](const QModelIndex& parent) { forgetUnder(files_.filePath(parent)); });
    connect(&files_, &QAbstractItemModel::rowsRemoved, this,
            [this](const QModelIndex& parent) { forgetUnder(files_.filePath(parent)); });
    connect(&files_, &QAbstractItemModel::dataChanged, this,
            [this](const QModelIndex& first) { forgetUnder(files_.filePath(first.parent())); });
    connect(&files_, &QAbstractItemModel::modelReset, this, &ProjectFilesModel::forget);
    connect(&files_, &QFileSystemModel::fileRenamed, this,
            [this](const QString& folder) { forgetUnder(folder); });
}

void ProjectFilesModel::forget()
{
    checked_.clear();
}

void ProjectFilesModel::forgetUnder(const QString& folder)
{
    // An unnamed folder is the model's root: nothing narrower is known.
    if (folder.isEmpty()) {
        forget();
        return;
    }
    const auto prefix = folder.endsWith(QLatin1Char('/')) ? folder : folder + QLatin1Char('/');
    for (auto it = checked_.begin(); it != checked_.end();) {
        if (it.key().compare(folder, pathCase) == 0 || it.key().startsWith(prefix, pathCase))
            it = checked_.erase(it);
        else
            ++it;
    }
}

ProjectFilesModel::~ProjectFilesModel()
{
    // The owned source and root string are members: detach while both still
    // exist, before QObject's source-destruction notification can reach us.
    setSourceModel(nullptr);
}

bool ProjectFilesModel::inside(const QString& path, const QString& root)
{
    const auto relative = QDir(root).relativeFilePath(path);
    return !QDir::isAbsolutePath(relative) && relative != QStringLiteral("..") &&
           !relative.startsWith(QStringLiteral("../"));
}

void ProjectFilesModel::setProjectRoot(const QString& root, const QString& projectFile)
{
    const QFileInfo info(root);
    const auto accepted = !root.isEmpty() && info.exists() && info.isDir() && !linkedComponent(root)
        ? QDir::cleanPath(info.canonicalFilePath()) : QString{};
    const auto hidden = accepted.isEmpty() ? QString{} : QFileInfo(projectFile).fileName();
    if (accepted == root_) {
        if (hidden != hidden_) {
            // The project file was renamed: the same tree, another entry hidden.
            const bool filtering = ready();
            if (filtering) beginFilterChange();
            hidden_ = hidden;
            forget();
            if (filtering) {
                endFilterChange(Direction::Rows);
                Q_EMIT changed();
            }
        }
        return;
    }
    // Detaching invalidates persistent proxy indexes before changing the root.
    // The source's ordinary directory notifications cannot publish the old tree.
    setSourceModel(nullptr);
    forget();
    root_ = accepted;
    hidden_ = hidden;
    if (!root_.isEmpty()) {
        files_.setRootPath(root_);
        setSourceModel(&files_);
        sort(0);
    }
    Q_EMIT changed();
}

QModelIndex ProjectFilesModel::rootIndex() const
{
    return ready() ? mapFromSource(files_.index(root_)) : QModelIndex{};
}

void ProjectFilesModel::refresh()
{
    forget();
    const auto current = root_;
    setProjectRoot(current, hidden_);
    if (ready()) {
        beginFilterChange();
        endFilterChange(Direction::Rows);
        Q_EMIT changed();
    }
}

QString ProjectFilesModel::safePath(const QString& path) const
{
    if (!ready() || path.isEmpty())
        return {};
    const QFileInfo rootInfo(root_), info(path);
    if (!rootInfo.isDir() || rootInfo.canonicalFilePath().compare(root_, pathCase) != 0 ||
        !info.exists() || linkedComponent(path))
        return {};
    const auto canonical = QDir::cleanPath(info.canonicalFilePath());
    if (canonical.isEmpty() || !inside(canonical, root_))
        return {};
    const auto relative = QDir(root_).relativeFilePath(canonical);
    const auto first = relative.section(QLatin1Char('/'), 0, 0);
    if (first.compare(QStringLiteral(".telemetry"), pathCase) == 0 ||
        (!hidden_.isEmpty() && relative.compare(hidden_, pathCase) == 0))
        return {};
    // The device's bytes as read are the program's record, not a file to
    // open: hidden wherever a device's folder keeps them.
    const auto records = telemetry::ux::DeviceBytes::folderName();
    for (const auto parts = relative.split(QLatin1Char('/'), Qt::SkipEmptyParts); const auto& part : parts)
        if (part.compare(records, pathCase) == 0)
            return {};
    return canonical;
}

QString ProjectFilesModel::pathFor(const QModelIndex& index) const
{
    if (!ready() || !index.isValid() || index.model() != this || index.column() != 0)
        return {};
    return safePath(files_.filePath(mapToSource(index)));
}

QString ProjectFilesModel::checkedPath(const QString& path) const
{
    if (!ready() || path.isEmpty())
        return {};
    const auto known = checked_.constFind(path);
    if (known != checked_.constEnd())
        return *known;
    // Bounded: a project tree the view has expanded, cleared on any change.
    if (checked_.size() >= 65536)
        checked_.clear();
    const auto result = safePath(path);
    checked_.insert(path, result);
    return result;
}

QString ProjectFilesModel::checkedPathFor(const QModelIndex& index) const
{
    if (!ready() || !index.isValid() || index.model() != this || index.column() != 0)
        return {};
    return checkedPath(files_.filePath(mapToSource(index)));
}

QString ProjectFilesModel::filePathAt(const QModelIndex& index) const
{
    const auto path = pathFor(index);
    return !path.isEmpty() && QFileInfo(path).isFile() ? path : QString{};
}

QString ProjectFilesModel::pathAt(const QModelIndex& index) const
{
    return pathFor(index);
}

bool ProjectFilesModel::isDirectory(const QModelIndex& index) const
{
    const auto path = pathFor(index);
    return !path.isEmpty() && QFileInfo(path).isDir();
}

QVariant ProjectFilesModel::data(const QModelIndex& index, int role) const
{
    const auto path = checkedPathFor(index);
    if (path.isEmpty())
        return {};
    // The source keeps what it read of each entry; actions check again.
    const auto source = mapToSource(index);
    const bool directory = files_.isDir(source);
    switch (role) {
    case Qt::DisplayRole:
    case NameRole: return files_.fileName(source);
    case RelativePathRole: return QDir(root_).relativeFilePath(path);
    case DirectoryRole: return directory;
    case LocalFileRole: return directory ? QString{} : path;
    case SizeRole: return directory ? QVariant{} : QVariant(files_.size(source));
    case DeviceDiffersRole:
    case DeviceReadAtRole: {
        // Only a device's folder keeps records; nothing else is looked at.
        const auto devices = QDir(root_).filePath(QStringLiteral("devices"));
        if (directory || !inside(path, devices))
            return role == DeviceDiffersRole ? QVariant(qint64{0}) : QVariant(QDateTime{});
        const auto copy = telemetry::ux::DeviceBytes::compare(path);
        if (role == DeviceDiffersRole)
            return copy.known ? copy.differs : qint64{0};
        return copy.readAt;
    }
    default: return {};
    }
}

void ProjectFilesModel::refreshDeviceState(const QString& localFile)
{
    if (!ready())
        return;
    const QList<int> roles{DeviceDiffersRole, DeviceReadAtRole};
    if (!localFile.isEmpty()) {
        // Only rows the view has already read, found by name from the root.
        // Asking the source for a path - QFileSystemModel::index(path) - makes
        // nodes of a folder not read yet, which is then never read or
        // watched: files added to it later were never shown.
        const auto path = QDir::cleanPath(QFileInfo(localFile).absoluteFilePath());
        if (!inside(path, root_))
            return;
        auto at = rootIndex();
        for (const auto parts = QDir(root_).relativeFilePath(path).split(QLatin1Char('/'), Qt::SkipEmptyParts); const auto& part : parts) {
            if (canFetchMore(at))
                return;
            QModelIndex found;
            for (int row = 0; row < rowCount(at) && !found.isValid(); ++row) {
                const auto child = index(row, 0, at);
                if (files_.fileName(mapToSource(child)).compare(part, pathCase) == 0)
                    found = child;
            }
            if (!found.isValid())
                return;
            at = found;
        }
        if (at.isValid() && at != rootIndex())
            Q_EMIT dataChanged(at, at, roles);
        return;
    }
    // Every row of every folder the view has opened.
    std::function<void(const QModelIndex&)> walk = [&](const QModelIndex& parent) {
        const int rows = rowCount(parent);
        if (rows == 0)
            return;
        Q_EMIT dataChanged(index(0, 0, parent), index(rows - 1, 0, parent), roles);
        for (int row = 0; row < rows; ++row) {
            const auto child = index(row, 0, parent);
            if (hasChildren(child) && !canFetchMore(child))
                walk(child);
        }
    };
    walk(rootIndex());
}

QHash<int, QByteArray> ProjectFilesModel::roleNames() const
{
    return {{NameRole, "name"}, {RelativePathRole, "relativePath"},
            {DirectoryRole, "directory"}, {LocalFileRole, "localFile"}, {SizeRole, "size"},
            {DeviceDiffersRole, "deviceDiffers"}, {DeviceReadAtRole, "deviceReadAt"}};
}

Qt::ItemFlags ProjectFilesModel::flags(const QModelIndex& index) const
{
    return checkedPathFor(index).isEmpty() ? Qt::NoItemFlags : Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}

int ProjectFilesModel::columnCount(const QModelIndex& parent) const
{
    return ready() ? QSortFilterProxyModel::columnCount(parent) : 0;
}

bool ProjectFilesModel::filterAcceptsColumn(int column, const QModelIndex&) const
{
    return column == 0;
}

bool ProjectFilesModel::filterAcceptsRow(int row, const QModelIndex& parent) const
{
    if (!ready())
        return false;
    const auto index = files_.index(row, 0, parent);
    const auto path = files_.filePath(index);
    if (!checkedPath(path).isEmpty())
        return true;
    // The source's ancestor chain is needed to map TreeView.rootIndex. It has
    // no readable roles or actionable flags outside the project itself.
    const QFileInfo info(path);
    return info.isDir() && !linkedComponent(path) &&
           inside(root_, QDir::cleanPath(info.canonicalFilePath()));
}

bool ProjectFilesModel::lessThan(const QModelIndex& left, const QModelIndex& right) const
{
    const bool leftDir = files_.isDir(left), rightDir = files_.isDir(right);
    if (leftDir != rightDir)
        return leftDir;
    return QString::compare(files_.fileName(left), files_.fileName(right), pathCase) < 0;
}
} // namespace telemetry_client
