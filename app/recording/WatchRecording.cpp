// Project-owned persistence; no second client or device-request queue. MIT.
#include "WatchRecording.hpp"
#include <QtCore/QSet>
#include "project/ProjectState.hpp"
#include <Telemetry/Recording/RecordedValues.hpp>
#include <Telemetry/UX/DeviceHere.hpp>
#include <Telemetry/UX/DeviceNames.hpp>
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/WatchlistModel.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QLocale>
#include <QtCore/QUuid>
#include <QtCore/QtEndian>
#include <algorithm>
#include <iterator>

namespace telemetry_client {
namespace {
namespace ux = telemetry::ux;
using Session = telemetry::integration::qt::ConnectionSession;
bool terminal(RecordingStore::State state)
{
    return state == RecordingStore::State::Finished || state == RecordingStore::State::Failed;
}
QString clock(qint64 utcMs) { return QDateTime::fromMSecsSinceEpoch(utcMs).toString(QStringLiteral("HH:mm:ss")); }
// With its day: what is said of an ended run may be read days later.
QString dayAndClock(qint64 utcMs)
{
    return QLocale().toString(QDateTime::fromMSecsSinceEpoch(utcMs), QStringLiteral("d MMM HH:mm:ss"));
}
// The day only where it is another one.
QString moment(qint64 utcMs)
{
    return QDateTime::fromMSecsSinceEpoch(utcMs).date() == QDate::currentDate() ? clock(utcMs) : dayAndClock(utcMs);
}
// What a device is called where it is meant alone, one that says an ID.
QString called(const ux::DeviceSaid& device)
{
    return device.shown().isEmpty() ? WatchRecording::tr("the device with the ID %1").arg(device.id) : device.told();
}
// Why a run does not go on that nobody ended: Start was pressed.
QString another() { return WatchRecording::tr("another one was started."); }
// A reason as a sentence: some come from below without their stop.
QString sentence(QString text)
{
    text = text.trimmed();
    if (!text.isEmpty() && !QStringLiteral(".!?…").contains(text.back())) text += u'.';
    return text;
}
int readingsOf(const ux::WatchFrame& frame) { return std::clamp(frame.count, 0, int(frame.rows.size())); }
// How long a changed list stands still before it is recorded as a session of its own although
// every value it reads is in the session there is. Each session describes the whole list, up to
// 8,192 values: values taken out one after another make one, not one for each.
constexpr qint64 settledNs = 1000000000;
} // namespace

WatchRecording::WatchRecording(ProjectState* project, ux::DynamicConfiguratorProvider* provider,
                               Session* session, QObject* parent)
    : QObject(parent), project_(project), provider_(provider), session_(session)
{
    retry_.setSingleShot(true);
    retry_.setInterval(ux::RecordingStop::retryMs);
    connect(&retry_, &QTimer::timeout, this, &WatchRecording::look);
    connect(&store_, &RecordingStore::ready, this, &WatchRecording::ready);
    connect(&store_, &RecordingStore::changed, this, &WatchRecording::queueUpdate);
    if (provider) {
        connect(provider, &ux::DynamicConfiguratorProvider::watchCompleted, this, &WatchRecording::capture);
        connect(provider, &ux::DynamicConfiguratorProvider::stateChanged, this, &WatchRecording::queueUpdate);
        connect(provider, &ux::DynamicConfiguratorProvider::stateChanged, this, &WatchRecording::follow);
        connect(provider, &ux::DynamicConfiguratorProvider::stateChanged, this, &WatchRecording::look);
        connect(provider, &QObject::destroyed, this, [this] { halt(tr("Watchlist closed"), End::Asked); });
    }
    if (session) {
        // A session that failed holds why; one closed by hand, or by the
        // program to open it again, holds nothing.
        connect(session, &Session::aboutToRetire, this, [this] {
            if (session_ && !session_->lastError().isEmpty()) lost(tr("The connection to the device was lost."));
            else halt(tr("Connection ended"), End::Asked);
        });
        connect(session, &Session::admissionChanged, this, [this] {
            if (busy_ && !current()) lost(tr("The connection to the device changed."));
        });
        connect(session, &Session::stateChanged, this, &WatchRecording::look);
        connect(session, &Session::identityChanged, this, [this] {
            if (!session_ || session_->identityState() == Session::IdentityState::Reading) return;
            // Renamed while it is recorded: called by its new name from now on.
            if (busy_ && !current_.device.id.isEmpty() && current_.device.id == session_->deviceId()) current_.device.name = ux::deviceHere(*session_).name;
            if (!awaited_) return look();
            const bool polling = *std::exchange(awaited_, std::nullopt);
            (void)begin(polling); // refused by now, it says why
        });
        connect(session, &QObject::destroyed, this, [this] { halt(tr("Connection closed"), End::Asked); });
        // The question at the foot of the window names the device that is there.
        connect(&ux::DeviceNames::instance(), &ux::DeviceNames::changed, this, [this] {
            if (asks_) say();
        });
    }
    if (project) connect(project, &ProjectState::stateChanged, this, [this] {
        if (project_ && project_->rootPath() == projectRoot_) return;
        QPointer<WatchRecording> alive(this);
        letGo(); // it was a run of that project
        if (!alive) return;
        if (awaited_) halt(tr("Project changed"), End::Asked); // so was this
        if (!alive) return;
        if (busy_) halt(tr("Project changed"), End::Asked);
        // What was said of the last run is no news of another project.
        else if (!runId_.isEmpty()) (void)forgetFinished();
    });
}

WatchRecording::~WatchRecording()
{
    // Normal window close waits asynchronously. This fallback still stops new
    // polling before RecordingStore joins its worker and accounts queued work.
    if (provider_ && busy_) provider_->stopWatch();
}

void WatchRecording::say()
{
    // First who looks for the device: the words that are asked for then have it.
    QPointer<WatchRecording> alive(this);
    if (const bool now = deviceWanted(); std::exchange(deviceWanted_, now) != now) Q_EMIT deviceWantedChanged();
    if (alive) Q_EMIT changed();
}

bool WatchRecording::interrupted() const
{
    return onDisk() || ((refusal_.isEmpty() || broken_) && (!interruption_.isEmpty() || !loss_.isEmpty() ||
        store_.progress().state == RecordingStore::State::Failed));
}
QString WatchRecording::failure() const
{
    const auto progress = store_.progress();
    if (progress.state != RecordingStore::State::Failed) return progress.error;
    const auto stop = slow_ ? ux::RecordingStop::slow() : ux::RecordingStop::of(progress, progress.databasePath, false);
    return stop.kind.isEmpty() ? progress.error : stop.words.left(1).toUpper() + stop.words.mid(1) + QStringLiteral(". ") + stop.advice;
}
QString WatchRecording::error() const
{
    if (!refusal_.isEmpty() && !broken_ && !retries()) return refusal_;
    if (busy() || !interrupted()) return {};
    const auto goesOn = [this] {
        return asks_ ? tr("Whether it goes on with the device that is connected now is asked at the foot of the window.")
                     : tr("It goes on %1.").arg(when());
    };
    if (const auto* disk = onDisk()) {
        QStringList said{tr("Not recording since %1: %2.").arg(dayAndClock(stoppedUtcMs()), disk->stop.words)};
        if (!disk->lost.isEmpty()) said.push_back(disk->lost);
        said.push_back(session_ && session_->ready() && !asks_
                           ? tr("It is tried again every %1 s, and goes on in the same run.").arg(QLocale().toString(ux::RecordingStop::retryMs / 1000))
                           : goesOn());
        said.push_back(disk->stop.advice);
        return said.join(u' ').trimmed();
    }
    const auto progress = store_.progress();
    QStringList said;
    // Of a disk that did not keep up both would say it.
    for (const auto& reason : {slow_ ? QString() : sentence(interruption_), sentence(loss_), sentence(failure())})
        if (!reason.isEmpty() && !said.contains(reason)) said.push_back(reason);
    said.push_back(savedUtcMs_ ? tr("Saved up to %1.").arg(dayAndClock(savedUtcMs_)) : tr("No values were saved."));
    if (progress.failedFrom > 0)
        said.push_back(tr("Accepted responses %1–%2 were not saved.")
            .arg(QString::number(progress.failedFrom), QString::number(progress.failedThrough)));
    if (broken_) said.push_back(goesOn());
    else if (!over_.isEmpty()) said.push_back(tr("It does not go on: %1").arg(over_));
    return tr("Recording stopped: %1").arg(said.join(u' '));
}
QString WatchRecording::awaiting() const
{
    if (busy()) return {};
    if (const auto* disk = onDisk(); disk && !asks_ && session_ && session_->ready())
        return tr("Not recording since %1: %2. Tried again every %3 s.").arg(moment(stoppedUtcMs()), disk->stop.words, QLocale().toString(ux::RecordingStop::retryMs / 1000));
    if (!broken_) return {};
    if (!asks_)
        return lookingFor_.isEmpty() ? tr("The recording goes on %1.").arg(when())
                                     : tr("Looking for %1… The recording goes on %2.").arg(lookingFor_, when());
    // The question first and the names last: where the line is too narrow for it, that is what is cut off.
    const auto before = broken_->device, now = said();
    const auto question = savedUtcMs_ ? tr("Is this the device that was recorded until %1?").arg(moment(savedUtcMs_))
                                      : tr("Is this the device that was being recorded?");
    if (!now.id.isEmpty()) return tr("%1 That one said no ID, and this is %2.").arg(question, called(now));
    if (!before.id.isEmpty()) return tr("%1 This one says no ID, and that was %2.").arg(question, called(before));
    return tr("%1 It says no ID.").arg(question);
}
QString WatchRecording::awaitingShort() const
{
    if (busy()) return {};
    if (const auto* disk = onDisk(); disk && !asks_) return tr("Not recording: %1").arg(disk->stop.words);
    if (!broken_) return {};
    return asks_ ? tr("Whether it goes on is asked at the foot of the window") : tr("Goes on %1").arg(when());
}
QString WatchRecording::when() const
{
    return lookingFor_.isEmpty() ? tr("once you connect to the device again") : tr("when the device is back");
}
void WatchRecording::setLookingFor(const QString& device)
{
    // It is found: whether the recording goes on is told in a moment, and nothing else before.
    if (std::exchange(lookingFor_, device) != device && broken_ && !(session_ && session_->ready())) say();
}
QString WatchRecording::status() const
{
    if (const auto problem = error(); !problem.isEmpty()) return problem;
    if (busy()) {
        const auto file = held();
        return file.isEmpty() ? running() : running() + QStringLiteral(" · ") + file;
    }
    if (!databasePath().isEmpty()) return tr("History saved · %1 requests").arg(committed());
    return tr("Watch history is saved in the project.");
}
QString WatchRecording::running() const
{
    if (awaited_) return tr("Waiting for the device to say its name…");
    if (waits_) return wentOnUtcMs_ ? tr("Goes on as soon as the device has answered what was asked before…")
                                    : tr("Begins as soon as the device has answered what was asked before…");
    if (starting()) return tr("Preparing project recording…");
    if (interrupted()) {
        const auto reason = !interruption_.isEmpty() ? interruption_ : !loss_.isEmpty() ? loss_ : failure();
        return tr("Recording stopped: %1 Saving the reads already taken…").arg(sentence(reason));
    }
    if (stopping_) return tr("Stopping: waiting for the accepted read and saving history…");
    if (splitUtcMs_)
        return tr("Recording goes on since %1 with the changed Watchlist · %2 saved / %3 accepted").arg(clock(splitUtcMs_), committed(), accepted());
    if (wentOnUtcMs_)
        return (wentOnDisk_ ? tr("Recording goes on since %1, when the file could be written again · %2 saved / %3 accepted")
                            : tr("Recording goes on since %1, when the device was back · %2 saved / %3 accepted")).arg(clock(wentOnUtcMs_), committed(), accepted());
    return tr("Recording · %1 saved / %2 accepted").arg(committed(), accepted());
}
QString WatchRecording::held() const
{
    return heldUntilUtcMs_ ? tr("Another program holds the recording's file. It is tried again until %1.").arg(clock(heldUntilUtcMs_))
                           : QString();
}
bool WatchRecording::current() const
{
    if (!project_ || !provider_ || !session_ || !project_->active() ||
        project_->rootPath() != projectRoot_ || !provider_->connected() || !session_->ready()) return false;
    const auto storage = session_->storage();
    const auto* watched = qobject_cast<ux::WatchlistModel*>(provider_->watchlist());
    return storage && storage->schema.valid() && storage->inspector.isCurrent() && watched &&
        storage->inspector.session() == source_.nativeSession &&
        storage->schema.fingerprint() == source_.fingerprint && storage->schema.generation() == source_.schemaGeneration;
}
QString WatchRecording::occupied(bool now) const
{
    if (!provider_ || !provider_->busy()) return {};
    if (provider_->reading())
        return now ? tr("Details is reading from the device. Try again when it has finished.")
                   : tr("Details was reading from the device.");
    if (provider_->batchPending())
        return now ? tr("A Batch is running. Try again when it has finished.") : tr("A Batch was running.");
    return now ? tr("Details is waiting for the device to answer. Try again when it has.")
               : tr("Details was waiting for the device to answer.");
}
QString WatchRecording::missing() const
{
    if (!project_ || !project_->active()) return tr("Open or create a project first: a recording is kept in its folder.");
    const auto storage = session_ ? session_->storage() : nullptr;
    if (!provider_ || !provider_->connected() || !session_ || !session_->ready() || session_->recoveryRequired() ||
        !storage || !storage->schema.valid() || !storage->inspector.isCurrent())
        return tr("Connect to a device first.");
    const auto* watched = qobject_cast<ux::WatchlistModel*>(provider_->watchlist());
    if (!watched || !watched->count()) return tr("The Watchlist is empty. Add the values to record.");
    if (provider_->watchActive()) return tr("Polling is running already. Stop it first.");
    // The Field that Details reads was just picked, and is read in a moment: waited for (first()).
    return provider_->reading() ? QString() : occupied(true);
}
bool WatchRecording::prepare(RecordingContext& context, const Broken* goesOn)
{
    refusal_ = missing();
    if (!refusal_.isEmpty()) return false;
    const auto storage = session_->storage();
    const auto* watched = qobject_cast<ux::WatchlistModel*>(provider_->watchlist());
    projectRoot_ = QFileInfo(project_->rootPath()).canonicalFilePath();
    if (projectRoot_.isEmpty()) {
        refusal_ = tr("The project's folder is not there: %1").arg(QDir::toNativeSeparators(project_->rootPath()));
        return false;
    }
    listed_ = watched->membership();
    source_ = {storage->inspector.session(), storage->schema.fingerprint(), storage->schema.generation()};
    const qint64 key = goesOn ? goesOn->session + 1 : 1;
    if (goesOn) context = goesOn->run;
    context.initialSession = sessionNow(key);
    auto& admission = context.initialSession;
    if (goesOn) {
        admission.reason = goesOn->stop.kind.isEmpty() ? QStringLiteral("connection") : goesOn->stop.kind;
    } else {
        context.folder = projectRoot_;
        context.runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const bool known = session_->identityState() == Session::IdentityState::Known;
        context.sourceId = known ? session_->deviceId() : QStringLiteral("connection-%1").arg(context.runId);
        context.sourceConfidence = known ? QStringLiteral("device") : QStringLiteral("connection-local");
        const auto token = QCryptographicHash::hash(context.sourceId.toUtf8(), QCryptographicHash::Sha256).toHex().left(24);
        context.file = QStringLiteral("devices/source_%1/recordings/history.sqlite").arg(QString::fromLatin1(token));
        context.startedUtcMs = admission.utcMs;
        context.monotonicOriginNs = admission.monotonicNs;
    }
    auto described = describe(refusal_);
    if (!described) return false;
    if (described->fields.isEmpty()) {
        refusal_ = tr("None of the watched values is on this device.");
        return false;
    }
    admission.fields = std::move(described->fields);
    fields_ = std::move(described->types);
    refusal_ = tooMany(admission);
    if (!refusal_.isEmpty()) return false;
    sessionOf_.clear();
    pending_.clear();
    sessionOf_.insert(listed_, key);
    asked_ = 0;
    answered_ = false;
    sessionKey_ = key;
    splitUtcMs_ = 0;
    sessionKeys_.clear();
    for (const auto& field : std::as_const(admission.fields)) sessionKeys_.insert(field.id);
    sessionFields_ = admission.fields;
    pace_.forget();
    emptied_ = false;
    if (!current()) refusal_ = tr("The connection to the device changed.");
    return refusal_.isEmpty();
}

std::optional<WatchRecording::Described> WatchRecording::describe(QString& why) const
{
    const auto storage = session_ ? session_->storage() : nullptr;
    const auto* watched = provider_ ? qobject_cast<ux::WatchlistModel*>(provider_->watchlist()) : nullptr;
    if (!storage || !storage->schema.valid() || !watched) {
        why = tr("The connection to the device changed.");
        return std::nullopt;
    }
    Described out;
    out.fields.reserve(watched->count());
    out.types.reserve(watched->count());
    ux::RecordedValues values(*storage);
    for (int row = 0; row < watched->count(); ++row) {
        const auto key = watched->key(row);
        // A row whose path no device holds now is never read, so never
        // recorded (WL-4c); the others record as before.
        if (ux::watch_key::isUnresolved(key)) continue;
        // Named as the Watchlist names the row, which is the live Plot's
        // key too: every group, the endpoint, the member ("device/Config.Gain").
        const auto path = watched->index(row, 0).data(ux::WatchlistModel::NameRole).toString();
        auto value = values.describe(key, path);
        if (!value) {
            why = tr("%1 can't be recorded: it is no number, bool or enum. Remove it from the Watchlist.").arg(path);
            return std::nullopt;
        }
        out.types.insert(key, value->type);
        out.fields.push_back(std::move(value->field));
    }
    return out;
}

RecordedSession WatchRecording::sessionNow(qint64 key) const
{
    const auto now = ux::WatchTimestamp::now();
    RecordedSession out;
    out.key = key;
    out.nativeSession = QString::number(source_.nativeSession);
    out.admission = QString::number(source_.schemaGeneration);
    out.fingerprint.resize(8);
    qToLittleEndian<quint64>(source_.fingerprint, out.fingerprint.data());
    out.utcMs = now.utcMs;
    out.monotonicNs = now.monotonicNs;
    return out;
}

QString WatchRecording::tooMany(const RecordedSession& session)
{
    const auto count = session.fields.size(), most = recordableValues(session);
    if (most == count) return {};
    return count - most == 1
        ? tr("%L1 values are watched, and their names are so long that a recording takes the first %L2 of them. "
             "Remove 1 value from the Watchlist to read or poll it.").arg(count).arg(most)
        : tr("%L1 values are watched, and their names are so long that a recording takes the first %L2 of them. "
             "Remove %L3 values from the Watchlist to read or poll it.").arg(count).arg(most).arg(count - most);
}

void WatchRecording::follow()
{
    // Without its connection the list cannot be described: the connection's
    // own end is told by the session.
    if (!busy_ || stopping_ || !current()) return;
    const auto* watched = qobject_cast<ux::WatchlistModel*>(provider_->watchlist());
    if (!watched || watched->membership() == listed_) return;
    // A read under way now was sent for the list as it was until now, unless the one known
    // before has not come back yet. That list and the new one are all that is still read.
    if (answered_ || !provider_->watchlistPending()) asked_ = 0;
    answered_ = false;
    if (!asked_ && provider_->watchlistPending()) asked_ = listed_;
    listed_ = watched->membership();
    listedNs_ = ux::WatchTimestamp::now().monotonicNs;
    for (auto list = pending_.begin(); list != pending_.end();)
        list = list.key() == asked_ ? std::next(list) : pending_.erase(list);
    // An empty list reads nothing, so it needs no session, and that nothing comes then is no silence.
    emptied_ = emptied_ || !watched->count();
    if (!watched->count()) return;
    if (std::exchange(emptied_, false)) pace_.forget();
    QString why;
    auto described = describe(why);
    if (!described) {
        halt(why, End::ByItself);
        return;
    }
    // Nor does one of which this device has nothing: nothing is asked for then either.
    if (described->fields.isEmpty()) {
        emptied_ = true;
        return;
    }
    // Told now, before a read of the new list that no session can take.
    auto next = sessionNow(sessionKey_ + 1);
    next.reason = QStringLiteral("watchlist");
    next.fields = described->fields;
    why = tooMany(next);
    if (!why.isEmpty()) {
        halt(why, End::ByItself);
        return;
    }
    pending_.insert(listed_, std::move(*described));
}

qint64 WatchRecording::sessionFor(quint64 membership, const RecordedFrame& read, QString& why)
{
    if (const auto known = sessionOf_.constFind(membership); known != sessionOf_.cend()) return *known;
    if (membership != listed_) follow(); // the list may have changed in this very moment
    const auto waiting = pending_.find(membership);
    // Every value of this read is in the session there is. A list that will not be read again,
    // or is still being changed, needs no session of its own for that.
    const bool held = std::all_of(read.rows.begin(), read.rows.begin() + read.count,
                                  [this](const RecordedRow& row) { return sessionKeys_.contains(row.field); });
    if (held && (waiting == pending_.end() || membership != listed_ ||
                 ux::WatchTimestamp::now().monotonicNs - listedNs_ < settledNs)) return sessionKey_;
    if (waiting == pending_.end()) {
        why = tr("A completed Watch request could not be assigned to this recording.");
        return 0;
    }
    auto described = std::move(*waiting);
    pending_.erase(waiting);
    QSet<quint64> keys;
    for (const auto& field : std::as_const(described.fields)) keys.insert(field.id);
    // A change undone before the next read leaves the same series: no split.
    if (keys == sessionKeys_) {
        sessionOf_.insert(membership, sessionKey_);
        return sessionKey_;
    }
    auto next = sessionNow(sessionKey_ + 1);
    const auto startsUtcMs = next.utcMs;
    next.reason = QStringLiteral("watchlist");
    next.fields = described.fields;
    // It was found good when the list changed: what it lacks now is room.
    if (!store_.beginSession(std::move(next))) {
        why = tr("The storage could not keep up with the reads.");
        return 0;
    }
    ++sessionKey_;
    splitUtcMs_ = startsUtcMs;
    sessionKeys_ = keys;
    sessionFields_ = std::move(described.fields);
    pace_.forget();
    for (auto type = described.types.cbegin(); type != described.types.cend(); ++type)
        fields_.insert(type.key(), type.value());
    sessionOf_.insert(membership, sessionKey_);
    return sessionKey_;
}

bool WatchRecording::begin(bool polling)
{
    if (busy() || updating_) return false;
    if (!unsaved_.empty()) {
        refusal_ = tr("Copy the unsaved response, then explicitly discard it before starting another recording.");
        say();
        return false;
    }
    refusal_.clear();
    if (retries()) {
        // The disk is being asked in this moment. What is pressed has its turn after that.
        if (!polling) {
            refusal_ = tr("The recording is being tried again. Read the values in a moment.");
            say();
            return false;
        }
        QPointer<WatchRecording> alive(this);
        letGo();
        if (!alive) return false;
        Q_EMIT told(tr("The recording does not go on: %1").arg(another()));
        if (!alive) return false;
        if (!busy_) return begin(polling);
        awaited_ = polling;
        say();
        return true;
    }
    if (broken_ && !polling) {
        refusal_ = missing();
        if (refusal_.isEmpty()) refusal_ = occupied(true);
        QPointer<WatchRecording> alive(this);
        const bool reads = refusal_.isEmpty();
        if (reads) {
            Q_EMIT told(tr("The values are read and not recorded: whether the recording goes on is not decided yet."));
            if (alive && provider_) provider_->refreshWatch();
        }
        if (alive) say();
        return reads;
    }
    if (missing().isEmpty() && session_->identityState() == Session::IdentityState::Reading) {
        QPointer<WatchRecording> alive(this);
        if (broken_) over(another());
        if (!alive || !project_) return false;
        awaited_ = polling;
        projectRoot_ = QFileInfo(project_->rootPath()).canonicalFilePath(); // for this project and no other
        say();
        return true;
    }
    RecordingContext context;
    if (!prepare(context)) {
        say();
        return false;
    }
    QPointer<WatchRecording> alive(this);
    if (broken_) over(another());
    if (!alive) return false;
    savedUtcMs_ = wentOnUtcMs_ = unrecorded_ = 0;
    breaks_ = {};
    before_ = {};
    written_ = wentOnDisk_ = false;
    return start(std::move(context), polling);
}
bool WatchRecording::start(RecordingContext&& context, bool polling, const Broken* goesOn)
{
    interruption_.clear();
    over_.clear();
    onPurpose_ = slow_ = false;
    retry_.stop();
    loss_.clear();
    unsettled_.clear();
    busy_ = true;
    polling_ = polling;
    started_ = stopping_ = waits_ = refused_ = opened_ = false;
    binding_ = 0;
    stopReason_ = QStringLiteral("watch completed");
    runId_ = context.runId;
    current_ = {context, said(), context.initialSession.key};
    current_.run.initialSession = {};
    if (goesOn) {
        // It is that device, by its ID or by the person's word: the ID it said once is the run's.
        if (current_.device.id.isEmpty() && !goesOn->device.id.isEmpty()) {
            current_.device.id = goesOn->device.id;
            current_.device.name = goesOn->device.name;
        }
        current_.stop = goesOn->stop;
        current_.lost = goesOn->lost;
    }
    QPointer<WatchRecording> alive(this);
    auto limits = limits_;
    // A backup that has the file just as a run goes on is waited for as in its middle; asked again later the file is
    // looked at, and let go for the next ten seconds.
    if (goesOn && current_.stop.kind.isEmpty()) limits.openLockedMs = limits.lockedMs;
    const bool accepted = store_.start(std::move(context), limits);
    if (!alive) return false;
    if (!accepted) {
        busy_ = false;
        refusal_ = store_.progress().error;
    }
    say();
    return accepted;
}
QString WatchRecording::notReady() const
{
    if (!current() || !provider_) return tr("The connection to the device changed.");
    if (const auto why = occupied(false); !why.isEmpty()) return why;
    if (!store_.hasCapacity()) return tr("The storage was not ready.");
    return {};
}
bool WatchRecording::first()
{
    const bool waits = current() && (wentOnUtcMs_ ? !occupied(false).isEmpty() : provider_->reading());
    if (std::exchange(waits_, waits) != waits) say();
    return waits;
}
void WatchRecording::ready()
{
    QPointer<WatchRecording> alive(this);
    // False, and it has ended or waits: it cannot read now.
    const auto reads = [&] {
        if (!alive || !busy_ || stopping_ || started_ || first() || !alive) return false;
        const auto reason = notReady();
        if (!reason.isEmpty()) halt(reason, End::ByItself);
        return reason.isEmpty();
    };
    if (!reads()) return;
    if (!std::exchange(opened_, true)) {
        Q_EMIT opened(databasePath(), runId_);
        if (!alive) return;
        written_ = true;
        for (auto& each : unsaved_)
            if (wentOnUtcMs_ && each.run == runId_ && !each.wentOnUtcMs) each.wentOnUtcMs = wentOnUtcMs_;
        if (wentOnUtcMs_) tellReturn();
        // Opening the history is a public notification. Its receiver can Stop, have Details read, or
        // retire the session before any device read has been submitted.
        if (!reads()) return;
    }
    started_ = true;
    current_.stop = {};
    current_.lost.clear();
    if (polling_) provider_->startWatch();
    else provider_->refreshWatch();
    if (!alive) return;
    // Of the Watchlist: what the Plot reads itself beside it is not recorded.
    const bool accepted = current() && provider_ && (provider_->watchlistActive() || provider_->watchlistPending());
    if (!accepted) {
        // The provider's words name what to change, when there was a list to read.
        const auto why = provider_ && provider_->watchCount() ? provider_->watchStatus() : QString{};
        halt(why.isEmpty() ? tr("The Watchlist did not start reading.")
                           : tr("The Watchlist did not start reading: %1").arg(why), End::ByItself);
    }
    queueUpdate();
}
void WatchRecording::tellReturn()
{
    // Of breaks that follow within ten minutes one line is enough: each of them is in the list of runs.
    const auto since = savedUtcMs_ ? savedUtcMs_ : breaks_.brokeUtcMs;
    if (!breaks_.count || breaks_.brokeUtcMs - breaks_.lastUtcMs >= togetherMs) breaks_ = {0, breaks_.line + 1, since, 0, 0, breaks_.brokeUtcMs};
    ++breaks_.count;
    // Where no value came between two breaks it is one hole, and the time before the last return is counted already.
    breaks_.missedMs += wentOnUtcMs_ - std::max(since, breaks_.lastUtcMs);
    breaks_.lastUtcMs = wentOnUtcMs_;
    wentOnDisk_ = !current_.stop.kind.isEmpty();
    auto line = wentOnDisk_ ? tr("The recording goes on: the file can be written again.") : tr("The recording goes on: the device is back.");
    const auto last = tr("Nothing was recorded from %1 to %2.").arg(moment(since), moment(wentOnUtcMs_));
    line += u' ';
    line += breaks_.count == 1
        ? last
        : tr("It broke off %1 times since %2, and %3 s are missing in all. The last time: %4")
              .arg(QString::number(breaks_.count), moment(breaks_.sinceUtcMs), QLocale().toString(double(breaks_.missedMs) / 1000, 'f', 1), last);
    Q_EMIT told(line, QStringLiteral("recording:%1.%2").arg(runId_).arg(breaks_.line));
}
void WatchRecording::stop()
{
    // A single read while a run waits is no recording: it ends alone, and the run goes on waiting.
    if (!busy() && broken_ && provider_ && provider_->watchActive()) return provider_->stopWatch();
    QPointer<WatchRecording> alive(this);
    letGo();
    if (alive) halt(tr("Stopped by user"), End::Asked);
}
ux::DeviceSaid WatchRecording::said() const
{
    const auto storage = session_ ? session_->storage() : nullptr;
    if (!storage || !storage->schema.valid()) return {.reading = true};
    auto here = ux::deviceHere(*session_);
    here.description = QString::number(storage->schema.fingerprint(), 16);
    return here;
}
void WatchRecording::lost(const QString& reason)
{
    // One read is one: only polling goes on. Not one that is being stopped, for whatever reason, and not one that was
    // stopped at the provider itself, whose last request may still be on its way.
    // One that ran out of time has ended by itself, and the connection goes after it.
    if (busy_ && polling_ && !stopping_ && (!started_ || (provider_ && !provider_->watchlistStopped()))) {
        broken_ = current_;
        broken_->session = sessionKey_;
        breaks_.brokeUtcMs = QDateTime::currentMSecsSinceEpoch();
    }
    halt(reason, End::ByItself);
}
void WatchRecording::setAsks(bool asks)
{
    if (std::exchange(asks_, asks) != asks) say();
}
void WatchRecording::over(const QString& why)
{
    broken_.reset();
    asks_ = false;
    retry_.stop();
    over_ = why;
    QPointer<WatchRecording> alive(this);
    Q_EMIT told(tr("The recording does not go on: %1").arg(why));
    if (alive) say();
}
void WatchRecording::look()
{
    if (std::exchange(waits_, false)) QMetaObject::invokeMethod(this, &WatchRecording::ready, Qt::QueuedConnection);
    if (!broken_ || busy_ || awaited_ || updating_) return;
    const auto now = said();
    if (now.reading || !provider_ || !provider_->connected() || !session_->ready()) return setAsks(false);
    const auto before = broken_->device;
    const auto same = ux::sameDevice(before, now);
    // With an ID on one side alone nobody can tell. What was typed for a device stays with it then (sameDevice() says No);
    // a recording does nothing to a device, so the person is asked.
    const bool unsure = before.id.isEmpty() || now.id.isEmpty();
    if (same == ux::SameDevice::No && !unsure) {
        const auto whole = [](const ux::DeviceSaid& device) { return device.shown().isEmpty() ? called(device) : tr("%1, ID %2").arg(device.shown(), device.id); };
        return over(tr("this is %1, and what was recorded is %2. Start polling to record this one.").arg(whole(now), whole(before)));
    }
    if (!ux::sameDescription(before, now))
        return over(tr("the device describes other values than before, as with another firmware. Start polling to record it."));
    const auto connection = session_->storage()->inspector.session();
    if (unsure && agreed_ != connection) return setAsks(true);
    // The provider says when it has finished: Details, or a single read of the values.
    if (!occupied(false).isEmpty() || provider_->watchActive() || provider_->watchPending()) return;
    if (!broken_->stop.kind.isEmpty() && retry_.isActive()) return;
    if (!QFileInfo::exists(QDir(broken_->run.folder).filePath(broken_->run.file))) {
        // The whole disk may be away for a while, one on the network or on a cable.
        if (!broken_->stop.kind.isEmpty() && !QFileInfo::exists(broken_->run.folder)) return retry_.start();
        return over(tr("its file is not there any more."));
    }
    const auto goesOn = *std::exchange(broken_, std::nullopt);
    asks_ = false;
    RecordingContext context;
    if (!prepare(context, &goesOn)) return over(std::exchange(refusal_, {}));
    wentOnUtcMs_ = context.initialSession.utcMs;
    // What was taken and did not come into the file was said, and lies in the hole: from here on nothing is lost.
    const auto committed = store_.progress().committed;
    before_ = {before_.first + committed, before_.second + committed};
    unrecorded_ = 0;
    (void)start(std::move(context), true, &goesOn);
}
void WatchRecording::failed(const RecordingStore::Progress& progress)
{
    // One that did not keep up may have written all it took in the end: it has stopped all the same.
    if (progress.state != RecordingStore::State::Failed && !slow_) return;
    for (auto& each : unsaved_)
        if (each.run == runId_ && each.why.isEmpty()) each.why = stopped();
    if (!polling_ || onPurpose_ || !written_) return broken_.reset();
    if (!broken_) {
        broken_ = current_;
        broken_->session = sessionKey_;
    }
    if (broken_->stop.kind.isEmpty() && started_) breaks_.brokeUtcMs = QDateTime::currentMSecsSinceEpoch();
    broken_->stop = slow_ ? ux::RecordingStop::slow() : ux::RecordingStop::of(progress, QDir(broken_->run.folder).filePath(broken_->run.file), true);
    if (progress.failedFrom > 0)
        broken_->lost = tr("Accepted responses %1–%2 were not saved.").arg(QString::number(progress.failedFrom), QString::number(progress.failedThrough));
    retry_.start();
}
void WatchRecording::goOn()
{
    const auto storage = session_ ? session_->storage() : nullptr;
    if (!asks_ || !storage) return;
    agreed_ = storage->inspector.session();
    QPointer<WatchRecording> alive(this);
    setAsks(false);
    if (alive) look();
}
void WatchRecording::letGo()
{
    const bool asked = retries();
    if (!broken_ && !asked) return;
    broken_.reset();
    asks_ = false;
    retry_.stop();
    if (asked) return halt(tr("Stopped by user"), End::Asked);
    say();
}
void WatchRecording::halt(const QString& reason, End end)
{
    if (std::exchange(awaited_, std::nullopt)) {
        // Nothing was begun, so nothing is to be written out.
        if (end == End::ByItself) refusal_ = tr("Recording did not start: %1").arg(sentence(reason));
        QPointer<WatchRecording> waited(this);
        say();
        if (waited) Q_EMIT finished(databasePath());
        return;
    }
    if (!busy_) return;
    onPurpose_ = onPurpose_ || end == End::Asked;
    if (!stopping_) {
        stopReason_ = reason;
        if (end == End::ByItself) interruption_ = reason;
    }
    stopping_ = true;
    waits_ = false;
    QPointer<WatchRecording> alive(this);
    if (provider_) provider_->stopWatch();
    // What is kept is not put away while the run ends (unsavedDiscardable): told now, and not a turn later.
    if (alive && hasUnsavedTerminal()) say();
    if (!alive) return;
    queueUpdate();
}
void WatchRecording::capture(const ux::WatchFrame& frame)
{
    if (!busy_ || !started_) return;
    // A final Drained completion belongs to its frozen origin even after the
    // live connection has already retired. Never query that retired schema.
    const bool origin = frame.source.nativeSession == source_.nativeSession &&
        frame.source.fingerprint == source_.fingerprint && frame.source.schemaGeneration == source_.schemaGeneration &&
        frame.sourceBinding > 0 && (!binding_ || binding_ == frame.sourceBinding);
    if (!origin || frame.count < 1 || frame.count > 32) {
        loss_ = tr("A completed Watch request could not be assigned to this recording.");
        keep(frame, loss_);
        halt(loss_, End::ByItself);
        return;
    }
    answered_ = true;
    // Each read goes to the session of the list it was asked for.
    auto out = ux::recordedFrame(frame, 0);
    QString why;
    out.session = sessionFor(frame.membership, out, why);
    if (!out.session) {
        loss_ = why;
        keep(frame, loss_);
        halt(loss_, End::ByItself);
        return;
    }
    binding_ = frame.sourceBinding;
    bool typed = frame.exact;
    for (int i = 0; i < frame.count; ++i) {
        const auto& given = frame.rows[size_t(i)].value.type;
        const auto type = fields_.constFind(out.rows[size_t(i)].field);
        typed = typed && type != fields_.cend() && given.typeId == type->typeId && given.scalar == type->scalar &&
            given.width == type->width && given.enumeration == type->enumeration;
    }
    QPointer<WatchRecording> alive(this);
    // Nothing came for long though the connection stood: the time between is a break with that reason, and the same values go
    // on in a session of their own. Without room for one they go on in this one.
    if (pace_.silentBefore(out, store_.sleptNs(), frame.periodMs) && typed && out.session == sessionKey_) {
        auto next = sessionNow(sessionKey_ + 1);
        next.reason = QStringLiteral("silence");
        next.fields = sessionFields_;
        if (store_.beginSession(std::move(next))) {
            for (auto& key : sessionOf_)
                if (key == sessionKey_) key = sessionKey_ + 1;
            out.session = ++sessionKey_;
        }
    }
    const auto accepted = typed ? store_.submit(out) : RecordingStore::Submission::Refused;
    if (!alive) return;
    if (accepted == RecordingStore::Submission::Refused) {
        keep(frame, typed ? QString() : tr("Its values have other types than the ones that are recorded."));
        loss_ = tr("Completed request %1 was not saved; its response remains available to copy.").arg(out.sequence);
        halt(loss_, End::ByItself);
    } else {
        bool values = false;
        for (int i = 0; i < out.count; ++i) values = values || out.rows[size_t(i)].width > 0;
        if (values) unsettled_.emplace_back(out.sequence, out.utcMs);
        if (accepted == RecordingStore::Submission::RetainedAtCapacity || !store_.hasCapacity()) {
            slow_ = true;
            halt(tr("The storage could not keep up with the reads."), End::ByItself);
        }
    }
    if (alive) queueUpdate(); // never finalize/drain from inside watchCompleted
}
void WatchRecording::keep(const ux::WatchFrame& frame, const QString& why)
{
    ++unrecorded_;
    refused_ = true;
    if (qsizetype(unsaved_.size()) < keptMost_)
        return unsaved_.push_back({frame, runId_, why, current_.run.startedUtcMs});
    ++droppedAnswers_;
    droppedReadings_ += readingsOf(frame);
}
QString WatchRecording::stopped() const
{
    const auto progress = store_.progress();
    const auto stop = slow_ ? ux::RecordingStop::slow() : ux::RecordingStop::of(progress, progress.databasePath, false);
    return stop.kind.isEmpty() ? sentence(progress.error) : sentence(stop.words.left(1).toUpper() + stop.words.mid(1));
}
QString WatchRecording::unsavedWords() const
{
    const auto readings = [](qint64 count) { return count == 1 ? tr("1 reading") : tr("%L1 readings").arg(count); };
    QStringList said;
    for (auto from = unsaved_.cbegin(); from != unsaved_.cend();) {
        // Those of one stop are told together.
        const auto to = std::find_if(from, unsaved_.cend(), [&from](const Kept& each) {
            return each.run != from->run || each.why != from->why || each.wentOnUtcMs != from->wentOnUtcMs;
        });
        qint64 count = 0;
        for (auto each = from; each != to; ++each) count += readingsOf(each->frame);
        const auto first = moment(from->frame.completed.utcMs), run = moment(from->runUtcMs);
        QStringList line{std::distance(from, to) == 1
            ? tr("The answer of %1, with %2, is not in the recording that began at %3.").arg(first, readings(count), run)
            : tr("%L1 answers from %2 on, with %3, are not in the recording that began at %4.").arg(qint64(std::distance(from, to))).arg(first, readings(count), run)};
        line.push_back(from->why.isEmpty() ? tr("It came when nothing more was taken into the file.") : from->why);
        if (from->wentOnUtcMs) line.push_back(tr("The recording went on at %1.").arg(moment(from->wentOnUtcMs)));
        said.push_back(line.join(u' '));
        from = to;
    }
    if (droppedAnswers_)
        said.push_back(droppedAnswers_ == 1 ? tr("1 more answer, with %1, came after that and could not be kept.").arg(readings(droppedReadings_))
                                            : tr("%L1 more answers, with %2, came after that and could not be kept.").arg(droppedAnswers_).arg(readings(droppedReadings_)));
    return said.join(u'\n');
}
QString WatchRecording::unsavedTerminalJson() const
{
    if (unsaved_.empty()) return {};
    if (unsaved_.size() == 1) return QString::fromUtf8(QJsonDocument(json(unsaved_.front())).toJson(QJsonDocument::Indented));
    QJsonArray all;
    for (const auto& each : unsaved_) all.push_back(json(each));
    return QString::fromUtf8(QJsonDocument(all).toJson(QJsonDocument::Indented));
}
QJsonObject WatchRecording::json(const Kept& kept)
{
    const auto& frame = kept.frame;
    QJsonArray rows;
    for (int i = 0; i < std::clamp(frame.count, 0, 32); ++i) {
        const auto& row = frame.rows[size_t(i)];
        const QByteArray bytes(reinterpret_cast<const char*>(row.value.bytes.data()), std::min<int>(row.value.size, 8));
        rows.push_back(QJsonObject{{QStringLiteral("field"), qint64(row.id)}, {QStringLiteral("leaf"), qint64(row.leaf)},
            {QStringLiteral("itemStatus"), row.itemStatus}, {QStringLiteral("valueStatus"), row.valueStatus},
            {QStringLiteral("typeId"), qint64(row.value.type.typeId)},
            {QStringLiteral("scalar"), int(row.value.type.scalar)}, {QStringLiteral("width"), row.value.type.width},
            {QStringLiteral("enumeration"), row.value.type.enumeration},
            {QStringLiteral("rawLittleEndianHex"), QString::fromLatin1(bytes.toHex())}});
    }
    return {{QStringLiteral("format"), QStringLiteral("telemetry-unsaved-watch-v1")},
        {QStringLiteral("run"), kept.run}, {QStringLiteral("sequence"), QString::number(frame.sequence)},
        {QStringLiteral("cycle"), QString::number(frame.cycle)}, {QStringLiteral("portion"), QString::number(frame.portion)},
        {QStringLiteral("sourceBinding"), QString::number(frame.sourceBinding)},
        {QStringLiteral("nativeSession"), QString::number(frame.source.nativeSession)},
        {QStringLiteral("fingerprintHex"), QString::number(frame.source.fingerprint, 16)},
        {QStringLiteral("schemaGeneration"), QString::number(frame.source.schemaGeneration)},
        {QStringLiteral("startedNs"), QString::number(frame.startedNs)},
        {QStringLiteral("completedNs"), QString::number(frame.completed.monotonicNs)},
        {QStringLiteral("utcMs"), QString::number(frame.completed.utcMs)},
        {QStringLiteral("clientStatus"), frame.native.client}, {QStringLiteral("dispatch"), frame.native.dispatch},
        {QStringLiteral("endpointStatus"), frame.native.endpoint}, {QStringLiteral("codec"), frame.native.codec},
        {QStringLiteral("valueStatus"), frame.native.value}, {QStringLiteral("presentationStatus"), frame.presentationStatus},
        {QStringLiteral("operation"), int(frame.operation)}, {QStringLiteral("phase"), int(frame.phase)},
        {QStringLiteral("correlated"), frame.correlated}, {QStringLiteral("exact"), frame.exact},
        {QStringLiteral("rows"), rows}};
}
bool WatchRecording::forgetFinished()
{
    if (busy_ || updating_ || !store_.reset()) return false;
    runId_.clear();
    broken_.reset();
    asks_ = false;
    retry_.stop();
    over_.clear();
    unrecorded_ = 0;
    before_ = {};
    refusal_.clear();
    if (unsaved_.empty()) {
        interruption_.clear();
        loss_.clear();
    }
    say();
    return true;
}
bool WatchRecording::discardUnsavedTerminal()
{
    if (!unsavedDiscardable()) return false;
    unsaved_.clear();
    droppedAnswers_ = droppedReadings_ = 0;
    say();
    return true;
}
void WatchRecording::queueUpdate()
{
    if (queued_) return;
    queued_ = true;
    QMetaObject::invokeMethod(this, [this] { queued_ = false; update(); }, Qt::QueuedConnection);
}
void WatchRecording::update()
{
    if (updating_) return;
    updating_ = true;
    QPointer<WatchRecording> alive(this);
    const auto progress = store_.progress();
    for (; !unsettled_.empty() && unsettled_.front().first <= progress.lastCommitted; unsettled_.pop_front())
        savedUtcMs_ = std::max(savedUtcMs_, unsettled_.front().second);
    // One wait has one end, whenever it is asked about; a shorter one than before is another.
    if (!progress.lockedMs) heldUntilUtcMs_ = 0;
    else if (!heldUntilUtcMs_ || progress.lockedMs < heldMs_)
        heldUntilUtcMs_ = QDateTime::currentMSecsSinceEpoch() + std::max<qint64>(0, limits_.lockedMs - progress.lockedMs);
    heldMs_ = progress.lockedMs;
    if (busy_) {
        // The store says why itself, in its progress.
        if (progress.state == RecordingStore::State::Failed && provider_ && provider_->watchActive()) halt({}, End::ByItself);
        if (!alive) return;
        // Polling ends at Stop, which comes through halt(). Without it, it failed. A read once ends
        // by itself, but its one cycle is counted only when every value was asked for.
        const bool reading = provider_ && (provider_->watchlistActive() || provider_->watchlistPending());
        if (!reading && started_ && !stopping_ && !terminal(progress.state)) {
            const auto why = provider_ ? provider_->watchStatus() : QString{};
            if (polling_)
                halt(why.isEmpty() ? tr("Polling ended.") : tr("Polling ended: %1").arg(why), End::ByItself);
            else if (provider_ && provider_->watchCount() && !provider_->watchPace().value(QStringLiteral("cycles")).toInt())
                halt(why.isEmpty() ? tr("The Watchlist was not read to its end.")
                                   : tr("The Watchlist was not read to its end: %1").arg(why), End::ByItself);
            if (!alive) return;
        }
        // The run is over when nothing is read any more, the Plot's own values included: the next
        // one begins with both.
        const bool pending = provider_ && (provider_->watchActive() || provider_->watchPending());
        if (!pending && (started_ || stopping_)) {
            if (!terminal(progress.state)) store_.stop(stopReason_);
            else {
                failed(progress);
                busy_ = false;
                started_ = false;
                Q_EMIT finished(progress.databasePath);
                if (!alive) return;
            }
        } else if (terminal(progress.state) && !started_) {
            failed(progress);
            busy_ = false;
            Q_EMIT finished(progress.databasePath);
            if (!alive) return;
        }
    }
    // A response that could not be assigned or saved is said, and nothing goes on over it; but for what the disk did not
    // take, which stays to be copied while the run goes on. One that is kept since before that run went on has had its say.
    if (broken_ && !busy_ && refused_ && broken_->stop.kind.isEmpty()) broken_.reset();
    updating_ = false;
    // Start was pressed while the disk was asked.
    if (!busy_ && awaited_ && session_ && session_->identityState() != Session::IdentityState::Reading) {
        const bool polling = *std::exchange(awaited_, std::nullopt);
        (void)begin(polling);
        return;
    }
    say();
    if (alive) look(); // the device may be back already
}
} // namespace telemetry_client
