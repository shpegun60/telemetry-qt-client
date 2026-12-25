// The open project: its .tproj file, the folder that holds it, and checked,
// atomic state. MIT.
#ifndef TELEMETRY_CLIENT_PROJECT_STATE_HPP
#define TELEMETRY_CLIENT_PROJECT_STATE_HPP
#pragma once

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QVariantMap>
#include <memory>

class QLockFile;

namespace telemetry_client {
// GUI-thread owned. App drains work and resolves dirty documents before changing
// the project; this object owns paths/state, never the device or its queue.
// A project is a .tproj file inside its folder: the folder is the root every
// project path is relative to, the file's name is the project's name, and
// .telemetry/ beside it keeps this computer's state (the lock, the layouts).
class ProjectState final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY stateChanged)
    // The .tproj, absolute; empty without a project.
    Q_PROPERTY(QString file READ file NOTIFY stateChanged)
    // The folder that holds the file.
    Q_PROPERTY(QString rootPath READ rootPath NOTIFY stateChanged)
    Q_PROPERTY(QString name READ name NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(QString documentsRoot READ documentsRoot NOTIFY stateChanged)
    Q_PROPERTY(QString deviceFilesRoot READ deviceFilesRoot NOTIFY stateChanged)
    Q_PROPERTY(QString stateRoot READ stateRoot NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap state READ state NOTIFY stateChanged)
    // The file was opened without the folder it was made in: none of the
    // project's own folders stood beside it, so its documents are not there.
    Q_PROPERTY(bool alone READ alone NOTIFY stateChanged)
    // Changes when another project, or none, takes this one's place: on create,
    // open and close (and Save as); never on save or rename. Undo history
    // and other per-project memory start again when it changes.
    Q_PROPERTY(int generation READ generation NOTIFY generationChanged)
public:
    static constexpr const char* suffix = "tproj";

    explicit ProjectState(QObject* parent = nullptr);
    ~ProjectState() override;
    bool active() const { return !root_.isEmpty(); }
    QString file() const { return file_; }
    QString rootPath() const { return root_; }
    QString name() const;
    QString error() const { return error_; }
    QString documentsRoot() const;
    QString deviceFilesRoot() const;
    QString stateRoot() const;
    QVariantMap state() const { return state_; }
    bool alone() const { return alone_; }
    int generation() const { return generation_; }

    // A new project in file (<folder>/<name>.tproj), its folder made when
    // missing. Refused where a project already is, or inside another's folder.
    Q_INVOKABLE bool create(const QString& file);
    // A .tproj, the folder that holds one, or an older project (its folder or
    // its .telemetry/project.json), which is converted to a .tproj first. Of
    // several in one folder the one named is opened; the folder alone is
    // refused, naming them.
    Q_INVOKABLE bool open(const QString& path);
    // Leaves the project: its lock is released and nothing is saved (the
    // window saves first). The window is then as without a project.
    Q_INVOKABLE bool close();
    // Refused, and nothing written, when the file is no longer where it was:
    // saving never makes it again.
    Q_INVOKABLE bool saveState(const QVariantMap& state);
    // The file was renamed, moved or deleted while the project was open.
    Q_INVOKABLE bool fileMissing() const;
    // Renames the file in place; the folder keeps its name.
    Q_INVOKABLE bool rename(const QString& name);
    // Returns a checked absolute path; it never creates a file or directory.
    Q_INVOKABLE QString filePath(const QString& relative) const;
    // Document paths in saved state; the project file and .telemetry are not documents.
    Q_INVOKABLE QString relativePath(const QString& absolute) const;
    // Where a new project named name at location leads: {file, folder} in the
    // system's form and, when it cannot be made there, {problem}; {openable}
    // is a project in the way, which the user may open instead. newFolder:
    // the project gets a folder of its own, named after it; unused: that
    // folder must not be there yet (Save as). Asks the disk, which may take
    // long in a network folder; from any thread (ProjectPlan).
    static QVariantMap plan(const QString& name, const QString& location, bool newFolder, bool unused = false);
    // The part of it that asks no disk: a name no file can have, a location
    // that is no path, else {file, folder}.
    static QVariantMap namedPlan(const QString& name, const QString& location, bool newFolder);
    // An older project at path that open() would convert: {name, fileName},
    // its name and the .tproj it gets; empty for anything else.
    Q_INVOKABLE QVariantMap olderProject(const QString& path) const;
    // What stands in the way of renaming the project to name, in the user's
    // words; empty when nothing.
    Q_INVOKABLE QString renameProblem(const QString& name) const;
    // What is wrong with name as a project's name, in the user's words; empty when nothing.
    static QString nameProblem(const QString& name);

    // What a project's state may weigh as JSON, wherever it is written, read,
    // converted or put into the window: a full Watchlist, 8,192 values under
    // paths of 200 characters, is half of it with a format for each value.
    static constexpr qint64 maxFileBytes = 8 * 1024 * 1024;
    // The project file's format, version 2: {"format": "telemetry-project",
    // "version": 2, "state": {...}}, written without line breaks and indents,
    // read with them too. The migration writes and reads its conversion back
    // through these.
    static bool readFile(const QString& root, const QString& file, QVariantMap& state, QString& error);
    static bool writeFile(const QString& root, const QString& file, const QVariantMap& state, QString& error);
    // The .tproj files directly in folder, by name.
    static QStringList projectFiles(const QString& folder);
    static bool isProjectFile(const QString& path);
    // The checked path of relative under root: empty when it would leave root
    // or pass a link. It never creates a file or directory.
    static QString checkedPath(const QString& root, const QString& relative);
    // Whether name, in .telemetry, is a copy an import was making: its staging
    // file, or QSaveFile's own temporary beside it, which is the only one on
    // the disk until the copy is whole.
    static bool isImportStaging(const QString& name);
Q_SIGNALS:
    void stateChanged();
    void generationChanged();
    // An older project was converted to file while it was opened.
    void converted(const QString& name, const QString& file);
private:
    struct Target;
    Target resolve(const QString& path) const;
    bool begin();
    bool finish(bool success, QString error = {});
    // Takes the project lock in root, unless this object already holds it. shared:
    // other projects lie in root too, and the lock may be held for one of them.
    bool lock(const QString& root, const QString& name, bool shared, std::unique_ptr<QLockFile>& held, QString& error) const;
    void publish(const QString& root, const QString& file, QVariantMap state, std::unique_ptr<QLockFile> held,
                 bool alone);
    static bool validState(const QString& root, const QVariantMap& state, QString& error);
    // The project in folder: its name, else empty.
    static QString projectIn(const QString& folder);
    // The nearest folder above folder that holds a project, else empty.
    static QString enclosingProject(const QString& folder);

    QString root_, file_, error_;
    QVariantMap state_;
    std::unique_ptr<QLockFile> lock_;
    bool changing_ = false, alone_ = false;
    int generation_ = 0;
};
} // namespace telemetry_client
#endif
