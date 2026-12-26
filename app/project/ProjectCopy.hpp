// Save project as: a copy of the open project in a new folder, made off the
// GUI thread; and the block copy ProjectImport shares. MIT.
#ifndef TELEMETRY_CLIENT_PROJECT_COPY_HPP
#define TELEMETRY_CLIENT_PROJECT_COPY_HPP
#pragma once

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <QtCore/QVariantMap>
#include <QtCore/QThread>
#include <functional>
#include <memory>

class QFile;
class QIODevice;

namespace telemetry_client {
class ProjectState;

// One copy engine for imports and Save as: size bytes of input into output in
// 64 KiB blocks. cancelled() is asked before each block and copied(total)
// told after it. Read or Write, with why, when a block could not be moved.
enum class BlockCopy { Done, Cancelled, Read, Write };
BlockCopy copyBlocks(QIODevice& input, QIODevice& output, qint64 size, const std::function<bool()>& cancelled,
                     const std::function<void(qint64)>& copied, QString& why);

// GUI-thread owner. The host keeps the project still while a copy runs (the
// same idle guard as a switch) and has saved it first. The worker borrows no
// QObject; destruction cancels and joins. The copy holds everything in the
// project's folder but *.lock, SQLite's -shm, the import staging and another
// project's .tproj beside its own; with
// recordings left out, also devices/<source>/recordings/ and the state's
// recordingView. Each file keeps its time, by which the newest of the kept
// Modbus maps is told, and is on the disk itself before the .tproj is written,
// last: a power cut leaves a whole copy or none. A copy that stops - cancelled
// or failed - removes exactly the files and folders it made.
class ProjectCopy final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY stateChanged)
    Q_PROPERTY(bool cancelling READ cancelling NOTIFY stateChanged)
    Q_PROPERTY(qint64 copied READ copied NOTIFY stateChanged)
    Q_PROPERTY(qint64 total READ total NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    // What the open project holds, measured off the GUI thread by measure():
    // -1 until known.
    Q_PROPERTY(qint64 projectBytes READ projectBytes NOTIFY measured)
    Q_PROPERTY(qint64 recordingBytes READ recordingBytes NOTIFY measured)
public:
    // Hands what was written to file over to the disk; false with why. A check
    // stands in for a disk that refuses.
    using Flush = std::function<bool(QFile& file, QString& why)>;
    explicit ProjectCopy(ProjectState* project, QObject* parent = nullptr, Flush flush = {});
    ~ProjectCopy() override;
    bool active() const { return active_; }
    bool cancelling() const { return cancelling_; }
    qint64 copied() const { return copied_; }
    qint64 total() const { return total_; }
    QString error() const { return error_; }
    qint64 projectBytes() const { return projectBytes_; }
    qint64 recordingBytes() const { return recordingBytes_; }

    // Measures the open project's files: what a copy takes, with and without
    // its recordings.
    Q_INVOKABLE void measure();
    // The drive location is on: {volume ("D:"), free bytes}; free -1 when unknown.
    // Asks the disk; from any thread.
    static QVariantMap space(const QString& location);
    // Copies the open project to file (<new folder>/<name>.tproj, the folder
    // not there yet), its .tproj holding state.
    Q_INVOKABLE bool start(const QString& file, const QVariantMap& state, bool leaveRecordingsOut);
    // Cooperative between blocks; a copy that finished stays finished.
    Q_INVOKABLE void cancel();
    // "3.4 GB", the user's units for a copy.
    Q_INVOKABLE static QString sizeText(qint64 bytes);
Q_SIGNALS:
    void stateChanged();
    void measured();
    // The copy's .tproj when it was made; else empty, with error (empty when
    // cancelled). After the worker's cleanup, always on this object's thread.
    void finished(const QString& file, const QString& error, bool cancelled);
private:
    struct Job;
    struct Result;
    static Result run(const std::shared_ptr<Job>& job, const std::function<void()>& progress);
    void complete(const std::shared_ptr<Job>& job, const Result& result);
    bool refuse(QString error);

    QPointer<ProjectState> project_;
    Flush flush_;
    std::shared_ptr<Job> job_;
    std::unique_ptr<QThread> worker_;
    QString error_;
    qint64 copied_ = 0, total_ = 0, projectBytes_ = -1, recordingBytes_ = -1;
    int measuring_ = 0;
    bool active_ = false, cancelling_ = false;
};
} // namespace telemetry_client
#endif
