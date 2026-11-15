#include "RecordingHistory.hpp"
#include "RecordingStore.hpp"
#include <QtCore/QCoreApplication>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QEvent>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QPointer>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtCore/QUuid>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlError>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <optional>
#include <set>
using namespace telemetry_client;
namespace {
int checks = 0, failures = 0, warnings = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; std::fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); } } while(false)
void messages(QtMsgType type, const QMessageLogContext&, const QString& text)
{
    if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg) ++warnings;
    std::fprintf(stderr,"Qt: %s\n",qPrintable(text));
}
bool waitFor(const std::function<bool()>& done)
{
    QElapsedTimer timer; timer.start();
    while (!done() && timer.elapsed() < 10000) { QCoreApplication::processEvents(); QThread::msleep(1); }
    return done();
}
HistoryResult read(RecordingHistory& reader, HistoryRequest request)
{
    std::optional<HistoryResult> result;
    QObject context;
    QObject::connect(&reader, &RecordingHistory::finished, &context, [&](HistoryResult value) {
        CHECK(QThread::currentThread() == QCoreApplication::instance()->thread()); result = std::move(value);
    });
    const auto token = reader.query(request);
    CHECK(token != 0);
    CHECK(waitFor([&] { return result.has_value(); }));
    if (!result) { reader.cancel(); return {}; }
    CHECK(result->token == token && result->generation == request.generation && !reader.busy());
    return std::move(*result);
}
class CancelAtDelivery final : public QObject {
public:
    explicit CancelAtDelivery(RecordingHistory& reader) : reader(reader) { reader.installEventFilter(this); }
    bool invoked = false;
protected:
    bool eventFilter(QObject* receiver,QEvent* event) override {
        if(receiver==&reader && event->type()==QEvent::MetaCall && reader.busy()) {
            invoked=true;reader.cancel();
        }
        return false;
    }
private:
    RecordingHistory& reader;
};
class Db {
public:
    explicit Db(const QString& path) : name(QUuid::createUuid().toString()), db(QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name))
    { db.setDatabaseName(path); CHECK(db.open()); }
    ~Db() { db.close(); db = {}; QSqlDatabase::removeDatabase(name); }
    void exec(const QString& text) { QSqlQuery q(db); CHECK(q.exec(text)); }
