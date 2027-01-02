// The Trend's recorded runs: the library's RecordedTraces over the open project's
// recordings (TR-2, DQ-1f). MIT.
#ifndef TELEMETRY_CLIENT_PROJECT_TRACES_HPP
#define TELEMETRY_CLIENT_PROJECT_TRACES_HPP
#pragma once
#include "Recording.hpp"
#include <Telemetry/Recording/RecordedTraces.hpp>
#include <QtCore/QHash>
#include <QtCore/QPointer>
#include <QtCore/QStringList>

namespace telemetry_client {
class ProjectState;
using telemetry::ux::RecordedTraces;

// Its folder is the project's while one is open, and its files are the ones the
// program itself records there (projectRecording). What a project keeps of it is
// capture()'s, "recordingView" in project.json.
class ProjectTraces final : public RecordedTraces {
    Q_OBJECT
public:
    explicit ProjectTraces(ProjectState* project, HistoryReader* reader = nullptr, QObject* parent = nullptr);
    // A run has begun in this file. It is shown when nothing is, or the run
    // before it: the one written last, or the newest of the same file, as a
    // project opened again shows it. An earlier run, chosen, stays and so does
    // every run on one axis; the new one is in the run picker. A run that goes on
    // after a break takes no other's place.
    void begun(const QString& file, const QString& run);
    // The run that may go on after a break, or empty, and what the list says of it.
    void awaits(const QString& run, const QString& words) { setOpenRun(run, {}, words); }
    // The devices that this program knows by name: a recording has only the ID of its own.
    void knows(const QVariantList& devices) { setKnownDevices(devices); }
    // Recordings were taken away, or have come.
    void lookAround() { if (looked_) lookBeside(); }
    // The recordings of a project: their databases' plain paths.
    static QStringList databases(const QString& projectRoot);

protected:
    bool accepts(const QString& file) const override;
    Words words() const override;
    // Each device has a file of its own (devices/source_…): the newest run of each of the others, newest files
    // first, read one after another by the reader, each let go before the next, and kept until the file is another
    // one. Not before somebody opens the list: a project is opened without a look at any of them.
    void lookBeside() override;

private:
    static constexpr int besideMost = 40;
    struct Beside {
        QString stamp; // the file's size and time as it was read
        QVariantMap run; // empty: it has no run
    };
    void readBeside();
    void sayBeside();
    void besideAnother();
    void follow();
    // The same, once the runs of the file are listed.
    void lookAtNewest();
    QPointer<ProjectState> project_;
    QString newRun_; // begun, and not decided yet whether it is shown
    QString lastRun_; // begun last
    HistoryReader* reader_ = nullptr;
    QObject lane_; // these reads are nobody else's: one of the open file takes the place of none
    QHash<QString, Beside> besides_; // by the file as open() takes it
    QStringList wanted_;
    QString shown_; // the file that is open, as the rows beside it were said
    qsizetype all_ = 0; // how many recordings the project has
    bool reading_ = false, looked_ = false;
};
} // namespace telemetry_client
#endif
