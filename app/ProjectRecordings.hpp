// The open project's recordings as a whole: what they hold, and Clear
// recordings. MIT.
#ifndef TELEMETRY_CLIENT_PROJECT_RECORDINGS_HPP
#define TELEMETRY_CLIENT_PROJECT_RECORDINGS_HPP
#pragma once
#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QVariantMap>

namespace telemetry::recording { class HistoryReader; }
namespace telemetry::ux { class RecordedTraces; }
namespace telemetry_client {
using telemetry::recording::HistoryReader;
using telemetry::ux::RecordedTraces;
class ProjectState;
class WatchRecording;

// GUI-thread owned. Recordings are never removed on their own: only the user
// removes them, a file at a time or every one of the open project's by Clear
// recordings, which asks first with what goes and how much (survey()).
//
// A recording is devices/<source>/recordings/<name>.sqlite with the recording
// format's application id, and its SQLite sidecars. Clear never stops a
// recording: while this program records it refuses with the reason, and a
// database another program is writing (its lock held) is kept and named.
// Before a file is removed the reader closes its connections to it and
// Trend lets it go, so no handle or lock of this program is left on it.
class ProjectRecordings final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool clearing READ clearing NOTIFY changed)
    Q_PROPERTY(QString result READ result NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    ProjectRecordings(ProjectState* project, WatchRecording* recording, RecordedTraces* history,
                      HistoryReader* reader, QObject* parent = nullptr);
    bool clearing() const { return clearing_; }
    // What the last Clear did, in a sentence; empty before one.
    QString result() const { return result_; }
    // Why the last clear() was refused.
    QString error() const { return error_; }
    // What Clear recordings would remove now, for its question:
    // {root, runs, recordings (files), bytes, size (bytes in words), refusal
    // (why it cannot now; empty when it can), others (.sqlite files that are
    // not recordings, which stay)}. Numbers are qint64.
    Q_INVOKABLE QVariantMap survey() const;
    // Removes them, after the question. root: the survey's, so a project
    // switched since is not cleared. False, with error(), when refused; true
    // when started: cleared() follows once the files are gone.
    Q_INVOKABLE bool clear(const QString& root);
    // The recordings of a project: their databases' plain paths.
    static QStringList databases(const QString& projectRoot);
Q_SIGNALS:
    void changed();
    // complete: every recording was removed; otherwise result() names what stays.
    void cleared(bool complete);
private:
    QString refusal() const;
    void finish(const QString& root);
    QPointer<ProjectState> project_;
    QPointer<WatchRecording> recording_;
    QPointer<RecordedTraces> history_;
    QPointer<HistoryReader> reader_;
    bool clearing_ = false;
    QString result_, error_;
};
} // namespace telemetry_client
#endif