private:
    QString name; QSqlDatabase db;
};
RecordedSession session(qint64 key)
{
    RecordedSession result;
    result.key = key; result.nativeSession = QString::number(key); result.admission = QStringLiteral("admission-%1").arg(key);
    result.fingerprint = QByteArray(8,char(key)); result.utcMs = 1000; result.monotonicNs = 0;
    result.fields = {{1,QStringLiteral("dotted.group"),QStringLiteral("Sensor.Value"),RecordedScalar::F64,false},
        {2,QStringLiteral("dotted.group"),QStringLiteral("ExactU64"),RecordedScalar::U64,false},
        {3,QStringLiteral("dotted.group"),QStringLiteral("ExactNaN"),RecordedScalar::F32,false},
        {4,QStringLiteral("dotted.group"),QStringLiteral("ExactS64"),RecordedScalar::S64,false},
        {5,QStringLiteral("dotted.group"),QStringLiteral("EnumU16"),RecordedScalar::U16,true},
        {6,QStringLiteral("dotted.group"),QStringLiteral("SignedExact"),RecordedScalar::S64,false}};
    return result;
}
RecordingContext context(const QString& root, QString relative = QStringLiteral("devices/source_1/recordings/history.sqlite"))
{
    RecordingContext result;
    result.projectRoot = QFileInfo(root).canonicalFilePath(); result.relativeDatabase = relative;
    result.runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    result.sourceId = QStringLiteral("source_1"); result.sourceConfidence = QStringLiteral("connection-local");
    result.startedUtcMs = 1000; result.monotonicOriginNs = 0; result.initialSession = session(1);
    return result;
}
void bits(RecordedRow& row, double value)
{
    quint64 data; std::memcpy(&data,&value,sizeof(data)); row.field = 1; row.width = 8;
    for (int i=0;i<8;++i) row.raw[i]=quint8(data>>(i*8));
}
RecordedFrame frame(qint64 sequence, double value=0)
{
    RecordedFrame result;
    result.sequence=sequence; result.session=1; result.cycle=sequence; result.count=1;
    result.startedNs=sequence*10-1; result.completedNs=sequence*10; result.utcMs=10000-sequence;
    bits(result.rows[0],value); return result;
}
HistoryRequest request(const RecordingContext& context)
{
    HistoryRequest result;
    result.projectRoot=context.projectRoot; result.relativeDatabase=context.relativeDatabase; result.runId=context.runId;
    result.session=1; result.field=1; result.fromNs=0; result.throughNs=3000; result.generation=77; return result;
}
void fixture(const RecordingContext& parameters)
{
    RecordingStore store;
    CHECK(store.start(parameters,{512,1024*1024}));
    CHECK(waitFor([&]{return store.progress().state==RecordingStore::State::Recording;}));
    for(int i=1;i<=200;++i) {
        auto sample=frame(i,i==50?25:i==150?-30:0);
        if(i==2) bits(sample.rows[0],-0.0);
        if(i==75) {sample.status=19;sample.rows[0].field=2;sample.rows[0].width=0;sample.disposition=FrameDisposition::Failed;}
        if(i==101) {sample.rows[0].valueStatus=3;sample.rows[0].width=0;}
        if(i==120) sample.disposition=FrameDisposition::Drained;
        if(i==180) {const auto raw=QByteArray::fromHex("452301000000f87f");std::copy(raw.begin(),raw.end(),sample.rows[0].raw.begin());}
        if(i==100) {
            sample.count=6; sample.rows[1].field=2;sample.rows[1].width=8;sample.rows[1].raw.fill(0xff);
            sample.rows[2].field=3;sample.rows[2].width=4;
            const auto raw=QByteArray::fromHex("4523c17f");std::copy(raw.begin(),raw.end(),sample.rows[2].raw.begin());
            for(const auto& [index,field,encoded]:std::array<std::tuple<int,int,QByteArray>,3>{
                std::tuple{3,4,QByteArray::fromHex("0000000000000080")},
                std::tuple{4,5,QByteArray::fromHex("ffff")},
                std::tuple{5,6,QByteArray::fromHex("010000000000e0ff")}}) {
                sample.rows[index].field=quint32(field);sample.rows[index].width=quint8(encoded.size());
                std::copy(encoded.begin(),encoded.end(),sample.rows[index].raw.begin());
            }
        }
        CHECK(store.submit(sample)==RecordingStore::Submission::Queued);
    }
    CHECK(store.beginSession(session(2)));
    auto next=frame(201,999);next.session=2; CHECK(store.submit(next)==RecordingStore::Submission::Queued);
    CHECK(store.stop()); CHECK(waitFor([&]{return store.progress().state==RecordingStore::State::Finished;}));
    CHECK(store.progress().committed==201);
}
void ranges(const RecordingContext& parameters)
{
    RecordingHistory reader;
    auto query=request(parameters);query.buckets=1;
    const auto result=read(reader,query);
    CHECK(result.error.isEmpty() && !result.truncated && !result.cancelled);
    CHECK(result.series.group==QStringLiteral("dotted.group") && result.series.name==QStringLiteral("Sensor.Value"));
    CHECK(result.series.fingerprint==QByteArray(8,char(1)) && result.series.sourceId==QStringLiteral("source_1"));
    CHECK(result.series.runMonotonicOriginNs==parameters.monotonicOriginNs && result.series.hasSamples &&
        result.series.firstSampleNs==10 && result.series.lastSampleNs==2000);
    CHECK(result.scannedRows==200 && result.points.size()<30);
    bool maximum=false,minimum=false,needBreak=true; int gaps=0; HistoryKey previous;
    for(const auto& point:result.points) {
        CHECK(!previous.valid || point.key.monotonicNs>=previous.monotonicNs); previous=point.key;
        if(point.gap!=HistoryPoint::Gap::None) {
            ++gaps;needBreak=true;CHECK(!point.plot && point.breakBefore);
            if(point.key.sequence==101) CHECK(point.itemStatus==0 && point.itemValueStatus==3 && point.valueStatus==0 && point.raw.isEmpty());
            if(point.key.sequence==180) CHECK(point.raw==QByteArray::fromHex("452301000000f87f"));
        } else {
            if(needBreak) CHECK(point.breakBefore);
            needBreak=false; maximum|=point.plot==25; minimum|=point.plot==-30;
        }
    }
    CHECK(maximum && minimum && gaps==4);
    query.mode=HistoryRequest::Mode::RawRange;query.maximumPoints=16;
    std::set<qint64> sequences;int pages=0;
    do {
        const auto page=read(reader,query);CHECK(page.error.isEmpty() && page.points.size()<=16);
        for(const auto& point:page.points) CHECK(sequences.insert(point.key.sequence).second);
        query.after=page.next;++pages;
        CHECK(!page.truncated || page.next.valid);
        if(!page.truncated) break;
    } while(pages<30);
    CHECK(sequences.size()==199 && !sequences.contains(75) && !sequences.contains(201));
    query=request(parameters);query.mode=HistoryRequest::Mode::RawRange;query.maximumScannedRows=10;
    const auto bounded=read(reader,query);
    CHECK(bounded.truncated && bounded.points.size()==10 && bounded.scannedRows==10 && bounded.next.sequence==10);
    query=request(parameters);query.buckets=1;query.maximumPoints=4;
    maximum=minimum=false;pages=0;
    do {
        const auto page=read(reader,query);CHECK(page.error.isEmpty() && page.points.size()<=4);
        for(const auto& point:page.points) {maximum|=point.plot==25;minimum|=point.plot==-30;}
        CHECK(!page.truncated || (!page.points.isEmpty() && page.next.sequence==page.points.back().key.sequence));
        CHECK(!page.truncated || !query.after.valid || page.next.sequence>query.after.sequence);
        query.after=page.next;++pages;if(!page.truncated)break;
    }while(pages<30);
    CHECK(maximum && minimum && pages<30);
    query=request(parameters);query.mode=HistoryRequest::Mode::LatestPlot;query.latestWindowNs=200;
    const auto latest=read(reader,query);CHECK(latest.error.isEmpty() && latest.fromNs==1800 && latest.throughNs==2000);
    CHECK(!latest.points.isEmpty() && latest.points.back().key.sequence==200);
    query.session=2;
    const auto separate=read(reader,query);
    CHECK(separate.error.isEmpty() && separate.series.fingerprint==QByteArray(8,char(2)) && separate.points.size()==1 && separate.points[0].plot==999);
}
void catalogue(const RecordingContext& parameters)
{
    RecordingHistory reader;
    HistoryRequest query;
    query.mode=HistoryRequest::Mode::Catalog;
    query.projectRoot=parameters.projectRoot;query.relativeDatabase=parameters.relativeDatabase;query.generation=88;
    const auto result=read(reader,query);
    CHECK(result.error.isEmpty() && !result.truncated && result.seriesList.size()==12 && result.points.isEmpty());
    bool populated=false,empty=false,second=false;
    std::set<std::pair<qint64,qint64>> identities;
    for(const auto& series:result.seriesList) {
        CHECK(series.runId==parameters.runId && series.runMonotonicOriginNs==parameters.monotonicOriginNs);
        CHECK(identities.emplace(series.session,series.field).second);
        if(series.session==1 && series.field==1) {
            populated=true;CHECK(series.hasSamples && series.firstSampleNs==10 && series.lastSampleNs==2000);
            CHECK(series.group==QStringLiteral("dotted.group") && series.name==QStringLiteral("Sensor.Value") && series.fingerprint==QByteArray(8,char(1)));
        }
        if(series.session==2 && series.field==2) {empty=true;CHECK(!series.hasSamples && series.firstSampleNs==0 && series.lastSampleNs==0);}
        if(series.session==2 && series.field==1) {second=true;CHECK(series.hasSamples && series.firstSampleNs==2010 && series.lastSampleNs==2010 && series.fingerprint==QByteArray(8,char(2)));}
    }
    CHECK(populated && empty && second);
    query.maximumSeries=3;const auto limited=read(reader,query);
    CHECK(limited.error.isEmpty() && limited.truncated && limited.seriesList.size()==3);
    query.maximumSeries=4097;CHECK(reader.query(query)==0 && !reader.error().isEmpty());
}
void cursor(const RecordingContext& parameters)
{
    RecordingHistory reader;auto query=request(parameters);query.mode=HistoryRequest::Mode::Nearest;query.cursorNs=1505;
    auto nearest=read(reader,query);CHECK(nearest.error.isEmpty() && nearest.points.size()==1 && nearest.points[0].key.sequence==150 && nearest.points[0].plot==-30);
    query.cursorNs=20;nearest=read(reader,query);
    CHECK(nearest.points.size()==1 && nearest.points[0].raw==QByteArray::fromHex("0000000000000080") && nearest.points[0].plot && std::signbit(*nearest.points[0].plot));
    query.field=2;query.cursorNs=1000;nearest=read(reader,query);
    CHECK(nearest.error.isEmpty() && nearest.points.size()==1 && nearest.points[0].raw==QByteArray::fromHex("ffffffffffffffff") && !nearest.points[0].plot);
    query.field=3;nearest=read(reader,query);
    CHECK(nearest.error.isEmpty() && nearest.points.size()==1 && nearest.points[0].raw==QByteArray::fromHex("4523c17f") && !nearest.points[0].plot);
    query.field=4;nearest=read(reader,query);
    CHECK(nearest.error.isEmpty() && nearest.points.size()==1 && nearest.points[0].raw==QByteArray::fromHex("0000000000000080") && !nearest.points[0].plot);
    query.field=5;nearest=read(reader,query);
    CHECK(nearest.error.isEmpty() && nearest.series.enumeration && nearest.points.size()==1 && nearest.points[0].raw==QByteArray::fromHex("ffff") && nearest.points[0].plot==65535);
    query.field=6;nearest=read(reader,query);
    CHECK(nearest.error.isEmpty() && nearest.points.size()==1 && nearest.points[0].raw==QByteArray::fromHex("010000000000e0ff") && nearest.points[0].plot==-9007199254740991.0);
    query.field=1;query.cursorNs=1010;nearest=read(reader,query);
    CHECK(nearest.error.isEmpty() && nearest.points.size()==1 && nearest.points[0].itemValueStatus==3 && nearest.points[0].gap==HistoryPoint::Gap::Status);
    query.mode=HistoryRequest::Mode::AtOrBefore;query.cursorNs=755;
    nearest=read(reader,query);
    CHECK(nearest.error.isEmpty()&&nearest.points.size()==1&&nearest.points[0].key.monotonicNs==750&&nearest.points[0].gap==HistoryPoint::Gap::Event);
}
QByteArray digest(const QString& path)
{
    QFile file(path);CHECK(file.open(QIODevice::ReadOnly));return QCryptographicHash::hash(file.readAll(),QCryptographicHash::Sha256);
}
void refusals(const RecordingContext& parameters)
{
    RecordingHistory reader;auto query=request(parameters);
    QString rawRoot=parameters.projectRoot,rawRelative=parameters.relativeDatabase;rawRoot.detach();rawRelative.detach();
    query.projectRoot=QString::fromRawData(rawRoot.constData(),rawRoot.size());
    query.relativeDatabase=QString::fromRawData(rawRelative.constData(),rawRelative.size());
    std::optional<HistoryResult> frozen;QObject frozenContext;
    QObject::connect(&reader,&RecordingHistory::finished,&frozenContext,[&](HistoryResult value){frozen=std::move(value);});
    CHECK(reader.query(query)!=0);rawRoot.fill(u'X');rawRelative.fill(u'Y');
    CHECK(waitFor([&]{return frozen.has_value();}) && frozen->error.isEmpty() && !frozen->points.isEmpty());
    query=request(parameters);
    query.relativeDatabase=QStringLiteral("devices/missing/recordings/no.sqlite");
    auto result=read(reader,query);CHECK(!result.error.isEmpty());CHECK(!QFileInfo::exists(QDir(parameters.projectRoot).filePath(QStringLiteral("devices/missing"))));
    query=request(parameters);query.relativeDatabase=QStringLiteral("../outside.sqlite");CHECK(!read(reader,query).error.isEmpty());
    query=request(parameters);query.session=999;CHECK(!read(reader,query).error.isEmpty());
    query=request(parameters);query.maximumPoints=4097;CHECK(reader.query(query)==0 && !reader.error().isEmpty());
    const auto directory=QDir(parameters.projectRoot).filePath(QStringLiteral("devices/source_1/recordings/"));
    const auto original=QDir(parameters.projectRoot).filePath(parameters.relativeDatabase);
    for(const auto& item:std::array<std::pair<QString,QString>,3>{
        std::pair{QStringLiteral("foreign"),QStringLiteral("PRAGMA application_id=7")},
        std::pair{QStringLiteral("wrong-columns"),QStringLiteral("ALTER TABLE samples ADD COLUMN unsupported INTEGER")},
        std::pair{QStringLiteral("unknown-scalar"),QStringLiteral("UPDATE fields SET scalar=257 WHERE id=1")}}) {
        const auto path=directory+item.first+QStringLiteral(".sqlite");CHECK(QFile::copy(original,path));
        {Db db(path);db.exec(item.second);}
        const auto before=digest(path);query=request(parameters);query.relativeDatabase=QStringLiteral("devices/source_1/recordings/%1.sqlite").arg(item.first);
        CHECK(!read(reader,query).error.isEmpty());CHECK(digest(path)==before);
    }
    query=request(parameters);query.mode=HistoryRequest::Mode::RawRange;
    const auto token=reader.query(query);CHECK(token!=0 && reader.query(query)==0);reader.cancel();
    std::optional<HistoryResult> cancelled;QObject context;
    QObject::connect(&reader,&RecordingHistory::finished,&context,[&](HistoryResult value){cancelled=std::move(value);});
    CHECK(waitFor([&]{return cancelled.has_value();}));CHECK(cancelled && cancelled->cancelled && cancelled->points.isEmpty());
    for(const auto mode:{HistoryRequest::Mode::RawRange,HistoryRequest::Mode::Catalog}) {
        RecordingHistory late;CancelAtDelivery atDelivery(late);auto lateRequest=request(parameters);lateRequest.mode=mode;
        const auto result=read(late,lateRequest);
        CHECK(atDelivery.invoked && result.cancelled && result.points.isEmpty() && result.seriesList.isEmpty());
    }
    QPointer<RecordingHistory> owner=new RecordingHistory;
    CHECK(owner->query(request(parameters))!=0);delete owner.data();CHECK(owner.isNull());QCoreApplication::processEvents();
}
void live(const QString& root)
{
    auto parameters=context(root,QStringLiteral("devices/source_1/recordings/live.sqlite"));
    RecordingStore store;CHECK(store.start(parameters));CHECK(waitFor([&]{return store.progress().state==RecordingStore::State::Recording;}));
    const auto path=QDir(root).filePath(parameters.relativeDatabase);Db blocker(path);blocker.exec(QStringLiteral("BEGIN IMMEDIATE"));
    CHECK(store.submit(frame(1,12))==RecordingStore::Submission::Queued);
    RecordingHistory reader;auto query=request(parameters);query.mode=HistoryRequest::Mode::RawRange;
    auto hidden=read(reader,query);CHECK(hidden.error.isEmpty() && hidden.points.isEmpty() && store.progress().committed==0);
    blocker.exec(QStringLiteral("COMMIT"));CHECK(waitFor([&]{return store.progress().committed==1;}));
    auto committed=read(reader,query);CHECK(committed.error.isEmpty() && committed.points.size()==1 && committed.points[0].plot==12);
    CHECK(store.stop() && waitFor([&]{return store.progress().state==RecordingStore::State::Finished;}));
}
void categorical(const QString& root)
{
    auto c=context(root,QStringLiteral("devices/source_1/recordings/categorical.sqlite"));
    c.initialSession.fields={{1,"control","State",RecordedScalar::U16,true}};
    auto& field=c.initialSession.fields.front();
    field.labels={{QByteArray::fromHex("0000"),"Idle"},{QByteArray::fromHex("0100"),"Run"},{QByteArray::fromHex("0200"),"Fault"}};
    field.labelsComplete=true;
    RecordingStore store;CHECK(store.start(c));CHECK(waitFor([&]{return store.progress().state==RecordingStore::State::Recording;}));
    for(int i=1;i<=5;++i) {
        auto f=frame(i);f.completedNs=(i==3?2:i)*10;f.startedNs=f.completedNs-1;
        f.rows[0].width=2;f.rows[0].raw.fill(0);f.rows[0].raw[0]=quint8(i<=3?i-1:5-i);
        CHECK(store.submit(f)==RecordingStore::Submission::Queued);
    }
    CHECK(store.stop()&&waitFor([&]{return store.progress().state==RecordingStore::State::Finished;}));
    RecordingHistory reader;auto q=request(c);q.buckets=1;
    auto values=read(reader,q);
    CHECK(values.error.isEmpty()&&!values.truncated&&values.points.size()==5);
    CHECK(values.series.labelsComplete&&values.series.labels.size()==3&&values.series.labels[1].name=="Run");
    if(values.points.size()==5) CHECK(values.points[1].raw==QByteArray::fromHex("0100")&&values.points[3].raw==QByteArray::fromHex("0100"));
    q.maximumPoints=4;values=read(reader,q);CHECK(values.truncated&&values.points.size()==4&&values.next.valid);
    q.fromNs=15;q.throughNs=45;values=read(reader,q);
    CHECK(values.truncated&&values.points.size()==4&&values.scannedRows==4&&values.next.sequence==4);
    if(values.points.size()==4) CHECK(values.points.front().boundary&&!values.points.back().boundary);
    q.after=values.next;values=read(reader,q);
    CHECK(!values.truncated&&!values.next.valid&&values.points.size()==1&&values.points[0].boundary&&values.points[0].key.sequence==5);
    q.after={};
    q.mode=HistoryRequest::Mode::AtOrBefore;q.cursorNs=19;
    values=read(reader,q);CHECK(values.points.size()==1&&values.points[0].plot==0);
    q.cursorNs=20;values=read(reader,q);CHECK(values.points.size()==1&&values.points[0].plot==2&&values.points[0].key.sequence==3);
    q.cursorNs=0;values=read(reader,q);CHECK(values.points.isEmpty());
    // Old recordings remain readonly-readable without consulting a live device.
    const auto path=QDir(root).filePath(c.relativeDatabase);
    const auto legacy=QDir(root).filePath(QStringLiteral("devices/source_1/recordings/categorical-v1.sqlite"));
    CHECK(QFile::copy(path,legacy));
    {Db db(legacy);db.exec("DROP TABLE enum_labels");db.exec("DROP TABLE enum_metadata");
     db.exec("ALTER TABLE fields DROP COLUMN member");db.exec("ALTER TABLE fields DROP COLUMN endpoint");db.exec("PRAGMA user_version=1");}
    q.relativeDatabase=QStringLiteral("devices/source_1/recordings/categorical-v1.sqlite");q.cursorNs=25;
    const auto before=digest(legacy);values=read(reader,q);
    CHECK(values.error.isEmpty()&&values.series.labels.isEmpty()&&!values.series.labelsComplete&&values.points[0].plot==2&&digest(legacy)==before);
    // Appending a new run upgrades metadata only. Existing samples stay exact.
    auto next=c;next.runId=QUuid::createUuid().toString(QUuid::WithoutBraces);next.relativeDatabase=q.relativeDatabase;
    RecordingStore append;CHECK(append.start(next));CHECK(waitFor([&]{return append.progress().state==RecordingStore::State::Recording;}));
    CHECK(append.stop()&&waitFor([&]{return append.progress().state==RecordingStore::State::Finished;}));
    values=read(reader,q);CHECK(values.error.isEmpty()&&values.series.labels.isEmpty()&&values.points[0].raw==QByteArray::fromHex("0200"));
    q.runId=next.runId;values=read(reader,q);CHECK(values.error.isEmpty()&&values.series.labelsComplete&&values.series.labels.size()==3);

    for (const bool badComplete : {true, false}) {
        const auto relative=badComplete ? QStringLiteral("devices/source_1/recordings/bad-complete.sqlite")
                                       : QStringLiteral("devices/source_1/recordings/bad-ordinal.sqlite");
        CHECK(QFile::copy(path,QDir(root).filePath(relative)));
        {
            Db corrupt(QDir(root).filePath(relative));
            corrupt.exec("PRAGMA ignore_check_constraints=ON");
            if (badComplete) corrupt.exec("UPDATE enum_metadata SET complete=4294967297");
            else {
                corrupt.exec("DELETE FROM enum_labels WHERE ordinal<>0");
                corrupt.exec("UPDATE enum_labels SET ordinal=4294967296");
            }
        }
        auto malformed=request(c);malformed.relativeDatabase=relative;
        CHECK(!read(reader,malformed).error.isEmpty());
    }
    // An out-of-budget right anchor must not be decoded early. Report the
    // complete bounded prefix, then validate that actual row on continuation.
    const auto deferred=QStringLiteral("devices/source_1/recordings/deferred-successor.sqlite");
    CHECK(QFile::copy(path,QDir(root).filePath(deferred)));
    {Db corrupt(QDir(root).filePath(deferred));corrupt.exec("UPDATE samples SET raw=x'00' WHERE sequence=5");}
    auto bounded=request(c);bounded.relativeDatabase=deferred;bounded.fromNs=15;bounded.throughNs=45;bounded.maximumPoints=4;
    values=read(reader,bounded);
    CHECK(values.error.isEmpty()&&values.truncated&&values.points.size()==4&&values.next.sequence==4);
    bounded.after=values.next;CHECK(!read(reader,bounded).error.isEmpty());
    // A resumed page does not decode the already-consumed leading anchor.
    const auto resumed=QStringLiteral("devices/source_1/recordings/consumed-predecessor.sqlite");
    CHECK(QFile::copy(path,QDir(root).filePath(resumed)));
    bounded.relativeDatabase=resumed;bounded.after={};bounded.maximumScannedRows=1;
    values=read(reader,bounded);CHECK(values.truncated&&values.points.size()==1&&values.next.sequence==1);
    bounded.after=values.next;
    {Db corrupt(QDir(root).filePath(resumed));corrupt.exec("UPDATE samples SET raw=x'00' WHERE sequence=1");}
    values=read(reader,bounded);
    CHECK(values.error.isEmpty()&&values.truncated&&values.points.size()==1&&values.scannedRows==1&&values.next.sequence==2);
}
void categoricalBoundaries(const QString& root)
{
    auto c=context(root,QStringLiteral("devices/source_1/recordings/boundaries.sqlite"));
    c.initialSession.fields={{1,"control","Enabled",RecordedScalar::Boolean,false},
                             {2,"control","Mode",RecordedScalar::U16,true}};
    RecordingStore store;CHECK(store.start(c));
    CHECK(waitFor([&]{return store.progress().state==RecordingStore::State::Recording;}));
    for (int i=1;i<=4;++i) {
        auto f=frame(i);f.completedNs=i==4?90:i==3?50:i==2?30:10;f.startedNs=f.completedNs-1;
        f.count=2;
        f.rows[0].field=1;f.rows[0].width=1;f.rows[0].raw.fill(0);f.rows[0].raw[0]=i==2?1:0;
        f.rows[1].field=2;f.rows[1].width=2;f.rows[1].raw.fill(0);f.rows[1].raw[0]=quint8(i-1);
        if (i==3) {f.status=19;f.disposition=FrameDisposition::Failed;f.count=1;f.rows[0].field=2;f.rows[0].width=0;}
        CHECK(store.submit(f)==RecordingStore::Submission::Queued);
    }
    auto second=c.initialSession;second.key=2;second.nativeSession="2";second.admission="second";
    CHECK(store.beginSession(second));
    auto next=frame(5);next.session=2;next.completedNs=110;next.startedNs=109;next.count=1;
    next.rows[0].field=1;next.rows[0].width=1;next.rows[0].raw.fill(0);next.rows[0].raw[0]=1;
    CHECK(store.submit(next)==RecordingStore::Submission::Queued);
    CHECK(store.stop()&&waitFor([&]{return store.progress().state==RecordingStore::State::Finished;}));
    RecordingHistory reader;
    for (const quint32 field : {quint32(1),quint32(2)}) {
        auto q=request(c);q.field=field;q.fromNs=15;q.throughNs=25;
        auto result=read(reader,q);
        CHECK(result.error.isEmpty()&&!result.truncated&&result.scannedRows==2&&result.points.size()==2);
        if(result.points.size()==2) {
            CHECK(result.points[0].key.monotonicNs==10&&result.points[1].key.monotonicNs==30);
            CHECK(result.points[0].boundary&&result.points[1].boundary);
            CHECK(result.points[0].breakBefore&&!result.points[1].breakBefore);
        }
        q.mode=HistoryRequest::Mode::RawRange;result=read(reader,q);
        CHECK(result.error.isEmpty()&&result.points.isEmpty());
        q.mode=HistoryRequest::Mode::AtOrBefore;q.cursorNs=25;result=read(reader,q);
        CHECK(result.points.size()==1&&result.points[0].key.monotonicNs==10&&!result.points[0].boundary);
        q.mode=HistoryRequest::Mode::PlotRange;q.fromNs=35;q.throughNs=45;result=read(reader,q);
        CHECK(result.points.size()==2&&result.points[0].plot.has_value()&&!result.points[1].plot);
        if(result.points.size()==2) CHECK(result.points[1].boundary&&result.points[1].key.monotonicNs==50&&result.points[1].breakBefore);
        q.fromNs=55;q.throughNs=85;result=read(reader,q);
        CHECK(result.points.size()==2&&!result.points[0].plot&&result.points[1].plot.has_value());
        if(result.points.size()==2) CHECK(result.points[0].key.monotonicNs==50&&result.points[1].key.monotonicNs==90&&result.points[1].breakBefore);
        q.fromNs=91;q.throughNs=109;result=read(reader,q);
        CHECK(result.points.size()==1&&result.points[0].boundary&&result.points[0].key.monotonicNs==90);
        q.fromNs=0;q.throughNs=9;result=read(reader,q);
        CHECK(result.points.size()==1&&result.points[0].boundary&&result.points[0].key.monotonicNs==10&&result.points[0].breakBefore);
        q.mode=HistoryRequest::Mode::LatestPlot;q.latestWindowNs=5;result=read(reader,q);
        CHECK(result.fromNs==85&&result.throughNs==90&&result.points.size()==2);
        if(result.points.size()==2) CHECK(result.points[0].boundary&&!result.points[1].boundary&&result.points[0].key.monotonicNs==50);
        q.mode=HistoryRequest::Mode::PlotRange;q.fromNs=15;q.throughNs=85;q.maximumPoints=4;
        result=read(reader,q);
        CHECK(result.points.size()==4&&!result.truncated&&result.scannedRows==4);
        if(result.points.size()==4) CHECK(result.points.front().boundary&&result.points.back().boundary);
        q.maximumScannedRows=1;
        QVector<qint64> sequences;int pages=0;
        do {
            result=read(reader,q);++pages;
            CHECK(result.error.isEmpty()&&result.points.size()<=1&&result.scannedRows<=1);
            for(const auto& point:result.points) sequences.push_back(point.key.sequence);
            if(result.truncated) CHECK(result.next.valid&&(!q.after.valid||result.next.sequence>q.after.sequence));
            q.after=result.next;
        } while(result.truncated&&pages<6);
        CHECK((sequences==QVector<qint64>{1,2,3,4})&&pages==4&&!result.truncated);
    }
}
} // namespace
// Values inside a struct Field are series of their own: listed after their
// Field's name by member, read by their 64-bit key, named by path.
void memberCatalogue(const QString& root)
{
    auto parameters = context(root, QStringLiteral("devices/source_1/recordings/members.sqlite"));
    const quint64 gainKey = 9 | quint64{1} << 32, sampleKey = 9 | quint64{6} << 32;
    RecordedField gain{gainKey, QStringLiteral("device"), QStringLiteral("Config"), RecordedScalar::F64, false};
    gain.endpoint = 9; gain.member = QStringLiteral("Gain");
    RecordedField sample = gain; sample.id = sampleKey; sample.member = QStringLiteral("Samples[3]");
    parameters.initialSession.fields = {sample, gain, {7, QStringLiteral("device"), QStringLiteral("Config2"), RecordedScalar::F64, false}};
    RecordingStore store;
    CHECK(store.start(parameters));
    CHECK(waitFor([&]{return store.progress().state==RecordingStore::State::Recording;}));
    for (int i = 1; i <= 3; ++i) {
        auto read = frame(i, i * 1.5);
        // The last as a Field of a Batch (WL-6), read back as it was recorded.
        read.operation = i == 3 ? RecordedOperation::Batch : RecordedOperation::FieldRead;
        read.count = 2;
        read.rows[0].field = gainKey;
        read.rows[1] = read.rows[0];
        read.rows[1].field = sampleKey;
        CHECK(store.submit(read) == RecordingStore::Submission::Queued);
    }
    CHECK(store.stop()); CHECK(waitFor([&]{return store.progress().state==RecordingStore::State::Finished;}));
    RecordingHistory reader;
    HistoryRequest query;
    query.mode = HistoryRequest::Mode::Catalog;
    query.projectRoot = parameters.projectRoot; query.relativeDatabase = parameters.relativeDatabase;
    auto result = read(reader, query);
    CHECK(result.error.isEmpty() && result.seriesList.size() == 3);
    // By group, name, member: Config.Gain, Config.Samples[3], then Config2.
    CHECK(result.seriesList[0].member == QStringLiteral("Gain") && result.seriesList[0].field == qint64(gainKey) &&
          result.seriesList[0].endpoint == 9);
    CHECK(result.seriesList[1].member == QStringLiteral("Samples[3]") && result.seriesList[2].member.isEmpty() &&
          result.seriesList[2].field == 7 && result.seriesList[2].endpoint == 7);
    query = request(parameters);
    query.mode = HistoryRequest::Mode::RawRange;
    query.field = qint64(sampleKey);
    result = read(reader, query);
    CHECK(result.error.isEmpty() && result.series.member == QStringLiteral("Samples[3]") && result.points.size() == 3);
    CHECK(result.points[2].plot && *result.points[2].plot == 4.5);
    CHECK(result.points[0].operation == RecordedOperation::FieldRead &&
          result.points[2].operation == RecordedOperation::Batch);
}

