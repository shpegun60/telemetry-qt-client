// Real localhost Watch -> owned completion -> project SQLite, no GUI. MIT.
#include "recording/WatchRecording.hpp"
#include "recording/ProjectTraces.hpp"
#include "recording/ProjectRecordings.hpp"
#include "project/ProjectState.hpp"
#include "recording/Recording.hpp"
#include "DemoDevice.hpp"
#include "Device.hpp"
#include "DeviceServer.hpp"
#include "recording/KeptAnswer.hpp"
#include "LoadProfile.hpp"
#include "device/HeldLink.hpp"
#include "recording/FailingDisk.hpp"
#include <Telemetry/UX/QtConnectionBinding.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QLocale>
#include <QtCore/QRegularExpression>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTextStream>
#include <QtCore/QThread>
#include <QtCore/QUuid>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <tuple>
#include <utility>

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
    // readMany: whether the device reads several Fields in one request.
    // watched: the Fields in the Watchlist to begin with.
    explicit Fixture(const QString& root, bool pushes = false, bool readMany = true,
                     const QStringList& watched = {QStringLiteral("Voltage"), QStringLiteral("Counter")})
    {
        CHECK(project.create(root + QStringLiteral("/project.tproj")));
        demo::DemoDevice::Options options;
        options.paused = true;
        // The checks here step in between a request and its reply (the server's own signals), so the
        // device stays on this thread.
        options.ownThread = false;
        options.readMany = readMany;
        options.deviceId = QStringLiteral("WATCH-RECORDING-CHECK");
        CHECK(device.start(options));
        CHECK(session.connectTcpReference(QStringLiteral("127.0.0.1"), device.port()));
        CHECK(await([&] { return session.ready() && provider->connected() && !session.busy() &&
            session.identityState() == host::ConnectionSession::IdentityState::Known; }));
        CHECK(session.deviceId() == options.deviceId);
        for (const auto& name : watched) {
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
// The device that is only numbers, load00/V00, load00/V01... load127/V63: as many values as the
// Watchlist holds, 8,192.
struct Load {
    Load() { emulator::load::install(); }
    ~Load() { emulator::setProfileOverride(nullptr); }
};
void fill(Fixture& f, int count)
{
    f.provider->clearWatch();
    QVariantList rows;
    for (int i = 0; i < count; ++i)
        rows << QVariantMap{{QStringLiteral("group"), QStringLiteral("load%1").arg(i / 64, 2, 10, QLatin1Char('0'))},
                            {QStringLiteral("name"), QStringLiteral("V%1").arg(i % 64, 2, 10, QLatin1Char('0'))}};
    CHECK(f.provider->addWatchBindings(rows).value(QStringLiteral("added")).toInt() == count);
    CHECK(await([&] { return !f.provider->busy(); }) && f.provider->watchCount() == count);
}
// What a run's end says, against its file. The time is that of the last read whose values are in it.
QString savedWords(const QString& path)
{
    Database db(path);
    const auto last = db.scalar(QStringLiteral("SELECT max(b.utc) FROM batches b WHERE b.run=(SELECT max(id) FROM runs) AND EXISTS "
        "(SELECT 1 FROM samples s WHERE s.run=b.run AND s.sequence=b.sequence AND s.raw IS NOT NULL)"));
    return last.isNull() ? QStringLiteral("No values were saved.")
        : QStringLiteral("Saved up to %1.").arg(QLocale().toString(QDateTime::fromMSecsSinceEpoch(last.toLongLong()),
                                                             QStringLiteral("d MMM HH:mm:ss")));
}
int savedBatches(const QString& path)
{
    Database db(path);
    return db.scalar(QStringLiteral("SELECT count(*) FROM batches WHERE run=(SELECT max(id) FROM runs)")).toInt();
}
// It ended by itself: it says that it stopped, why, and up to when its values are in the file.
void endedByItself(Fixture& f, const char* why)
{
    CHECK(await([&] { return !f.recording->busy(); }));
    const auto said = f.recording->error();
    QTextStream(stdout) << "  " << said << Qt::endl;
    CHECK(said.startsWith(QStringLiteral("Recording stopped: ")) && said.contains(QString::fromUtf8(why)));
    CHECK(said.contains(savedWords(f.path)));
    CHECK(f.recording->progress().committed == savedBatches(f.path));
    CHECK(f.recording->status() == said && f.recording->property("interrupted").toBool());
}
// The disk stopped it: it says since when nothing is recorded, why, and that it is tried again; and then the same run goes on.
void stoppedByTheDisk(Fixture& f, const char* why, const char* more = nullptr)
{
    CHECK(await([&] { return !f.recording->busy(); }));
    const auto said = f.recording->error(), run = f.recording->runId();
    QTextStream(stdout) << "  " << said << Qt::endl;
    CHECK(said.startsWith(QStringLiteral("Not recording since ") + savedWords(f.path).mid(int(qstrlen("Saved up to "))).chopped(1) + u':') && said.contains(QString::fromUtf8(why)) &&
          (!more || said.contains(QString::fromUtf8(more))));
    CHECK(f.recording->status() == said && f.recording->interrupted() && !f.recording->awaiting().isEmpty());
    const auto saved = f.recording->committed().toLongLong();
    CHECK(saved == savedBatches(f.path));
    CHECK(await([&] { return f.recording->busy() && f.recording->committed().toLongLong() >= saved + 5; }) && f.recording->runId() == run && f.recording->error().isEmpty());
    f.recording->stop();
    CHECK(await([&] { return !f.recording->busy(); }) && f.recording->accepted() == f.recording->committed());
}
// The user or the program asked for the end: nothing went wrong, and nothing says so.
void endedAsAsked(Fixture& f)
{
    CHECK(await([&] { return !f.recording->busy(); }));
    CHECK(f.recording->error().isEmpty() && !f.recording->property("interrupted").toBool());
    CHECK(f.recording->status().startsWith(QStringLiteral("History saved")));
    CHECK(f.recording->progress().accepted == f.recording->progress().committed);
}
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
    CHECK(f.recording->progress().state == RecordingStore::State::Failed);
    CHECK(f.recording->error().startsWith(QStringLiteral("Recording stopped: ")) &&
        f.recording->error().endsWith(QStringLiteral("No values were saved.")) && f.recording->status() == f.recording->error());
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
    endedAsAsked(f);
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
    CHECK(await([&] { return f.recording->status().contains(QStringLiteral("with the changed Watchlist")); }));
    const auto split = f.recording->progress().accepted; // the last of the first list may still wait to be written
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
    CHECK(await([&] { return f.recording->status().contains(QStringLiteral("with the changed Watchlist")); }));
    const auto split = f.recording->progress().accepted; // the last of the first list may still wait to be written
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
    CHECK(await([&] { return f.recording->status().contains(QStringLiteral("with the changed Watchlist")); }));
    const auto split = f.recording->progress().accepted; // the last of the first list may still wait to be written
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
// The Watchlist changes much faster than it is read: in every round eleven times between two
// reads, which used to end the recording when the read under way came back. No read is lost.
void quickEdits(const QString& root)
{
    Fixture f(root);
    f.provider->setWatchIntervalMs(0);
    int frames = 0;
    QObject callbacks;
    const auto counted = QObject::connect(f.provider, &ux::DynamicConfiguratorProvider::watchCompleted, &callbacks, [&] { ++frames; });
    CHECK(f.recording->begin(true));
    CHECK(await([&] { return f.recording->progress().committed >= 3; }));
    constexpr int rounds = 30;
    int round = 0;
    for (; round < rounds && f.provider->watchActive(); ++round) {
        // A read of the list as the round before left it may be under way now.
        const int seen = frames;
        CHECK(await([&] { return !f.provider->watchActive() || (frames > seen && f.provider->watchPending()); }));
        // A third value in and out again; an odd number, so that every round leaves another list.
        // It is read with the first two, in one request, so what is under way brings it at times.
        for (int i = 0; i < 11; ++i) {
            if (f.provider->watchCount() == 3) f.provider->removeWatch(2);
            else CHECK(f.provider->addWatchBindings({pathOf("measure", round % 4 < 2 ? "Current" : "Power")})
                           .value(QStringLiteral("added")).toInt() == 1);
        }
    }
    QTextStream(stdout) << "  11 changes between two reads: " << round << " of " << rounds << " rounds; "
        << f.recording->status() << Qt::endl;
    CHECK(round == rounds && f.provider->watchActive() && !f.recording->interrupted());
    QObject::disconnect(counted);
    f.recording->stop();
    endedAsAsked(f);
    CHECK(f.recording->unrecorded() == QStringLiteral("0") && !f.recording->hasUnsavedTerminal());
    Database db(f.path);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM samples s LEFT JOIN fields f ON f.run=s.run AND f.session=s.session AND f.id=s.field WHERE f.id IS NULL")).toInt() == 0);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM samples s JOIN fields f ON f.run=s.run AND f.session=s.session AND f.id=s.field WHERE f.path IN('measure/Current','measure/Power')")).toInt() > 0);
}
// The Plot reads values of its own beside the Watchlist. The Watchlist changes while only such a
// read is under way, and again while a read of the list between is: that read still has its list.
void quickEditsWithPlot(const QString& root)
{
    Fixture f(root);
    f.provider->setWatchIntervalMs(0);
    CHECK(f.provider->plotPaths({QStringLiteral("device/Config.Gain")}).value(QStringLiteral("status")).toString() == QStringLiteral("ok") &&
        f.provider->plotReadCount() == 1);
    CHECK(f.recording->begin(true));
    CHECK(await([&] { return f.recording->progress().committed >= 3; }));
    const auto swap = [&](const char* name) {
        if (f.provider->watchCount() == 3) f.provider->removeWatch(2);
        CHECK(f.provider->addWatchBindings({pathOf("measure", name)}).value(QStringLiteral("added")).toInt() == 1);
    };
    constexpr int rounds = 20;
    int round = 0;
    const auto ended = [&] { return !f.recording->busy() || f.recording->interrupted(); };
    for (; round < rounds && !ended(); ++round) {
        CHECK(await([&] { return ended() || (!f.provider->watchlistPending() && f.provider->watchPending()); }));
        swap(round % 2 ? "Power" : "Current");
        CHECK(await([&] { return ended() || f.provider->watchlistPending(); }));
        swap(round % 2 ? "Current" : "Power");
    }
    QTextStream(stdout) << "  the list changed beside a read of the Plot's: " << round << " of " << rounds << " rounds; "
        << f.recording->status() << Qt::endl;
    CHECK(round == rounds && f.provider->watchlistActive() && !f.recording->interrupted());
    f.recording->stop();
    endedAsAsked(f);
    CHECK(f.recording->unrecorded() == QStringLiteral("0") && !f.recording->hasUnsavedTerminal());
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
    endedAsAsked(f);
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
    endedAsAsked(f);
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
    endedByItself(f, "its response remains available to copy");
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
// Another program holds the file for a moment, and not for the thirty seconds the recording waits for it: the queue fills,
// polling stops, and the reads taken are written out after all. That is no good end: it says so once they are,
// with the time of the last one in the file, and goes on after a while.
void storageBehind(const QString& root)
{
    Fixture f(root);
    // The queue of 1.2.0, full in a moment: the program's own holds some 30,000 requests.
    RecordingLimits few;
    few.queuedItems = 128;
    f.recording->setLimits(few);
    f.recording->setRetryMs(1000);
    f.provider->setWatchIndividual(true);
    f.provider->setWatchIntervalMs(0);
    CHECK(f.recording->begin(true));
    CHECK(await([&] { return f.recording->progress().committed >= 5; }));
    {
        Database other(f.path);
        (void)other.query(QStringLiteral("BEGIN IMMEDIATE"));
        // For as long as 128 reads take here: the file is held until they have come, and the recording waits for it longer
        // than this does. By turns alone, without a pause between them.
        QElapsedTimer clock; clock.start();
        while (f.provider->watchActive() && clock.elapsed() < 20000) QCoreApplication::processEvents();
        CHECK(!f.provider->watchActive() && f.recording->busy());
        // Not settled while the reads wait: what is shown says that it stopped, and no time yet.
        CHECK(f.recording->error().isEmpty() && f.recording->property("interrupted").toBool());
        CHECK(f.recording->status().startsWith(QStringLiteral("Recording stopped: ")) &&
            !f.recording->status().contains(QStringLiteral("up to")));
        (void)other.query(QStringLiteral("ROLLBACK"));
    }
    CHECK(await([&] { return !f.recording->busy(); }));
    CHECK(f.recording->progress().state == RecordingStore::State::Finished &&
        f.recording->progress().accepted == f.recording->progress().committed && f.recording->progress().committed > 100);
    stoppedByTheDisk(f, ": the disk does not keep up with the recording. ", " Record fewer values, or less often, or on a faster disk.");
    f.once(); // the next run starts clean
}
// The file held for longer than that: the reads that waited are lost, and the time is that of the last one saved.
void storageHeld(const QString& root)
{
    Fixture f(root);
    // A second, where the program waits thirty for a file held by another.
    RecordingLimits brief;
    brief.lockedMs = 1000;
    f.recording->setLimits(brief);
    f.recording->setRetryMs(1000);
    f.provider->setWatchIntervalMs(50);
    qint64 lastAccepted = 0;
    QObject callbacks;
    const auto completions = QObject::connect(f.provider, &ux::DynamicConfiguratorProvider::watchCompleted, &callbacks,
        [&](const ux::WatchFrame& frame) { if (f.recording->progress().lastAccepted == frame.sequence) lastAccepted = frame.completed.utcMs; });
    CHECK(f.recording->begin(true));
    CHECK(await([&] { return f.recording->progress().committed >= 5; }));
    qint64 lastSaved = 0;
    {
        Database other(f.path);
        (void)other.query(QStringLiteral("BEGIN IMMEDIATE"));
        CHECK(await([&] { return !f.recording->busy(); }));
        (void)other.query(QStringLiteral("ROLLBACK"));
        lastSaved = other.scalar(QStringLiteral("SELECT max(utc) FROM batches")).toLongLong();
    }
    QObject::disconnect(completions);
    CHECK(f.recording->progress().state == RecordingStore::State::Failed &&
        f.recording->progress().accepted > f.recording->progress().committed);
    CHECK(lastSaved > 0 && lastAccepted - lastSaved > 500);
    stoppedByTheDisk(f, ": another program holds the file. ", " were not saved.");
}
// A pause of the disk at the rate this device answers at: 2,048 values with nothing between the
// reads, and a second connection that holds the file for 3 s. The polling goes on and every read
// of the pause is in the file after it.
void pauseOfTheDisk(const QString& root)
{
    const Load load;
    Fixture f(root, false, true, {});
    fill(f, 2048);
    f.provider->setWatchIntervalMs(0);
    CHECK(f.recording->begin(true));
    CHECK(await([&] { return f.recording->progress().committed >= 64; }));
    qint64 accepted = 0;
    {
        Database other(f.path);
        (void)other.query(QStringLiteral("BEGIN IMMEDIATE"));
        const auto before = f.recording->progress().accepted;
        QElapsedTimer clock;
        clock.start();
        while (f.provider->watchActive() && clock.elapsed() < 3000) QCoreApplication::processEvents();
        accepted = f.recording->progress().accepted;
        QTextStream(stdout) << "  the disk paused: read for " << clock.elapsed() << " ms, " << accepted - before
            << " requests" << (f.recording->interrupted() ? QStringLiteral("; ") + f.recording->status() : QString()) << Qt::endl;
        CHECK(f.provider->watchActive() && !f.recording->interrupted());
        (void)other.query(QStringLiteral("ROLLBACK"));
    }
    CHECK(await([&] { return f.recording->progress().committed > accepted; }, 60000));
    f.recording->stop();
    CHECK(await([&] { return !f.recording->busy(); }, 60000));
    endedAsAsked(f);
    CHECK(savedBatches(f.path) == f.recording->progress().accepted);
}
// The device goes away while it is recorded: not the user's doing.
void connectionLost(const QString& root)
{
    Fixture f(root);
    f.provider->setWatchIntervalMs(20);
    CHECK(f.recording->begin(true));
    CHECK(await([&] { return f.recording->progress().committed >= 5; }));
    f.device.stop();
    endedByItself(f, "The connection to the device was lost.");
    CHECK(!f.session.ready() && f.recording->progress().committed >= 5);
}
void lostBeforeFirstRead(const QString& root)
{
    Fixture f(root);
    QObject callbacks;
    const auto ready = QObject::connect(f.recording.get(), &WatchRecording::opened, &callbacks, [&] { f.device.stop(); });
    CHECK(f.recording->begin(true));
    endedByItself(f, "The connection to the device was lost. No values were saved.");
    QObject::disconnect(ready);
}
// Start is pressed while the device's name is still being read, as it is for a moment after every connection: the
// recording waits for it and is the device's, not that of a connection without a name.
void nameBeingRead(const QString& root)
{
    Fixture f(root);
    f.provider->setWatchIntervalMs(20);
    HeldLink link;
    CHECK(link.listen(f.device.port()));
    QObject receiver;
    bool hold = true;
    QObject::connect(&f.session, &host::ConnectionSession::stateChanged, &receiver, [&] {
        if (hold && f.session.ready()) link.hold(); // the name is asked for now, and not answered
    });
    const auto connectAgain = [&] {
        f.session.disconnect();
        CHECK(await([&] { return !f.session.ready() && !f.session.busy(); }));
        CHECK(f.session.connectTcpReference(QStringLiteral("127.0.0.1"), link.port()));
        CHECK(await([&] { return f.session.ready() && f.provider->connected(); }));
        CHECK(f.session.identityState() == host::ConnectionSession::IdentityState::Reading);
    };
    const auto runs = [&] {
        qint64 all = 0;
        for (const auto paths = ProjectRecordings::databases(f.project.rootPath()); const auto& path : paths)
            all += Database(path).scalar(QStringLiteral("SELECT count(*) FROM runs")).toLongLong();
        return all;
    };
    connectAgain();
    CHECK(f.recording->begin(true) && f.recording->busy() && f.recording->starting());
    CHECK(!await([&] { return !f.recording->busy(); }, 300) && runs() == 0);
    QTextStream(stdout) << "  " << f.recording->status() << Qt::endl;
    link.letGo();
    CHECK(await([&] { return f.recording->progress().committed >= 3; }));
    CHECK(f.session.deviceId() == QStringLiteral("WATCH-RECORDING-CHECK") && f.recording->databasePath() == f.path);
    f.recording->stop();
    endedAsAsked(f);
    CHECK(runs() == 1);
    // Stop before the name is there: nothing is recorded, and nothing begins later.
    int finished = 0;
    QObject::connect(f.recording.get(), &WatchRecording::finished, &receiver, [&] { ++finished; });
    connectAgain();
    CHECK(f.recording->begin(true) && !f.recording->begin(true));
    f.recording->stop();
    CHECK(!f.recording->busy() && f.recording->error().isEmpty() && finished == 1);
    link.letGo();
    CHECK(await([&] { return f.session.identityState() == host::ConnectionSession::IdentityState::Known; }));
    CHECK(!await([&] { return f.recording->busy(); }, 300) && runs() == 1);
    // The project is saved or renamed meanwhile: it is the same one. Another is opened: the recording was not for that.
    connectAgain();
    CHECK(f.recording->begin(true) && f.project.rename(QStringLiteral("renamed")) && f.recording->busy());
    CHECK(f.project.create(root + QStringLiteral("-other/other.tproj")) && f.project.rootPath().endsWith(QStringLiteral("-other")));
    QTextStream(stdout) << "  another project: " << f.recording->status() << Qt::endl;
    CHECK(!f.recording->busy() && f.recording->error().isEmpty() && finished == 2);
    link.letGo();
    CHECK(await([&] { return f.session.identityState() == host::ConnectionSession::IdentityState::Known; }));
    CHECK(!await([&] { return f.recording->busy(); }, 300) && runs() == 0);
    CHECK(f.project.open(root + QStringLiteral("/renamed.tproj")) && runs() == 1);
    // The device goes meanwhile: that it did not start is said, once and with the reason.
    connectAgain();
    hold = false;
    CHECK(f.recording->begin(true));
    f.device.stop();
    CHECK(await([&] { return !f.session.ready() && !f.recording->busy(); }) && runs() == 1);
    QTextStream(stdout) << "  " << f.recording->error() << Qt::endl;
    CHECK(f.recording->error() == QStringLiteral("Recording did not start: The connection to the device was lost."));
}
// The device's cable: pulled while it is recorded, and with the same device or another one at its end again. The Trend
// looks on, as the window has it.
struct Cable {
    Fixture& f;
    HeldLink link;
    QObject wired;
    demo::DemoDevice::Options options;
    HistoryReader reader;
    ProjectTraces trend{&f.project, &reader};
    QStringList told, opened;

    explicit Cable(Fixture& fixture, bool identified = true) : f(fixture)
    {
        f.provider->setWatchIntervalMs(20);
        options.paused = true;
        options.ownThread = false;
        options.deviceId = QStringLiteral("WATCH-RECORDING-CHECK");
        options.deviceName = QStringLiteral("Pump 3");
        options.withoutId = !identified;
        CHECK(link.listen(f.device.port()));
        auto* recording = f.recording.get();
        QObject::connect(recording, &WatchRecording::told, &wired, [this](const QString& line) {
            told << line;
            QTextStream(stdout) << "  Log: " << line << Qt::endl;
        });
        QObject::connect(recording, &WatchRecording::opened, &wired, [this](const QString& path, const QString& run) {
            opened << run;
            trend.begun(path, run);
        });
        QObject::connect(recording, &WatchRecording::finished, &wired, [this](const QString&) { trend.setLiveRunId({}); });
        QObject::connect(recording, &WatchRecording::changed, &wired,
                         [this, recording] { trend.awaits(recording->awaiting().isEmpty() ? QString() : recording->runId(), recording->awaitingShort()); });
        f.session.disconnect();
        CHECK(await([&] { return !f.session.ready() && !f.session.busy(); }));
        f.device.stop();
        back();
    }
    // The device is at the end of the cable, and said which one it is.
    void back(bool elsewhere = false)
    {
        CHECK(f.device.start(options));
        link.leadTo(f.device.port());
        CHECK(f.session.connectTcpReference(QStringLiteral("127.0.0.1"), elsewhere ? f.device.port() : link.port()));
        CHECK(await([&] { return f.session.ready() && f.provider->connected() && f.session.identityState() != host::ConnectionSession::IdentityState::Reading; }));
        CHECK(f.session.deviceId() == (options.withoutId ? QString() : options.deviceId));
    }
    // quiet: between two requests. One that did not finish is settled at the address it was sent to, and until then
    // the session takes no other.
    void pull(bool quiet = false)
    {
        CHECK(!quiet || await([&] { return !f.session.busy() && !f.provider->watchPending(); }));
        f.device.stop();
        CHECK(await([&] { return !f.session.ready() && !f.recording->busy(); }));
    }
    // An answer that came in the moment the disk stopped is kept to be copied, and Start is refused until somebody has put it away.
    void discards()
    {
        if (!f.recording->busy() && f.recording->hasUnsavedTerminal()) {
            CHECK(f.recording->discardUnsavedTerminal());
            ++discarded;
        }
    }
    int discarded = 0;
    // What there is to be seen where a wait came to nothing.
    bool saw(bool good, const char* what)
    {
        if (!good)
            QTextStream(stdout) << "  " << what << ": busy " << f.recording->busy() << ", saved " << f.recording->committed() << " of " << f.recording->accepted() << ", unsaved " << f.recording->hasUnsavedTerminal()
                                << ", polled " << f.provider->watchActive() << ", connected " << f.session.ready() << ", identity " << int(f.session.identityState()) << ", to recover " << f.session.recoveryRequired()
                                << ", \"" << f.session.lastError() << "\"; waits \"" << f.recording->awaiting() << "\", refused \"" << f.recording->refusal() << "\", error \"" << f.recording->error() << "\"" << Qt::endl;
        return good;
    }
    void records()
    {
        discards();
        const auto before = f.recording->progress().committed;
        CHECK(f.recording->begin(true) || f.recording->busy());
        CHECK(await([&] { return f.recording->progress().committed != before && f.recording->progress().committed >= 5; }));
    }
    // Neither polled nor recorded, for a while.
    bool still()
    {
        return !await([&] { return f.recording->busy() || f.provider->watchActive() || f.provider->watchPending(); }, 400);
    }
    void ends()
    {
        f.recording->stop();
        endedAsAsked(f);
    }
    qint64 runs() const
    {
        qint64 all = 0;
        for (const auto paths = ProjectRecordings::databases(f.project.rootPath()); const auto& path : paths)
            all += Database(path).scalar(QStringLiteral("SELECT count(*) FROM runs")).toLongLong();
        return all;
    }
    QVariantMap entry() { return trend.runs().value(0).toMap(); }
};
QString reasonsOf(const QString& path)
{
    return Database(path).scalar(QStringLiteral("SELECT group_concat(reason) FROM (SELECT reason FROM events WHERE kind='session' ORDER BY run,session)")).toString();
}
// Somebody has to connect again, so that is what every sentence about it says.
const auto waitsAtTheFoot = QStringLiteral("The recording goes on once you connect to the device again.");
// The connection breaks off while the Watchlist is polled, and the same device comes back: its run goes on by itself, as
// one more session, with a hole in it that is as long as the device was away and has its reason in the file. Whatever
// address it is at, and though the connection breaks again before a value came. After Stop nothing goes on.
void goesOnWithItsDevice(const QString& root)
{
    Fixture f(root);
    Cable cable(f);
    // Details holds a Field: it is read once when the device is back, and the recording waits for that.
    CHECK(f.provider->selectEndpoint(endpoint(f.provider->endpoints(), QStringLiteral("Voltage"))));
    CHECK(await([&] { return !f.provider->busy(); }));
    cable.records();
    CHECK(await([&] { return !cable.trend.busy() && cable.trend.runs().size() == 1; }));
    int shownAnew = 0;
    // That it is shown at all is told a turn after it is in the list.
    (void)await([] { return false; }, 100);
    QObject::connect(&cable.trend, &RecordedTraces::runChanged, &cable.wired, [&] { ++shownAnew; });
    const auto run = f.recording->runId();
    CHECK(f.recording->awaiting().isEmpty() && !f.recording->asks());
    cable.pull();
    const auto first = f.recording->committed().toLongLong();
    QTextStream(stdout) << "  " << f.recording->error() << Qt::endl << "  " << f.recording->awaiting() << Qt::endl;
    CHECK(f.recording->error().startsWith(QStringLiteral("Recording stopped: The connection to the device was lost. Saved up to ")) &&
          f.recording->error().endsWith(QStringLiteral(" It goes on once you connect to the device again.")));
    CHECK(f.recording->awaiting() == waitsAtTheFoot && !f.recording->asks() && cable.still());
    CHECK(await([&] { return cable.entry().value(QStringLiteral("detail")) == QStringLiteral("Goes on once you connect to the device again"); }));
    cable.back();
    CHECK(await([&] { return f.recording->busy() && f.recording->committed().toLongLong() >= first + 5; }));
    QTextStream(stdout) << "  " << f.recording->status() << Qt::endl;
    CHECK(f.recording->runId() == run && f.recording->error().isEmpty() && !f.recording->interrupted() && f.recording->awaiting().isEmpty());
    CHECK(f.recording->status().contains(QStringLiteral(", when the device was back · ")) && cable.told.size() == 1 &&
          cable.told[0].startsWith(QStringLiteral("The recording goes on: the device is back. Nothing was recorded from ")));
    // Away again, and once more as soon as it is back.
    cable.pull();
    const auto again = QObject::connect(f.recording.get(), &WatchRecording::opened, &cable.wired, [&] { f.device.stop(); });
    cable.back();
    CHECK(await([&] { return cable.opened.size() == 3 && !f.recording->busy() && !f.session.ready(); }));
    QObject::disconnect(again);
    CHECK(!f.recording->awaiting().isEmpty() && f.recording->error().contains(QStringLiteral("Saved up to ")));
    const auto second = f.recording->committed().toLongLong();
    cable.back();
    CHECK(await([&] { return f.recording->busy() && f.recording->committed().toLongLong() >= second + 5; }));
    // And at another address: when the next request had gone out already, once more from the old one.
    int breaks = 3;
    for (cable.pull(true); f.session.recoveryRequired(); cable.pull(true)) {
        const auto saved = f.recording->committed().toLongLong();
        cable.back();
        CHECK(++breaks < 20 && cable.saw(await([&] { return f.recording->busy() && f.recording->committed().toLongLong() >= saved + 5; }), "back at its address"));
    }
    const auto third = f.recording->committed().toLongLong();
    cable.back(true);
    CHECK(cable.saw(await([&] { return f.recording->busy() && f.recording->committed().toLongLong() >= third + 5; }), "at another address"));
    cable.ends();
    CHECK(cable.opened == QStringList(breaks + 2, run) && f.recording->accepted() == f.recording->committed());
    CHECK(reasonsOf(f.path) == QStringLiteral("admission") + QStringLiteral(",connection").repeated(breaks + 1) && cable.runs() == 1);
    {
        Database db(f.path);
        CHECK(db.scalar(QStringLiteral("SELECT state FROM runs")).toString() == QStringLiteral("closed"));
        CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM batches")).toLongLong() == f.recording->committed().toLongLong());
        CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM batches WHERE session=1")).toLongLong() == first);
        // Mostly no value came in the session that broke at once; where one did, that is a piece of the run with a break on each side.
        // A request without an answer is in the file as well, and is none.
        breaks = db.scalar(QStringLiteral("SELECT count(DISTINCT session) FROM samples WHERE raw IS NOT NULL")).toInt() - 1;
        CHECK(db.scalar(QStringLiteral("SELECT (SELECT min(start_ns) FROM batches WHERE session=2)-(SELECT max(end_ns) FROM batches WHERE session=1)")).toLongLong() > 400'000'000);
    }
    // One run in the Trend, with its breaks and why; what is shown stayed as it was.
    CHECK(await([&] { return !cable.trend.busy() && cable.entry().value(QStringLiteral("breaks")).toList().size() == breaks; }));
    QTextStream(stdout) << "  " << cable.entry().value(QStringLiteral("title")).toString() << "; " << cable.entry().value(QStringLiteral("detail")).toString() << Qt::endl;
    for (const auto holes = cable.entry().value(QStringLiteral("breaks")).toList(); const auto& each : holes)
        CHECK(each.toMap().value(QStringLiteral("why")) == QStringLiteral("no connection"));
    CHECK(cable.trend.runs().size() == 1 && shownAnew == 0);
    // Stopped by hand: it is over, whatever the connection does.
    const auto lines = cable.told.size();
    cable.pull();
    CHECK(f.recording->awaiting().isEmpty() && f.recording->error().isEmpty());
    cable.back();
    CHECK(cable.still() && cable.runs() == 1 && cable.told.size() == lines);
}
// What ends the wait: Stop, another project though the first one is opened again, the person's word. And what was no
// recording that goes on: a single read, a connection closed by hand.
void goesOnNoMore(const QString& root)
{
    Fixture f(root);
    Cable cable(f);
    const auto over = [&](int line) {
        const auto runs = cable.runs();
        cable.back();
        const bool good = cable.still() && cable.runs() == runs && cable.told.isEmpty() && f.recording->awaiting().isEmpty();
        check(good, "nothing goes on", line);
        CHECK(!f.recording->status().contains(QStringLiteral("goes on")));
    };
    cable.records();
    cable.pull();
    CHECK(!f.recording->awaiting().isEmpty());
    f.recording->stop();
    over(__LINE__);
    cable.records();
    cable.pull();
    f.recording->letGo();
    over(__LINE__);
    cable.records();
    cable.pull();
    CHECK(!f.recording->awaiting().isEmpty() && f.project.create(root + QStringLiteral("-other/other.tproj")));
    CHECK(f.recording->awaiting().isEmpty() && f.recording->error().isEmpty());
    CHECK(f.project.open(root + QStringLiteral("/project.tproj")));
    over(__LINE__);
    cable.records();
    f.session.disconnect();
    CHECK(await([&] { return !f.recording->busy() && !f.session.busy(); }));
    f.device.stop();
    CHECK(f.recording->awaiting().isEmpty() && f.recording->error().isEmpty());
    over(__LINE__);
    // A single read that no answer came to.
    cable.link.hold();
    CHECK(f.recording->begin(false) && await([&] { return f.provider->watchPending(); }));
    cable.pull();
    CHECK(f.recording->interrupted() && f.recording->awaiting().isEmpty());
    over(__LINE__);
}
// Another device is there: nothing goes on, and one line says why. By its ID, though its firmware is the same; and by
// what it describes, though the ID is. Its own run is not for it either once another one was there.
void goesOnWithNoOther(const QString& root)
{
    Fixture f(root);
    Cable cable(f);
    const auto same = cable.options;
    const auto refused = [&](const char* words, int line) {
        check(cable.still() && cable.told.size() == 1 && cable.told[0].startsWith(QStringLiteral("The recording does not go on: ")) &&
              cable.told[0].contains(QString::fromUtf8(words)) && f.recording->awaiting().isEmpty() && !f.recording->asks(), words, line);
        // In the window as well, not in the Log alone.
        CHECK(f.recording->error().startsWith(QStringLiteral("Recording stopped: ")) && !f.recording->error().contains(QStringLiteral("goes on")) &&
              f.recording->error().contains(QStringLiteral(" It does not go on: ")) && f.recording->error().contains(QString::fromUtf8(words)));
        cable.told.clear();
    };
    cable.records();
    cable.pull();
    cable.options.deviceId = QStringLiteral("ANOTHER-ONE");
    cable.options.deviceName = QStringLiteral("Pump 4");
    cable.back();
    refused("this is Pump 4, ID ANOTHER-ONE, and what was recorded is Pump 3, ID WATCH-RECORDING-CHECK.", __LINE__);
    CHECK(cable.runs() == 1);
    cable.pull();
    cable.options = same;
    cable.back();
    CHECK(cable.still() && cable.told.isEmpty() && cable.runs() == 1);
    // Its file was removed meanwhile.
    cable.records();
    cable.pull();
    cable.trend.closeDatabase();
    bool removed = false;
    cable.reader.release(f.project.rootPath(), [&] { removed = QFile::remove(f.path); });
    CHECK(await([&] { return removed; }));
    cable.back();
    refused("its file is not there any more.", __LINE__);
    CHECK(cable.runs() == 0);
    // The same device with another firmware.
    cable.records();
    cable.pull();
    {
        Load load;
        cable.back();
        refused("the device describes other values than before, as with another firmware.", __LINE__);
        cable.pull();
    }
    cable.back();
    CHECK(cable.still() && cable.told.isEmpty() && cable.runs() == 1);
}
// A device that says no ID may be the same one and may not: it is asked, and nothing is read or recorded before the
// answer. Asked anew for every connection; Start is an answer too, and begins another run.
void goesOnWhenTold(const QString& root)
{
    Fixture f(root);
    Cable cable(f, false);
    const auto asked = [&](int line) {
        const auto saved = f.recording->committed();
        const auto run = f.recording->runId();
        CHECK(await([&] { return f.recording->asks(); }));
        const bool good = cable.still() && f.recording->asks() && f.recording->committed() == saved && f.recording->runId() == run &&
            f.recording->awaiting().startsWith(QStringLiteral("Is this the device that was recorded until ")) &&
            f.recording->awaiting().endsWith(QStringLiteral("? It says no ID.")) && f.recording->error().endsWith(QStringLiteral(" is asked at the foot of the window."));
        if (!good)
            QTextStream(stdout) << "  asks " << f.recording->asks() << ", saved " << f.recording->committed() << " of " << saved << ": " << f.recording->error() << Qt::endl;
        check(good, "asked, and nothing recorded", line);
    };
    cable.records();
    const auto run = f.recording->runId(), file = f.recording->databasePath();
    const auto first = f.recording->committed().toLongLong();
    cable.pull();
    CHECK(!f.recording->asks() && f.recording->awaiting() == waitsAtTheFoot);
    cable.back();
    QTextStream(stdout) << "  " << f.recording->awaiting() << Qt::endl;
    asked(__LINE__);
    cable.pull();
    CHECK(!f.recording->asks() && !f.recording->awaiting().isEmpty());
    f.recording->goOn(); // nobody is asked now
    cable.back();
    asked(__LINE__);
    f.recording->goOn();
    CHECK(await([&] { return f.recording->busy() && f.recording->committed().toLongLong() >= first + 5; }));
    CHECK(f.recording->runId() == run && f.recording->databasePath() == file);
    CHECK(!f.recording->asks() && f.recording->awaiting().isEmpty());
    CHECK(cable.told.size() == 1);
    cable.pull();
    CHECK(reasonsOf(file) == QStringLiteral("admission,connection") && cable.runs() == 1);
    // No.
    cable.back();
    asked(__LINE__);
    f.recording->letGo();
    CHECK(!f.recording->asks() && cable.still() && cable.runs() == 1 && cable.told.size() == 1);
    // Start, while it is asked: a run of its own, and the one before is over.
    cable.records();
    CHECK(f.recording->runId() != run);
    cable.pull();
    cable.back();
    asked(__LINE__);
    CHECK(await([&] { return cable.entry().value(QStringLiteral("detail")) == QStringLiteral("Whether it goes on is asked at the foot of the window"); }));
    const auto left = f.recording->runId();
    cable.records();
    CHECK(f.recording->runId() != left && !f.recording->asks() && f.recording->awaiting().isEmpty());
    CHECK(cable.told.size() == 2 && cable.told[1] == QStringLiteral("The recording does not go on: another one was started."));
    cable.ends();
    CHECK(cable.runs() == 3 && cable.told.size() == 2);
}
// The values say something about whose they are, so they are read while it is asked, and as often as one likes: nothing of
// that is recorded, the question stays with its time, and the answer holds though such a read is on its way.
void readWhileAsked(const QString& root)
{
    Fixture f(root);
    Cable cable(f, false);
    int completed = 0;
    QObject::connect(f.provider, &ux::DynamicConfiguratorProvider::watchCompleted, &cable.wired, [&](const ux::WatchFrame&) { ++completed; });
    // Nobody is there: what is missing is said, and the run waits as before.
    cable.records();
    const auto run = f.recording->runId();
    cable.pull();
    // Whoever pressed hears why not, and the run that waits keeps its words: Start is no other matter.
    for (const bool polling : {false, true})
        CHECK(!f.recording->begin(polling) && f.recording->refusal() == QStringLiteral("Connect to a device first.") && f.recording->awaiting() == waitsAtTheFoot &&
              f.recording->interrupted() && f.recording->error().startsWith(QStringLiteral("Recording stopped: The connection to the device was lost. Saved up to ")) &&
              f.recording->error().endsWith(QStringLiteral(" It goes on once you connect to the device again.")));
    cable.back();
    CHECK(await([&] { return f.recording->asks(); }));
    const auto question = f.recording->awaiting(), saved = f.recording->committed();
    for (int i = 1; i <= 3; ++i) {
        const int before = completed;
        CHECK(f.recording->begin(false) && !f.recording->busy());
        CHECK(await([&] { return completed > before && !f.provider->watchActive() && !f.provider->watchPending(); }));
        CHECK(cable.still() && f.recording->asks() && f.recording->awaiting() == question && f.recording->committed() == saved &&
              f.recording->runId() == run && cable.runs() == 1 && reasonsOf(f.recording->databasePath()) == QStringLiteral("admission"));
        CHECK(cable.told.size() == i && cable.told.back() == QStringLiteral("The values are read and not recorded: whether the recording goes on is not decided yet."));
    }
    // Stop, while such a read is on its way, ends that alone.
    cable.link.hold();
    CHECK(f.recording->begin(false) && f.provider->watchActive());
    f.recording->stop();
    CHECK(f.recording->asks() && f.recording->awaiting() == question);
    cable.link.letGo();
    CHECK(await([&] { return !f.provider->watchPending() && !f.provider->watchActive(); }) && f.recording->asks());
    // Yes, while one is.
    cable.link.hold();
    CHECK(f.recording->begin(false) && f.provider->watchPending());
    f.recording->goOn();
    CHECK(cable.still() == false && !f.recording->busy() && !f.recording->asks() && f.recording->awaiting() == waitsAtTheFoot);
    cable.link.letGo();
    CHECK(await([&] { return f.recording->busy() && f.recording->committed().toLongLong() >= saved.toLongLong() + 5; }));
    CHECK(f.recording->runId() == run && f.recording->error().isEmpty());
    cable.ends();
    CHECK(reasonsOf(f.recording->databasePath()) == QStringLiteral("admission,connection") && cable.runs() == 1);
}
// Another program has the file just as the device comes back: it is waited for as in the middle of a run, and said; the
// run goes on then. Stop or another break ends the waiting. After half a minute it is let go and asked for again every ten
// seconds, in words that a person knows, and the night goes on in the same run once the file is free.
void fileHeldAtReturn(const QString& root)
{
    Fixture f(root);
    Cable cable(f);
    cable.records();
    const auto run = f.recording->runId();
    cable.pull();
    const auto first = f.recording->committed().toLongLong();
    const auto waits = [&] { return await([&] { return !f.recording->held().isEmpty(); }); };
    {
        Database other(f.path);
        const auto sessions = [&] { return other.scalar(QStringLiteral("SELECT count(*) FROM sessions")).toInt(); };
        (void)other.query(QStringLiteral("BEGIN IMMEDIATE"));
        cable.back();
        CHECK(waits());
        QTextStream(stdout) << "  " << f.recording->status() << Qt::endl;
        CHECK(f.recording->busy() && !f.provider->watchActive() && f.recording->error().isEmpty() && f.recording->status().contains(f.recording->held()));
        (void)await([] { return false; }, 1500);
        CHECK(f.recording->busy() && f.recording->error().isEmpty() && cable.told.isEmpty());
        // The connection goes once more while it waits, and the device is back again.
        cable.pull();
        CHECK(f.recording->awaiting() == waitsAtTheFoot && sessions() == 1);
        cable.back();
        CHECK(waits() && f.recording->busy());
        (void)other.query(QStringLiteral("ROLLBACK"));
        CHECK(await([&] { return f.recording->committed().toLongLong() >= first + 5; }));
        CHECK(f.recording->runId() == run && f.recording->held().isEmpty() && cable.told.size() == 1 && sessions() == 2);
        cable.pull();
        // Stop: nothing waits any more, and nothing was written.
        (void)other.query(QStringLiteral("BEGIN IMMEDIATE"));
        cable.back();
        CHECK(waits());
        f.recording->stop();
        CHECK(await([&] { return !f.recording->busy(); }) && f.recording->error().isEmpty() && f.recording->awaiting().isEmpty() && cable.still());
        (void)other.query(QStringLiteral("ROLLBACK"));
        CHECK(sessions() == 2);
    }
    CHECK(await([&] { return !cable.trend.busy() && cable.entry().value(QStringLiteral("breaks")).toList().size() == 1; }));
    // For longer than that.
    cable.records();
    const auto longer = f.recording->runId();
    cable.pull();
    RecordingLimits brief;
    brief.lockedMs = 2000;
    f.recording->setLimits(brief);
    f.recording->setRetryMs(500);
    const auto saved = f.recording->committed().toLongLong();
    {
        Database other(f.path);
        (void)other.query(QStringLiteral("BEGIN IMMEDIATE"));
        cable.back();
        CHECK(waits() && await([&] { return !f.recording->busy(); }));
        QTextStream(stdout) << "  " << f.recording->error() << Qt::endl << "  " << f.recording->awaiting() << Qt::endl;
        CHECK(f.recording->error().startsWith(QStringLiteral("Not recording since ")) && f.recording->error().contains(QStringLiteral(": another program holds the file. ")) &&
              f.recording->error().contains(QStringLiteral("tried again every 10 s, and goes on in the same run")) && !f.recording->error().contains(QStringLiteral("locked")));
        CHECK(QRegularExpression(QStringLiteral("^Not recording since \\d\\d:\\d\\d:\\d\\d: another program holds the file\\. Tried again every 10 s\\.$")).match(f.recording->awaiting()).hasMatch());
        const auto said = f.recording->error();
        bool other_words = false;
        QObject::connect(f.recording.get(), &WatchRecording::changed, &cable.wired, [&] { other_words = other_words || f.recording->busy() || f.recording->error() != said; });
        (void)await([] { return false; }, 4000);
        CHECK(!other_words && !f.recording->awaiting().isEmpty());
        QObject::disconnect(f.recording.get(), &WatchRecording::changed, &cable.wired, nullptr);
        QObject::connect(f.recording.get(), &WatchRecording::changed, &cable.wired, [&cable, recording = f.recording.get()] {
            cable.trend.awaits(recording->awaiting().isEmpty() ? QString() : recording->runId(), recording->awaitingShort());
        });
        (void)other.query(QStringLiteral("ROLLBACK"));
    }
    CHECK(await([&] { return f.recording->busy() && f.recording->committed().toLongLong() >= saved + 5; }));
    CHECK(f.recording->runId() == longer && f.recording->error().isEmpty() && f.recording->status().contains(QStringLiteral("when the file could be written again")));
    CHECK(cable.told.back().startsWith(QStringLiteral("The recording goes on: the file can be written again. ")));
    cable.ends();
    CHECK(reasonsOf(f.path).endsWith(QStringLiteral(",stopped:locked")));
    CHECK(await([&] { return !cable.trend.busy() && cable.entry().value(QStringLiteral("breaks")).toList().size() == 1; }) &&
          cable.entry().value(QStringLiteral("breaks")).toList()[0].toMap().value(QStringLiteral("why")) == QStringLiteral("another program held the file"));
}
// The disk stops it in the middle: it is full, or another program holds the file for longer than is waited for. It is asked
// again every ten seconds, and the same run goes on, with the reason in the file; so it does when the device went meanwhile.
// Stop ends that, and Start begins another run, also in the moment in which the disk is asked.
void diskStops(const QString& root)
{
    CHECK(FailingDisk::install());
    Fixture f(root);
    Cable cable(f);
    f.recording->setRetryMs(300);
    const auto stops = [&](int code, const char* words, int line) {
        cable.told.clear();
        FailingDisk::code = code;
        const auto expected = QStringLiteral(": ") + QString::fromUtf8(words) + QStringLiteral(". ");
        check(await([&] { return !f.recording->busy() && !f.recording->awaiting().isEmpty(); }) && f.recording->error().startsWith(QStringLiteral("Not recording since ")) &&
              f.recording->error().contains(expected) && f.recording->awaiting().contains(expected) && f.recording->interrupted(), words, line);
        QTextStream(stdout) << "  " << f.recording->error() << Qt::endl << "  " << f.recording->awaiting() << Qt::endl;
        CHECK(!f.recording->error().contains(QStringLiteral("SQLite")) && f.recording->errorDetail().contains(QStringLiteral("what it is")));
        CHECK(!await([&] { return f.recording->busy() || f.provider->watchActive() || f.recording->error().isEmpty(); }, 1500) && cable.told.isEmpty());
    };
    const auto goesOn = [&](const QString& run, int line) {
        FailingDisk::code = 0;
        const auto saved = f.recording->committed().toLongLong();
        check(await([&] { return f.recording->busy() && f.recording->committed().toLongLong() >= saved + 5; }) && f.recording->runId() == run && f.recording->error().isEmpty() &&
              f.recording->awaiting().isEmpty() && f.recording->accepted().toLongLong() >= f.recording->committed().toLongLong() &&
              f.recording->unrecorded() == QStringLiteral("0"), "the same run goes on", line);
    };
    cable.records();
    const auto run = f.recording->runId();
    stops(13, "the disk is full", __LINE__);
    CHECK(f.recording->error().contains(QStringLiteral(" Make room on ")));
    CHECK(await([&] { return cable.entry().value(QStringLiteral("detail")) == QStringLiteral("Not recording: the disk is full"); }));
    goesOn(run, __LINE__);
    CHECK(cable.told.size() == 1 && cable.told[0].startsWith(QStringLiteral("The recording goes on: the file can be written again. Nothing was recorded from ")));
    stops(8, "the file may not be written", __LINE__);
    CHECK(f.recording->error().contains(QStringLiteral(" Look whether ")));
    goesOn(run, __LINE__);
    stops(5, "another program holds the file", __LINE__);
    // The device goes, too: it is what is waited for first, and what it broke off for stays the disk's.
    f.device.stop();
    // An attempt of the disk may be under way in that moment: until it has come back nothing is waited for.
    CHECK(await([&] { return !f.session.ready() && f.recording->awaiting() == waitsAtTheFoot && f.recording->deviceWanted(); }));
    FailingDisk::code = 0;
    CHECK(!await([&] { return f.recording->busy(); }, 1000));
    cable.back();
    goesOn(run, __LINE__);
    CHECK(reasonsOf(f.path) == QStringLiteral("admission,stopped:full,stopped:readonly,stopped:locked"));
    // Stop.
    stops(13, "the disk is full", __LINE__);
    f.recording->stop();
    FailingDisk::code = 0;
    CHECK(await([&] { return !f.recording->busy(); }) && cable.still() && f.recording->awaiting().isEmpty() && cable.runs() == 1);
    // Start, twenty times at whatever moment of the asking: another run, and the one before is over.
    for (int i = 0; i < 20; ++i) {
        cable.records();
        const auto before = f.recording->runId();
        FailingDisk::code = 13;
        CHECK(await([&] { return !f.recording->busy() && !f.recording->awaiting().isEmpty(); }));
        cable.told.clear();
        (void)await([] { return false; }, 280 + 3 * i);
        FailingDisk::code = 0;
        cable.discards();
        CHECK(f.recording->begin(true) || !f.recording->refusal().isEmpty() || f.recording->runId() == before);
        CHECK(cable.saw(await([&] { return f.recording->busy() && f.recording->committed().toLongLong() >= 3 && f.provider->watchActive(); }), "Start while the disk is asked"));
        f.recording->stop();
        CHECK(await([&] { return !f.recording->busy(); }) && f.recording->error().isEmpty());
    }
    QTextStream(stdout) << "  answers kept to be copied, and put away: " << cable.discarded << Qt::endl;
    CHECK(cable.still() && Database(f.path).scalar(QStringLiteral("SELECT count(*) FROM runs WHERE state='open'")).toInt() == 0);
}
// An answer that the disk did not take is kept with its own words while the run goes on: a second one beside it, what has no
// room any more counted, and none of them ends the run at the next break. Discard is refused only while a run is ending.
void keptAnswers(const QString& root)
{
    CHECK(FailingDisk::install());
    Fixture f(root);
    Cable cable(f);
    f.recording->setRetryMs(300);
    CHECK(f.provider->watchCount() >= 2);
    f.provider->setWatchIndividual(true);
    const auto ready = [](const std::function<bool()>& done) { return await(done); };
    const auto array = [&] { return QJsonDocument::fromJson(f.recording->unsavedTerminalJson().toUtf8()).array().size(); };
    const auto stops = [&] { stopWithAnAnswer(*f.provider, *f.recording, ready); };
    const auto goesOn = [&] {
        FailingDisk::code = 0;
        const auto saved = f.recording->committed().toLongLong();
        return cable.saw(await([&] { return f.recording->busy() && f.recording->committed().toLongLong() >= saved + 5; }), "goes on over a kept answer");
    };
    CHECK(f.recording->unsavedWords().isEmpty() && !f.recording->unsavedDiscardable() && !f.recording->discardUnsavedTerminal());
    cable.records();
    const auto run = f.recording->runId();
    stops();
    QTextStream(stdout) << "  " << f.recording->unsavedWords() << Qt::endl;
    CHECK(f.recording->hasUnsavedTerminal() && f.recording->unsavedWords().contains(QStringLiteral(", with 1 reading, is not in the recording that began at ")) &&
          f.recording->unsavedWords().endsWith(QStringLiteral(" The disk is full.")));
    CHECK(goesOn() && f.recording->error().isEmpty() && f.recording->unsavedWords().contains(QStringLiteral(" The recording went on at ")));
    // The device goes and comes: what is kept of before has had its say, and the run goes on.
    cable.pull();
    cable.back();
    CHECK(goesOn() && f.recording->runId() == run && f.recording->hasUnsavedTerminal());
    // A second one beside it, each with its own sentence, and both to be copied; then there is no room for more.
    stops();
    QTextStream(stdout) << "  " << f.recording->unsavedWords() << Qt::endl;
    CHECK(array() == 2 && f.recording->unsavedWords().count(QStringLiteral("The answer of ")) == 2 && f.recording->unsavedWords().count(QStringLiteral("The recording went on at ")) == 1);
    CHECK(goesOn() && f.recording->unsavedWords().count(QStringLiteral("The recording went on at ")) == 2);
    f.recording->setKeptMost(2);
    stops();
    QTextStream(stdout) << "  " << f.recording->unsavedWords() << Qt::endl;
    CHECK(array() == 2 && f.recording->unsavedWords().endsWith(QStringLiteral("\n1 more answer, with 1 reading, came after that and could not be kept.")));
    // Put away while the recording goes on, and nothing of it is missing. While it ends it has to wait.
    CHECK(goesOn() && f.recording->busy() && f.recording->unsavedDiscardable() && f.recording->discardUnsavedTerminal() && f.recording->busy());
    CHECK(!f.recording->hasUnsavedTerminal() && f.recording->unsavedWords().isEmpty() && f.recording->unsavedTerminalJson().isEmpty());
    stops();
    CHECK(f.recording->hasUnsavedTerminal() && goesOn());
    // That it has to wait is told with Stop itself: Discard would be lit for a moment, and do nothing.
    int waits = 0;
    const auto telling = QObject::connect(f.recording.get(), &WatchRecording::changed, f.recording.get(), [&] { waits += !f.recording->unsavedDiscardable(); });
    f.recording->stop();
    CHECK(waits > 0 && QObject::disconnect(telling));
    CHECK(f.recording->busy() && !f.recording->unsavedDiscardable() && !f.recording->discardUnsavedTerminal() && f.recording->hasUnsavedTerminal());
    CHECK(await([&] { return !f.recording->busy(); }) && f.recording->error().isEmpty() && f.recording->unsavedDiscardable() && f.recording->discardUnsavedTerminal());
    CHECK(f.recording->accepted() == f.recording->committed() && cable.runs() == 1 && cable.still());
}
// What the Log counts when no value came between two breaks: one hole, from the last reading on, as the list has it; and
// where none ever came, from the first break on.
void breaksWithoutAValue(const QString& root)
{
    Fixture f(root);
    Cable cable(f);
    const auto breaksAtOnce = [&](int times) {
        const auto at = QObject::connect(f.recording.get(), &WatchRecording::opened, &cable.wired, [&] { f.device.stop(); });
        for (int i = 0; i < times; ++i) {
            const auto opened = cable.opened.size();
            cable.back();
            CHECK(await([&] { return cable.opened.size() == opened + 1 && !f.recording->busy() && !f.session.ready(); }));
        }
        QObject::disconnect(at);
    };
    const auto missing = [&] {
        const auto found = QRegularExpression(QStringLiteral("It broke off (\\d+) times since (\\S+), and (\\S+) s are missing in all\\. ")).match(cable.told.back());
        QTextStream(stdout) << "  " << cable.told.back() << Qt::endl;
        CHECK(found.hasMatch() && QRegularExpression(QStringLiteral("^\\d\\d:\\d\\d:\\d\\d$")).match(found.captured(2)).hasMatch());
        return std::pair(found.captured(1).toInt(), QLocale().toDouble(found.captured(3)));
    };
    // Nothing answers from the first moment on.
    cable.link.hold();
    CHECK(f.recording->begin(true) && await([&] { return f.provider->watchPending(); }));
    QElapsedTimer clock;
    clock.start();
    cable.pull();
    breaksAtOnce(2);
    auto [times, seconds] = missing();
    CHECK(times == 2 && seconds > 0 && seconds * 1000 <= double(clock.elapsed()) + 100);
    f.recording->letGo();
    cable.told.clear();
    cable.back();
    cable.records();
    cable.pull();
    breaksAtOnce(3);
    const auto saved = f.recording->committed().toLongLong();
    cable.back();
    CHECK(await([&] { return f.recording->committed().toLongLong() >= saved + 5; }));
    std::tie(times, seconds) = missing();
    cable.ends();
    CHECK(await([&] { return !cable.trend.busy() && !cable.entry().value(QStringLiteral("breaks")).toList().isEmpty(); }));
    double all = 0;
    for (const auto holes = cable.entry().value(QStringLiteral("breaks")).toList(); const auto& each : holes)
        all += (each.toMap().value(QStringLiteral("toUtcMs")).toDouble() - each.toMap().value(QStringLiteral("fromUtcMs")).toDouble()) / 1000;
    QTextStream(stdout) << "  the list has " << all << " s" << Qt::endl;
    CHECK(times == 4 && std::abs(seconds - all) < 0.7);
}
// Nothing comes for a while though the connection stands: this program stood still, or the computer slept, also where the steady
// clock stood still with it (Linux). The same run goes on, with a break and its reason where a straight line stood; a shorter wait
// is none, and neither is an answer that takes long, for that is the device's own pace.
void nothingCame(const QString& root)
{
    qint64 slept = 5'000'000'000;
    telemetry::recording::detail::setSleptClock([&slept] { return slept; });
    const struct Awake {
        ~Awake() { telemetry::recording::detail::setSleptClock({}); }
    } awake;
    Fixture f(root);
    Cable cable(f);
    cable.records();
    const auto run = f.recording->runId();
    const auto goesOn = [&] {
        const auto saved = f.recording->committed().toLongLong();
        return await([&] { return f.recording->busy() && f.recording->committed().toLongLong() >= saved + 5; });
    };
    const auto between = [&] { return await([&] { return !f.session.busy() && !f.provider->watchPending(); }); };
    cable.link.hold();
    (void)await([] { return false; }, 6500);
    cable.link.letGo();
    CHECK(goesOn() && between());
    QThread::msleep(2000);
    CHECK(goesOn() && between());
    QThread::msleep(6500);
    CHECK(goesOn() && between());
    slept += 3600ll * 1'000'000'000;
    CHECK(goesOn());
    CHECK(f.recording->busy() && f.recording->runId() == run && f.recording->error().isEmpty() && f.recording->unrecorded() == QStringLiteral("0") && cable.told.isEmpty());
    f.recording->stop();
    CHECK(await([&] { return !f.recording->busy(); }));
    CHECK(await([&] { return !cable.trend.busy() && !cable.entry().value(QStringLiteral("breaks")).toList().isEmpty(); }));
    const auto holes = cable.entry().value(QStringLiteral("breaks")).toList();
    QList<double> lasted;
    for (const auto& each : holes) {
        const auto hole = each.toMap();
        lasted << (hole.value(QStringLiteral("toUtcMs")).toDouble() - hole.value(QStringLiteral("fromUtcMs")).toDouble()) / 1000;
        QTextStream(stdout) << "  a break of " << lasted.back() << " s: " << hole.value(QStringLiteral("why")).toString() << Qt::endl;
        CHECK(hole.value(QStringLiteral("why")) == QStringLiteral("nothing came") && !hole.value(QStringLiteral("wrong")).toBool());
    }
    CHECK(reasonsOf(f.path) == QStringLiteral("admission,silence,silence") && cable.runs() == 1);
    CHECK(lasted.size() == 2 && lasted[0] > 6.3 && lasted[0] < 9 && lasted[1] >= 3600 && lasted[1] < 3603);
}
// The Watchlist is emptied while it is recorded, or has only a value left that this device lacks, and nothing is asked for: that is
// no silence of the device. With the same values again the run goes on as it was; with other ones there is one session more, with its
// readings and its own reason.
void nothingAsked(const QString& root)
{
    for (const auto* what : {"the same values", "another value", "the same values, and one left that the device lacks"}) {
        const bool same = qstrcmp(what, "another value") != 0, lacks = qstrlen(what) > 20;
        const auto folder = root + QLatin1Char('/') + (lacks ? QStringLiteral("lacks") : same ? QStringLiteral("same") : QStringLiteral("other"));
        CHECK(QDir().mkpath(folder));
        Fixture f(folder);
        if (lacks) CHECK(f.provider->restoreWatchBindings({pathOf("measure", "Voltage"), pathOf("measure", "Counter"), pathOf("measure", "Gone")}).value(QStringLiteral("status")) == QStringLiteral("ok"));
        f.provider->setWatchIntervalMs(50);
        // With a request on its way, whose answer comes when the list is empty already.
        CHECK(f.recording->begin(true) && await([&] { return f.recording->progress().committed >= 5; }) && await([&] { return f.provider->watchPending(); }));
        if (lacks) for (int i = 0; i < 2; ++i) f.provider->removeWatch(0);
        else f.provider->clearWatch();
        (void)await([] { return false; }, 6500);
        CHECK(f.provider->watchCount() == int(lacks) && f.provider->watchActive() && f.recording->busy());
        const auto before = f.recording->progress().committed;
        const auto paths = same ? QVariantList{pathOf("measure", "Voltage"), pathOf("measure", "Counter")} : QVariantList{pathOf("device", "Config", "Gain")};
        CHECK(f.provider->addWatchBindings(paths).value(QStringLiteral("added")).toInt() == paths.size());
        CHECK(await([&] { return f.recording->progress().committed >= before + 5; }));
        f.recording->stop();
        CHECK(await([&] { return !f.recording->busy(); }));
        QTextStream(stdout) << "  " << what << ": " << reasonsOf(f.path) << Qt::endl;
        CHECK(reasonsOf(f.path) == (same ? QStringLiteral("admission") : QStringLiteral("admission,watchlist")));
    }
}
// A line that falls silent: the request runs out of its own time, polling ends with it, and only then the connection is
// given up. Nobody stopped anything, so it goes on when the device is back. It takes half a minute, for the time is real, and
// the break in the list has all of it: it is counted from the last value, not from the request that came back without one (TR-6).
void silentLine(const QString& root)
{
    Fixture f(root);
    Cable cable(f);
    cable.records();
    const auto run = f.recording->runId();
    CHECK(await([&] { return f.provider->watchPending(); }));
    cable.link.hold();
    QElapsedTimer silent;
    silent.start();
    CHECK(await([&] { return !f.session.ready() && !f.recording->busy(); }, 60000));
    QTextStream(stdout) << "  " << f.recording->error() << Qt::endl;
    CHECK(f.recording->awaiting() == waitsAtTheFoot && f.recording->deviceWanted());
    f.device.stop();
    CHECK(await([&] { return !f.session.busy(); }));
    const auto saved = f.recording->committed().toLongLong();
    cable.back();
    CHECK(await([&] { return f.recording->busy() && f.recording->committed().toLongLong() >= saved + 5; }) && f.recording->runId() == run);
    const double most = double(silent.elapsed()) / 1000;
    cable.ends();
    CHECK(await([&] { return !cable.trend.busy() && !cable.entry().value(QStringLiteral("breaks")).toList().isEmpty(); }));
    const auto breaks = cable.entry().value(QStringLiteral("breaks")).toList();
    const auto hole = breaks.value(0).toMap();
    const double seconds = (hole.value(QStringLiteral("toUtcMs")).toDouble() - hole.value(QStringLiteral("fromUtcMs")).toDouble()) / 1000;
    QTextStream(stdout) << "  a break of " << seconds << " s: " << hole.value(QStringLiteral("why")).toString() << Qt::endl;
    CHECK(breaks.size() == 1 && seconds > 29 && seconds <= most + 1);
}
// Stopped at the provider itself, past the recorder, with a request on its way; and the connection goes before the answer:
// it was stopped, so nothing goes on.
void stoppedPastIt(const QString& root)
{
    Fixture f(root);
    Cable cable(f);
    cable.records();
    cable.link.hold();
    CHECK(await([&] { return f.provider->watchPending(); }));
    f.provider->stopWatch();
    CHECK(f.provider->watchPending() && f.recording->busy());
    cable.pull();
    CHECK(f.recording->awaiting().isEmpty());
    cable.back();
    CHECK(cable.still() && cable.runs() == 1 && cable.told.isEmpty());
}
// An ID is said on one side of the break alone: that does not say whether it is the same device, so the person is asked,
// with the name it had or has. What they say holds: the ID belongs to the run from then on, so the device that says it
// again goes on unasked, and one with another ID does not go on.
void goesOnWhenAnIdIsMissing(const QString& root)
{
    Fixture f(root);
    Cable cable(f);
    const auto same = cable.options;
    const auto asked = [&](const char* words, int line) {
        const auto saved = f.recording->committed();
        const bool good = await([&] { return f.recording->asks(); }) && cable.still() && f.recording->asks() && f.recording->committed() == saved &&
            QRegularExpression(QString::fromUtf8(words)).match(f.recording->awaiting()).hasMatch();
        QTextStream(stdout) << "  " << f.recording->awaiting() << Qt::endl;
        check(good, words, line);
    };
    const auto goesOn = [&](const QString& run, int line) {
        const auto saved = f.recording->committed().toLongLong();
        check(await([&] { return f.recording->busy() && f.recording->committed().toLongLong() >= saved + 5; }) && f.recording->runId() == run &&
              !f.recording->asks() && f.recording->error().isEmpty(), "the run goes on", line);
    };
    cable.records();
    const auto run = f.recording->runId();
    cable.pull();
    cable.options.withoutId = true;
    cable.back();
    asked("^Is this the device that was recorded until \\d\\d:\\d\\d:\\d\\d\\? This one says no ID, and that was Pump 3\\.$", __LINE__);
    CHECK(cable.told.isEmpty() && cable.runs() == 1);
    f.recording->goOn();
    goesOn(run, __LINE__);
    CHECK(f.recording->databasePath() == f.path);
    cable.pull();
    cable.options = same;
    cable.back();
    goesOn(run, __LINE__);
    cable.pull();
    CHECK(reasonsOf(f.path) == QStringLiteral("admission,connection,connection") && cable.runs() == 1 && cable.told.size() == 2);
    // No, this time.
    cable.options.withoutId = true;
    cable.back();
    asked("\\? This one says no ID, and that was Pump 3\\.$", __LINE__);
    f.recording->letGo();
    CHECK(cable.still() && cable.runs() == 1 && f.recording->awaiting().isEmpty());
    // The other way round: it was recorded without one, and says one now.
    cable.records();
    const auto nameless = f.recording->runId(), file = f.recording->databasePath();
    CHECK(nameless != run && file != f.path);
    cable.pull();
    cable.options = same;
    cable.back();
    asked("^Is this the device that was recorded until \\d\\d:\\d\\d:\\d\\d\\? That one said no ID, and this is Pump 3\\.$", __LINE__);
    f.recording->goOn();
    goesOn(nameless, __LINE__);
    CHECK(f.recording->databasePath() == file && cable.runs() == 2);
    cable.pull();
    cable.told.clear();
    cable.options.deviceId = QStringLiteral("ANOTHER-ONE");
    cable.options.deviceName = QStringLiteral("Pump 4");
    cable.back();
    CHECK(cable.still() && !f.recording->asks() && cable.told.size() == 1 &&
          cable.told[0].contains(QStringLiteral("this is Pump 4, ID ANOTHER-ONE, and what was recorded is Pump 3, ID WATCH-RECORDING-CHECK.")));
    CHECK(reasonsOf(file) == QStringLiteral("admission,connection") && cable.runs() == 2);
    // Without a name it is called by its ID.
    cable.options = same;
    cable.options.deviceName.clear();
    cable.pull();
    cable.back();
    cable.records();
    cable.pull();
    cable.options.withoutId = true;
    cable.back();
    asked("\\? This one says no ID, and that was the device with the ID WATCH-RECORDING-CHECK\\.$", __LINE__);
}
// The run a Trend shows when another one begins in the same file.
void trendFollows(const QString& root)
{
    Fixture f(root);
    f.provider->setWatchIntervalMs(20);
    f.once();
    f.once();
    HistoryReader reader;
    const auto shown = [](ProjectTraces& trend) { return trend.run().value(QStringLiteral("runId")).toString(); };
    const auto listed = [&](ProjectTraces& trend, int runs) { return await([&] { return !trend.busy() && trend.runs().size() == runs; }); };
    // Recorded with this Trend looking on, as the window has it.
    const auto record = [&](ProjectTraces& trend) {
        QObject wired;
        QObject::connect(f.recording.get(), &WatchRecording::opened, &wired, [&](const QString& path, const QString& run) { trend.begun(path, run); });
        QObject::connect(f.recording.get(), &WatchRecording::finished, &wired, [&](const QString&) { trend.setLiveRunId({}); });
        CHECK(f.recording->begin(true) && await([&] { return f.recording->progress().committed >= 3; }));
        const auto run = f.recording->runId();
        CHECK(await([&] { return !trend.busy() && !trend.loading(); }));
        f.recording->stop();
        CHECK(await([&] { return !f.recording->busy(); }));
        return run;
    };
    {
        // The program starts again: the project shows the run it showed last, the newest of its file.
        ProjectTraces trend(&f.project, &reader);
        CHECK(trend.open(f.path) && listed(trend, 2) && trend.runIndex() == 0);
        const auto first = record(trend);
        CHECK(shown(trend) == first && listed(trend, 3));
        // The next one after it, as ever.
        const auto second = record(trend);
        CHECK(shown(trend) == second && listed(trend, 4) && trend.runIndex() == 0);
        // An earlier one, chosen: it stays, and the new run is in the list.
        CHECK(trend.selectRun(2));
        const auto earlier = shown(trend);
        const auto next = record(trend);
        CHECK(listed(trend, 5) && shown(trend) == earlier && trend.runs().front().toMap().value(QStringLiteral("runId")) == next);
        // Every run on one axis stays too, with the new one among them.
        CHECK(trend.selectAllRuns() && await([&] { return !trend.busy(); }));
        (void)record(trend);
        CHECK(listed(trend, 6) && trend.allRuns());
    }
    // Start opens the project and records at once: the list of its runs is not read yet.
    ProjectTraces trend(&f.project, &reader);
    CHECK(trend.open(f.path) && trend.runs().isEmpty());
    const auto run = record(trend);
    CHECK(shown(trend) == run && listed(trend, 7));
}
// Stop was pressed first, or Disconnect: what the link does after that changes nothing.
void askedFirst(const QString& root)
{
    Fixture f(root);
    f.provider->setWatchIntervalMs(20);
    CHECK(f.recording->begin(true));
    CHECK(await([&] { return f.recording->progress().committed >= 3; }));
    f.recording->stop();
    f.device.stop();
    CHECK(await([&] { return !f.session.ready(); }));
    endedAsAsked(f);
}
void projectClosed(const QString& root)
{
    Fixture f(root);
    f.provider->setWatchIntervalMs(20);
    CHECK(f.recording->begin(true));
    CHECK(await([&] { return f.recording->progress().committed >= 3; }));
    CHECK(f.project.close());
    endedAsAsked(f);
}
// Start while Details reads the Field that was just picked: it has its turn after that, and says so meanwhile.
void afterDetails(const QString& root)
{
    Fixture f(root);
    f.provider->setWatchIntervalMs(20);
    HeldLink link;
    CHECK(link.listen(f.device.port()));
    f.session.disconnect();
    CHECK(await([&] { return !f.session.ready() && !f.session.busy(); }));
    CHECK(f.session.connectTcpReference(QStringLiteral("127.0.0.1"), link.port()));
    CHECK(await([&] { return f.session.ready() && f.provider->connected() && f.session.identityState() == host::ConnectionSession::IdentityState::Known; }));
    CHECK(f.provider->selectEndpoint(endpoint(f.provider->endpoints(), QStringLiteral("Voltage"))) && await([&] { return !f.provider->busy(); }));
    const auto picked = [&] {
        link.hold();
        CHECK(f.provider->refresh() && f.provider->reading());
    };
    const auto waits = [&] { return !await([&] { return !f.recording->starting(); }, 300) && f.provider->reading() && f.recording->accepted() == QStringLiteral("0"); };
    for (const bool polling : {true, false}) {
        picked();
        CHECK(f.recording->begin(polling) && f.recording->busy() && waits() && f.recording->waiting() && f.recording->error().isEmpty());
        QTextStream(stdout) << "  " << f.recording->status() << Qt::endl;
        CHECK(f.recording->status() == QStringLiteral("Begins as soon as the device has answered what was asked before…"));
        link.letGo();
        CHECK(await([&] { return f.recording->progress().committed >= (polling ? 3 : 1); }));
        CHECK(!f.recording->waiting());
        if (polling) f.recording->stop();
        endedAsAsked(f);
    }
    // Stop meanwhile, and the connection lost: nothing begins later.
    picked();
    CHECK(f.recording->begin(true) && waits());
    f.recording->stop();
    CHECK(await([&] { return !f.recording->busy(); }) && f.recording->error().isEmpty());
    link.letGo();
    CHECK(await([&] { return !f.provider->busy(); }) && !await([&] { return f.recording->busy() || f.provider->watchActive(); }, 300));
    picked();
    CHECK(f.recording->begin(true) && waits());
    f.device.stop();
    CHECK(await([&] { return !f.session.ready() && !f.recording->busy(); }) && f.recording->accepted() == QStringLiteral("0"));
}
// The run is prepared and then there is nothing to read, or something else reads.
void notStarted(const QString& root)
{
    Fixture f(root);
    QObject callbacks;
    std::function<void()> opened;
    QObject::connect(f.recording.get(), &WatchRecording::opened, &callbacks, [&] { opened(); });
    opened = [&] { f.provider->clearWatch(); };
    CHECK(f.recording->begin(true));
    endedByItself(f, "The Watchlist did not start reading. No values were saved.");
    CHECK(f.provider->addWatchBindings({pathOf("measure", "Voltage")}).value(QStringLiteral("added")).toInt() == 1);
    CHECK(f.provider->selectEndpoint(endpoint(f.provider->endpoints(), QStringLiteral("Voltage"))));
    CHECK(await([&] { return !f.provider->busy(); }));
    // Details reads just as the file is there: that is waited for, and its being there is told once.
    int told = 0;
    opened = [&] { CHECK(++told == 1 && f.provider->refresh() && f.provider->reading()); };
    CHECK(f.recording->begin(true) && await([&] { return f.recording->progress().committed >= 3; }) && told == 1);
    f.recording->stop();
    endedAsAsked(f);
    // A Batch is the program's own work, and is not waited for.
    CHECK(f.provider->addBatchPaths({QStringLiteral("measure/Voltage")}).value(QStringLiteral("added")).toInt() == 1);
    opened = [&] { CHECK(f.provider->executeBatch() && f.provider->batchPending()); };
    CHECK(f.recording->begin(true));
    endedByItself(f, "A Batch was running. No values were saved.");
    opened = [] {};
    CHECK(await([&] { return !f.provider->busy(); }));
    f.once();
}
// Read and Start say what is in the way, each condition by its own name.
void whatIsMissing(const QString& root)
{
    Fixture f(root);
    QStringList said;
    const auto refused = [&](const char* named) {
        const auto requests = f.device.requests();
        for (const bool polling : {false, true}) {
            CHECK(!f.recording->begin(polling) && !f.recording->busy());
            CHECK(f.device.requests() == requests && f.recording->status() == f.recording->error());
        }
        const auto why = f.recording->error();
        QTextStream(stdout) << "  " << named << ": " << why << Qt::endl;
        CHECK(why.contains(QString::fromLatin1(named)) && !said.contains(why));
        said << why;
    };
    const auto free = [&] { return await([&] { return !f.provider->busy() && !f.provider->watchPending(); }); };
    CHECK(f.project.close());
    refused("project");
    CHECK(f.project.open(root + QStringLiteral("/project.tproj")));
    CHECK(f.provider->addBatchPaths({QStringLiteral("measure/Voltage")}).value(QStringLiteral("added")).toInt() == 1);
    CHECK(f.provider->executeBatch() && f.provider->batchPending());
    refused("Batch");
    CHECK(free());
    f.provider->startWatch();
    refused("Polling");
    f.provider->stopWatch();
    CHECK(free() && !f.provider->watchActive());
    f.provider->clearWatch();
    refused("The Watchlist is empty");
    (void)f.provider->addWatchBindings({pathOf("gone", "Value")});
    CHECK(f.provider->watchCount() == 1);
    refused("on this device");
    f.session.disconnect();
    CHECK(await([&] { return !f.session.busy() && !f.session.ready(); }));
    refused("Connect");
    CHECK(said.size() == 6);
}
// The device has no way to do what the Watchlist asks: its own words are kept.
void readingRefused(const QString& root)
{
    Fixture f(root, false, false);
    CHECK(f.recording->begin(true));
    endedByItself(f, "The Watchlist did not start reading: This device can't read several Fields at once");
}
// The Plot reads a value of its own, which this device can: that is not the Watchlist's reading,
// and the recording is not kept "Recording" by it when the Watchlist does not start,
void plotReadsAlone(const QString& root)
{
    Fixture f(root, false, false);
    f.provider->setWatchIntervalMs(20);
    CHECK(f.provider->plotPaths({QStringLiteral("device/Config.Gain")}).value(QStringLiteral("status")).toString() == QStringLiteral("ok"));
    CHECK(f.provider->plotReadCount() == 1 && f.recording->begin(true));
    endedByItself(f, "The Watchlist did not start reading: This device can't read several Fields at once");
    CHECK(!f.provider->watchActive());
}
// nor when it ends later, at a value it cannot read.
void plotReadsOn(const QString& root)
{
    Fixture f(root, false, false, {});
    f.provider->setWatchIntervalMs(20);
    CHECK(f.provider->addWatchBindings({pathOf("device", "Config", "Gain")}).value(QStringLiteral("added")).toInt() == 1);
    CHECK(f.provider->plotPaths({QStringLiteral("device/Config.SamplePeriodMs")}).value(QStringLiteral("status")).toString() == QStringLiteral("ok"));
    CHECK(f.provider->plotReadCount() == 1 && f.recording->begin(true));
    CHECK(await([&] { return f.recording->progress().committed >= 3; }));
    CHECK(f.provider->addWatchBindings({pathOf("measure", "Voltage")}).value(QStringLiteral("added")).toInt() == 1);
    endedByItself(f, "Polling ended: This device can't read several Fields at once");
}
// Read all now that stops part way: the first portion is read, the second cannot be. It does not
// say that the history is saved, as if it were whole.
void readOnceHalf(const QString& root)
{
    Fixture f(root, false, false, {});
    CHECK(f.provider->addWatchBindings({pathOf("device", "Config", "Gain"), pathOf("measure", "Voltage")}).value(QStringLiteral("added")).toInt() == 2);
    CHECK(f.recording->begin(false));
    endedByItself(f, "The Watchlist was not read to its end: This device can't read several Fields at once");
    CHECK(f.recording->progress().committed == 1);
    // One that is read whole says nothing, with a value the Plot reads beside it too.
    f.provider->removeWatch(1);
    f.once();
    CHECK(f.provider->plotPaths({QStringLiteral("device/Config.SamplePeriodMs")}).value(QStringLiteral("status")).toString() == QStringLiteral("ok"));
    f.once();
    CHECK(f.recording->status().startsWith(QStringLiteral("History saved")));
}
// Polling that ends without a Stop is not an end the user asked for.
void pollingEnded(const QString& root)
{
    Fixture f(root);
    f.provider->setWatchIntervalMs(20);
    CHECK(f.recording->begin(true));
    CHECK(await([&] { return f.recording->progress().committed >= 3; }));
    f.provider->stopWatch(); // not through the recording: as when a read fails
    endedByItself(f, "Polling ended");
}
// What was said of a run goes with its project: it is no news of the next one.
void nextProject(const QString& root)
{
    Fixture f(root);
    f.provider->setWatchIntervalMs(20);
    CHECK(f.recording->begin(true));
    CHECK(await([&] { return f.recording->progress().committed >= 3; }));
    f.device.stop();
    endedByItself(f, "The connection to the device was lost.");
    CHECK(f.project.close());
    CHECK(f.recording->error().isEmpty() && f.recording->databasePath().isEmpty() && f.recording->accepted() == QStringLiteral("0"));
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
// Everything a Watchlist holds is recorded, 8,192 values; and values taken out of such a list
// one by one while it is read cost the recording nothing: neither its end nor a description of
// the whole list for each of them.
void fullWatchlist(const QString& root)
{
    const Load load;
    Fixture f(root, false, true, {});
    fill(f, 8192);
    const bool taken = f.recording->begin(false);
    QTextStream(stdout) << "  8192 values: " << (taken ? QStringLiteral("taken") : f.recording->error()) << Qt::endl;
    CHECK(taken);
    CHECK(await([&] { return !f.recording->busy(); }, 60000));
    CHECK(f.recording->error().isEmpty() && f.recording->progress().committed == 256);
    {
        Database db(f.path);
        CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM fields")).toInt() == 8192);
        CHECK(db.scalar(QStringLiteral("SELECT count(DISTINCT field) FROM samples WHERE raw IS NOT NULL")).toInt() == 8192);
    }
    f.provider->setWatchIntervalMs(0);
    CHECK(f.recording->begin(true));
    CHECK(await([&] { return f.recording->progress().committed >= 256; }, 60000));
    constexpr int edits = 60;
    for (int i = 0; i < edits; ++i) {
        f.provider->removeWatch(f.provider->watchCount() - 1);
        const auto accepted = f.recording->progress().accepted;
        CHECK(await([&] { return f.recording->progress().accepted > accepted || !f.provider->watchActive(); }));
        CHECK(f.provider->watchActive());
    }
    // Left alone, the list is recorded as it is.
    CHECK(await([&] { return f.recording->status().contains(QStringLiteral("with the changed Watchlist")); }, 60000));
    const auto split = f.recording->progress().accepted;
    CHECK(await([&] { return f.recording->progress().committed > split; }, 60000));
    f.recording->stop();
    CHECK(await([&] { return !f.recording->busy(); }, 60000));
    endedAsAsked(f);
    CHECK(f.recording->unrecorded() == QStringLiteral("0"));
    Database db(f.path);
    const int sessions = db.scalar(QStringLiteral("SELECT count(*) FROM sessions WHERE run=2")).toInt();
    QTextStream(stdout) << "  " << edits << " values taken out one by one: " << sessions << " sessions" << Qt::endl;
    CHECK(sessions >= 2 && sessions <= edits / 6);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM fields WHERE run=2 AND session=%1").arg(sessions)).toInt() == 8192 - edits);
    CHECK(db.scalar(QStringLiteral("SELECT count(*) FROM samples s LEFT JOIN fields f ON f.run=s.run AND f.session=s.session AND f.id=s.field WHERE f.id IS NULL")).toInt() == 0);
}
// Values no device holds now, a saved project's on another device for example: there is nothing to record.
void noneOnThisDevice(const QString& root)
{
    const auto named = [](const char* name) {
        return QVariantMap{{QStringLiteral("group"), QStringLiteral("measure")}, {QStringLiteral("name"), QString::fromLatin1(name)}};
    };
    Fixture f(root, false, true, {});
    CHECK(f.provider->restoreWatchBindings({named("Gone")}).value(QStringLiteral("status")) == QStringLiteral("ok"));
    CHECK(f.provider->watchCount() == 1);
    const auto requests = f.device.requests();
    for (const bool polling : {true, false}) {
        CHECK(!f.recording->begin(polling) && !f.recording->busy());
        CHECK(f.recording->error() == QStringLiteral("None of the watched values is on this device."));
        CHECK(!f.recording->property("interrupted").toBool() && !QFileInfo::exists(f.path));
    }
    CHECK(f.device.requests() == requests && !f.provider->watchActive() && !f.provider->watchPending());
    // The last one the device has is removed while it is recorded, and another is added.
    CHECK(f.provider->restoreWatchBindings({named("Voltage"), named("Gone")}).value(QStringLiteral("status")) == QStringLiteral("ok"));
    f.provider->setWatchIntervalMs(20);
    CHECK(f.recording->begin(true) && await([&] { return f.recording->progress().committed >= 3; }));
    f.provider->removeWatch(0);
    CHECK(f.provider->watchCount() == 1);
    (void)await([] { return false; }, 300);
    CHECK(f.recording->busy() && f.recording->error().isEmpty());
    const auto before = f.recording->progress().committed;
    CHECK(f.provider->addWatchBindings({named("Counter")}).value(QStringLiteral("added")).toInt() == 1);
    CHECK(await([&] { return f.recording->progress().committed > before + 3; }));
    f.recording->stop();
    endedAsAsked(f);
    checkSessions(f.path, 2);
}
// More values than a recording takes. A full Watchlist is taken (full-watchlist), so it is names
// of about 900 characters each that come to this, and no device here has such: the list is made
// up. The number said is true: the list cut to it is recorded, with one more it is refused again.
void moreThanARecordingTakes(const QString& root)
{
    CHECK(QDir().mkpath(root));
    const auto list = [](int count, int characters) {
        RecordedSession session;
        session.key = 1; session.nativeSession = QStringLiteral("1"); session.admission = QStringLiteral("1");
        session.fingerprint = QByteArray(8, 'l'); session.utcMs = 1000;
        session.fields.reserve(count);
        for (int i = 0; i < count; ++i)
            session.fields.push_back({quint64(i) + 1, QStringLiteral("%1").arg(i, characters, 10, QLatin1Char('0')), RecordedScalar::F32, false});
        return session;
    };
    const auto number = [](int n) { return QLocale().toString(n); };
    // The words, and the number of values they say it takes.
    const auto takes = [&](const QString& said, int count) {
        static const QRegularExpression words(QStringLiteral("takes the first (.+?) of them\\."));
        const int most = QLocale().toInt(words.match(said).captured(1));
        QTextStream(stdout) << "  " << said << Qt::endl;
        CHECK(said.contains(number(count) + QStringLiteral(" values are watched, and their names are so long")) &&
            said.contains(count - most == 1 ? QStringLiteral("Remove 1 value from the Watchlist")
                                            : QStringLiteral("Remove %1 values from the Watchlist").arg(number(count - most))));
        CHECK(most > 1024 && most < count);
        return most;
    };
    const auto starts = [&](const RecordedSession& session) {
        RecordingContext context;
        context.folder = QFileInfo(root).canonicalFilePath();
        context.file = QStringLiteral("devices/source_long/recordings/%1.sqlite").arg(session.fields.size());
        context.runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        context.sourceId = QStringLiteral("long");
        context.sourceConfidence = QStringLiteral("connection-local");
        context.startedUtcMs = 1000;
        context.initialSession = session;
        RecordingStore store;
        return store.start(context) && await([&] { return store.progress().state != RecordingStore::State::Starting; }, 60000) &&
            store.progress().state == RecordingStore::State::Recording;
    };
    CHECK(WatchRecording::tooMany(list(8192, 200)).isEmpty() && WatchRecording::tooMany(list(8192, 800)).isEmpty());
    const int most = takes(WatchRecording::tooMany(list(8192, 2000)), 8192);
    CHECK(WatchRecording::tooMany(list(most, 2000)).isEmpty() && starts(list(most, 2000)));
    CHECK(takes(WatchRecording::tooMany(list(most + 1, 2000)), most + 1) == most && !starts(list(most + 1, 2000)));
}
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
    const std::pair<const char*, void (*)(const QString&)> cases[]{
        {"start-failure", sqlStartFailure},
        {"stop-starting", stopWhileStarting},
        {"stop-opened", stopWhenOpened},
        {"read-once", readOnce},
        {"members", members},
        {"change-while-recording", changeWhileRecording},
        {"clear-while-recording", clearWhileRecording},
        {"pushed-recording", pushedRecording},
        {"quick-edits", quickEdits},
        {"quick-edits-with-plot", quickEditsWithPlot},
        {"stop-accepted", stopAccepted},
        {"disconnect-accepted", disconnectAccepted},
        {"fatal-refusal", fatalRefusal},
        {"storage-behind", storageBehind},
        {"storage-held", storageHeld},
        {"pause-of-the-disk", pauseOfTheDisk},
        {"connection-lost", connectionLost},
        {"lost-before-first-read", lostBeforeFirstRead},
        {"goes-on", goesOnWithItsDevice},
        {"goes-on-no-more", goesOnNoMore},
        {"goes-on-with-no-other", goesOnWithNoOther},
        {"goes-on-when-told", goesOnWhenTold},
        {"goes-on-id-missing", goesOnWhenAnIdIsMissing},
        {"read-while-asked", readWhileAsked},
        {"file-held-at-return", fileHeldAtReturn},
        {"disk-stops", diskStops},
        {"kept-answers", keptAnswers},
        {"nothing-came", nothingCame},
        {"nothing-asked", nothingAsked},
        {"breaks-without-a-value", breaksWithoutAValue},
        {"silent-line", silentLine},
        {"stopped-past-it", stoppedPastIt},
        {"name-being-read", nameBeingRead},
        {"trend-follows", trendFollows},
        {"asked-first", askedFirst},
        {"project-closed", projectClosed},
        {"after-details", afterDetails},
        {"not-started", notStarted},
        {"what-is-missing", whatIsMissing},
        {"reading-refused", readingRefused},
        {"plot-reads-alone", plotReadsAlone},
        {"plot-reads-on", plotReadsOn},
        {"read-once-half", readOnceHalf},
        {"polling-ended", pollingEnded},
        {"next-project", nextProject},
        {"none-on-this-device", noneOnThisDevice},
        {"more-than-it-takes", moreThanARecordingTakes},
        {"full-watchlist", fullWatchlist},
        {"clear-recordings", clearRecordings},
        {"clear-deep", clearDeep},
    };
    // All of them, or those named after the folder.
    const auto named = application.arguments().mid(2);
    for (const auto& [name, run] : cases)
        if (named.isEmpty() || named.contains(QLatin1String(name))) {
            QTextStream(stdout) << name << Qt::endl;
            run(path(name));
        }
    CHECK(warnings == 0);
    QTextStream(stdout) << "Watch recording checks=" << checks << " warnings=" << warnings
        << " artifacts=" << artifacts.path() << Qt::endl;
    return 0;
}
