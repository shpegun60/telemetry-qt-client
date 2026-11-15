// Client-only bounded read path; no transport/provider references. MIT.
#include "RecordingHistory.hpp"
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QPointer>
#include <QtCore/QSet>
#include <QtCore/QThread>
#include <QtCore/QUuid>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <tuple>

namespace telemetry_client {
namespace {
constexpr int applicationId = 0x544c5231;
constexpr int pageRows = 256;
struct ReadFailure : std::runtime_error {
    explicit ReadFailure(const QString& text, QString native = {})
        : std::runtime_error(text.toUtf8().constData()), code(std::move(native)) {}
    QString code;
};
[[noreturn]] void fail(const QString& text) { throw ReadFailure(text); }
[[noreturn]] void fail(const QSqlError& error) { throw ReadFailure(error.text(), error.nativeErrorCode()); }
QSqlQuery sql(QSqlDatabase& db, const QString& text, const QVariantList& values = {})
{
    QSqlQuery query(db);
    query.setForwardOnly(true);
    if (!query.prepare(text)) fail(query.lastError());
    for (const auto& value : values) query.addBindValue(value);
    if (!query.exec()) fail(query.lastError());
    return query;
}
QVariant scalar(QSqlDatabase& db, const QString& text, const QVariantList& values = {})
{
    auto query = sql(db, text, values);
    if (!query.next()) fail(QStringLiteral("A required history row is missing."));
    return query.value(0);
}
bool linked(QString path)
{
    path = QFileInfo(path).absoluteFilePath();
    for (;;) {
        const QFileInfo file(path);
        if (file.isSymbolicLink() || file.isJunction() || file.isShortcut() || file.isAlias()) return true;
        const auto parent = file.absolutePath();
        if (parent == path) return false;
        path = parent;
    }
}
bool token(const QString& text)
{
    if (text.isEmpty() || text.size() > 80) return false;
    for (auto c : text)
        if (!(c >= u'a' && c <= u'z') && !(c >= u'A' && c <= u'Z') &&
            !(c >= u'0' && c <= u'9') && c != u'_' && c != u'-') return false;
    return true;
}
QString checkedPath(const HistoryRequest& request)
{
    const QFileInfo root(request.projectRoot);
#ifdef Q_OS_WIN
    constexpr auto pathCase = Qt::CaseInsensitive;
#else
    constexpr auto pathCase = Qt::CaseSensitive;
#endif
    if (!root.isDir() || linked(request.projectRoot) || root.canonicalFilePath().compare(request.projectRoot, pathCase) != 0)
        fail(QStringLiteral("The checked project root is unavailable or linked."));
    const auto parts = request.relativeDatabase.split(u'/', Qt::KeepEmptyParts);
    if (parts.size() != 4 || parts[0] != u"devices" || !token(parts[1]) || parts[2] != u"recordings" ||
        !parts[3].endsWith(u".sqlite") || !token(parts[3].chopped(7)))
        fail(QStringLiteral("Expected an existing devices/<source>/recordings/<name>.sqlite in this project."));
    const auto path = QDir(request.projectRoot).filePath(request.relativeDatabase);
    if (!QFileInfo(path).isFile() || linked(path)) fail(QStringLiteral("The history database is missing, linked or not a file."));
    for (const auto* suffix : {"-wal", "-shm", "-journal"})
        if (linked(path + QLatin1String(suffix))) fail(QStringLiteral("A SQLite history sidecar is linked."));
    return path;
}
int schema(QSqlDatabase& db)
{
    const int version = scalar(db, QStringLiteral("PRAGMA user_version")).toInt();
    if (scalar(db, QStringLiteral("PRAGMA application_id")).toInt() != applicationId ||
        version < 1 || version > 5)
        fail(QStringLiteral("Unsupported history database application/version."));
    const std::pair<const char*, const char*> tables[] = {
        {"runs", "id,source,confidence,utc,origin_ns,state,reason"},
        {"sessions", "run,key,native,admission,fingerprint,utc,mono_ns"},
        {"fields", version >= 4 ? "run,session,id,grp,name,enumeration,scalar,width,endpoint,member"
                                : "run,session,id,grp,name,enumeration,scalar,width"},
        {"batches", "run,sequence,session,cycle,portion,start_ns,end_ns,utc,status,dispatch,endpoint_status,codec,value_status,operation,disposition"},
        {"samples", "run,sequence,ordinal,session,field,mono_ns,status,value_status,raw"},
        {"events", "id,run,session,sequence,kind,reason"}};
    for (const auto& [table, expected] : tables) {
        if (scalar(db, QStringLiteral("SELECT count(*) FROM sqlite_master WHERE type='table' AND name=?"), {QLatin1String(table)}).toInt() != 1)
            fail(QStringLiteral("The recording schema is incomplete."));
        QStringList columns;
        auto info = sql(db, QStringLiteral("PRAGMA table_info(%1)").arg(QLatin1String(table)));
        while (info.next()) columns.push_back(info.value(1).toString());
        if (columns.join(u',') != QLatin1String(expected)) fail(QStringLiteral("The recording schema columns do not match version 1."));
    }
    if (version >= 2) {
        for (const auto& [table, expected] : std::array{
                 std::pair{"enum_metadata", "run,session,field,complete"},
                 std::pair{"enum_labels", "run,session,field,ordinal,raw,name"}}) {
            if (scalar(db, QStringLiteral("SELECT count(*) FROM sqlite_master WHERE type='table' AND name=?"), {QLatin1String(table)}).toInt() != 1)
                fail(QStringLiteral("The recording enum metadata schema is incomplete."));
            QStringList columns;
            auto info = sql(db, QStringLiteral("PRAGMA table_info(%1)").arg(QLatin1String(table)));
            while (info.next()) columns.push_back(info.value(1).toString());
            if (columns.join(u',') != QLatin1String(expected))
                fail(QStringLiteral("The recording enum metadata columns do not match version 2."));
        }
    }
    return version;
}
int width(RecordedScalar value)
{
    switch (value) {
    case RecordedScalar::Boolean: case RecordedScalar::U8: case RecordedScalar::S8: return 1;
    case RecordedScalar::U16: case RecordedScalar::S16: return 2;
    case RecordedScalar::U32: case RecordedScalar::S32: case RecordedScalar::F32: return 4;
    case RecordedScalar::U64: case RecordedScalar::S64: case RecordedScalar::F64: return 8;
    }
    return 0;
}
// Before version 4 every series is a whole Field: its endpoint is its id.
QString seriesSql(int version)
{
    return QStringLiteral(
        "SELECT f.run,f.session,f.id,r.source,r.confidence,s.native,s.admission,s.fingerprint,f.grp,f.name,f.enumeration,f.scalar,f.width,r.origin_ns,"
        "(SELECT min(v.mono_ns) FROM samples v WHERE v.run=f.run AND v.session=f.session AND v.field=f.id),"
        "(SELECT max(v.mono_ns) FROM samples v WHERE v.run=f.run AND v.session=f.session AND v.field=f.id),%1 "
        "FROM fields f JOIN sessions s ON s.run=f.run AND s.key=f.session JOIN runs r ON r.id=f.run ")
        .arg(version >= 4 ? QStringLiteral("f.endpoint,f.member AS mbr") : QStringLiteral("f.id,'' AS mbr"));
}
HistorySeries series(QSqlQuery& query, int version)
{
    HistorySeries result;
    result.runId = query.value(0).toString(); result.session = query.value(1).toLongLong();
    bool validField = false, validEndpoint = false;
    const auto field = query.value(2).toLongLong(&validField);
    const auto endpoint = query.value(16).toLongLong(&validEndpoint);
    result.member = query.value(17).toString();
    // A whole Field is its endpoint; a value inside one (version 4) is keyed
    // above 2^32 with its endpoint in the low word, and names its member.
    const bool identity = validField && validEndpoint && field >= 0 && field < (qint64{1} << 51) &&
        endpoint >= 0 && endpoint <= qint64(std::numeric_limits<quint32>::max()) &&
        (result.member.isEmpty() ? field == endpoint && field <= qint64(std::numeric_limits<quint32>::max())
                                 : version >= 4 && field > qint64(std::numeric_limits<quint32>::max()) &&
                                       quint32(field) == quint32(endpoint) && result.member.size() <= 1024);
    if (!identity || result.session <= 0 || QUuid::fromString(result.runId).isNull())
        fail(QStringLiteral("Invalid recording series identity."));
    result.field = field;
    result.endpoint = quint32(endpoint);
    result.sourceId = query.value(3).toString(); result.sourceConfidence = query.value(4).toString();
    result.nativeSession = query.value(5).toString(); result.admission = query.value(6).toString();
    result.fingerprint = query.value(7).toByteArray(); result.group = query.value(8).toString(); result.name = query.value(9).toString();
    const int enumeration = query.value(10).toInt(), scalarCode = query.value(11).toInt();
    if (scalarCode < int(RecordedScalar::Boolean) || scalarCode > int(RecordedScalar::F64))
        fail(QStringLiteral("Unknown recording scalar code."));
    result.enumeration = enumeration == 1; result.scalar = RecordedScalar(scalarCode); result.width = query.value(12).toInt();
    result.runMonotonicOriginNs = query.value(13).toLongLong();
    result.hasSamples = !query.value(14).isNull();
    if (result.hasSamples) { result.firstSampleNs = query.value(14).toLongLong(); result.lastSampleNs = query.value(15).toLongLong(); }
    if (result.sourceId.isEmpty() || result.sourceId.size() > 256 ||
        (result.sourceConfidence != u"device" && result.sourceConfidence != u"connection-local") ||
        result.nativeSession.isEmpty() || result.nativeSession.size() > 128 || result.admission.isEmpty() || result.admission.size() > 128 ||
        result.fingerprint.isEmpty() || result.fingerprint.size() > 64 || result.group.size() > 256 ||
        result.name.isEmpty() || result.name.size() > 256 || (enumeration != 0 && enumeration != 1) ||
        result.runMonotonicOriginNs < 0 ||
        (result.hasSamples && (result.firstSampleNs < 0 || result.lastSampleNs < result.firstSampleNs)) ||
        !width(result.scalar) || width(result.scalar) != result.width ||
        (result.enumeration && (result.scalar == RecordedScalar::Boolean || result.scalar == RecordedScalar::F32 || result.scalar == RecordedScalar::F64)))
        fail(QStringLiteral("Invalid recording field metadata."));
    return result;
}
HistorySeries series(QSqlDatabase& db, const HistoryRequest& request, int version)
{
    auto query = sql(db, seriesSql(version) + QStringLiteral("WHERE f.run=? AND f.session=? AND f.id=?"),
        {request.runId, request.session, request.field});
    if (!query.next()) fail(QStringLiteral("The requested run/session/field does not exist."));
    auto result = series(query, version);
    if (query.next()) fail(QStringLiteral("The recording field identity is ambiguous."));
    return result;
}
void enumLabels(QSqlDatabase& db, HistorySeries& definition, int version)
{
    if (version < 2 || !definition.enumeration) return;
    const QVariantList identity{definition.runId, definition.session, definition.field};
    auto metadata = sql(db, QStringLiteral("SELECT complete,typeof(complete) FROM enum_metadata WHERE run=? AND session=? AND field=?"), identity);
    // A v1 database may have been upgraded for a later recording; its old
    // sessions deliberately remain numeric-only.
    if (!metadata.next()) return;
    const auto complete = metadata.value(0).toLongLong();
    if (metadata.value(1).toString() != u"integer" || (complete != 0 && complete != 1) || metadata.next())
        fail(QStringLiteral("Invalid frozen enum metadata."));
    definition.labelsComplete = complete == 1;
    auto labels = sql(db, QStringLiteral("SELECT ordinal,substr(raw,1,9),substr(name,1,257),typeof(raw),typeof(name),typeof(ordinal) FROM enum_labels WHERE run=? AND session=? AND field=? ORDER BY ordinal LIMIT 257"), identity);
    QSet<QByteArray> seen;
    while (labels.next()) {
        const auto raw = labels.value(1).toByteArray();
        const auto name = labels.value(2).toString();
        if (definition.labels.size() == 256 || labels.value(0).toLongLong() != definition.labels.size() ||
            raw.size() != definition.width || name.isEmpty() || name.size() > 256 || seen.contains(raw) ||
            labels.value(3).toString() != u"blob" || labels.value(4).toString() != u"text" || labels.value(5).toString() != u"integer")
            fail(QStringLiteral("Invalid or excessive frozen enum labels."));
        seen.insert(raw);
        definition.labels.push_back({raw, name});
    }
}
std::optional<double> plottable(RecordedScalar scalarCode, const QByteArray& raw)
{
    quint64 bits = 0;
    for (int i = 0; i < raw.size(); ++i) bits |= quint64(quint8(raw[i])) << (i * 8);
    if (scalarCode == RecordedScalar::Boolean) return bits <= 1 ? std::optional<double>(double(bits)) : std::nullopt;
    if (scalarCode == RecordedScalar::F32) {
        static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
        const quint32 narrow = quint32(bits); float value;
        std::memcpy(&value, &narrow, sizeof(value));
        return std::isfinite(value) ? std::optional<double>(double(value)) : std::nullopt;
    }
    if (scalarCode == RecordedScalar::F64) {
        static_assert(sizeof(double) == 8 && std::numeric_limits<double>::is_iec559);
        double value; std::memcpy(&value, &bits, sizeof(value));
        return std::isfinite(value) ? std::optional<double>(value) : std::nullopt;
    }
    constexpr quint64 maximumExactInteger = (quint64(1) << 53) - 1;
    const bool isSigned = scalarCode == RecordedScalar::S8 || scalarCode == RecordedScalar::S16 ||
        scalarCode == RecordedScalar::S32 || scalarCode == RecordedScalar::S64;
    if (isSigned && (bits & (quint64(1) << (raw.size() * 8 - 1)))) {
        const quint64 mask = raw.size() == 8 ? std::numeric_limits<quint64>::max() : (quint64(1) << (raw.size() * 8)) - 1;
        const quint64 magnitude = ((~bits) & mask) + 1;
        return magnitude <= maximumExactInteger ? std::optional<double>(-double(magnitude)) : std::nullopt;
    }
    return bits <= maximumExactInteger ? std::optional<double>(double(bits)) : std::nullopt;
}
auto key(const HistoryKey& value) { return std::tuple(value.monotonicNs, value.sequence, value.ordinal); }
HistoryPoint point(QSqlQuery& row, const HistorySeries& definition)
{
    HistoryPoint result;
    result.key = {row.value(0).toLongLong(), row.value(1).toLongLong(), row.value(2).toInt(), true};
    result.itemStatus = row.value(3).toInt(); result.itemValueStatus = row.value(15).toInt(); result.raw = row.value(4).toByteArray();
    result.status = row.value(5).toInt(); result.dispatch = row.value(6).toInt(); result.endpointStatus = row.value(7).toInt();
    result.codec = row.value(8).toInt(); result.valueStatus = row.value(9).toInt();
    const int operation = row.value(10).toInt(), disposition = row.value(11).toInt();
    if (operation < 1 || operation > 3 || disposition < 1 || disposition > 3)
        fail(QStringLiteral("Unknown history operation/disposition."));
    result.operation = RecordedOperation(operation); result.disposition = FrameDisposition(disposition);
    result.utcMs = row.value(12).toLongLong(); result.startedNs = row.value(13).toLongLong();
    const bool event = row.value(14).toBool();
    if (result.key.monotonicNs < 0 || result.key.sequence <= 0 || result.key.ordinal < -1 || result.key.ordinal > 31 ||
        result.startedNs < 0 || result.startedNs > result.key.monotonicNs || result.utcMs < 0 ||
        (result.operation != RecordedOperation::FieldRead && result.operation != RecordedOperation::ReadMany &&
            result.operation != RecordedOperation::Batch) ||
        (result.disposition != FrameDisposition::Applied && result.disposition != FrameDisposition::Failed && result.disposition != FrameDisposition::Drained) ||
        (row.value(16).toString() != u"null" && row.value(16).toString() != u"blob") ||
        (event && !result.raw.isEmpty()) || (!result.raw.isEmpty() && result.raw.size() != definition.width))
        fail(QStringLiteral("A history row has invalid type, width, order or disposition."));
    if (event) result.gap = HistoryPoint::Gap::Event;
    else if (result.status || result.dispatch || result.endpointStatus || result.codec || result.valueStatus || result.itemStatus || result.itemValueStatus || result.raw.isEmpty())
        result.gap = HistoryPoint::Gap::Status;
    else if (result.disposition != FrameDisposition::Applied) result.gap = HistoryPoint::Gap::Drained;
    else {
        result.plot = plottable(definition.scalar, result.raw);
        if (!result.plot) result.gap = HistoryPoint::Gap::NonPlottable;
    }
    return result;
}
QString rowsSql(bool events)
{
    const auto rows = QStringLiteral(
        "SELECT s.mono_ns AS t,b.sequence AS seq,s.ordinal AS ord,s.status AS item,s.raw AS raw,b.status AS status,"
        "b.dispatch AS dispatch,b.endpoint_status AS endpoint,b.codec AS codec,b.value_status AS value_status,"
        "b.operation AS operation,b.disposition AS disposition,b.utc AS utc,b.start_ns AS started,0 AS event,s.value_status AS item_value_status,typeof(s.raw) AS raw_type "
        "FROM samples s JOIN batches b ON b.run=s.run AND b.sequence=s.sequence "
        "WHERE s.run=? AND s.session=? AND s.field=?");
    if (!events) return rows;
    return rows + QStringLiteral(
        " UNION ALL SELECT b.end_ns,b.sequence,-1,0,NULL,b.status,b.dispatch,b.endpoint_status,b.codec,b.value_status,"
        "b.operation,b.disposition,b.utc,b.start_ns,1,0,'null' FROM batches b WHERE b.run=? AND b.session=? "
        "AND EXISTS(SELECT 1 FROM events e WHERE e.run=b.run AND e.sequence=b.sequence AND e.kind='gap') "
        "AND NOT EXISTS(SELECT 1 FROM samples s WHERE s.run=b.run AND s.sequence=b.sequence AND s.session=b.session AND s.field=?)");
}
QVariantList rowValues(const HistoryRequest& request, bool events)
{
    QVariantList values{request.runId, request.session, request.field};
    if (events) values.append(QVariantList{request.runId, request.session, request.field});
    return values;
}
} // namespace
struct RecordingHistory::Work {
    std::atomic_bool cancelled{false};
    HistoryResult result;
};
RecordingHistory::RecordingHistory(QObject* parent) : QObject(parent) {}
RecordingHistory::~RecordingHistory()
{
    cancel();
    if (thread_) { thread_->wait(); delete thread_; }
}
void RecordingHistory::cancel() { if (work_) work_->cancelled.store(true, std::memory_order_relaxed); }
quint64 RecordingHistory::query(HistoryRequest request)
{
    Q_ASSERT(QThread::currentThread() == thread());
    if (busy_) return 0;
    const auto run = QUuid::fromString(request.runId);
    const bool catalog = request.mode == HistoryRequest::Mode::Catalog;
    if ((!catalog && run.isNull()) || request.projectRoot.size() > 32768 || request.relativeDatabase.size() > 512 ||
        (!catalog && request.session <= 0) || request.fromNs < 0 || request.throughNs < request.fromNs || request.cursorNs < 0 ||
        request.latestWindowNs <= 0 || request.maximumPoints < 4 || request.maximumPoints > 4096 ||
        request.buckets < 1 || request.buckets > 1024 || request.maximumSeries < 1 || request.maximumSeries > 4096 || request.maximumScannedRows < 1 || request.maximumScannedRows > 1000000 ||
        (request.after.valid && (request.after.monotonicNs < 0 || request.after.sequence <= 0 || request.after.ordinal < -1 || request.after.ordinal > 31)) ||
        (request.mode != HistoryRequest::Mode::RawRange && request.mode != HistoryRequest::Mode::Nearest && request.mode != HistoryRequest::Mode::AtOrBefore &&
            request.mode != HistoryRequest::Mode::PlotRange && request.mode != HistoryRequest::Mode::LatestPlot && request.mode != HistoryRequest::Mode::Catalog) ||
        nextToken_ == std::numeric_limits<quint64>::max()) {
        error_ = QStringLiteral("Invalid or excessive history request."); Q_EMIT changed(); return 0;
    }
    request.runId = run.toString(QUuid::WithoutBraces);
    request.projectRoot = QString(request.projectRoot.constData(), request.projectRoot.size());
    request.relativeDatabase = QString(request.relativeDatabase.constData(), request.relativeDatabase.size());
    auto work = std::make_shared<Work>();
    const auto resultToken = ++nextToken_;
    work->result.token = resultToken; work->result.generation = request.generation;
    work_ = work; busy_ = true; error_.clear();
    thread_ = QThread::create([this, work, request = std::move(request)]() mutable { execute(work, std::move(request)); });
    thread_->start(); Q_EMIT changed();
    return resultToken;
}
void RecordingHistory::complete(const std::shared_ptr<Work>& work)
{
    if (work_ != work) return;
    // The worker has completed all SQL and only queued this notification. Join
    // before publishing idle, so a completion receiver can start the next query.
    thread_->wait(); delete thread_; thread_ = nullptr;
    auto result = std::move(work->result);
    // Cancellation still applies after SQL finished but before its owner-thread
    // notification was delivered. Do not publish an obsolete completed result.
    result.cancelled = result.cancelled || work->cancelled.load(std::memory_order_relaxed);
    if (result.cancelled) { result.points.clear(); result.seriesList.clear(); }
    work_.reset(); busy_ = false;
    QPointer<RecordingHistory> alive(this);
    Q_EMIT changed();
    if (alive) Q_EMIT finished(std::move(result));
}
void RecordingHistory::execute(const std::shared_ptr<Work>& work, HistoryRequest request)
{
    const auto connection = QStringLiteral("telemetry-history-%1").arg(QUuid::createUuid().toString());
    auto& result = work->result;
    {
        QSqlDatabase db;
        try {
            const auto path = checkedPath(request);
            db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
            db.setDatabaseName(path);
            db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=1000"));
            if (!db.open()) fail(db.lastError());
            sql(db, QStringLiteral("PRAGMA query_only=ON"));
            if (!db.transaction()) fail(db.lastError());
            const int version = schema(db);
            if (request.mode == HistoryRequest::Mode::Catalog) {
                auto rows = sql(db, seriesSql(version) + QStringLiteral("ORDER BY r.utc DESC,f.run,f.session DESC,f.grp,f.name,mbr,f.id LIMIT ?"), {request.maximumSeries + 1});
                while (rows.next() && !work->cancelled.load(std::memory_order_relaxed)) {
                    if (result.seriesList.size() == request.maximumSeries) { result.truncated = true; break; }
                    result.seriesList.push_back(series(rows, version));
                }
            } else {
            result.series = series(db, request, version);
            enumLabels(db, result.series, version);
            if (request.mode == HistoryRequest::Mode::LatestPlot) {
                const auto latest = scalar(db, QStringLiteral("SELECT max(mono_ns) FROM samples WHERE run=? AND session=? AND field=?"),
                    {request.runId, request.session, request.field});
                request.throughNs = latest.isNull() ? 0 : latest.toLongLong();
                request.fromNs = qMax(qint64(0), request.throughNs - request.latestWindowNs);
            }
            result.fromNs = request.fromNs; result.throughNs = request.throughNs;
            if (request.mode == HistoryRequest::Mode::AtOrBefore) {
                // Categorical readouts must not show a future state. Include
                // recorded gap events, and resolve equal arrival times by the
                // last retained sequence/ordinal, without crossing admissions.
                auto values = rowValues(request, true); values.push_back(request.cursorNs);
                auto row = sql(db, QStringLiteral("SELECT * FROM (") + rowsSql(true) +
                    QStringLiteral(") WHERE t<=? ORDER BY t DESC,seq DESC,ord DESC LIMIT 1"), values);
                if (row.next()) { result.points.push_back(point(row, result.series)); ++result.scannedRows; }
            } else if (request.mode == HistoryRequest::Mode::Nearest) {
                std::optional<HistoryPoint> nearest;
                for (const bool before : {true, false}) {
                    if (work->cancelled.load(std::memory_order_relaxed)) break;
                    auto values = rowValues(request, false); values.push_back(request.cursorNs);
                    auto row = sql(db, QStringLiteral("SELECT * FROM (") + rowsSql(false) +
                        (before ? QStringLiteral(") WHERE t<=? ORDER BY t DESC,seq ASC,ord ASC LIMIT 1")
                                : QStringLiteral(") WHERE t>=? ORDER BY t ASC,seq ASC,ord ASC LIMIT 1")), values);
                    if (row.next()) {
                        auto candidate = point(row, result.series); ++result.scannedRows;
                        const auto distance = qAbs(candidate.key.monotonicNs - request.cursorNs);
                        if (!nearest || distance < qAbs(nearest->key.monotonicNs - request.cursorNs) ||
                            (distance == qAbs(nearest->key.monotonicNs - request.cursorNs) && key(candidate.key) < key(nearest->key)))
                            nearest = std::move(candidate);
                    }
                }
                if (nearest) result.points.push_back(std::move(*nearest));
            } else {
                const bool events = request.mode != HistoryRequest::Mode::RawRange;
                // An extrema envelope can erase a non-extreme enum state.
                // Categorical history retains every returned observation in
                // order and reports partial when the existing point cap fills.
                const bool categorical = events && (result.series.enumeration || result.series.scalar == RecordedScalar::Boolean);
                const bool plot = events && !categorical;
                HistoryKey after = request.after, emitted;
                QVector<HistoryPoint> envelope;
                qint64 bucket = -1;
                bool breakNext = true, done = false;
                const auto boundary = [&](bool before) {
                    if (work->cancelled.load(std::memory_order_relaxed)) return;
                    // Only the first page needs the leading anchor. Parsing
                    // it again would spend an uncharged decoded row on every
                    // small-budget continuation.
                    if (before && request.after.valid) return;
                    auto values = rowValues(request, true);
                    values.push_back(before ? request.fromNs : request.throughNs);
                    auto row = sql(db, QStringLiteral("SELECT * FROM (") + rowsSql(true) +
                        (before ? QStringLiteral(") WHERE t<? ORDER BY t DESC,seq DESC,ord DESC LIMIT 1")
                                : QStringLiteral(") WHERE t>? ORDER BY t ASC,seq ASC,ord ASC LIMIT 1")), values);
                    if (!row.next()) return;
                    if (result.scannedRows == request.maximumScannedRows || result.points.size() == request.maximumPoints) {
                        result.truncated = true;
                        return;
                    }
                    auto current = point(row, result.series);
                    // There is only one neighbour on each side of the entire
                    // requested range, even when a caller follows result.next.
                    if (request.after.valid && key(current.key) <= key(request.after)) return;
                    current.boundary = true;
                    current.breakBefore = breakNext || current.gap != HistoryPoint::Gap::None;
                    breakNext = current.gap != HistoryPoint::Gap::None;
                    result.points.push_back(current);
                    ++result.scannedRows;
                    after = emitted = current.key;
                };
                const auto flush = [&]() {
                    if (envelope.isEmpty()) return true;
                    std::sort(envelope.begin(), envelope.end(), [](const auto& a, const auto& b) { return key(a.key) < key(b.key); });
                    envelope.erase(std::unique(envelope.begin(), envelope.end(), [](const auto& a, const auto& b) { return key(a.key) == key(b.key); }), envelope.end());
                    if (envelope.size() > request.maximumPoints - result.points.size()) return false;
                    envelope.front().breakBefore = breakNext;
                    for (qsizetype i = 1; i < envelope.size(); ++i) envelope[i].breakBefore = false;
                    result.points += envelope;
                    emitted = envelope.back().key;
                    envelope.clear(); breakNext = false;
                    return true;
                };
                if (categorical) boundary(true);
                while (!done && !work->cancelled.load(std::memory_order_relaxed)) {
                    auto values = rowValues(request, events);
                    values.append(QVariantList{request.fromNs, request.throughNs,
                        after.valid ? after.monotonicNs : qint64(-1), after.valid ? after.monotonicNs : qint64(-1),
                        after.valid ? after.sequence : qint64(-1), after.valid ? after.sequence : qint64(-1), after.valid ? after.ordinal : -2,
                        int(qMin(qint64(pageRows), request.maximumScannedRows - result.scannedRows + 1))});
                    auto rows = sql(db, QStringLiteral("SELECT * FROM (") + rowsSql(events) + QStringLiteral(
                        ") WHERE t>=? AND t<=? AND (t>? OR (t=? AND (seq>? OR (seq=? AND ord>?)))) ORDER BY t,seq,ord LIMIT ?"), values);
                    int count = 0;
                    while (rows.next()) {
                        ++count;
                        if (work->cancelled.load(std::memory_order_relaxed)) { done = true; break; }
                        if (result.scannedRows == request.maximumScannedRows) { result.truncated = true; done = true; break; }
                        auto current = point(rows, result.series);
                        if (!plot) {
                            if (result.points.size() == request.maximumPoints) { result.truncated = true; done = true; break; }
                            current.breakBefore = breakNext || current.gap != HistoryPoint::Gap::None;
                            breakNext = current.gap != HistoryPoint::Gap::None;
                            result.points.push_back(current); emitted = current.key;
                        } else {
                            const qint64 nextBucket = request.throughNs == request.fromNs ? 0 : qMin(qint64(request.buckets - 1),
                                qint64((static_cast<long double>(current.key.monotonicNs - request.fromNs) * request.buckets) /
                                    (static_cast<long double>(request.throughNs - request.fromNs) + 1)));
                            if (nextBucket != bucket || current.gap != HistoryPoint::Gap::None) {
                                if (!flush()) { result.truncated = true; done = true; break; }
                                bucket = nextBucket;
                            }
                            if (current.gap != HistoryPoint::Gap::None) {
                                if (result.points.size() == request.maximumPoints) { result.truncated = true; done = true; break; }
                                current.breakBefore = true; result.points.push_back(current); emitted = current.key; breakNext = true;
                            } else if (envelope.isEmpty()) {
                                envelope = {current, current, current, current}; // first, min, max, last
                            } else {
                                if (*current.plot < *envelope[1].plot) envelope[1] = current;
                                if (*current.plot > *envelope[2].plot) envelope[2] = current;
                                envelope[3] = current;
                            }
                        }
                        ++result.scannedRows; after = current.key; result.next = after;
                    }
                    if (count == 0) done = true;
                }
                if (!flush()) result.truncated = true;
                // Never skip an unreturned in-range state just to obtain the
                // right anchor. On a capped query, continuation resumes with
                // that state before considering the actual successor.
                if (categorical && !result.truncated) boundary(false);
                result.next = result.truncated ? emitted : HistoryKey{};
            }
            }
            if (!db.rollback()) fail(db.lastError()); // end read snapshot, never commit writes
        } catch (const ReadFailure& error) {
            result.error = QString::fromUtf8(error.what()).left(8192); result.sqlErrorCode = error.code.left(128); result.points.clear(); result.seriesList.clear();
            if (db.isOpen()) db.rollback();
        } catch (const std::exception& error) {
            result.error = QString::fromUtf8(error.what()).left(8192); result.points.clear(); result.seriesList.clear();
            if (db.isOpen()) db.rollback();
        }
        db.close(); db = {};
        if (QSqlDatabase::contains(connection)) QSqlDatabase::removeDatabase(connection);
    }
    result.cancelled = work->cancelled.load(std::memory_order_relaxed);
    if (result.cancelled) { result.points.clear(); result.seriesList.clear(); }
    QMetaObject::invokeMethod(this, [this, work] { complete(work); }, Qt::QueuedConnection);
}
} // namespace telemetry_client