// A version 2 file reads the same before and after a new run moved it to
// version 4; a value's key in a version 2 file is refused.
void legacyFile(const QString& root)
{
    const auto relative = QStringLiteral("devices/source_1/recordings/legacy-v2.sqlite");
    auto parameters = context(root, relative);
    RecordingStore store;
    CHECK(store.start(parameters));
    CHECK(waitFor([&]{return store.progress().state==RecordingStore::State::Recording;}));
    for (int i = 1; i <= 4; ++i) CHECK(store.submit(frame(i, i)) == RecordingStore::Submission::Queued);
    CHECK(store.stop()); CHECK(waitFor([&]{return store.progress().state==RecordingStore::State::Finished;}));
    const auto path = QDir(parameters.projectRoot).filePath(relative);
    {Db db(path);db.exec("ALTER TABLE fields DROP COLUMN member");db.exec("ALTER TABLE fields DROP COLUMN endpoint");
     db.exec("PRAGMA user_version=2");}
    RecordingHistory reader;
    auto query = request(parameters);
    query.mode = HistoryRequest::Mode::RawRange;
    const auto before = read(reader, query);
    CHECK(before.error.isEmpty() && before.points.size() == 4 && before.series.member.isEmpty() && before.series.endpoint == 1);
    {
        // A key above 2^32 has no meaning before version 4.
        const auto copy = QDir(parameters.projectRoot).filePath(QStringLiteral("devices/source_1/recordings/legacy-bad.sqlite"));
        CHECK(QFile::copy(path, copy));
        {Db db(copy);db.exec(QStringLiteral("UPDATE fields SET id=%1 WHERE id=2").arg(qint64(2 | quint64{1} << 32)));}
        HistoryRequest bad;
        bad.mode = HistoryRequest::Mode::Catalog;
        bad.projectRoot = parameters.projectRoot; bad.relativeDatabase = QStringLiteral("devices/source_1/recordings/legacy-bad.sqlite");
        CHECK(!read(reader, bad).error.isEmpty());
    }
    auto next = parameters;
    next.runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    RecordingStore append;
    CHECK(append.start(next));
    CHECK(waitFor([&]{return append.progress().state==RecordingStore::State::Recording;}));
    CHECK(append.stop()); CHECK(waitFor([&]{return append.progress().state==RecordingStore::State::Finished;}));
    const auto after = read(reader, query);
    CHECK(after.error.isEmpty() && after.points.size() == before.points.size());
    for (int i = 0; i < after.points.size(); ++i)
        CHECK(after.points[i].raw == before.points[i].raw && after.points[i].key.sequence == before.points[i].key.sequence);
}

