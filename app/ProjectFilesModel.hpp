// Read-only navigation of the active project's files; no device or file writes. MIT.
#ifndef TELEMETRY_CLIENT_PROJECT_FILES_MODEL_HPP
#define TELEMETRY_CLIENT_PROJECT_FILES_MODEL_HPP
#pragma once

#include <QtCore/QHash>
#include <QtCore/QSortFilterProxyModel>
#include <QtGui/QFileSystemModel>

namespace telemetry_client {
// Qt owns lazy enumeration and filesystem notifications. The host chooses the
// project; this proxy hides its internal state (.telemetry/ and the project's
// own .tproj beside it) and refuses linked paths.
class ProjectFilesModel final : public QSortFilterProxyModel {
    Q_OBJECT
    Q_PROPERTY(QString rootPath READ rootPath NOTIFY changed)
    Q_PROPERTY(QModelIndex rootIndex READ rootIndex NOTIFY changed)
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
public:
    enum Role {
        NameRole = Qt::UserRole + 1,
        RelativePathRole,
        DirectoryRole,
        LocalFileRole,
        SizeRole
    };
    Q_ENUM(Role)

    explicit ProjectFilesModel(QObject* parent = nullptr);
    ~ProjectFilesModel() override;
    QString rootPath() const { return root_; }
    QModelIndex rootIndex() const;
    // Reset observers may ask while setProjectRoot has detached the source.
    bool ready() const { return !root_.isEmpty() && sourceModel() == &files_; }
    // Only existing directories without symbolic links/junctions are admitted.
    // Empty or invalid input clears the model. This never creates a directory.
    // projectFile: the name of the project's file in root, hidden like .telemetry.
    void setProjectRoot(const QString& root, const QString& projectFile = {});
    // Revalidate the root and current filters; Qt watches directory changes.
    Q_INVOKABLE void refresh();
    // An actionable existing regular file, rechecked against the current root.
    // The caller checks again at the actual open/copy boundary. As with Qt's
    // standard models, a plain QModelIndex must not survive a model reset;
    // retain a relative path or QPersistentModelIndex instead.
    Q_INVOKABLE QString filePathAt(const QModelIndex& index) const;
    // A checked existing file or directory for Copy path / Show in folder.
    Q_INVOKABLE QString pathAt(const QModelIndex& index) const;
    Q_INVOKABLE bool isDirectory(const QModelIndex& index) const;

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    int columnCount(const QModelIndex& parent = {}) const override;
    bool setData(const QModelIndex&, const QVariant&, int = Qt::EditRole) override { return false; }
    Qt::DropActions supportedDropActions() const override { return Qt::IgnoreAction; }
    Qt::DropActions supportedDragActions() const override { return Qt::IgnoreAction; }

Q_SIGNALS:
    void changed();

protected:
    bool filterAcceptsRow(int row, const QModelIndex& parent) const override;
    bool filterAcceptsColumn(int column, const QModelIndex& parent) const override;
    bool lessThan(const QModelIndex& left, const QModelIndex& right) const override;

private:
    static bool inside(const QString& path, const QString& root);
    static bool linkedComponent(const QString& path);
    QString safePath(const QString& path) const;
    QString pathFor(const QModelIndex& index) const;
    // The same check, remembered per source path for the view's roles, flags
    // and filtering; cleared on any change the source reports and on refresh.
    QString checkedPath(const QString& path) const;
    QString checkedPathFor(const QModelIndex& index) const;
    void forget();
    // What the cache knows of a folder and everything under it.
    void forgetUnder(const QString& folder);
    QFileSystemModel files_;
    QString root_, hidden_;
    mutable QHash<QString, QString> checked_;
};
} // namespace telemetry_client
#endif
