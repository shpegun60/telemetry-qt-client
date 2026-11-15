// Client-owned recording storage. No SDK, UX, provider or transport dependency. MIT.
#include "RecordingStore.hpp"

#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QLockFile>
#include <QtCore/QMutex>
#include <QtCore/QPointer>
#include <QtCore/QSet>
#include <QtCore/QThread>
#include <QtCore/QUrl>
#include <QtCore/QUuid>
#include <QtCore/QVariant>
#include <QtCore/QWaitCondition>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <algorithm>
#include <deque>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>
#include <variant>

namespace telemetry_client {
namespace {
constexpr qint64 maxMetadata = 1024 * 1024;
constexpr int applicationId = 0x544c5231; // TLR1
using Item = std::variant<RecordedSession, RecordedFrame>;

int width(RecordedScalar scalar)
{
    switch (scalar) {
    case RecordedScalar::Boolean: case RecordedScalar::U8: case RecordedScalar::S8: return 1;
    case RecordedScalar::U16: case RecordedScalar::S16: return 2;
    case RecordedScalar::U32: case RecordedScalar::S32: case RecordedScalar::F32: return 4;
    case RecordedScalar::U64: case RecordedScalar::S64: case RecordedScalar::F64: return 8;
    }
    return 0;
}
qint64 cost(const RecordedSession& session)
{
    qint64 bytes = sizeof(Item);
    // Count retained capacities too: a tiny QString/QVector can still share a
    // large backing allocation after the caller resized it.
    const auto add = [&](qsizetype count, qint64 elementBytes) {
        if (count < 0 || count > (maxMetadata - bytes) / elementBytes) return false;
        bytes += count * elementBytes;
        return true;
    };
    if (!add(std::max(session.fingerprint.size(), session.fingerprint.capacity()), 1) ||
        !add(std::max(session.nativeSession.size(), session.nativeSession.capacity()), 2) ||
        !add(std::max(session.admission.size(), session.admission.capacity()), 2) ||
        !add(std::max(session.reason.size(), session.reason.capacity()), 2) ||
        !add(std::max(session.fields.size(), session.fields.capacity()), sizeof(RecordedField))) return maxMetadata + 1;
    for (const auto& field : session.fields) {
        if (!add(std::max(field.group.size(), field.group.capacity()), 2) ||
            !add(std::max(field.name.size(), field.name.capacity()), 2) ||
            !add(std::max(field.member.size(), field.member.capacity()), 2) ||
            !add(std::max(field.labels.size(), field.labels.capacity()), sizeof(RecordedEnumLabel))) return maxMetadata + 1;
        for (const auto& label : field.labels)
            if (!add(std::max(label.name.size(), label.name.capacity()), 2) ||
                !add(std::max(label.raw.size(), label.raw.capacity()), 1)) return maxMetadata + 1;
    }
    return bytes;
}
qint64 cost(const Item& item)
{
    if (const auto* session = std::get_if<RecordedSession>(&item)) return cost(*session);
    return sizeof(Item);
}
bool valid(const RecordedSession& session)
{
    if (session.key <= 0 || session.utcMs < 0 || session.monotonicNs < 0 ||
        session.nativeSession.isEmpty() || session.nativeSession.size() > 128 ||
        session.admission.isEmpty() || session.admission.size() > 128 ||
        session.reason.isEmpty() || session.reason.size() > 64 ||
        session.fingerprint.isEmpty() || session.fingerprint.size() > 64 ||
        session.fields.isEmpty() || session.fields.size() > 4096)
        return false;
    QSet<quint64> ids;
    for (const auto& field : session.fields) {
        // A whole Field is its endpoint; a value inside one is keyed above
        // 2^32, its low word the endpoint, and names its member.
        const bool member = !field.member.isEmpty();
        if (member ? field.id <= 0xffffffffu || quint32(field.id) != field.endpoint || field.member.size() > 1024 ||
                         field.id >= (quint64{1} << 51)
                   : field.id > 0xffffffffu || (field.endpoint != 0 && field.endpoint != field.id))
            return false;
        if (field.group.size() > 256 || field.name.isEmpty() || field.name.size() > 256 ||
            !width(field.scalar) || ids.contains(field.id) ||
            (field.enumeration && (field.scalar == RecordedScalar::Boolean ||
                field.scalar == RecordedScalar::F32 || field.scalar == RecordedScalar::F64)))
            return false;
        if (field.labels.size() > 256 || (!field.enumeration && (!field.labels.isEmpty() || field.labelsComplete)))
            return false;
        QSet<QByteArray> codes;
        for (const auto& label : field.labels) {
            if (label.raw.size() != width(field.scalar) || label.name.isEmpty() || label.name.size() > 256 || codes.contains(label.raw))
                return false;
            codes.insert(label.raw);
        }
        ids.insert(field.id);
    }
    return cost(session) <= maxMetadata;
}
bool valid(const RecordedFrame& frame)
{
    if (frame.sequence <= 0 || frame.session <= 0 || frame.cycle < 0 || frame.portion < 0 ||
        frame.startedNs < 0 || frame.completedNs < frame.startedNs || frame.utcMs < 0 ||
        !frame.count || frame.count > frame.rows.size() ||
        (frame.operation != RecordedOperation::FieldRead && frame.operation != RecordedOperation::ReadMany &&
            frame.operation != RecordedOperation::Batch) ||
        // A FieldRead holds one Field, or up to 32 values of one struct or
        // array; so does each frame of a Batch, one Field of it.
        ((frame.operation == RecordedOperation::FieldRead || frame.operation == RecordedOperation::Batch) &&
            frame.count != 1 &&
            !std::all_of(frame.rows.begin(), frame.rows.begin() + frame.count, [&frame](const RecordedRow& row) {
                return row.field > 0xffffffffu && quint32(row.field) == quint32(frame.rows[0].field);
            })) ||
        (frame.disposition != FrameDisposition::Applied && frame.disposition != FrameDisposition::Failed &&
            frame.disposition != FrameDisposition::Drained))
        return false;
    for (int i = 0; i != frame.count; ++i) {
        const auto& row = frame.rows[i];
        if (row.width != 0 && row.width != 1 && row.width != 2 && row.width != 4 && row.width != 8)
            return false;
        if ((row.status != 0 || row.valueStatus != 0 || frame.status != 0 || frame.dispatch != 0 ||
            frame.endpointStatus != 0 || frame.codec != 0 || frame.valueStatus != 0) && row.width != 0)
            return false;
    }
    return true;
}
QString owned(const QString& value)
{
    return QString(value.constData(), value.size());
}
void freeze(RecordedSession& session)
{
    // Implicitly shared values made with fromRawData still borrow the caller's
    // buffer. Copy the actual characters/bytes before crossing the thread.
    session.nativeSession = owned(session.nativeSession);
    session.admission = owned(session.admission);
    session.reason = owned(session.reason);
    session.fingerprint = QByteArray(session.fingerprint.constData(), session.fingerprint.size());
    QVector<RecordedField> fields;
    fields.reserve(session.fields.size());
    for (const auto& field : session.fields) {
        RecordedField copy{field.id, owned(field.group), owned(field.name), field.scalar, field.enumeration};
        copy.labelsComplete = field.labelsComplete;
        copy.member = owned(field.member);
        copy.endpoint = copy.member.isEmpty() ? quint32(field.id) : field.endpoint;
        for (const auto& label : field.labels)
            copy.labels.push_back({QByteArray(label.raw.constData(), label.raw.size()), owned(label.name)});
        fields.push_back(std::move(copy));
    }
    session.fields = std::move(fields);
}
bool linked(const QString& path)
{
    auto current = QFileInfo(path).absoluteFilePath();
    for (;;) {
        const QFileInfo file(current);
        if (file.isSymbolicLink() || file.isJunction() || file.isShortcut() || file.isAlias()) return true;
        const auto parent = file.absolutePath();
        if (parent == current) return false;
        current = parent;
    }
}
bool safeToken(const QString& token)
{
    if (token.isEmpty() || token.size() > 80) return false;
    for (const auto c : token)
        if (!(c >= u'a' && c <= u'z') && !(c >= u'A' && c <= u'Z') &&
            !(c >= u'0' && c <= u'9') && c != u'_' && c != u'-') return false;
    return true;
}
QString checkedDatabase(const RecordingContext& context)
{
    const QFileInfo root(context.projectRoot);
#ifdef Q_OS_WIN
    constexpr auto pathCase = Qt::CaseInsensitive;
#else
    constexpr auto pathCase = Qt::CaseSensitive;
#endif
    if (!root.isDir() || linked(context.projectRoot) ||
        root.canonicalFilePath().compare(context.projectRoot, pathCase) != 0)
        throw std::runtime_error("The project root is unavailable or contains a linked component.");
    const auto parts = context.relativeDatabase.split(u'/', Qt::KeepEmptyParts);
    if (parts.size() != 4 || parts[0] != u"devices" || !safeToken(parts[1]) ||
        parts[2] != u"recordings" || !parts[3].endsWith(u".sqlite") ||
        !safeToken(parts[3].chopped(7)))
        throw std::runtime_error("Expected devices/<source>/recordings/<name>.sqlite inside the project.");
    auto path = context.projectRoot;
    for (qsizetype i = 0; i != parts.size(); ++i) {
        path = QDir(path).filePath(parts[i]);
        if (linked(path)) throw std::runtime_error("A recording path component is linked.");
        const QFileInfo file(path);
        if (i + 1 != parts.size()) {
            if (file.exists() && !file.isDir()) throw std::runtime_error("A recording parent is not a directory.");
            if (!file.exists() && !QDir().mkdir(path)) throw std::runtime_error("Could not create a recording directory.");
        } else if (file.exists() && !file.isFile()) {
            throw std::runtime_error("The recording database is not a regular file.");
        }
    }
    for (const auto* suffix : {"", "-wal", "-shm", "-journal", ".lock"})
        if (linked(path + QLatin1String(suffix))) throw std::runtime_error("A recording sidecar is linked.");
    return path;
}

class SqlFailure final : public std::runtime_error {
public:
    explicit SqlFailure(const QString& reason, QString code = {})
        : std::runtime_error(reason.toUtf8().constData()), code(std::move(code)) {}
    QString code;
};
// All instances, queries and destruction of this helper stay on the worker thread.
class Sql final {
public:
    explicit Sql(QSqlDatabase& db) : db_(db) {}
    QSqlQuery query(const QString& text, const QVariantList& values = {})
    {
        QSqlQuery result(db_);
        if (!result.prepare(text)) fail(result.lastError());
        for (const auto& value : values) result.addBindValue(value);
        if (!result.exec()) fail(result.lastError());
        return result;
    }
    QVariant scalar(const QString& text, const QVariantList& values = {})
    {
        auto result = query(text, values);
        if (!result.next()) fail(QStringLiteral("A required recording row is missing."));
        return result.value(0);
    }
    void begin() { if (!db_.transaction()) fail(db_.lastError()); }
    void commit() { if (!db_.commit()) fail(db_.lastError()); }
    [[noreturn]] static void fail(const QString& reason) { throw SqlFailure(reason); }
    [[noreturn]] static void fail(const QSqlError& error) { throw SqlFailure(error.text(), error.nativeErrorCode()); }
private:
    QSqlDatabase& db_;
};

// A frozen field's declared width by (session, field), filled as each
// session is inserted: a sample row is checked against it without a query.
using FieldWidths = QHash<QPair<qint64, qint64>, int>;

void insertSession(Sql& sql, const QString& run, const RecordedSession& session, FieldWidths& widths)
{
    sql.query(QStringLiteral("INSERT INTO sessions VALUES(?,?,?,?,?,?,?)"),
        {run, session.key, session.nativeSession, session.admission, session.fingerprint,
            session.utcMs, session.monotonicNs});
    for (const auto& field : session.fields) {
        const auto id = qint64(field.id);
        sql.query(QStringLiteral("INSERT INTO fields(run,session,id,grp,name,enumeration,scalar,width,endpoint,member) "
                                 "VALUES(?,?,?,?,?,?,?,?,?,?)"),
            {run, session.key, id, field.group.isNull() ? QStringLiteral("") : field.group, field.name, int(field.enumeration),
                int(field.scalar), width(field.scalar), qint64(field.endpoint), field.member.isNull() ? QStringLiteral("") : field.member});
        widths.insert({qint64(session.key), id}, width(field.scalar));
        if (field.enumeration) {
            sql.query(QStringLiteral("INSERT INTO enum_metadata VALUES(?,?,?,?)"),
                {run, session.key, id, int(field.labelsComplete)});
            for (int ordinal = 0; ordinal < field.labels.size(); ++ordinal) {
                const auto& label = field.labels[ordinal];
                sql.query(QStringLiteral("INSERT INTO enum_labels VALUES(?,?,?,?,?,?)"),
                    {run, session.key, id, ordinal, label.raw, label.name});
            }
        }
    }
    sql.query(QStringLiteral("INSERT INTO events(run,session,kind,reason) VALUES(?,?,'session',?)"),
        {run, session.key, session.reason});
}
void insertFrame(Sql& sql, const QString& run, const RecordedFrame& frame, const FieldWidths& widths)
{
    sql.query(QStringLiteral("INSERT INTO batches VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)"),
        {run, frame.sequence, frame.session, frame.cycle, frame.portion, frame.startedNs,
            frame.completedNs, frame.utcMs, frame.status, frame.dispatch, frame.endpointStatus,
            frame.codec, frame.valueStatus, int(frame.operation), int(frame.disposition)});
    for (int i = 0; i != frame.count; ++i) {
        const auto& row = frame.rows[i];
        const auto known = widths.constFind({qint64(frame.session), qint64(row.field)});
        if (known == widths.constEnd())
            Sql::fail(QStringLiteral("A sample names a field its session did not declare."));
        const auto declared = *known;
        if ((row.width && row.width != declared) || (!row.width && row.status == 0 && row.valueStatus == 0 && frame.status == 0 &&
            frame.dispatch == 0 && frame.endpointStatus == 0 && frame.codec == 0 && frame.valueStatus == 0))
            Sql::fail(QStringLiteral("The completed value width/status disagrees with its frozen field definition."));
        const QVariant raw = row.width ? QVariant(QByteArray(reinterpret_cast<const char*>(row.raw.data()), row.width))
            : QVariant(QMetaType(QMetaType::QByteArray));
        sql.query(QStringLiteral("INSERT INTO samples VALUES(?,?,?,?,?,?,?,?,?)"),
            {run, frame.sequence, i, frame.session, qint64(row.field), frame.completedNs, row.status, row.valueStatus, raw});
    }
    if (frame.status != 0 || frame.dispatch != 0 || frame.endpointStatus != 0 || frame.codec != 0 ||
        frame.valueStatus != 0 || frame.disposition != FrameDisposition::Applied)
        sql.query(QStringLiteral("INSERT INTO events(run,session,sequence,kind,reason) VALUES(?,?,?,'gap',?)"),
            {run, frame.session, frame.sequence, QStringLiteral("status=%1; dispatch=%2; endpoint=%3; codec=%4; value=%5; disposition=%6")
                .arg(frame.status).arg(frame.dispatch).arg(frame.endpointStatus).arg(frame.codec)
                .arg(frame.valueStatus).arg(int(frame.disposition))});
}
} // namespace

// Qt's own file APIs reach past MAX_PATH because Qt hands Windows an
// extended-length name (\\?\C:\... or \\?\UNC\server\share\...). SQLite opens
// the name it is given, so a plain one fails once the database, or the -wal,
// -shm or -journal name SQLite makes by appending to it, passes 260
// characters. QLockFile creates its file under the extended name but deletes
// it under the plain one, so past MAX_PATH it leaves the lock behind and the
// next recording in that database finds it owned; given the extended name, it
// deletes what it made. The path must be absolute and clean: Windows does not
// normalise a name with this prefix. Always, not only when long: one spelling
// for every recording, as Qt's own, rather than a threshold that the sidecar
// suffixes would make easy to get wrong by a few characters.
QString extendedLengthPath(const QString& path)
{
#ifdef Q_OS_WIN
    const auto native = QDir::toNativeSeparators(QDir::cleanPath(QFileInfo(path).absoluteFilePath()));
    if (native.startsWith(QLatin1String("\\\\")))
        return QStringLiteral("\\\\?\\UNC\\") + native.mid(2);
    return QStringLiteral("\\\\?\\") + native;
#else
    return path;
#endif
}
// SQLite's default Windows VFS takes names up to 1040 bytes (a 1133-character
// path failed with the prefix); its win32-longpath VFS, otherwise the same,
// takes up to 65534 bytes, where Windows itself stops at 32767 characters. A
// VFS is chosen by a URI, so the extended name is percent-encoded into one:
// '#', '%' or '&' in a folder name stays part of the path.
void nameRecordingDatabase(QSqlDatabase& db, const QString& path, const QString& options)
{
#ifdef Q_OS_WIN
    db.setDatabaseName(QStringLiteral("file:") + QString::fromLatin1(QUrl::toPercentEncoding(extendedLengthPath(path))) +
        QStringLiteral("?vfs=win32-longpath"));
    db.setConnectOptions(options.isEmpty() ? QStringLiteral("QSQLITE_OPEN_URI") : options + QStringLiteral(";QSQLITE_OPEN_URI"));
#else
    db.setDatabaseName(path);
    db.setConnectOptions(options);
#endif
}

struct RecordingStore::Shared {
    QMutex mutex;
    QWaitCondition wake;
    std::deque<Item> queue;
    std::optional<RecordedFrame> reserve;
    RecordingLimits limits;
    Progress progress;
    bool stop = false, destroying = false, notified = false, readyPending = false, finishedPending = false;
    QString stopReason;
};

RecordingStore::RecordingStore(QObject* parent) : QObject(parent), state_(std::make_shared<Shared>()) {}
RecordingStore::~RecordingStore()
{
    {
        QMutexLocker lock(&state_->mutex);
        state_->destroying = true;
        state_->stop = true;
        state_->stopReason = QStringLiteral("owner destroyed before explicit stop");
        state_->wake.wakeOne();
    }
    if (thread_) { thread_->wait(); delete thread_; }
}
RecordingStore::Progress RecordingStore::progress() const
{
    QMutexLocker lock(&state_->mutex);
    return state_->progress;
}
bool RecordingStore::hasCapacity() const
{
    QMutexLocker lock(&state_->mutex);
    return state_->progress.state == State::Recording &&
        state_->queue.size() < size_t(state_->limits.queuedItems) &&
        state_->progress.queuedBytes <= state_->limits.queuedBytes - qint64(sizeof(Item));
}
bool RecordingStore::start(RecordingContext context, RecordingLimits limits)
{
    Q_ASSERT(QThread::currentThread() == thread());
    if (thread_ && thread_->isRunning()) return false;
    if (thread_) { thread_->wait(); delete thread_; thread_ = nullptr; }
    auto next = std::make_shared<Shared>();
    next->limits = limits;
    const auto uuid = QUuid::fromString(context.runId);
    const auto confidence = context.sourceConfidence;
    if (uuid.isNull() || context.sourceId.isEmpty() || context.sourceId.size() > 256 ||
        context.projectRoot.size() > 32768 || context.relativeDatabase.size() > 512 ||
        (confidence != u"device" && confidence != u"connection-local") ||
        context.startedUtcMs < 0 || context.monotonicOriginNs < 0 || !valid(context.initialSession) ||
        limits.queuedItems < 1 || limits.queuedItems > 4096 ||
        limits.queuedBytes < qint64(sizeof(Item)) || limits.queuedBytes > 64 * 1024 * 1024) {
        next->progress.state = State::Failed;
        next->progress.error = QStringLiteral("Invalid or excessive recording context/limits.");
        state_ = next;
        Q_EMIT changed();
        return false;
    }
    context.runId = uuid.toString(QUuid::WithoutBraces);
    context.projectRoot = owned(context.projectRoot);
    context.relativeDatabase = owned(context.relativeDatabase);
    context.sourceId = owned(context.sourceId);
    context.sourceConfidence = owned(context.sourceConfidence);
    freeze(context.initialSession);
    state_ = next;
    next->progress.state = State::Starting;
    thread_ = QThread::create([this, next, context = std::move(context)]() mutable { worker(next, std::move(context)); });
    thread_->start();
    Q_EMIT changed();
    return true;
}
bool RecordingStore::reset()
{
    Q_ASSERT(QThread::currentThread() == thread());
    const auto state = progress().state;
    if ((thread_ && thread_->isRunning()) ||
        (state != State::Idle && state != State::Finished && state != State::Failed)) return false;
    if (thread_) { thread_->wait(); delete thread_; thread_ = nullptr; }
    // A notification still queued for the old run finds another state_ and stops.
    state_ = std::make_shared<Shared>();
    Q_EMIT changed();
    return true;
}
bool RecordingStore::beginSession(RecordedSession session)
{
    Q_ASSERT(QThread::currentThread() == thread());
    if (!valid(session)) return false;
    freeze(session);
    const qint64 bytes = cost(session);
    {
        QMutexLocker lock(&state_->mutex);
        if (state_->progress.state != State::Recording ||
            state_->queue.size() >= size_t(state_->limits.queuedItems) ||
            bytes > state_->limits.queuedBytes - state_->progress.queuedBytes) return false;
        state_->queue.emplace_back(std::move(session));
        state_->progress.queuedBytes += bytes;
        state_->progress.queuedItems = qsizetype(state_->queue.size());
        state_->wake.wakeOne();
    }
    return true;
}
RecordingStore::Submission RecordingStore::submit(RecordedFrame frame)
{
    Q_ASSERT(QThread::currentThread() == thread());
    if (!valid(frame)) return Submission::Refused;
    Submission result = Submission::Queued;
    {
        QMutexLocker lock(&state_->mutex);
        auto& progress = state_->progress;
        if (progress.state != State::Recording || frame.sequence <= progress.lastAccepted ||
            progress.accepted == std::numeric_limits<qint64>::max()) return Submission::Refused;
        ++progress.accepted;
        progress.lastAccepted = frame.sequence;
        if (state_->queue.size() >= size_t(state_->limits.queuedItems) ||
            qint64(sizeof(Item)) > state_->limits.queuedBytes - progress.queuedBytes) {
            state_->reserve = std::move(frame);
            progress.state = State::Draining;
            progress.error = QStringLiteral("Recording capacity reached; terminal frame %1 retained. Stop polling.")
                .arg(progress.lastAccepted);
            state_->stopReason = QStringLiteral("backpressure; retained sequence=%1").arg(progress.lastAccepted);
            state_->stop = true;
            result = Submission::RetainedAtCapacity;
        } else {
            state_->queue.emplace_back(std::move(frame));
            progress.queuedBytes += sizeof(Item);
            progress.queuedItems = qsizetype(state_->queue.size());
        }
        state_->wake.wakeOne();
    }
    notify(state_);
    return result;
}
bool RecordingStore::stop(QString reason)
{
    Q_ASSERT(QThread::currentThread() == thread());
    if (reason.isEmpty() || reason.size() > 1024) return false;
    reason = owned(reason);
    {
        QMutexLocker lock(&state_->mutex);
        if (state_->progress.state == State::Draining) return true;
        if (state_->progress.state != State::Recording && state_->progress.state != State::Starting) return false;
        state_->stop = true;
        state_->stopReason = std::move(reason);
        state_->progress.state = State::Draining;
        state_->wake.wakeOne();
    }
    notify(state_);
    return true;
}
void RecordingStore::notify(const std::shared_ptr<Shared>& state)
{
    QMutexLocker lock(&state->mutex);
    if (state->notified || state->destroying) return;
    state->notified = true;
    QMetaObject::invokeMethod(this, [this, state] { deliver(state); }, Qt::QueuedConnection);
}
void RecordingStore::deliver(const std::shared_ptr<Shared>& state)
{
    if (state_ != state) return;
    bool readyPending, finishedPending;
    {
        QMutexLocker lock(&state->mutex);
        state->notified = false;
        readyPending = std::exchange(state->readyPending, false);
        finishedPending = std::exchange(state->finishedPending, false);
    }
    QPointer<RecordingStore> alive(this);
    Q_EMIT changed();
    if (!alive || state_ != state) return;
    if (readyPending && progress().state == State::Recording) Q_EMIT ready();
    if (!alive || state_ != state) return;
    if (finishedPending) Q_EMIT finished();
}

void RecordingStore::worker(const std::shared_ptr<Shared>& state, RecordingContext context)
{
    const auto connectionName = QStringLiteral("telemetry-recording-%1").arg(QUuid::createUuid().toString());
    qint64 transactionFrames = 0, transactionFirst = 0, transactionLast = 0;
    QString failure, nativeErrorCode, path;
    {
        QSqlDatabase db;
        std::unique_ptr<QLockFile> owner;
        try {
            path = checkedDatabase(context);
            owner = std::make_unique<QLockFile>(extendedLengthPath(path) + QStringLiteral(".lock"));
            owner->setStaleLockTime(0);
            if (!owner->tryLock(0)) Sql::fail(QStringLiteral("Another writer owns %1.").arg(path));
            // Revalidate after acquiring ownership, before SQLite creates sidecars.
            if (checkedDatabase(context) != path) Sql::fail(QStringLiteral("The recording path changed."));
            db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
            nameRecordingDatabase(db, path, QStringLiteral("QSQLITE_BUSY_TIMEOUT=1000"));
            if (!db.open()) Sql::fail(db.lastError());
            Sql sql(db);
            const auto version = sql.scalar(QStringLiteral("PRAGMA user_version")).toInt();
            if (version == 0 && sql.scalar(QStringLiteral("PRAGMA application_id")).toInt() == 0) {
                if (sql.scalar(QStringLiteral("SELECT count(*) FROM sqlite_master WHERE name NOT GLOB 'sqlite_*'")).toInt())
                    Sql::fail(QStringLiteral("Refusing an unrelated database without a recording version."));
            } else if (version < 1 || version > 5 || sql.scalar(QStringLiteral("PRAGMA application_id")).toInt() != applicationId) {
                Sql::fail(QStringLiteral("Unsupported recording database format."));
            }
            // Validate ownership before this persistent pragma can modify an
            // existing file. An unrelated SQLite database must stay untouched.
            if (sql.scalar(QStringLiteral("PRAGMA journal_mode=WAL")).toString().toLower() != u"wal")
                Sql::fail(QStringLiteral("SQLite did not enable WAL recording."));
            sql.query(QStringLiteral("PRAGMA synchronous=FULL"));
            sql.query(QStringLiteral("PRAGMA foreign_keys=ON"));
            if (version == 0) {
                sql.begin();
                for (const auto* statement : {
                    "CREATE TABLE runs(id TEXT PRIMARY KEY,source TEXT NOT NULL,confidence TEXT NOT NULL,utc INTEGER NOT NULL,origin_ns INTEGER NOT NULL,state TEXT NOT NULL,reason TEXT)",
                    "CREATE TABLE sessions(run TEXT NOT NULL,key INTEGER NOT NULL,native TEXT NOT NULL,admission TEXT NOT NULL,fingerprint BLOB NOT NULL,utc INTEGER NOT NULL,mono_ns INTEGER NOT NULL,PRIMARY KEY(run,key),FOREIGN KEY(run) REFERENCES runs(id))",
                    "CREATE TABLE fields(run TEXT NOT NULL,session INTEGER NOT NULL,id INTEGER NOT NULL,grp TEXT NOT NULL,name TEXT NOT NULL,enumeration INTEGER NOT NULL,scalar INTEGER NOT NULL,width INTEGER NOT NULL CHECK(width IN(1,2,4,8)),PRIMARY KEY(run,session,id),FOREIGN KEY(run,session) REFERENCES sessions(run,key))",
                    "CREATE TABLE batches(run TEXT NOT NULL,sequence INTEGER NOT NULL,session INTEGER NOT NULL,cycle INTEGER NOT NULL,portion INTEGER NOT NULL,start_ns INTEGER NOT NULL,end_ns INTEGER NOT NULL,utc INTEGER NOT NULL,status INTEGER NOT NULL,dispatch INTEGER NOT NULL,endpoint_status INTEGER NOT NULL,codec INTEGER NOT NULL,value_status INTEGER NOT NULL,operation INTEGER NOT NULL,disposition INTEGER NOT NULL,PRIMARY KEY(run,sequence),FOREIGN KEY(run,session) REFERENCES sessions(run,key))",
                    "CREATE TABLE samples(run TEXT NOT NULL,sequence INTEGER NOT NULL,ordinal INTEGER NOT NULL,session INTEGER NOT NULL,field INTEGER NOT NULL,mono_ns INTEGER NOT NULL,status INTEGER NOT NULL,value_status INTEGER NOT NULL,raw BLOB CHECK(raw IS NULL OR length(raw) IN(1,2,4,8)),PRIMARY KEY(run,sequence,ordinal),FOREIGN KEY(run,sequence) REFERENCES batches(run,sequence),FOREIGN KEY(run,session,field) REFERENCES fields(run,session,id))",
                    "CREATE INDEX sample_time ON samples(run,session,field,mono_ns,sequence)",
                    "CREATE TABLE events(id INTEGER PRIMARY KEY,run TEXT NOT NULL,session INTEGER,sequence INTEGER,kind TEXT NOT NULL,reason TEXT NOT NULL,FOREIGN KEY(run) REFERENCES runs(id))"})
                    sql.query(QLatin1String(statement));
                sql.query(QStringLiteral("PRAGMA application_id=%1").arg(applicationId));
                sql.query(QStringLiteral("PRAGMA user_version=1"));
                sql.commit();
            }
            if (version < 2) {
                // Add immutable presentation facts, leaving all recorded raw
                // samples untouched. Old v1 sessions have no dictionary.
                sql.begin();
                sql.query(QStringLiteral("CREATE TABLE enum_metadata(run TEXT NOT NULL,session INTEGER NOT NULL,field INTEGER NOT NULL,complete INTEGER NOT NULL CHECK(complete IN(0,1)),PRIMARY KEY(run,session,field),FOREIGN KEY(run,session,field) REFERENCES fields(run,session,id))"));
                sql.query(QStringLiteral("CREATE TABLE enum_labels(run TEXT NOT NULL,session INTEGER NOT NULL,field INTEGER NOT NULL,ordinal INTEGER NOT NULL CHECK(ordinal>=0 AND ordinal<256),raw BLOB NOT NULL CHECK(length(raw) IN(1,2,4,8)),name TEXT NOT NULL,PRIMARY KEY(run,session,field,ordinal),UNIQUE(run,session,field,raw),FOREIGN KEY(run,session,field) REFERENCES enum_metadata(run,session,field))"));
                sql.query(QStringLiteral("PRAGMA user_version=2"));
                sql.commit();
            }
            // Version 3 only added the indexes below (some development builds
            // wrote it); version 4 names each series' endpoint and member, so a
            // value inside a struct or array Field is a series of its own. Old
            // rows are whole Fields: their endpoint is their id.
            if (version < 4) {
                sql.begin();
                QStringList columns;
                auto info = sql.query(QStringLiteral("PRAGMA table_info(fields)"));
                while (info.next()) columns.push_back(info.value(1).toString());
                if (columns.join(u',') != u"run,session,id,grp,name,enumeration,scalar,width")
                    Sql::fail(QStringLiteral("The recording's fields table is not version 1's."));
                sql.query(QStringLiteral("ALTER TABLE fields ADD COLUMN endpoint INTEGER NOT NULL DEFAULT 0"));
                sql.query(QStringLiteral("ALTER TABLE fields ADD COLUMN member TEXT NOT NULL DEFAULT ''"));
                sql.query(QStringLiteral("UPDATE fields SET endpoint=id"));
                sql.query(QStringLiteral("PRAGMA user_version=4"));
                sql.commit();
            }
            // Version 5 may hold operation 3, a Field of a Batch (WL-6). The
            // tables are version 4's; a Client that knows only FieldRead and
            // ReadMany refuses the file by its version instead of failing on
            // a row.
            if (version < 5) {
                sql.begin();
                sql.query(QStringLiteral("PRAGMA user_version=5"));
                sql.commit();
            }
            // Indexes, made on every open and never a new version: a Client
            // of any version still reads the file. The gap events a plot
            // marks, found without a scan of every event, and a session's
            // batches in time order.
            sql.begin();
            sql.query(QStringLiteral("CREATE INDEX IF NOT EXISTS events_gap ON events(run,sequence) WHERE kind='gap'"));
            sql.query(QStringLiteral("CREATE INDEX IF NOT EXISTS batch_end ON batches(run,session,end_ns)"));
            sql.commit();
            sql.begin();
            sql.query(QStringLiteral("UPDATE runs SET state='unclean',reason='previous writer did not stop cleanly' WHERE state='open'"));
            sql.query(QStringLiteral("INSERT INTO runs VALUES(?,?,?,?,?,'open',NULL)"),
                {context.runId, context.sourceId, context.sourceConfidence, context.startedUtcMs, context.monotonicOriginNs});
            FieldWidths widths;
            insertSession(sql, context.runId, context.initialSession, widths);
            sql.commit();
            {
                QMutexLocker lock(&state->mutex);
                state->progress.databasePath = path;
                if (!state->stop) { state->progress.state = State::Recording; state->readyPending = true; }
            }
            notify(state);
            bool transaction = false;
            auto commit = [&] {
                if (!transaction) return;
                sql.commit();
                transaction = false;
                {
                    QMutexLocker lock(&state->mutex);
                    state->progress.committed += transactionFrames;
                    if (transactionFrames) state->progress.lastCommitted = transactionLast;
                }
                transactionFrames = transactionFirst = transactionLast = 0;
                notify(state);
            };
            for (;;) {
                std::optional<Item> next;
                {
                    QMutexLocker lock(&state->mutex);
                    if (!state->queue.empty()) {
                        const auto bytes = cost(state->queue.front());
                        next.emplace(std::move(state->queue.front()));
                        state->queue.pop_front();
                        state->progress.queuedBytes -= bytes;
                        state->progress.queuedItems = qsizetype(state->queue.size());
                    } else if (state->reserve) {
                        next.emplace(std::move(*state->reserve));
                        state->reserve.reset();
                    } else if (state->stop) {
                        break;
                    } else if (!transaction) {
                        state->wake.wait(&state->mutex);
                        continue;
                    }
                }
                if (!next) { commit(); continue; }
                if (!transaction) { sql.begin(); transaction = true; }
                if (const auto* session = std::get_if<RecordedSession>(&*next)) {
                    insertSession(sql, context.runId, *session, widths);
                    // Metadata-only producers cannot keep an unbounded SQL
                    // transaction open while never adding a sample frame.
                    commit();
                } else {
                    const auto& frame = std::get<RecordedFrame>(*next);
                    if (!transactionFrames) transactionFirst = frame.sequence;
                    transactionLast = frame.sequence;
                    insertFrame(sql, context.runId, frame, widths);
                    ++transactionFrames;
                }
                if (transactionFrames >= 64) commit();
            }
            commit();
            QString reason;
            bool capacityFailure;
            {
                QMutexLocker lock(&state->mutex);
                reason = state->stopReason;
                capacityFailure = !state->progress.error.isEmpty();
            }
            sql.begin();
            sql.query(QStringLiteral("INSERT INTO events(run,kind,reason) VALUES(?,'stop',?)"), {context.runId, reason});
            sql.query(QStringLiteral("UPDATE runs SET state=?,reason=? WHERE id=?"),
                {capacityFailure ? QStringLiteral("backpressure") : QStringLiteral("closed"), reason, context.runId});
            sql.commit();
            // Commit is the durability acknowledgement. A concurrent reader may keep
            // WAL pages alive; checkpoint progress is not a stronger durability claim.
            sql.query(QStringLiteral("PRAGMA wal_checkpoint(PASSIVE)"));
            db.close();
        } catch (const SqlFailure& error) {
            failure = QString::fromUtf8(error.what()).left(8192);
            nativeErrorCode = error.code.left(128);
            if (db.isOpen()) db.rollback();
        } catch (const std::exception& error) {
            failure = QString::fromUtf8(error.what()).left(8192);
            if (db.isOpen()) db.rollback();
        }
        db.close();
        db = {};
        // Release the process writer lock only after all SQL handles have gone.
        if (QSqlDatabase::contains(connectionName)) QSqlDatabase::removeDatabase(connectionName);
        owner.reset();
    }
    {
        QMutexLocker lock(&state->mutex);
        auto& progress = state->progress;
        if (!failure.isEmpty()) {
            progress.error = QStringLiteral("Recording %1 failed: %2").arg(path.isEmpty() ? context.relativeDatabase : path, failure);
            progress.sqlErrorCode = nativeErrorCode;
            if (progress.accepted != progress.committed) {
                progress.failedFrom = transactionFirst;
                if (!progress.failedFrom) {
                    for (const auto& item : state->queue)
                        if (const auto* frame = std::get_if<RecordedFrame>(&item)) { progress.failedFrom = frame->sequence; break; }
                    if (!progress.failedFrom && state->reserve) progress.failedFrom = state->reserve->sequence;
                }
                progress.failedThrough = progress.lastAccepted;
            }
        }
        progress.state = progress.error.isEmpty() ? State::Finished : State::Failed;
        state->queue.clear(); state->reserve.reset();
        progress.queuedBytes = 0; progress.queuedItems = 0;
        state->finishedPending = true;
    }
    notify(state);
}
} // namespace telemetry_client
