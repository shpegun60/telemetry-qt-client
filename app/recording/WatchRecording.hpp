// One project recording over the existing Watchlist and session. MIT.
#ifndef TELEMETRY_CLIENT_WATCH_RECORDING_HPP
#define TELEMETRY_CLIENT_WATCH_RECORDING_HPP
#pragma once

#include "Recording.hpp"
#include <Telemetry/Recording/RecordingPace.hpp>
#include <Telemetry/Recording/RecordingStop.hpp>
#include <Telemetry/UX/SameDevice.hpp>
#include <Telemetry/UX/WatchFrame.hpp>
#include <QtCore/QHash>
#include <QtCore/QJsonObject>
#include <QtCore/QSet>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <deque>
#include <optional>
#include <utility>
#include <vector>

namespace telemetry::integration::qt { class ConnectionSession; }
namespace telemetry::ux { class DynamicConfiguratorProvider; }
namespace telemetry_client {
class ProjectState;

// GUI-thread owner. Only the existing provider sends reads. Its owned terminal
// signal is enqueued directly; Qt signals never contain a SQL connection/view.
// A run ends at Stop, Disconnect or another project. An end nobody asked for - the
// storage fell behind, the connection was lost, polling failed - says so, why, and
// up to when its values are saved.
//
// Polling that a lost connection ended goes on, in the same run and without another Start, when that
// device is connected again: the one with its ID and its description (ux::sameDevice), whatever port
// or address it is at. The time between is a break of the run, with its reason in the file.
// With another device nothing goes on, and one line says why (told). Where the one or the
// other says no ID it may be the same one and may not: asks is true then, and nothing is
// recorded before goOn() or letGo(). What the person said holds for the run. A single read meanwhile is a read and is
// not recorded: the values say something about whose they are. Stop, Start, another project and removed recordings end the
// wait.
//
// A disk that is full, a file that another program holds for too long: such an end is no end of the night either. The run
// is tried again every ten seconds, as the UX's own recorder does it, and goes on in the same run (ux::RecordingStop).
class WatchRecording final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool starting READ starting NOTIFY changed)
    // Start waits for the device's name, or for what Details is reading: busy, and nothing is recorded yet.
    Q_PROPERTY(bool waiting READ waiting NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    // Why begin() was not taken, for whoever pressed. A run that waits keeps its own words in error meanwhile.
    Q_PROPERTY(QString refusal READ refusal NOTIFY changed)
    // SQLite's words, for whoever looks into it; error has those for a person.
    Q_PROPERTY(QString errorDetail READ errorDetail NOTIFY changed)
    Q_PROPERTY(bool interrupted READ interrupted NOTIFY changed)
    // What the run that broke off with the connection waits for, or the question about it, in
    // words; empty when none waits.
    Q_PROPERTY(QString awaiting READ awaiting NOTIFY changed)
    // It is a question: goOn() says yes, letGo() no.
    Q_PROPERTY(bool asks READ asks NOTIFY changed)
    // It waits for its device to be connected again, and no question is open: whoever connects looks for it.
    Q_PROPERTY(bool deviceWanted READ deviceWanted NOTIFY deviceWantedChanged)
    // Which device is looked for, "Pump 3 on COM6", as he says it; empty while nobody looks, and then a person has to connect.
    Q_PROPERTY(QString lookingFor READ lookingFor WRITE setLookingFor NOTIFY changed)
    // It broke off again soon after it had gone on; and it is recorded since a break. One line in the Log counts such
    // breaks (told), so that no other is written for each.
    Q_PROPERTY(bool repeats READ repeats NOTIFY changed)
    Q_PROPERTY(bool wentOn READ wentOn NOTIFY changed)
    Q_PROPERTY(QString held READ held NOTIFY changed)
    Q_PROPERTY(QString databasePath READ databasePath NOTIFY changed)
    Q_PROPERTY(QString runId READ runId NOTIFY changed)
    Q_PROPERTY(QString accepted READ accepted NOTIFY changed)
    Q_PROPERTY(QString committed READ committed NOTIFY changed)
    Q_PROPERTY(QString unrecorded READ unrecorded NOTIFY changed)
    Q_PROPERTY(bool hasUnsavedTerminal READ hasUnsavedTerminal NOTIFY changed)
    Q_PROPERTY(QString unsavedWords READ unsavedWords NOTIFY changed)
    Q_PROPERTY(bool unsavedDiscardable READ unsavedDiscardable NOTIFY changed)
public:
    WatchRecording(ProjectState* project, telemetry::ux::DynamicConfiguratorProvider* provider,
                   telemetry::integration::qt::ConnectionSession* session, QObject* parent = nullptr);
    ~WatchRecording() override;
    // Not while a disk that failed is asked again: nothing is recorded before it says yes, and every ten seconds the
    // window would say otherwise for a moment.
    bool busy() const { return (busy_ && !retries()) || awaited_; }
    bool waiting() const { return awaited_.has_value() || (waits_ && !retries()); }
    bool starting() const { return awaited_ || (busy_ && !started_ && !stopping_ && !retries()); }
    QString status() const;
    // Why begin() was refused, or what a run that did not end as asked says
    // of itself; settled, and empty until then, once its last accepted read
    // is in the file or reported lost.
    QString error() const;
    QString refusal() const { return refusal_; }
    QString errorDetail() const { return onDisk() || interrupted() ? store_.progress().error : QString(); }
    // The run is ending, or has ended, by itself, or lost a read.
    bool interrupted() const;
    // While another program holds the recording's file locked: that it does, and until when it
    // is tried again. Told from the first second on; empty otherwise.
    QString held() const;
    QString databasePath() const { return store_.progress().databasePath; }
    QString runId() const { return runId_; }
    QString awaiting() const;
    // The same of its row in the list of runs, in few words.
    QString awaitingShort() const;
    bool asks() const { return asks_; }
    bool deviceWanted() const { return broken_ && !busy() && !asks_; }
    QString lookingFor() const { return lookingFor_; }
    void setLookingFor(const QString& device);
    bool repeats() const { return broken_ && breaks_.count > 0 && breaks_.brokeUtcMs - breaks_.lastUtcMs < togetherMs; }
    bool wentOn() const { return busy_ && wentOnUtcMs_; }
    // Of the whole run, whatever breaks it had.
    QString accepted() const { return QString::number(before_.first + store_.progress().accepted); }
    QString committed() const { return QString::number(before_.second + store_.progress().committed); }
    QString unrecorded() const { return QString::number(unrecorded_); }
    // Answers that did not come into the file: they are kept to be copied, until somebody puts them away, whatever the
    // recording does meanwhile. A new run cannot silently take their place.
    bool hasUnsavedTerminal() const { return !unsaved_.empty(); }
    // What they are, of when and of which run, why they are not in the file, and whether the recording went on without them.
    // error() speaks of the run, which may be well again by then; these are the words of what is kept. Never empty while there is one.
    QString unsavedWords() const;
    // An object for one answer, an array of them for more.
    Q_INVOKABLE QString unsavedTerminalJson() const;
    // Not while a run is ending, which still looks at them, nor while it waits for the device's name.
    bool unsavedDiscardable() const { return hasUnsavedTerminal() && !awaited_ && !(busy_ && stopping_); }
    Q_INVOKABLE bool discardUnsavedTerminal();
    // False means no start was accepted. True first commits schema/metadata,
    // then explicitly starts the provider, if the frozen admission still holds.
    // While the device's name is still being read it waits for that first.
    Q_INVOKABLE bool begin(bool polling);
    Q_INVOKABLE void stop();
    // The device that is connected is the one that was recorded: its run goes on.
    Q_INVOKABLE void goOn();
    // The run that broke off is over, whichever device comes.
    Q_INVOKABLE void letGo();
    // The last run's path and counters, once its file was removed (Clear
    // recordings) or another project is open. Not while recording. An unsaved
    // response stays, and so does the problem that says why it was not saved.
    bool forgetFinished();
    RecordingStore::Progress progress() const { return store_.progress(); }
    // What a run begun from now on may keep waiting for the disk. The program keeps the
    // library's own; the checks that fill it, or wait for its end, take less.
    void setLimits(const RecordingLimits& limits) { limits_ = limits; }
    // The checks do not wait ten seconds each time either.
    void setRetryMs(int milliseconds) { retry_.setInterval(milliseconds); }
    // Nor do they fill this.
    void setKeptMost(int answers) { keptMost_ = answers; }
    // What to say of a list that a recording does not take whole, with how many of these values
    // it takes; empty for one it takes. A full Watchlist is taken: only names so long that their
    // description finds no room are too many.
    static QString tooMany(const RecordedSession& session);
Q_SIGNALS:
    void changed();
    void deviceWantedChanged();
    // Metadata is committed; observers may open the independent readonly view.
    void opened(const QString& databasePath, const QString& runId);
    void finished(const QString& databasePath);
    // A line for the Log: a run went on after a break, or does not and why. With a key it takes the place of the one
    // that was told with it before: a run that breaks off again and again has one line, which counts.
    void told(const QString& line, const QString& key = {});
private:
    // changed(), and deviceWantedChanged() before it where that is another.
    void say();
    // A run that a lost connection broke off, or the disk, and the device it is of.
    struct Broken {
        RecordingContext run; // without its session
        telemetry::ux::DeviceSaid device;
        qint64 session = 0; // its newest one
        telemetry::ux::RecordingStop stop{}; // of the disk; without a kind it was the connection alone
        QString lost{}; // which responses were taken and did not come into the file
    };
    // A run that the disk stopped is being asked for again, and has not begun yet.
    bool retries() const { return busy_ && !started_ && !stopping_ && !current_.stop.kind.isEmpty(); }
    // The one that waits for the disk, or is being asked for again.
    const Broken* onDisk() const
    {
        return broken_ && !broken_->stop.kind.isEmpty() ? &*broken_ : retries() ? &current_ : nullptr;
    }
    // It has ended, and the store has failed: the disk's fault, and what comes of it.
    void failed(const RecordingStore::Progress& progress);
    // What the store says when it failed, for a person.
    QString failure() const;
    // The same as a sentence, without what to do about it.
    QString stopped() const;
    // Since when nothing is recorded.
    qint64 stoppedUtcMs() const { return savedUtcMs_ ? savedUtcMs_ : runStartedUtcMs(); }
    qint64 runStartedUtcMs() const { return broken_ ? broken_->run.startedUtcMs : current_.run.startedUtcMs; }
    // What the device that is connected says of itself; reading while there is none.
    telemetry::ux::DeviceSaid said() const;
    // When a run that broke off goes on, as each of the sentences about it ends.
    QString when() const;
    // It goes on now, for the Log.
    void tellReturn();
    // The connection has gone by itself.
    void lost(const QString& reason);
    // Whether the device of the run that broke off is there: it goes on, asks, or is over.
    void look();
    void setAsks(bool asks);
    // It does not go on, for this reason.
    void over(const QString& why);
    bool current() const;
    // The first thing missing for a read that is recorded, in words; empty when nothing is.
    QString missing() const;
    // What of the program has the device now and has to finish first, as a refusal says it, or
    // (now false) as the end of a run that did not come to its first read; empty when nothing.
    QString occupied(bool now) const;
    // False, with refusal_ saying why. A run of its own, or a session more of the one that broke off.
    bool prepare(RecordingContext& context, const Broken* goesOn = nullptr);
    bool start(RecordingContext&& context, bool polling, const Broken* goesOn = nullptr);
    // The watched rows as recorded fields, with each series' value type.
    struct Described {
        QVector<RecordedField> fields;
        QHash<quint64, telemetry::ux::WatchValueType> types;
    };
    // Nothing, with why in words, when one of them is no value a recording takes.
    std::optional<Described> describe(QString& why) const;
    // A session of this connection that begins now, for the caller's values.
    RecordedSession sessionNow(qint64 key) const;
    // The Watchlist changed while recording: its rows are described now, and
    // become a new session when a read of them first arrives.
    void follow();
    // The session a completed read goes to; 0, with why, when it has none.
    qint64 sessionFor(quint64 membership, const RecordedFrame& read, QString& why);
    void ready();
    void capture(const telemetry::ux::WatchFrame& frame);
    // An answer that does not come into the file, and why, a sentence; "" where the disk says it in a moment.
    void keep(const telemetry::ux::WatchFrame& frame, const QString& why);
    // What a run under way says of itself.
    QString running() const;
    void queueUpdate();
    void update();
    // Who ended the run: the user or the program (Stop, Disconnect, another
    // project, the window), or nobody.
    enum class End { Asked, ByItself };
    // Stops polling and lets the store write out what it holds. The first
    // reason stays: what follows from an end is not its cause.
    void halt(const QString& reason, End end);
    // Why the first read cannot be sent now; empty when it can.
    QString notReady() const;
    // What was asked before has its turn first, and ready() comes again after it (waits_): of a run that goes on all of it,
    // for Details reads its Field again when the device is back; of one that Start begins the Field Details reads, just picked.
    bool first();

    QPointer<ProjectState> project_;
    QPointer<telemetry::ux::DynamicConfiguratorProvider> provider_;
    QPointer<telemetry::integration::qt::ConnectionSession> session_;
    RecordingStore store_;
    RecordingLimits limits_;
    // refusal_: why begin() was not taken. interruption_: why the run ended by
    // itself. loss_: a read that never reached the store.
    QString projectRoot_, refusal_, interruption_, loss_, stopReason_, runId_;
    // The accepted reads that brought values, {sequence, UTC ms}, until the
    // store has committed them; then the latest time among those.
    std::deque<std::pair<qint64, qint64>> unsettled_;
    qint64 savedUtcMs_ = 0;
    // By series: a whole Field's id, or a value's key (id | (1 + leaf) << 32).
    QHash<quint64, telemetry::ux::WatchValueType> fields_;
    telemetry::ux::WatchSourceSnapshot source_;
    // The session each Watchlist membership is recorded under, the rows of the
    // two memberships that may still be read and have none yet - the newest,
    // listed_, and the one the read under way was sent for, asked_ - and the
    // session the last read went to. However many times the list changes
    // between two reads, no third one is ever read: one read is under way at a
    // time, and the next is sent for the list as it is then.
    QHash<quint64, qint64> sessionOf_;
    QHash<quint64, Described> pending_;
    quint64 listed_ = 0, asked_ = 0;
    // A read came back since listed_ last changed: asked_ is of an earlier one.
    bool answered_ = false;
    qint64 listedNs_ = 0; // when listed_ last changed, by the monotonic clock
    qint64 sessionKey_ = 1;
    QSet<quint64> sessionKeys_;
    QVector<RecordedField> sessionFields_;
    telemetry::recording::RecordingPace pace_; // of its readings, for a time in which nothing came
    bool emptied_ = false; // the list was, since then: nothing was asked for
    // How long the file has been held, as last told, and until when it is tried again.
    qint64 heldMs_ = 0, heldUntilUtcMs_ = 0;
    qint64 splitUtcMs_ = 0;
    qint64 binding_ = 0, unrecorded_ = 0;
    // See unsavedWords(). Of so many more only the number is known, and of how many readings.
    struct Kept {
        telemetry::ux::WatchFrame frame;
        QString run, why;
        qint64 runUtcMs = 0, wentOnUtcMs = 0; // the run began, and went on without it
    };
    std::vector<Kept> unsaved_;
    int keptMost_ = 32;
    qint64 droppedAnswers_ = 0, droppedReadings_ = 0;
    static QJsonObject json(const Kept& kept);
    bool refused_ = false; // there was one since the run began, or went on last
    // Start was pressed while the device's name was being read, and with it whether to poll: a
    // recording is filed under the device, so it begins once that is known. Nothing is begun yet.
    std::optional<bool> awaited_;
    // The run being recorded, and the one that may go on.
    Broken current_;
    std::optional<Broken> broken_;
    QTimer retry_;
    // Why the run that broke off last does not go on.
    QString over_;
    // Its end was asked for; it is in the file; the disk did not keep up; and the last break it went on after was the disk's.
    bool onPurpose_ = false, written_ = false, slow_ = false, wentOnDisk_ = false;
    // The connection whose device was said to be the same one, by its number.
    quint32 agreed_ = 0;
    bool asks_ = false;
    // It begins, or goes on, as soon as the provider has finished what it asked the device before (first()).
    bool waits_ = false;
    bool opened_ = false; // opened() is told once, however often it waits
    QString lookingFor_;
    // The breaks that are told in one line: how many, since when, how long nothing was recorded in all, and when the last ended.
    static constexpr qint64 togetherMs = 600'000;
    struct Breaks {
        int count = 0, line = 0;
        qint64 sinceUtcMs = 0, missedMs = 0, lastUtcMs = 0, brokeUtcMs = 0;
    } breaks_;
    bool deviceWanted_ = false; // as it was told last
    // Since when the run went on; 0 for one without a break. What it had accepted and saved before that.
    qint64 wentOnUtcMs_ = 0;
    std::pair<qint64, qint64> before_{};
    bool busy_ = false, polling_ = false, started_ = false, stopping_ = false;
    bool queued_ = false, updating_ = false;
};
} // namespace telemetry_client
#endif
