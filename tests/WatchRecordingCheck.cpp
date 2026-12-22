// Real localhost Watch -> owned completion -> project SQLite, no GUI. MIT.
#include "recording/WatchRecording.hpp"
#include "recording/ProjectTraces.hpp"
#include "recording/ProjectRecordings.hpp"
#include "project/ProjectState.hpp"
#include "recording/Recording.hpp"
#include "DemoDevice.hpp"
#include "Device.hpp"
#include "DeviceServer.hpp"
#include <Telemetry/UX/QtConnectionBinding.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTextStream>
#include <QtCore/QThread>
#include <QtCore/QUuid>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <functional>
#include <memory>
#include <cstdlib>

namespace ux = telemetry::ux;
namespace host = telemetry::integration::qt;
using namespace telemetry_client;
namespace {
int checks = 0, warnings = 0;
void check(bool good, const char* condition, int line)
{
    ++checks;
    if (!good) {
        QTextStream(stderr) << "Watch recording FAIL " << line << ": " << condition << Qt::endl;
        std::abort();
    }
}
#define CHECK(condition) check(bool(condition), #condition, __LINE__)
bool await(const std::function<bool()>& ready, int timeoutMs = 10000)
{
    QElapsedTimer time;
    time.start();
    while (!ready() && time.elapsed() < timeoutMs) {
        QCoreApplication::processEvents();
        QThread::msleep(1);
    }
    return ready();
}
QModelIndex endpoint(QAbstractItemModel* model, const QString& name, const QModelIndex& parent = {})
{
    for (int row = 0; row != model->rowCount(parent); ++row) {
        const auto index = model->index(row, 0, parent);
        if (model->data(index, ux::EndpointModel::IsEndpointRole).toBool() &&
            model->data(index, ux::EndpointModel::NameRole).toString() == name) return index;
        const auto child = endpoint(model, name, index);
        if (child.isValid()) return child;
    }
    return {};
}
class Database {
public:
    explicit Database(const QString& path) : name_(QUuid::createUuid().toString())
    {
        db_ = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name_);
        db_.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=1000"));
        db_.setDatabaseName(path);
        CHECK(db_.open());
    }
    ~Database()
    {
        db_.close();
        db_ = {};
        QSqlDatabase::removeDatabase(name_);
    }
    QSqlQuery query(const QString& sql)
    {
        QSqlQuery result(db_);
        const bool executed = result.exec(sql);
        if (!executed) QTextStream(stderr) << result.lastError().text() << Qt::endl;
        CHECK(executed);
        return result;
    }
    QVariant scalar(const QString& sql)
    {
        auto result = query(sql);
        CHECK(result.next());
        return result.value(0);
    }
private:
    QString name_;
    QSqlDatabase db_;
};
struct Fixture {
    ProjectState project;
    demo::DemoDevice device;
    host::ConnectionSession session;
    ux::QtConnectionBinding presentation{&session};
    QObject providerOwner;
    ux::DynamicConfiguratorProvider* provider = presentation.createProvider(&providerOwner);
    std::unique_ptr<WatchRecording> recording;
    QString path;
    quint64 writes = 0, commands = 0, services = 0;