// A project deep in the file system records and reads back like any other.
// Its root alone passes MAX_PATH (260), so the database, its lock and every
// sidecar SQLite derives from its name (-wal, -shm, -journal) lie past it on
// Windows. One folder carries characters a URI reads as syntax, and letters
// outside ASCII, so a name handed on as a URI must still be the same path.
void deepProject(const QString& root)
{
    auto deep = QFileInfo(root).canonicalFilePath() + QStringLiteral("/odd #1 50% & a=b; тека");
    for (int i = 0; deep.size() < 280; ++i)
        deep += QStringLiteral("/deep-project-folder-") + QString::number(i) + QStringLiteral("-abcdefghijklmnopqrstuvwxyz");
    CHECK(QDir().mkpath(deep));
    const auto parameters = context(deep);
    const auto path = QDir(parameters.projectRoot).filePath(parameters.relativeDatabase);
    CHECK(path.size() > 300);
    const auto report = [](const char* stage, const QString& error) {
        if (!error.isEmpty()) std::fprintf(stderr, "deep project, %s: %s\n", stage, qPrintable(error));
    };
    RecordingHistory reader;
    // Two runs into the same database in one process: the second finds the
    // first one's lock released, not left behind.
    auto second = parameters;
    second.runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    for (const auto& [run, frames] : {std::pair{parameters, 20}, std::pair{second, 5}}) {
        auto query = request(run);
        query.mode = HistoryRequest::Mode::RawRange;
        RecordingStore store;
        CHECK(store.start(run));
        CHECK(waitFor([&]{return store.progress().state!=RecordingStore::State::Starting;}));
        report("start", store.progress().error);
        CHECK(store.progress().state == RecordingStore::State::Recording);
        for (int i = 1; i <= frames; ++i) CHECK(store.submit(frame(i, i)) == RecordingStore::Submission::Queued);
        CHECK(waitFor([&]{return store.progress().committed==frames;}));
        // The write-ahead log and its index sit beside the database under the
        // plain name, and a reader opens the file while the writer holds them.
        CHECK(QFileInfo(path + QStringLiteral("-wal")).isFile() && QFileInfo(path + QStringLiteral("-shm")).isFile());
        const auto live = read(reader, query);
        report("live read", live.error);
        CHECK(live.error.isEmpty() && live.points.size() == frames);
        CHECK(store.stop());
        CHECK(waitFor([&]{const auto state=store.progress().state;
            return state==RecordingStore::State::Finished || state==RecordingStore::State::Failed;}));
        const auto done = store.progress();
        report("stop", done.error);
        // What the user is shown is the plain path, not SQLite's spelling of it.
        CHECK(done.state == RecordingStore::State::Finished && done.committed == frames && done.databasePath == path);
    }
    CHECK(QFileInfo(path).isFile());
    // Nothing beside the database but what SQLite keeps: no lock left behind.
    const auto entries = QDir(QFileInfo(path).absolutePath()).entryList(QDir::Files | QDir::Hidden);
    CHECK(entries.contains(QStringLiteral("history.sqlite")));
    for (const auto& entry : entries)
        CHECK(entry == u"history.sqlite" || entry == u"history.sqlite-wal" || entry == u"history.sqlite-shm");
    for (const auto& [run, frames] : {std::pair{parameters, 20}, std::pair{second, 5}}) {
        auto query = request(run);
        query.mode = HistoryRequest::Mode::RawRange;
        const auto result = read(reader, query);
        report("read", result.error);
        CHECK(result.error.isEmpty() && !result.truncated && result.points.size() == frames);
        for (int i = 0; i < result.points.size(); ++i)
            CHECK(result.points[i].key.sequence == i + 1 && result.points[i].plot == double(i + 1));
    }
    HistoryRequest catalog;
    catalog.mode = HistoryRequest::Mode::Catalog;
    catalog.projectRoot = parameters.projectRoot; catalog.relativeDatabase = parameters.relativeDatabase; catalog.generation = 89;
    const auto series = read(reader, catalog);
    report("catalog", series.error);
    CHECK(series.error.isEmpty() && series.seriesList.size() == 12);
}

int main(int argc,char** argv)
{
    QCoreApplication app(argc,argv);qInstallMessageHandler(messages);
    CHECK(QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE")));
    QTemporaryDir root(QDir::currentPath()+QStringLiteral("/history-project-XXXXXX"));CHECK(root.isValid());
    if(!root.isValid())return 1;
    const auto parameters=context(root.path());fixture(parameters);
    const auto databasePath=QDir(parameters.projectRoot).filePath(parameters.relativeDatabase);const auto before=digest(databasePath);
    ranges(parameters);catalogue(parameters);cursor(parameters);refusals(parameters);CHECK(digest(databasePath)==before);live(root.path());categorical(root.path());categoricalBoundaries(root.path());
    memberCatalogue(root.path());legacyFile(root.path());deepProject(root.path());
    QCoreApplication::processEvents();CHECK(warnings==0);
    std::printf("history-reader: %d checks, %d failures, %d Qt warnings\n",checks,failures,warnings);return failures?1:0;
}
