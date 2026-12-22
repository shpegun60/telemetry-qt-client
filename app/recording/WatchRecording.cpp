// Project-owned persistence; no second client, timer or device-request queue. MIT.
#include "WatchRecording.hpp"
#include <QtCore/QSet>
#include "project/ProjectState.hpp"
#include <Telemetry/Recording/RecordedValues.hpp>
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/WatchlistModel.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QUuid>
#include <QtCore/QtEndian>
#include <algorithm>

namespace telemetry_client {
namespace {
namespace ux = telemetry::ux;
using Session = telemetry::integration::qt::ConnectionSession;
bool terminal(RecordingStore::State state)
{
    return state == RecordingStore::State::Finished || state == RecordingStore::State::Failed;
}
} // namespace

WatchRecording::WatchRecording(ProjectState* project, ux::DynamicConfiguratorProvider* provider,
                               Session* session, QObject* parent)
    : QObject(parent), project_(project), provider_(provider), session_(session)
{
    connect(&store_, &RecordingStore::ready, this, &WatchRecording::ready);
    connect(&store_, &RecordingStore::changed, this, &WatchRecording::queueUpdate);
    if (provider) {
        connect(provider, &ux::DynamicConfiguratorProvider::watchCompleted, this, &WatchRecording::capture);
        connect(provider, &ux::DynamicConfiguratorProvider::stateChanged, this, &WatchRecording::queueUpdate);
        connect(provider, &ux::DynamicConfiguratorProvider::stateChanged, this, &WatchRecording::follow);
        connect(provider, &QObject::destroyed, this, [this] { halt(tr("Watchlist closed")); });
    }
    if (session) {
        connect(session, &Session::aboutToRetire, this, [this] { halt(tr("Connection ended")); });
        connect(session, &Session::admissionChanged, this, [this] {
            if (busy_ && !current()) halt(tr("Device session changed"));
        });
        connect(session, &QObject::destroyed, this, [this] { halt(tr("Connection closed")); });
    }
    if (project) connect(project, &ProjectState::stateChanged, this, [this] {
        if (busy_ && (!project_ || project_->rootPath() != projectRoot_)) halt(tr("Project changed"));
    });
}

WatchRecording::~WatchRecording()
{
    // Normal window close waits asynchronously. This fallback still stops new
    // polling before RecordingStore joins its worker and accounts queued work.
    if (provider_ && busy_) provider_->stopWatch();
}

QString WatchRecording::error() const
{
    const auto progress = store_.progress();
    auto problem = !error_.isEmpty() ? error_ : progress.error;
    if (progress.failedFrom > 0)
        problem += tr(" Accepted responses %1–%2 were not saved.")
            .arg(QString::number(progress.failedFrom), QString::number(progress.failedThrough));
    return problem;
}
QString WatchRecording::status() const
{
    if (!error().isEmpty()) return tr("Recording stopped: %1").arg(error());
    if (starting()) return tr("Preparing project recording…");
    if (busy_ && stopping_) return tr("Stopping: waiting for the accepted read and saving history…");
    if (busy_ && sessionKey_ > 1)
        return tr("Recording continues as session %1 from %2: the Watchlist changed · %3 saved / %4 accepted")
            .arg(sessionKey_).arg(QDateTime::fromMSecsSinceEpoch(splitUtcMs_).toString(QStringLiteral("HH:mm:ss")),
                                  committed(), accepted());
    if (busy_) return tr("Recording · %1 saved / %2 accepted").arg(committed(), accepted());
    if (!databasePath().isEmpty()) return tr("History saved · %1 requests").arg(committed());
    return tr("Watch history is saved in the project.");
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
bool WatchRecording::prepare(RecordingContext& context)
{
    if (!project_ || !project_->active() || !provider_ || !session_ || !session_->ready() ||
        !provider_->connected() || provider_->busy() || provider_->watchActive() || session_->recoveryRequired()) return false;
    const auto storage = session_->storage();
    const auto* watched = qobject_cast<ux::WatchlistModel*>(provider_->watchlist());
    if (!storage || !storage->schema.valid() || !storage->inspector.isCurrent() || !watched || !watched->count()) return false;
    projectRoot_ = QFileInfo(project_->rootPath()).canonicalFilePath();
    if (projectRoot_.isEmpty()) return false;
    membership_ = watched->membership();
    source_ = {storage->inspector.session(), storage->schema.fingerprint(), storage->schema.generation()};
    const auto now = ux::WatchTimestamp::now();
    context.folder = projectRoot_;
    context.runId = runId_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const bool known = session_->identityState() == Session::IdentityState::Known;
    context.sourceId = known ? session_->deviceId() : QStringLiteral("connection-%1").arg(context.runId);
    context.sourceConfidence = known ? QStringLiteral("device") : QStringLiteral("connection-local");
    const auto token = QCryptographicHash::hash(context.sourceId.toUtf8(), QCryptographicHash::Sha256).toHex().left(24);
    context.file = QStringLiteral("devices/source_%1/recordings/history.sqlite").arg(QString::fromLatin1(token));
    context.startedUtcMs = now.utcMs;
    context.monotonicOriginNs = now.monotonicNs;
    auto& admission = context.initialSession;
    admission.key = 1;
    admission.nativeSession = QString::number(source_.nativeSession);
    admission.admission = QString::number(source_.schemaGeneration);
    admission.fingerprint.resize(8);
    qToLittleEndian<quint64>(source_.fingerprint, admission.fingerprint.data());
    admission.utcMs = now.utcMs;
    admission.monotonicNs = now.monotonicNs;
    const auto described = describe();
    if (!described) return false;
    admission.fields = described->fields;
    fields_ = described->types;
    sessionOf_.clear();
    pending_.clear();
    sessionOf_.insert(membership_, 1);
    sessionKey_ = 1;
    splitUtcMs_ = 0;
    sessionKeys_.clear();
    for (const auto& field : std::as_const(admission.fields)) sessionKeys_.insert(field.id);
    return current();
}

std::optional<WatchRecording::Described> WatchRecording::describe() const
{
    if (!provider_ || !session_) return std::nullopt;
    const auto storage = session_->storage();
    const auto* watched = qobject_cast<ux::WatchlistModel*>(provider_->watchlist());
    if (!storage || !storage->schema.valid() || !watched) return std::nullopt;
    Described out;
    ux::RecordedValues values(*storage);
    for (int row = 0; row < watched->count(); ++row) {
        const auto key = watched->key(row);
        // A row whose path no device holds now is never read, so never
        // recorded (WL-4c); the others record as before.
        if (ux::watch_key::isUnresolved(key)) continue;
        // Named as the Watchlist names the row, which is the live Plot's
        // key too: every group, the endpoint, the member ("device/Config.Gain").
        const auto value = values.describe(key, watched->index(row, 0).data(ux::WatchlistModel::NameRole).toString());
        if (!value) return std::nullopt;
        out.types.insert(key, value->type);
        out.fields.push_back(value->field);
    }
    return out;
}

void WatchRecording::follow()
{
    if (!busy_ || stopping_ || !provider_) return;
    const auto* watched = qobject_cast<ux::WatchlistModel*>(provider_->watchlist());
    if (!watched || sessionOf_.contains(watched->membership()) || pending_.contains(watched->membership())) return;
    // An empty list reads nothing, so it needs no session.
    if (!watched->count()) return;
    const auto described = describe();
    if (!described) {
        halt(tr("A watched value can't be recorded"));
        return;
    }
    // A few lists may wait for their first read; older ones are never read.
    if (pending_.size() >= 8) pending_.clear();
    pending_.insert(watched->membership(), *described);
}

qint64 WatchRecording::sessionFor(quint64 membership)
{
    if (const auto known = sessionOf_.constFind(membership); known != sessionOf_.cend()) return *known;
    auto waiting = pending_.find(membership);
    if (waiting == pending_.end()) {
        const auto* watched = provider_ ? qobject_cast<ux::WatchlistModel*>(provider_->watchlist()) : nullptr;
        if (!watched || watched->membership() != membership) return 0;
        follow();
        waiting = pending_.find(membership);
        if (waiting == pending_.end()) return 0;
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
    const auto now = ux::WatchTimestamp::now();
    RecordedSession next;
    next.key = sessionKey_ + 1;
    next.nativeSession = QString::number(source_.nativeSession);
    next.admission = QString::number(source_.schemaGeneration);
    next.fingerprint.resize(8);
    qToLittleEndian<quint64>(source_.fingerprint, next.fingerprint.data());
    next.utcMs = now.utcMs;
    next.monotonicNs = now.monotonicNs;
    next.reason = QStringLiteral("watchlist");
    next.fields = std::move(described.fields);
    if (!store_.beginSession(std::move(next))) return 0;
    ++sessionKey_;
    splitUtcMs_ = now.utcMs;
    sessionKeys_ = keys;
    for (auto type = described.types.cbegin(); type != described.types.cend(); ++type)
        fields_.insert(type.key(), type.value());
    sessionOf_.insert(membership, sessionKey_);
    return sessionKey_;
}

bool WatchRecording::begin(bool polling)
{
    if (busy_ || updating_) return false;
    if (unsaved_) {
        error_ = tr("Copy the unsaved response, then explicitly discard it before starting another recording.");
        Q_EMIT changed();
        return false;
    }
    error_.clear();
    RecordingContext context;
    if (!prepare(context)) {
        error_ = tr("Open a project, connect and choose watched Fields before recording.");
        Q_EMIT changed();
        return false;
    }
    busy_ = true;
    polling_ = polling;
    started_ = stopping_ = false;
    binding_ = unrecorded_ = 0;
    stopReason_ = QStringLiteral("watch completed");
    QPointer<WatchRecording> alive(this);
    const bool accepted = store_.start(std::move(context));
    if (!alive) return false;
    if (!accepted) busy_ = false;
    Q_EMIT changed();
    return accepted;
}
void WatchRecording::ready()
{
    if (!busy_) return;
    if (stopping_ || !current() || !provider_ || provider_->busy() || !store_.hasCapacity()) {
        halt(stopping_ ? stopReason_ : tr("The connection changed before recording was ready"));
        return;
    }
    QPointer<WatchRecording> alive(this);
    Q_EMIT opened(databasePath(), runId_);
    if (!alive) return;
    // Opening the history is a public notification. Its receiver can Stop or
    // retire the session before any device read has been submitted.
    if (stopping_ || !current() || !provider_ || provider_->busy()) {
        halt(stopping_ ? stopReason_ : tr("The connection changed before recording started"));
        return;
    }
    started_ = true;
    if (polling_) provider_->startWatch();
    else provider_->refreshWatch();
    if (!alive) return;
    const bool accepted = current() && provider_ && (provider_->watchActive() || provider_->watchPending());
    if (!accepted) halt(tr("The Watchlist did not accept the start"));
    queueUpdate();
}
void WatchRecording::stop() { halt(tr("Stopped by user")); }
void WatchRecording::halt(const QString& reason)
{
    if (!busy_) return;
    stopping_ = true;
    stopReason_ = reason;
    QPointer<WatchRecording> alive(this);
    if (provider_) provider_->stopWatch();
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
        if (!unsaved_) unsaved_ = frame;
        error_ = tr("A completed Watch request could not be assigned to this recording.");
        ++unrecorded_;
        halt(error_);
        return;
    }
    // Each read goes to the session of the list it was asked for.
    const auto session = sessionFor(frame.membership);
    if (!session) {
        if (!unsaved_) unsaved_ = frame;
        error_ = tr("A completed Watch request could not be assigned to this recording.");
        ++unrecorded_;
        halt(error_);
        return;
    }
    binding_ = frame.sourceBinding;
    const auto out = ux::recordedFrame(frame, session);
    bool typed = frame.exact;
    for (int i = 0; i < frame.count; ++i) {
        const auto& given = frame.rows[size_t(i)].value.type;
        const auto type = fields_.constFind(out.rows[size_t(i)].field);
        typed = typed && type != fields_.cend() && given.typeId == type->typeId && given.scalar == type->scalar &&
            given.width == type->width && given.enumeration == type->enumeration;
    }
    QPointer<WatchRecording> alive(this);
    const auto accepted = typed ? store_.submit(out) : RecordingStore::Submission::Refused;
    if (!alive) return;
    if (accepted == RecordingStore::Submission::Refused) {
        if (!unsaved_) unsaved_ = frame;
        ++unrecorded_;
        error_ = tr("Completed request %1 was not saved. Recording stopped; its response remains available to copy.").arg(out.sequence);
        halt(error_);
    } else if (accepted == RecordingStore::Submission::RetainedAtCapacity || !store_.hasCapacity()) {
        halt(tr("Storage cannot keep up; accepted data is being saved"));
    }
    if (alive) queueUpdate(); // never finalize/drain from inside watchCompleted
}
QString WatchRecording::unsavedTerminalJson() const
{
    if (!unsaved_) return {};
    const auto& frame = *unsaved_;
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
    const QJsonObject object{{QStringLiteral("format"), QStringLiteral("telemetry-unsaved-watch-v1")},
        {QStringLiteral("run"), runId_}, {QStringLiteral("sequence"), QString::number(frame.sequence)},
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
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Indented));
}
bool WatchRecording::forgetFinished()
{
    if (busy_ || updating_ || !store_.reset()) return false;
    runId_.clear();
    unrecorded_ = 0;
    if (!unsaved_) error_.clear();
    Q_EMIT changed();
    return true;
}
bool WatchRecording::discardUnsavedTerminal()
{
    if (busy_ || !unsaved_) return false;
    unsaved_.reset();
    Q_EMIT changed();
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
    if (busy_) {
        if (progress.state == RecordingStore::State::Failed && provider_ && provider_->watchActive()) halt(tr("Storage failed"));
        if (!alive) return;
        const bool pending = provider_ && (provider_->watchActive() || provider_->watchPending());
        if (!pending && (started_ || stopping_)) {
            if (!terminal(progress.state)) store_.stop(stopReason_);
            else {
                busy_ = false;
                started_ = false;
                Q_EMIT finished(progress.databasePath);
                if (!alive) return;
            }
        } else if (terminal(progress.state) && !started_) {
            busy_ = false;
            Q_EMIT finished(progress.databasePath);
            if (!alive) return;
        }
    }
    updating_ = false;
    Q_EMIT changed();
}
} // namespace telemetry_client
