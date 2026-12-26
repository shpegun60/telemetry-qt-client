// One cancellable file import into the active project. Host-only. MIT.
#ifndef TELEMETRY_CLIENT_PROJECT_IMPORT_HPP
#define TELEMETRY_CLIENT_PROJECT_IMPORT_HPP
#pragma once

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <QtCore/QThread>
#include <functional>
#include <memory>

namespace telemetry_client {
class ProjectState;
// GUI-thread owner. The host prevents project switches while active. The worker
// borrows no QObject and uses only captured paths; destruction cancels and joins.
class ProjectImport final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY stateChanged)
    Q_PROPERTY(double progress READ progress NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
public:
    explicit ProjectImport(ProjectState* project, QObject* parent = nullptr);
    ~ProjectImport() override;
    bool active() const { return active_; }
    double progress() const { return progress_; }
    QString error() const { return error_; }
    Q_INVOKABLE bool start(const QString& source);
    // Cooperative between 64 KiB reads; a completed publication stays success.
    Q_INVOKABLE void cancel();
Q_SIGNALS:
    void stateChanged();
    // A successful local filename, or an empty filename and an error. Emitted
    // after worker cleanup, always on this object's thread.
    void finished(const QString& localFile, const QString& error);
private:
    struct Job;
    struct Result;
    static Result copy(const std::shared_ptr<Job>& job, const std::function<void()>& progress);
    void complete(const std::shared_ptr<Job>& job, const Result& result);
    bool refuse(QString error);

    QPointer<ProjectState> project_;
    std::shared_ptr<Job> job_;
    std::unique_ptr<QThread> worker_;
    QString error_;
    double progress_ = 0;
    bool active_ = false, publishing_ = false;
};
} // namespace telemetry_client
#endif