    // pushes: whether the device may push the Fields (SUB-1). Off by
    // default: these checks hold polled reads - accepted, drained, stopped.
    explicit Fixture(const QString& root, bool pushes = false)
    {
        CHECK(project.create(root + QStringLiteral("/project.tproj")));
        demo::DemoDevice::Options options;
        options.paused = true;
        // The checks here step in between a request and its reply (the server's own signals), so the
        // device stays on this thread.
        options.ownThread = false;
        options.deviceId = QStringLiteral("WATCH-RECORDING-CHECK");
        CHECK(device.start(options));
        CHECK(session.connectTcpReference(QStringLiteral("127.0.0.1"), device.port()));
        CHECK(await([&] { return session.ready() && provider->connected() && !session.busy() &&
            session.identityState() == host::ConnectionSession::IdentityState::Known; }));
        CHECK(session.deviceId() == options.deviceId);
        for (const auto& name : {QStringLiteral("Voltage"), QStringLiteral("Counter")}) {
            const auto item = endpoint(provider->endpoints(), name);
            CHECK(item.isValid());
            CHECK(provider->addWatchMany({QVariant::fromValue(item)}).value("added").toInt() == 1);
        }
        const auto token = QCryptographicHash::hash(options.deviceId.toUtf8(), QCryptographicHash::Sha256).toHex().left(24);
        path = project.filePath(QStringLiteral("devices/source_%1/recordings/history.sqlite").arg(QString::fromLatin1(token)));
        CHECK(!path.isEmpty());
        writes = device.writes(); commands = device.commands(); services = device.services();
        provider->setWatchPushAllowed(pushes);
        recording = std::make_unique<WatchRecording>(&project, provider, &session);
    }
    ~Fixture()
    {
        recording->stop();
        CHECK(await([&] { return !recording->busy() && !provider->watchActive() && !provider->watchPending(); }));
        CHECK(device.writes() == writes && device.commands() == commands && device.services() == services);
        session.disconnect();
        CHECK(await([&] { return !session.busy(); }));
        device.stop();
    }
    void once()
    {
        CHECK(recording->begin(false));
        CHECK(await([&] { return !recording->busy(); }));
        CHECK(recording->progress().state == RecordingStore::State::Finished);
        CHECK(recording->error().isEmpty() && !recording->hasUnsavedTerminal());
        CHECK(recording->progress().accepted == recording->progress().committed &&
            recording->progress().committed > 0);
    }
};
void sqlStartFailure(const QString& root)
{
    Fixture f(root);
    CHECK(QDir().mkpath(QFileInfo(f.path).absolutePath()));
    QFile invalid(f.path);
    CHECK(invalid.open(QIODevice::WriteOnly));
    CHECK(invalid.write("not a SQLite recording") == 22);
    invalid.close();
    const auto requests = f.device.requests();
    CHECK(f.recording->begin(false));
    CHECK(await([&] { return !f.recording->busy(); }));
    CHECK(f.recording->progress().state == RecordingStore::State::Failed && !f.recording->error().isEmpty());
    CHECK(f.device.requests() == requests && !f.provider->watchActive() && !f.provider->watchPending());
    CHECK(invalid.open(QIODevice::ReadOnly) && invalid.readAll() == QByteArrayLiteral("not a SQLite recording"));
}
void stopWhileStarting(const QString& root)
{
    Fixture f(root);
    const auto requests = f.device.requests();
    CHECK(f.recording->begin(true));
    CHECK(f.recording->starting());
    f.recording->stop(); // no event-loop turn can have delivered store.ready
    CHECK(await([&] { return !f.recording->busy(); }));
    CHECK(f.device.requests() == requests && !f.provider->watchActive() && !f.provider->watchPending());
    CHECK(f.recording->progress().accepted == 0 && f.recording->progress().committed == 0);
}
void stopWhenOpened(const QString& root)
{
    Fixture f(root);
    const auto requests = f.device.requests();
    QObject callbacks;
    int opened = 0, finished = 0;
    const auto terminal = QObject::connect(f.recording.get(), &WatchRecording::finished,
        &callbacks, [&](const QString& path) { ++finished; CHECK(path == f.path); });
    const auto ready = QObject::connect(f.recording.get(), &WatchRecording::opened,
        &callbacks, [&](const QString& path, const QString& runId) {
            ++opened;
            CHECK(path == f.path && runId == f.recording->runId());
            CHECK(!QUuid::fromString(runId).isNull());
            CHECK(f.recording->busy() && f.recording->starting());
            CHECK(f.recording->progress().state == RecordingStore::State::Recording);
            CHECK(f.device.requests() == requests && !f.provider->watchActive() && !f.provider->watchPending());
            Database db(path);
            CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM runs")).toInt() == 1);
            CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM fields")).toInt() == 2);
            CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM batches")).toInt() == 0);
            f.recording->stop(); // a public opened observer may stop before the first read
            CHECK(!f.recording->begin(true)); // no nested run while the first is being flushed
        });
    CHECK(f.recording->begin(true));
    CHECK(await([&] { return !f.recording->busy(); }));
    QObject::disconnect(ready);
    QObject::disconnect(terminal);
    CHECK(opened == 1 && finished == 1);
    CHECK(f.recording->progress().state == RecordingStore::State::Finished);
    CHECK(f.recording->progress().accepted == 0 && f.recording->progress().committed == 0);
    CHECK(f.device.requests() == requests && !f.provider->watchActive() && !f.provider->watchPending());
    Database db(f.path);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM runs WHERE state='closed'")).toInt() == 1);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM batches")).toInt() == 0);
    QCoreApplication::processEvents();
    CHECK(f.device.requests() == requests && opened == 1 && finished == 1);
}
void members(const QString& root)
{
    // Two values of the struct device.Config, beside two whole Fields: one
    // read of Config records two series of their own, keyed and named.
    Fixture f(root);
    const auto added = f.provider->addWatchBindings({
        QVariantMap{{QStringLiteral("group"), QStringLiteral("device")}, {QStringLiteral("name"), QStringLiteral("Config")},
                    {QStringLiteral("member"), QStringLiteral("Gain")}},
        QVariantMap{{QStringLiteral("group"), QStringLiteral("device")}, {QStringLiteral("name"), QStringLiteral("Config")},
                    {QStringLiteral("member"), QStringLiteral("Enabled")}}});
    CHECK(added.value(QStringLiteral("added")).toInt() == 2 && f.provider->watchCount() == 4);
    f.once();
    Database db(f.path);
    CHECK(db.scalar(QStringLiteral("PRAGMA user_version")).toInt() == 7);
    // Named by their full path, as the Watchlist and the live Plot name them.
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM fields WHERE path LIKE 'device/Config.%' AND id>4294967295 AND (id & 4294967295)=endpoint")).toInt() == 2);
    CHECK(db.scalar(QStringLiteral("SELECT count(DISTINCT endpoint) FROM fields WHERE id>4294967295")).toInt() == 1);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM fields WHERE id<=4294967295 AND path LIKE 'measure/%'")).toInt() == 2);
    CHECK(db.scalar(QStringLiteral("SELECT hex(s.raw) FROM samples s JOIN fields f ON f.run=s.run AND f.session=s.session AND f.id=s.field WHERE f.path='device/Config.Gain'")).toString() == QStringLiteral("0000803F"));
    CHECK(db.scalar(QStringLiteral("SELECT hex(s.raw) FROM samples s JOIN fields f ON f.run=s.run AND f.session=s.session AND f.id=s.field WHERE f.path='device/Config.Enabled'")).toString() == QStringLiteral("01"));
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM batches WHERE operation=1 AND (SELECT count(*) FROM samples s WHERE s.run=batches.run AND s.sequence=batches.sequence)=2 AND (SELECT min(field) FROM samples s WHERE s.run=batches.run AND s.sequence=batches.sequence)>4294967295")).toInt() == 1);
    // CL-3: the unit and the range the device declares, with the value; a
    // bool has neither and no row.
    const auto declared = [&db](const char* column, const char* path) {
        return db.scalar(QStringLiteral("SELECT %1 FROM field_limits l JOIN fields f ON f.run=l.run AND f.session=l.session AND f.id=l.field "
                                        "WHERE f.path='%2'").arg(QLatin1String(column), QLatin1String(path))).toString();
    };
    CHECK(declared("l.unit||' '||hex(l.low)||' '||hex(l.high)", "device/Config.Gain") == QStringLiteral("V/V 00000000 00002041"));
    CHECK(declared("l.unit||' '||(l.low IS NULL)", "measure/Voltage") == QStringLiteral("V 1"));
    CHECK(declared("count(*)", "device/Config.Enabled") == QStringLiteral("0"));
    CHECK(db.scalar(QStringLiteral("PRAGMA integrity_check")).toString() == QStringLiteral("ok"));
}
// Fix 8: the Watchlist changes while it is recorded. Each read goes to the
// session of the list it was asked for: a changed list begins a new session
// (reason "watchlist"), and no sample names a field its session lacks.
QVariantMap pathOf(const char* group, const char* name, const char* member = nullptr)
{
    QVariantMap binding{{QStringLiteral("group"), QString::fromLatin1(group)}, {QStringLiteral("name"), QString::fromLatin1(name)}};
    if (member) binding.insert(QStringLiteral("member"), QString::fromLatin1(member));
    return binding;
}
void checkSessions(const QString& path, int sessions)
{
    Database db(path);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM sessions")).toInt() == sessions);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM events WHERE kind='session' AND reason='watchlist'")).toInt() == sessions - 1);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM samples s LEFT JOIN fields f ON f.run=s.run AND f.session=s.session AND f.id=s.field WHERE f.id IS NULL")).toInt() == 0);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM samples WHERE session=%1").arg(sessions)).toInt() > 0);
    CHECK(db.scalar(QStringLiteral("PRAGMA integrity_check")).toString() == QStringLiteral("ok"));
}
void changeWhileRecording(const QString& root)
{
    Fixture f(root);
    f.provider->setWatchIntervalMs(50);
    CHECK(f.recording->begin(true));
    CHECK(await([&] { return f.recording->progress().committed >= 2; }));
    const auto added = f.provider->addWatchBindings({pathOf("device", "Config", "Gain")});
    CHECK(added.value(QStringLiteral("added")).toInt() == 1 && f.provider->watchActive() && f.recording->busy());
    CHECK(await([&] { return f.recording->status().contains(QStringLiteral("session 2")); }));
    const auto split = f.recording->progress().committed;
    CHECK(await([&] { return f.recording->progress().committed >= split + 2; }));
    f.recording->stop();
    CHECK(await([&] { return !f.recording->busy(); }));
    CHECK(!f.recording->hasUnsavedTerminal());
    checkSessions(f.path, 2);
    Database db(f.path);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM fields WHERE session=2")).toInt() == 3);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM samples s JOIN fields f ON f.run=s.run AND f.session=s.session AND f.id=s.field WHERE f.path='device/Config.Gain'")).toInt() > 0);
}
void clearWhileRecording(const QString& root)
{
    Fixture f(root);
    f.provider->setWatchIntervalMs(50);
    CHECK(f.recording->begin(true));
    CHECK(await([&] { return f.recording->progress().committed >= 1; }));
    f.provider->clearWatch();
    CHECK(f.provider->watchCount() == 0 && f.provider->watchActive() && f.recording->busy());
    CHECK(f.provider->addWatchBindings({pathOf("measure", "Voltage")}).value(QStringLiteral("added")).toInt() == 1);
    CHECK(await([&] { return f.recording->status().contains(QStringLiteral("session 2")); }));
    const auto split = f.recording->progress().committed;
    CHECK(await([&] { return f.recording->progress().committed >= split + 1; }));
    f.recording->stop();
    CHECK(await([&] { return !f.recording->busy(); }));
    checkSessions(f.path, 2);
}
void readOnce(const QString& root)
{
    Fixture f(root);
    f.once();
    CHECK(f.recording->databasePath() == f.path && QFileInfo::exists(f.path));
    Database db(f.path);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM batches")).toInt() == 1);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM samples")).toInt() == 2);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM runs WHERE state='closed'")).toInt() == 1);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM batches WHERE status=0 AND dispatch=0 AND endpoint_status=0 AND codec=0 AND value_status=0 AND disposition=1")).toInt() == 1);
    // The paused emulator's model values, compared as canonical bytes in SQL;
    // no formatter or double reconstructs the stored values.
    CHECK(db.scalar(QStringLiteral("SELECT hex(s.raw) FROM samples s JOIN fields f ON f.run=s.run AND f.session=s.session AND f.id=s.field WHERE f.path='measure/Voltage'")).toString() == QStringLiteral("00006643"));
    CHECK(db.scalar(QStringLiteral("SELECT length(s.raw) FROM samples s JOIN fields f ON f.run=s.run AND f.session=s.session AND f.id=s.field WHERE f.path='measure/Counter'")).toInt() == 8);
    CHECK(db.scalar(QStringLiteral("PRAGMA integrity_check")).toString() == QStringLiteral("ok"));
    const auto requests = f.device.requests();
    QCoreApplication::processEvents();
    CHECK(f.device.requests() == requests && !f.provider->watchActive());
}
// The device pushes both Fields (SUB-1): the recording commits the pushed
// frames as the ReadMany they are. After the list changes, a push that still
// carries a Field taken out never reaches the new session.
void pushedRecording(const QString& root)
{
    Fixture f(root, true);
    f.provider->setWatchIntervalMs(50);
    CHECK(f.recording->begin(true));
    CHECK(await([&] { return f.provider->watchPace().value(QStringLiteral("pushed")).toInt() == 2; }));
    CHECK(await([&] { return f.recording->progress().committed >= 3; }));
    CHECK(!f.provider->watchPending());
    f.provider->clearWatch();
    CHECK(f.provider->addWatchBindings({pathOf("measure", "Voltage")}).value(QStringLiteral("added")).toInt() == 1);
    CHECK(await([&] { return f.recording->status().contains(QStringLiteral("session 2")); }));
    const auto split = f.recording->progress().committed;
    CHECK(await([&] { return f.recording->progress().committed >= split + 3; }));
    f.recording->stop();
    CHECK(await([&] { return !f.recording->busy(); }));
    CHECK(f.recording->error().isEmpty() && !f.recording->hasUnsavedTerminal());
    checkSessions(f.path, 2);
    Database db(f.path);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM fields WHERE session=2")).toInt() == 1);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM samples s WHERE NOT EXISTS (SELECT 1 FROM fields f "
                                   "WHERE f.run=s.run AND f.session=s.session AND f.id=s.field)")).toInt() == 0);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM samples WHERE session=2")).toInt() >= 3);
}
void stopAccepted(const QString& root)
{
    Fixture f(root);
    QObject callbacks;
    bool stopped = false;
    const auto link = QObject::connect(f.provider, &ux::DynamicConfiguratorProvider::stateChanged, &callbacks, [&] {
        if (!stopped && f.provider->watchPending()) {
            stopped = true;
            f.recording->stop(); // accepted request exists; its terminal must still be stored
        }
    });
    CHECK(f.recording->begin(true));
    CHECK(await([&] { return stopped && !f.recording->busy(); }));
    QObject::disconnect(link);
    CHECK(f.session.ready() && !f.provider->watchActive() && !f.provider->watchPending());
    CHECK(f.recording->progress().accepted == 1 && f.recording->progress().committed == 1);
    Database db(f.path);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM batches WHERE disposition=3")).toInt() == 1);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM samples")).toInt() == 2);
}
void disconnectAccepted(const QString& root)
{
    Fixture f(root);
    QObject callbacks;
    bool disconnected = false;
    const auto requests = f.device.requests();
    const auto link = QObject::connect(f.device.server(), &DeviceServer::stateChanged, &callbacks, [&] {
        if (!disconnected && f.provider->watchPending() && f.device.requests() > requests) {
            disconnected = true;
            f.session.disconnect(); // real server has decoded the request, before it writes its reply
        }
    });
    CHECK(f.recording->begin(true));
    CHECK(await([&] { return disconnected && !f.recording->busy(); }));
    QObject::disconnect(link);
    CHECK(!f.session.ready() && !f.provider->watchActive() && !f.provider->watchPending());
    CHECK(!f.recording->hasUnsavedTerminal() && f.recording->progress().committed == 1);
    Database db(f.path);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM batches WHERE disposition=3")).toInt() == 1);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM samples")).toInt() == 2);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM events WHERE kind='gap'")).toInt() > 0);
    const auto stoppedAt = f.device.requests();
    QCoreApplication::processEvents();
    CHECK(f.device.requests() == stoppedAt); // no retry or automatic restart
}
void fatalRefusal(const QString& root)
{
    Fixture f(root);
    f.once(); // creates a real valid owned recording database
    f.provider->setWatchIndividual(true); // two accepted requests, same FIFO
    Database db(f.path);
    (void)db.query(QStringLiteral("CREATE TRIGGER reject_sample BEFORE INSERT ON samples BEGIN SELECT RAISE(ABORT,'controlled sample refusal'); END"));
    QObject callbacks;
    bool locked = false, released = false;
    int completions = 0;
    const auto terminal = QObject::connect(f.provider, &ux::DynamicConfiguratorProvider::watchCompleted,
        &callbacks, [&](const ux::WatchFrame&) { ++completions; });
    const auto state = QObject::connect(f.provider, &ux::DynamicConfiguratorProvider::stateChanged, &callbacks, [&] {
        if (!f.provider->watchPending()) return;
        if (!locked) {
            // store.ready has committed the new run. Block ONLY sample writes.
            (void)db.query(QStringLiteral("BEGIN IMMEDIATE"));
            locked = true;
        } else if (!released && completions == 1) {
            // The second native request is already accepted. Let the worker fail
            // the first insert before this event-loop turn can deliver its reply.
            (void)db.query(QStringLiteral("COMMIT"));
            released = true;
            QElapsedTimer clock; clock.start();
            while (f.recording->progress().state != RecordingStore::State::Failed && clock.elapsed() < 5000)
                QThread::msleep(1); // deliberately do not process device events here
            CHECK(f.recording->progress().state == RecordingStore::State::Failed);
        }
    });
    CHECK(f.recording->begin(false));
    CHECK(await([&] { return !f.recording->busy(); }));
    QObject::disconnect(state); QObject::disconnect(terminal);
    if (locked && !released) (void)db.query(QStringLiteral("ROLLBACK"));
    CHECK(locked && released && completions == 2);
    CHECK(f.recording->progress().state == RecordingStore::State::Failed &&
        f.recording->progress().failedFrom > 0 && f.recording->progress().failedThrough >= f.recording->progress().failedFrom);
    CHECK(f.recording->error().contains(QString::number(f.recording->progress().failedFrom) +
        QStringLiteral("–") + QString::number(f.recording->progress().failedThrough)));
    CHECK(f.recording->hasUnsavedTerminal() && f.recording->unrecorded() == QStringLiteral("1"));
    const auto json = QJsonDocument::fromJson(f.recording->unsavedTerminalJson().toUtf8()).object();
    CHECK(json.value(QStringLiteral("format")).toString() == QStringLiteral("telemetry-unsaved-watch-v1"));
    CHECK(json.value(QStringLiteral("sequence")).toString().toLongLong() > f.recording->progress().lastAccepted);
    const auto requests = f.device.requests();
    CHECK(!f.recording->begin(true) && f.device.requests() == requests && f.recording->hasUnsavedTerminal());
    CHECK(f.recording->discardUnsavedTerminal() && !f.recording->hasUnsavedTerminal());
    CHECK(!f.recording->discardUnsavedTerminal());
    (void)db.query(QStringLiteral("DROP TRIGGER reject_sample"));
    f.once(); // explicit acknowledgement permits a new run; no automatic resume
}
// A database a program writes: its writer's lock is held until stopped.
struct OtherWriter {
    RecordingStore store;
    explicit OtherWriter(const QString& projectRoot)
    {
        RecordingContext context;
        context.folder = QFileInfo(projectRoot).canonicalFilePath();
        context.file = QStringLiteral("devices/source_other/recordings/history.sqlite");
        context.runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        context.sourceId = QStringLiteral("other");
        context.sourceConfidence = QStringLiteral("connection-local");
        context.startedUtcMs = 1000;
        auto& session = context.initialSession;
        session.key = 1; session.nativeSession = QStringLiteral("1"); session.admission = QStringLiteral("1");
        session.fingerprint = QByteArray(8, 'o'); session.utcMs = 1000;
        session.fields = {{1, QStringLiteral("other/Value"), RecordedScalar::U8, false}};
        CHECK(store.start(context));
        CHECK(await([&] { return store.progress().state == RecordingStore::State::Recording; }));
    }
    void stop()
    {
        CHECK(store.stop());
        CHECK(await([&] { return store.progress().state == RecordingStore::State::Finished; }));
    }
};
qint64 number(const QVariantMap& survey, const char* key) { return survey.value(QLatin1String(key)).toLongLong(); }
// Clear recordings: refused while recording, with the reason; then every
// recording of the project is gone - each database, its sidecars and its
// lock - after Trend let it go and the reader closed its connection; a
// database a program still writes, and one that is not a recording, stay.
void clearRecordings(const QString& root)
{
    Fixture f(root);
    HistoryReader reader;
    ProjectTraces history(&f.project, &reader);
    ProjectRecordings recordings(&f.project, f.recording.get(), &history, &reader);
    auto survey = recordings.survey();
    CHECK(number(survey, "recordings") == 0 && number(survey, "runs") == 0 &&
          survey.value(QStringLiteral("refusal")).toString().isEmpty() &&
          survey.value(QStringLiteral("root")).toString() == f.project.rootPath());
    f.once();
    f.once();
    // A database in a recordings folder that is not a recording.
    const auto foreign = QDir(QFileInfo(f.path).absolutePath()).filePath(QStringLiteral("notes.sqlite"));
    {Database notes(foreign); (void)notes.query(QStringLiteral("CREATE TABLE notes(text)"));}
    // Trend follows the recording: the reader holds a connection to it.
    CHECK(history.open(f.path) && await([&] { return !history.busy() && history.hasDatabase() && !history.runs().isEmpty(); }));
    history.setLiveRunId(f.recording->runId());
    CHECK(history.writing());
    CHECK(await([&] { return !history.busy(); }) && reader.statistics().open == 1);
    survey = recordings.survey();
    CHECK(number(survey, "recordings") == 1 && number(survey, "runs") == 2 && number(survey, "others") == 1 &&
          number(survey, "bytes") >= QFileInfo(f.path).size() && !survey.value(QStringLiteral("size")).toString().isEmpty());
    // While recording: refused with the reason, nothing touched.
    f.provider->setWatchIntervalMs(50);
    CHECK(f.recording->begin(true));
    CHECK(await([&] { return f.recording->progress().committed >= 1; }));
    CHECK(recordings.survey().value(QStringLiteral("refusal")).toString().contains(QStringLiteral("Stop it first")));
    CHECK(!recordings.clear(f.project.rootPath()) && recordings.error().contains(QStringLiteral("never stops a recording")) &&
          !recordings.clearing() && QFileInfo::exists(f.path) && f.recording->busy());
    f.recording->stop();
    CHECK(await([&] { return !f.recording->busy(); }));
    // A question about another project is not answered for this one.
    CHECK(!recordings.clear(f.project.rootPath() + QStringLiteral("/elsewhere")) && QFileInfo::exists(f.path));
    // Another program's recording, still being written, is kept and named.
    OtherWriter other(f.project.rootPath());
    const auto otherPath = f.project.filePath(QStringLiteral("devices/source_other/recordings/history.sqlite"));
    CHECK(number(recordings.survey(), "recordings") == 2);
    int cleared = 0;
    bool complete = false;
    QObject receiver;
    QObject::connect(&recordings, &ProjectRecordings::cleared, &receiver, [&](bool value) { ++cleared; complete = value; });
    CHECK(recordings.clear(f.project.rootPath()) && recordings.clearing());
    CHECK(await([&] { return cleared == 1; }) && !recordings.clearing());
    CHECK(!complete && recordings.result().startsWith(QStringLiteral("Cleared 3 runs (")) &&
          recordings.result().contains(QStringLiteral("another program is writing")));
    for (const auto* suffix : {"", "-wal", "-shm", "-journal", ".lock"})
        CHECK(!QFileInfo::exists(f.path + QLatin1String(suffix)));
    CHECK(QFileInfo::exists(foreign) && QFileInfo::exists(otherPath));
    // Trend let the file go: no database, no series; the reader holds nothing.
    CHECK(!history.hasDatabase() && history.runs().isEmpty() && !history.writing() && reader.statistics().open == 0);
    // The last run's path and counters went with its file.
    CHECK(f.recording->databasePath().isEmpty() && f.recording->committed() == QStringLiteral("0"));
    other.stop();
    CHECK(recordings.clear(f.project.rootPath()) && await([&] { return cleared == 2; }));
    CHECK(complete && recordings.result().startsWith(QStringLiteral("Cleared 1 run (")) && !QFileInfo::exists(otherPath) &&
          !QFileInfo::exists(otherPath + QStringLiteral(".lock")) && !QFileInfo::exists(QFileInfo(otherPath).absolutePath()));
    // Nothing left to clear; the next run starts a new file of its own.
    CHECK(number(recordings.survey(), "recordings") == 0);
    CHECK(recordings.clear(f.project.rootPath()) && await([&] { return cleared == 3; }) &&
          complete && recordings.result() == QStringLiteral("There were no recordings to clear."));
    f.once();
    Database db(f.path);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM runs")).toInt() == 1);
}
// The same with every file of the recording past MAX_PATH (260) on Windows.
// The project root stays below 236 characters: past that the project's own
// lock (.telemetry/project.lock) is a ProjectState matter, not this one's.
void clearDeep(const QString& root)
{
    auto deep = root;
    for (int i = 0; deep.size() < 180; ++i)
        deep += QStringLiteral("/deep-clear-") + QString::number(i);
    if (deep.size() < 215) deep += u'/' + QString(214 - deep.size(), u'p');
    CHECK(deep.size() >= 200 && deep.size() < 236);
    CHECK(QDir().mkpath(QFileInfo(deep).absolutePath()));
    Fixture f(deep);
    CHECK(f.path.size() > 260);
    HistoryReader reader;
    ProjectTraces history(&f.project, &reader);
    ProjectRecordings recordings(&f.project, f.recording.get(), &history, &reader);
    f.once();
    CHECK(history.open(f.path) && await([&] { return !history.busy() && !history.runs().isEmpty(); }) &&
          reader.statistics().open == 1);
    CHECK(number(recordings.survey(), "runs") == 1);
    bool complete = false, done = false;
    QObject receiver;
    QObject::connect(&recordings, &ProjectRecordings::cleared, &receiver, [&](bool value) { done = true; complete = value; });
    CHECK(recordings.clear(f.project.rootPath()) && await([&] { return done; }));
    CHECK(complete && recordings.result().startsWith(QStringLiteral("Cleared 1 run (")));
    for (const auto* suffix : {"", "-wal", "-shm", "-journal", ".lock"})
        CHECK(!QFileInfo::exists(f.path + QLatin1String(suffix)));
    CHECK(!history.hasDatabase() && reader.statistics().open == 0);
}
} // namespace

