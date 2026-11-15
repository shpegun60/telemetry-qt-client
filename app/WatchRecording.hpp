// One project recording over the existing Watchlist and session. MIT.
#ifndef TELEMETRY_CLIENT_WATCH_RECORDING_HPP
#define TELEMETRY_CLIENT_WATCH_RECORDING_HPP
#pragma once

#include "RecordingStore.hpp"
#include <Telemetry/UX/WatchFrame.hpp>
#include <QtCore/QHash>
#include <QtCore/QSet>
#include <QtCore/QPointer>
#include <optional>

namespace telemetry::integration::qt { class ConnectionSession; }
namespace telemetry::ux { class DynamicConfiguratorProvider; }
namespace telemetry_client {
class ProjectState;

// GUI-thread owner. Only the existing provider sends reads. Its owned terminal
// signal is enqueued directly; Qt signals never contain a SQL connection/view.
// A run ends at Stop/disconnect/admission change, never resumes automatically.
class WatchRecording final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool starting READ starting NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString databasePath READ databasePath NOTIFY changed)
    Q_PROPERTY(QString runId READ runId NOTIFY changed)
    Q_PROPERTY(QString accepted READ accepted NOTIFY changed)
    Q_PROPERTY(QString committed READ committed NOTIFY changed)
    Q_PROPERTY(QString unrecorded READ unrecorded NOTIFY changed)
    Q_PROPERTY(bool hasUnsavedTerminal READ hasUnsavedTerminal NOTIFY changed)
public:
    WatchRecording(ProjectState* project, telemetry::ux::DynamicConfiguratorProvider* provider,
                   telemetry::integration::qt::ConnectionSession* session, QObject* parent = nullptr);
    ~WatchRecording() override;
    bool busy() const { return busy_; }
    bool starting() const { return busy_ && !started_ && !stopping_; }
    QString status() const;
    QString error() const;
    QString databasePath() const { return store_.progress().databasePath; }
    QString runId() const { return runId_; }
    QString accepted() const { return QString::number(store_.progress().accepted); }
    QString committed() const { return QString::number(store_.progress().committed); }
    QString unrecorded() const { return QString::number(unrecorded_); }
    bool hasUnsavedTerminal() const { return unsaved_.has_value(); }
    Q_INVOKABLE QString unsavedTerminalJson() const;
    // Explicit acknowledgement only after polling/storage have stopped. A new
    // run cannot silently replace an unsaved terminal result from a failed run.
    Q_INVOKABLE bool discardUnsavedTerminal();
    // False means no start was accepted. True first commits schema/metadata,
    // then explicitly starts the provider, if the frozen admission still holds.
    Q_INVOKABLE bool begin(bool polling);
    Q_INVOKABLE void stop();
    // The last run's path and counters, once its file was removed (Clear
    // recordings). Not while recording. An unsaved response stays, and so
    // does the problem that says why it was not saved.
    bool forgetFinished();
    RecordingStore::Progress progress() const { return store_.progress(); }
Q_SIGNALS:
    void changed();
    // Metadata is committed; observers may open the independent readonly view.
    void opened(const QString& databasePath, const QString& runId);
    void finished(const QString& databasePath);
private:
    bool current() const;
    bool prepare(RecordingContext& context);
    // The watched rows as recorded fields, with each series' value type.
    struct Described {
        QVector<RecordedField> fields;
        QHash<quint64, telemetry::ux::WatchValueType> types;
    };
    std::optional<Described> describe() const;
    // The Watchlist changed while recording: its rows are described now, and
    // become a new session when a read of them first arrives.
    void follow();
    qint64 sessionFor(quint64 membership);
    void ready();
    void capture(const telemetry::ux::WatchFrame& frame);
    void queueUpdate();
    void update();
    void halt(const QString& reason);

    QPointer<ProjectState> project_;
    QPointer<telemetry::ux::DynamicConfiguratorProvider> provider_;
    QPointer<telemetry::integration::qt::ConnectionSession> session_;
    RecordingStore store_;
    QString projectRoot_, error_, stopReason_, runId_;
    // By series: a whole Field's id, or a value's key (id | (1 + leaf) << 32).
    QHash<quint64, telemetry::ux::WatchValueType> fields_;
    telemetry::ux::WatchSourceSnapshot source_;
    quint64 membership_ = 0;
    // The session each Watchlist membership is recorded under, the rows of a
    // membership not read yet, and the session the last read went to.
    QHash<quint64, qint64> sessionOf_;
    QHash<quint64, Described> pending_;
    qint64 sessionKey_ = 1;
    QSet<quint64> sessionKeys_;
    qint64 splitUtcMs_ = 0;
    qint64 binding_ = 0, unrecorded_ = 0;
    std::optional<telemetry::ux::WatchFrame> unsaved_;
    bool busy_ = false, polling_ = false, started_ = false, stopping_ = false;
    bool queued_ = false, updating_ = false;
};
} // namespace telemetry_client
#endif