int main(int argc, char** argv)
{
    // The emulated device serves Rich unless told otherwise; these checks
    // count Basic's tree, so every device this process makes serves Basic.
    demo::setDefaultProfile(emulator::Profile::Basic);
    QCoreApplication application(argc, argv);
    qInstallMessageHandler([](QtMsgType type, const QMessageLogContext&, const QString& text) {
        if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg) ++warnings;
        QTextStream(stderr) << text << Qt::endl;
    });
    const auto base = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath();
    CHECK(QDir().mkpath(base));
    // Short: SQLite takes no long-path prefix, and a journal beside a database
    // whose path is near 259 characters cannot be made on Windows.
    QTemporaryDir artifacts(QDir(base).filePath(QStringLiteral("wr-XXXXXX")));
    artifacts.setAutoRemove(false); // retain real database/error evidence
    CHECK(artifacts.isValid());
    const auto path = [&](const char* name) { return QDir(artifacts.path()).filePath(QString::fromLatin1(name)); };
    sqlStartFailure(path("start-failure"));
    stopWhileStarting(path("stop-starting"));
    stopWhenOpened(path("stop-opened"));
    readOnce(path("read-once"));
    members(path("members"));
    changeWhileRecording(path("change-while-recording"));
    clearWhileRecording(path("clear-while-recording"));
    pushedRecording(path("pushed-recording"));
    stopAccepted(path("stop-accepted"));
    disconnectAccepted(path("disconnect-accepted"));
    fatalRefusal(path("fatal-refusal"));
    clearRecordings(path("clear-recordings"));
    clearDeep(path("clear-deep"));
    CHECK(warnings == 0);
    QTextStream(stdout) << "Watch recording checks=" << checks << " warnings=" << warnings
        << " artifacts=" << artifacts.path() << Qt::endl;
    return 0;
}
