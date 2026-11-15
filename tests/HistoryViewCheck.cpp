#include "HistoryView.hpp"
#include "ProjectState.hpp"
#include "RecordingStore.hpp"
#include "MultiHistoryFixture.hpp"
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QEvent>
#include <QtCore/QFileInfo>
#include <QtCore/QPointer>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <QtCore/QUuid>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
using namespace telemetry_client;
namespace {
int checkCount = 0, failures = 0, warnings = 0;
#define CHECK(x)                                                               \
  do {                                                                         \
    ++checkCount;                                                              \
    if (!(x)) {                                                                \
      ++failures;                                                              \
      std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x);                     \
    }                                                                          \
  } while (false)
void messages(QtMsgType kind, const QMessageLogContext &, const QString &text) {
  if (kind == QtWarningMsg || kind == QtCriticalMsg || kind == QtFatalMsg)
    ++warnings;
  std::fprintf(stderr, "Qt: %s\n", qPrintable(text));
}
bool waitFor(const std::function<bool()> &done) {
  QElapsedTimer timer;
  timer.start();
  while (!done() && timer.elapsed() < 10000) {
    QCoreApplication::processEvents();
    QThread::msleep(1);
  }
  return done();
}
void idle(HistoryView &view) {
  CHECK(waitFor([&] { return !view.busy(); }));
  CHECK(view.error().isEmpty());
}
struct Fixture {
  RecordingContext context;
  QString database;
};
Fixture create(ProjectState &project) {
  Fixture f;
  auto &c = f.context;
  c.projectRoot = project.rootPath();
  c.relativeDatabase =
      QStringLiteral("devices/source_1/recordings/values.sqlite");
  c.runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
  c.sourceId = QStringLiteral("source_1");
  c.sourceConfidence = QStringLiteral("connection-local");
  c.startedUtcMs = 1000;
  c.monotonicOriginNs = 1000000000;
  auto &s = c.initialSession;
  s.key = 1;
  s.nativeSession = QStringLiteral("native");
  s.admission = QStringLiteral("admission");
  s.fingerprint = QByteArray(8, 'a');
  s.utcMs = 1000;
  s.monotonicNs = c.monotonicOriginNs;
  s.fields = {{1, QStringLiteral("raw.group"), QStringLiteral("HugeFloat"),
               RecordedScalar::F64, false},
              {2, QStringLiteral("raw.group"), QStringLiteral("ExactU64"),
               RecordedScalar::U64, false},
              {3, QStringLiteral("raw.group"), QStringLiteral("Empty"),
               RecordedScalar::U8, false},
              {4, QStringLiteral("raw.group"), QStringLiteral("ExactS64"),
               RecordedScalar::S64, false}};
  RecordingStore store;
  CHECK(store.start(c, {512, 1024 * 1024}));
  CHECK(waitFor([&] {
    return store.progress().state == RecordingStore::State::Recording;
  }));
  f.database = store.progress().databasePath;
  for (int i = 1; i <= 200; ++i) {
    RecordedFrame frame;
    frame.sequence = i;
    frame.session = 1;
    frame.cycle = i;
    frame.startedNs = c.monotonicOriginNs + i * 100000000LL - 1;
    frame.completedNs = frame.startedNs + 1;
    frame.utcMs = 1000 + i;
    frame.count = 1;
    auto &row = frame.rows[0];
    row.field = 1;
    row.width = 8;
    double value = i == 50 ? 1.79e308 : i == 150 ? -1.79e308 : double(i);
    quint64 bits;
    std::memcpy(&bits, &value, 8);
    for (int n = 0; n < 8; ++n)
      row.raw[n] = quint8(bits >> (n * 8));
    if (i == 75) {
      row.width = 0;
      row.valueStatus = 3;
    }
    if (i == 100) {
      frame.count = 3;
      frame.rows[1].field = 2;
      frame.rows[1].width = 8;
      frame.rows[1].raw.fill(0xff);
      frame.rows[2].field = 4;
      frame.rows[2].width = 8;
      frame.rows[2].raw[7] = 0x80;
    }
    if (i == 180) {
      const auto nan = QByteArray::fromHex("452301000000f87f");
      std::copy(nan.begin(), nan.end(), row.raw.begin());
    }
    CHECK(store.submit(frame) == RecordingStore::Submission::Queued);
  }
  CHECK(store.stop());
  CHECK(waitFor([&] {
    return store.progress().state == RecordingStore::State::Finished;
  }));
  CHECK(store.progress().committed == 200);
  return f;
}
int indexOf(const HistoryView &view, const QString &field) {
  const auto all = view.series();
  for (int i = 0; i < all.size(); ++i)
    if (all[i].toMap().value("field").toString() == field)
      return i;
  return -1;
}
void basic(ProjectState &project, const Fixture &f) {
  HistoryView view(&project);
  CHECK(view.open(f.database));
  idle(view);
  CHECK(view.hasDatabase());
  CHECK(view.series().size() == 4);
  CHECK(view.selectedIndex() >= 0);
  CHECK(!view.follow());
  CHECK(view.select(indexOf(view, "1")));
  idle(view);
  CHECK(view.points().size() <= 4096);
  CHECK(!view.points().isEmpty());
  CHECK(view.valueScale() > 1e300);
  CHECK(view.valueCaption().contains(
      QString::number(view.valueScale(), 'g', 17)));
  bool gap = false, positive = false, negative = false;
  for (const auto &v : view.points()) {
    auto point = v.toMap();
    CHECK(std::isfinite(point.value("x").toDouble()));
    CHECK(std::isfinite(point.value("y").toDouble()));
    gap |= !point.value("valid").toBool();
    positive |= point.value("y").toDouble() > 0.99;
    negative |= point.value("y").toDouble() < -0.99;
  }
  CHECK(gap && positive && negative);
  CHECK(std::isfinite(view.yMinimum()) && std::isfinite(view.yMaximum()));
  CHECK(view.yMinimum() < view.yMaximum());
  const auto source = view.sourceKey();
  CHECK(view.viewport(2, 5));
  CHECK(view.viewport(6, 9));
  idle(view);
  CHECK(view.sourceKey() == source);
  CHECK(view.viewportMinimum() == 6 && view.viewportMaximum() == 9);
  for (const auto &p : view.points())
    CHECK(p.toMap().value("x").toDouble() >= 6 &&
          p.toMap().value("x").toDouble() <= 9);
  CHECK(view.cursor(18, QStringLiteral("opaque/\u0416/1")));
  CHECK(view.cursor(7.5, QStringLiteral("opaque/\u0416/2")));
  idle(view);
  CHECK(view.cursorResult().value("token").toString() ==
        QStringLiteral("opaque/\u0416/2"));
  CHECK(view.cursorResult().value("state") == QStringLiteral("gap"));
  CHECK(view.cursor(18, "nan"));
  idle(view);
  CHECK(view.cursorResult().value("text").toString().contains("NaN"));
  CHECK(view.cursorResult().value("text").toString().contains(
      "452301000000f87f"));
  CHECK(view.cursorResult().value("state") == QStringLiteral("value"));
  CHECK(view.select(indexOf(view, "2")));
  idle(view);
  CHECK(view.points().size() == 1);
  CHECK(!view.points()[0].toMap().value("valid").toBool());
  CHECK(view.cursor(10, "u64"));
  idle(view);
  CHECK(view.cursorResult().value("text").toString().contains(
      "18446744073709551615"));
  CHECK(view.cursorResult().value("text").toString().contains(
      "ffffffffffffffff"));
  CHECK(view.select(indexOf(view, "4")));
  idle(view);
  CHECK(view.cursor(10, "s64"));
  idle(view);
  CHECK(view.cursorResult().value("text").toString().contains(
      "-9223372036854775808"));
  CHECK(view.select(indexOf(view, "3")));
  idle(view);
  CHECK(view.points().isEmpty());
  CHECK(view.cursor(1, "none"));
  idle(view);
  CHECK(view.cursorResult().value("state") == QStringLiteral("empty"));
  const auto oldPath = view.databasePath();
  CHECK(!view.open(f.database + "missing"));
  CHECK(view.databasePath() == oldPath);
  CHECK(!QFileInfo::exists(f.database + "missing"));
  CHECK(!view.viewport(std::nan(""), 3));
  CHECK(!view.cursor(1, {}));
  CHECK(!view.select(900));
  CHECK(project.rename(QStringLiteral("A renamed project")));
  CHECK(view.databasePath() == oldPath);
}
void persistence(ProjectState &project, const Fixture &f) {
  QVariantMap saved;
  {
    HistoryView view(&project);
    CHECK(view.open(f.database));
    idle(view);
    CHECK(view.select(indexOf(view, "4")));
    idle(view);
    view.setFollow(true);
    idle(view);
    CHECK(view.follow());
    saved = view.capture();
    CHECK(saved.value("session").metaType().id() == QMetaType::QString);
    CHECK(saved.value("field") == QStringLiteral("4"));
    CHECK(!saved.contains("follow"));
  }
  HistoryView restored(&project);
  CHECK(restored.restore(saved));
  idle(restored);
  CHECK(!restored.follow());
  CHECK(restored.series()[restored.selectedIndex()].toMap().value("field") ==
        QStringLiteral("4"));
  CHECK(restored.capture() == saved);
  auto missing = saved;
  missing["database"] = QStringLiteral("imports/absent.sqlite");
  CHECK(!restored.restore(missing));
  CHECK(!restored.error().isEmpty());
  CHECK(!QFileInfo::exists(
      project.filePath(missing.value("database").toString())));
  auto bad = saved;
  bad["session"] = 1;
  CHECK(!restored.restore(bad));
  bad = saved;
  bad["database"] = QStringLiteral("../outside.sqlite");
  CHECK(!restored.restore(bad));
  bad = saved;
  bad["secret"] = "none";
  CHECK(!restored.restore(bad));
  auto absent = saved;
  absent["field"] = QStringLiteral("12345");
  auto absentTraces = absent.value("traces").toList();
  auto absentTrace = absentTraces.first().toMap();
  absentTrace["field"] = QStringLiteral("12345");
  absentTraces[0] = absentTrace;
  absent["traces"] = absentTraces; // valid v2 primary, unavailable in this catalog
  CHECK(restored.restore(absent));
  CHECK(waitFor([&] { return !restored.busy(); }));
  CHECK(restored.selectedIndex() == -1);
  CHECK(!restored.error().isEmpty());
  CHECK(restored.capture() == absent);
  CHECK(restored.restore({}));
  CHECK(!restored.hasDatabase() && restored.series().isEmpty());
}
void asynchronous(ProjectState &project, const Fixture &f) {
  HistoryView view(&project);
  CHECK(view.open(f.database));
  view.setFollow(true);
  idle(view);
  CHECK(view.follow());
  CHECK(view.select(indexOf(view, "1")));
  idle(view);
  CHECK(!view.points().isEmpty());
  view.setFollow(false);
  idle(view);
  CHECK(view.select(indexOf(view, "1")));
  idle(view);
  const auto source = view.sourceKey();
  CHECK(view.viewport(0, 1));
  CHECK(view.cursor(0.5, "obsolete"));
  CHECK(view.viewport(10, 11));
  CHECK(view.cursor(10.5, "current"));
  idle(view);
  CHECK(view.sourceKey() == source);
  CHECK(view.cursorResult().value("token") == QStringLiteral("current"));
  CHECK(view.viewportMinimum() == 10 && view.viewportMaximum() == 11);
  QObject receiver;
  bool reentered = false;
  QObject::connect(&view, &HistoryView::changed, &receiver, [&] {
    if (!reentered && !view.series().isEmpty()) {
      reentered = true;
      CHECK(view.select(indexOf(view, "2")));
    }
  });
  CHECK(view.open(f.database));
  idle(view);
  CHECK(reentered);
  CHECK(view.series()[view.selectedIndex()].toMap().value("field") ==
        QStringLiteral("2"));
  auto *dying = new HistoryView(&project);
  QPointer<HistoryView> guard(dying);
  QObject deathReceiver;
  QObject::connect(dying, &HistoryView::changed, &deathReceiver, [&] {
    if (!dying->series().isEmpty())
      delete dying;
  });
  CHECK(dying->open(f.database));
  CHECK(waitFor([&] { return guard.isNull(); }));
  CHECK(view.viewport(0, 1));
  view.refresh();
  CHECK(view.select(indexOf(view, "4")));
  idle(view);
  CHECK(view.series()[view.selectedIndex()].toMap().value("field") ==
        QStringLiteral("4"));
  CHECK(!view.points().isEmpty());
  CHECK(view.open(f.database));
  QTemporaryDir other;
  CHECK(other.isValid());
  CHECK(project.create(other.path() + "/second/second.tproj"));
  CHECK(!view.hasDatabase());
  CHECK(view.points().isEmpty());
  CHECK(waitFor([&] { return !view.busy(); }));
  CHECK(project.open(f.context.projectRoot));
}
void numericAxes(ProjectState &project, const Fixture &source) {
  auto c = source.context;
  c.runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
  c.relativeDatabase =
      QStringLiteral("devices/source_1/recordings/axes.sqlite");
  auto &fields = c.initialSession.fields;
  fields.clear();
  for (quint32 id = 1; id <= 6; ++id)
    fields.push_back({id, QStringLiteral("axes"), QString::number(id),
                      RecordedScalar::F64, false});
  RecordingStore store;
  CHECK(store.start(c));
  CHECK(waitFor([&] {
    return store.progress().state == RecordingStore::State::Recording;
  }));
  const double values[] = {0.0,
                           1e-12,
                           (std::numeric_limits<double>::max)(),
                           -(std::numeric_limits<double>::max)(),
                           (std::numeric_limits<double>::denorm_min)(),
                           1.0};
  for (int sample = 1; sample <= 2; ++sample) {
    RecordedFrame frame;
    frame.sequence = frame.cycle = sample;
    frame.session = 1;
    frame.startedNs = c.monotonicOriginNs + sample * 1000000000LL - 1;
    frame.completedNs = frame.startedNs + 1;
    frame.utcMs = 1000 + sample;
    frame.count = 6;
    for (int i = 0; i < 6; ++i) {
      auto &row = frame.rows[i];
      row.field = i + 1;
      row.width = 8;
      const double value =
          i == 5 && sample == 2 ? std::nextafter(1.0, 2.0) : values[i];
      quint64 bits;
      std::memcpy(&bits, &value, 8);
      for (int n = 0; n < 8; ++n)
        row.raw[n] = quint8(bits >> (n * 8));
    }
    CHECK(store.submit(frame) == RecordingStore::Submission::Queued);
  }
  CHECK(store.stop());
  CHECK(waitFor([&] {
    return store.progress().state == RecordingStore::State::Finished;
  }));
  HistoryView view(&project);
  CHECK(view.open(store.progress().databasePath));
  idle(view);
  for (int i = 0; i < 6; ++i) {
    CHECK(view.select(indexOf(view, QString::number(i + 1))));
    idle(view);
    CHECK(std::isfinite(view.yMinimum()) && std::isfinite(view.yMaximum()));
    CHECK(view.yMinimum() < view.yMaximum());
    CHECK(std::isfinite(view.valueScale()) && view.valueScale() > 0);
    CHECK(view.points().size() == 2);
    for (const auto &entry : view.points()) {
      const auto point = entry.toMap();
      CHECK(point.value("valid").toBool());
      CHECK(std::isfinite(point.value("y").toDouble()));
      CHECK(point.value("y").toDouble() >= view.yMinimum());
      CHECK(point.value("y").toDouble() <= view.yMaximum());
    }
    if (i == 0)
      CHECK(view.yMinimum() == -1 && view.yMaximum() == 1);
    CHECK(view.cursor(1, QStringLiteral("axes/%1").arg(i)));
    idle(view);
    CHECK(view.cursorResult().value("state") == QStringLiteral("value"));
    CHECK(view.cursorResult().value("text").toString().contains(
        QStringLiteral("raw 0x")));
  }
}
void liveTail(ProjectState &project, const Fixture &source) {
  auto c = source.context;
  c.runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
  c.relativeDatabase =
      QStringLiteral("devices/source_1/recordings/live.sqlite");
  c.initialSession.fields.resize(1);
  RecordingStore store;
  CHECK(store.start(c));
  CHECK(waitFor([&] {
    return store.progress().state == RecordingStore::State::Recording;
  }));
  auto add = [&](qint64 sequence, double value) {
    RecordedFrame frame;
    frame.sequence = sequence;
    frame.session = 1;
    frame.cycle = sequence;
    frame.startedNs = c.monotonicOriginNs + sequence * 1000000000LL - 1;
    frame.completedNs = frame.startedNs + 1;
    frame.utcMs = 1000 + sequence;
    frame.count = 1;
    auto &row = frame.rows[0];
    row.field = 1;
    row.width = 8;
    quint64 bits;
    std::memcpy(&bits, &value, 8);
    for (int i = 0; i < 8; ++i)
      row.raw[i] = quint8(bits >> (i * 8));
    CHECK(store.submit(frame) == RecordingStore::Submission::Queued);
  };
  add(1, 1);
  CHECK(waitFor([&] { return store.progress().committed == 1; }));
  HistoryView view(&project);
  CHECK(view.open(store.progress().databasePath));
  idle(view);
  CHECK(view.points().size() == 1);
  const auto key = view.sourceKey();
  view.setFollow(true);
  idle(view);
  add(2, 2);
  CHECK(waitFor([&] { return store.progress().committed == 2; }));
  CHECK(waitFor([&] { return view.xMaximum() >= 2 && !view.busy(); }));
  CHECK(view.follow() && view.sourceKey() == key);
  CHECK(view.points().size() == 2);
  CHECK(view.viewportMaximum() >= 2);
  view.setFollow(false);
  idle(view);
  const auto revisionEnd = view.viewportMaximum();
  add(3, 3);
  CHECK(waitFor([&] { return store.progress().committed == 3; }));
  CHECK(view.viewportMaximum() == revisionEnd);
  CHECK(store.stop());
  CHECK(waitFor([&] {
    return store.progress().state == RecordingStore::State::Finished;
  }));
}

void multipleSeries(ProjectState &project) {
  checks::MultiHistoryFixture f;
  CHECK(f.create(project, QStringLiteral("multiple")));
  if (!f.error.isEmpty()) std::fprintf(stderr, "fixture: %s\n", qPrintable(f.error));
  HistoryView view(&project);
  CHECK(view.open(f.database, f.context.runId));
  idle(view);
  const int first = f.index(view, 1), second = f.index(view, 2);
  CHECK(first >= 0 && second >= 0 && first != second);
  CHECK(view.select(first));
  idle(view);
  const auto source = view.sourceKey();
  const auto firstKey = f.key(view, first);
  CHECK(!firstKey.isEmpty());
  CHECK(view.addSeries(second));
  idle(view);
  CHECK(view.traces().size() == 2 && view.sourceKey() == source);
  const auto secondKey = f.key(view, second);
  CHECK(!secondKey.isEmpty() && secondKey != firstKey);
  CHECK(view.viewport(1, 8));
  idle(view);
  const auto one = f.trace(view, firstKey), two = f.trace(view, secondKey);
  CHECK(one.value("points").toList().size() == 6);
  CHECK(two.value("points").toList().size() >= 6);
  CHECK(one.value("points").toList().first().toMap().value("x").toDouble() == 1);
  CHECK(two.value("points").toList().first().toMap().value("x").toDouble() == 3);
  CHECK(view.xMinimum() <= 1 && view.xMaximum() >= 8);
  bool gap = false;
  for (const auto &point : two.value("points").toList())
    gap |= !point.toMap().value("valid").toBool();
  CHECK(gap);
  CHECK(one.value("color") != two.value("color"));
  const auto color = two.value("color");
  const auto minimum = view.viewportMinimum(), maximum = view.viewportMaximum();
  CHECK(view.setSeriesVisible(secondKey, false));
  idle(view);
  CHECK(view.focusSeries(secondKey));
  idle(view);
  CHECK(!f.trace(view, secondKey).value("visible").toBool());
  CHECK(view.selectedIndex() == second && view.sourceKey() == source);
  CHECK(view.viewportMinimum() == minimum && view.viewportMaximum() == maximum);
  CHECK(f.trace(view, secondKey).value("color") == color);

  auto *reader = view.findChild<RecordingHistory *>();
  CHECK(reader);
  int started = 0;
  QObject receiver;
  if (reader) QObject::connect(reader, &RecordingHistory::changed, &receiver, [&] {
    if (reader->busy()) ++started;
  });
  CHECK(view.setSeriesVisible(firstKey, false));
  CHECK(waitFor([&] { return !view.busy(); }));
  const auto beforeHidden = started;
  CHECK(view.focusSeries(firstKey));
  QCoreApplication::processEvents();
  CHECK(started == beforeHidden);
  CHECK(view.traces().size() == 2);
  CHECK(!f.trace(view, firstKey).value("visible").toBool());
  CHECK(view.setSeriesVisible(firstKey, true));
  CHECK(view.setSeriesVisible(secondKey, true));
  idle(view);

  CHECK(view.addSeries(f.index(view, 3)));
  CHECK(view.addSeries(f.index(view, 4)));
  idle(view);
  CHECK(view.cursor(4, QStringLiteral("multi/exact")));
  idle(view);
  const auto samples = view.cursorResult().value("samples").toList();
  CHECK(samples.size() == 4);
  bool exactUnsigned = false, exactSigned = false;
  for (const auto &entry : samples) {
    const auto sample = entry.toMap();
    CHECK(sample.value("text").metaType().id() == QMetaType::QString);
    CHECK(sample.value("sampleX").toDouble() == 4);
    exactUnsigned |= sample.value("text").toString().contains("18446744073709551615");
    exactSigned |= sample.value("text").toString().contains("-9223372036854775808");
  }
  CHECK(exactUnsigned && exactSigned);
  CHECK(view.cursor(5, QStringLiteral("multi/gap")));
  idle(view);
  bool cursorGap = false;
  for (const auto &entry : view.cursorResult().value("samples").toList())
    cursorGap |= entry.toMap().value("key") == secondKey &&
                 entry.toMap().value("state") == QStringLiteral("gap");
  CHECK(cursorGap);

  const auto previous = view.capture();
  CHECK(!view.addSeries(checks::MultiHistoryFixture::index(view, f.context.runId, 2, 1)));
  CHECK(!view.addSeries(checks::MultiHistoryFixture::index(view, f.otherRun, 1, 1)));
  CHECK(view.capture() == previous);
  for (quint32 field = 5; field <= 16; ++field) CHECK(view.addSeries(f.index(view, field)));
  idle(view);
  CHECK(view.traces().size() == 16);
  const auto full = view.capture();
  CHECK(!view.addSeries(f.index(view, 17)));
  CHECK(view.capture() == full && view.traces().size() == 16);
  for (const auto &entry : view.traces())
    CHECK(entry.toMap().value("points").toList().size() <= 4096);
  CHECK(view.select(second));
  idle(view);
  CHECK(view.traces().size() == 1 && view.selectedIndex() == second);
}

void multiPersistence(ProjectState &project) {
  checks::MultiHistoryFixture f;
  CHECK(f.create(project, QStringLiteral("multi-persist")));
  HistoryView view(&project);
  CHECK(view.open(f.database, f.context.runId));
  idle(view);
  CHECK(view.select(f.index(view, 1)));
  CHECK(view.addSeries(f.index(view, 2)));
  idle(view);
  const auto firstKey = f.key(view, f.index(view, 1));
  const auto secondKey = f.key(view, f.index(view, 2));
  CHECK(view.setSeriesVisible(secondKey, false));
  CHECK(view.focusSeries(secondKey));
  CHECK(view.viewport(2, 6));
  idle(view);
  const auto saved = view.capture();
  CHECK(saved.value("version").toInt() == 3);
  CHECK(saved.value("field").toString() == QStringLiteral("2"));
  CHECK(saved.value("traces").toList().size() == 2);
  HistoryView restored(&project);
  CHECK(restored.restore(saved));
  idle(restored);
  CHECK(restored.capture() == saved);
  CHECK(restored.selectedIndex() == f.index(restored, 2));
  CHECK(!f.trace(restored, secondKey).value("visible").toBool());
  CHECK(f.trace(restored, firstKey).value("color") == f.trace(view, firstKey).value("color"));
  const auto savedTraces = restored.traces(); // rejection preserves this view's current plot
  auto corrupt = saved;
  auto members = corrupt.value("traces").toList();
  auto bad = members[1].toMap();
  bad["field"] = 2; // exact identifiers must be strings, never lossy numbers
  members[1] = bad;
  corrupt["traces"] = members;
  CHECK(!restored.restore(corrupt));
  CHECK(restored.capture() == saved);
  CHECK(restored.traces() == savedTraces);
  corrupt = saved;
  members = saved.value("traces").toList();
  members[1] = members[0];
  corrupt["traces"] = members;
  CHECK(!restored.restore(corrupt));
  CHECK(restored.capture() == saved);
  corrupt = saved;
  corrupt["field"] = QStringLiteral("18"); // primary must belong to basket
  CHECK(!restored.restore(corrupt));
  CHECK(restored.capture() == saved);
  auto legacy = saved;
  legacy["version"] = 1;
  legacy.remove("traces");
  CHECK(restored.restore(legacy));
  idle(restored);
  CHECK(restored.traces().size() == 1 && restored.selectedIndex() == f.index(restored, 2));

  CHECK(restored.restore(saved));
  idle(restored);
  const auto colors = restored.capture().value("traces");
  const int previousIndex = f.index(restored, 1);
  CHECK(f.sql("UPDATE fields SET name='ZZZ renamed signal' WHERE run=? AND session=1 AND id=1", {f.context.runId}));
  restored.refresh();
  idle(restored);
  CHECK(f.index(restored, 1) != previousIndex);
  CHECK(f.trace(restored, firstKey).value("index").toInt() == f.index(restored, 1));
  CHECK(restored.capture().value("traces") == colors);
  CHECK(f.sql("DELETE FROM fields WHERE run=? AND session=1 AND id=2", {f.context.runId}));
  restored.refresh();
  CHECK(waitFor([&] { return !restored.busy(); }));
  CHECK(restored.traces().size() == 2);
  CHECK(f.trace(restored, secondKey).value("index").toInt() == -1);
  CHECK(!restored.error().isEmpty());
  for (const auto &entry : restored.traces()) CHECK(entry.toMap().value("points").toList().isEmpty());
  CHECK(restored.removeSeries(secondKey));
  idle(restored);
  CHECK(restored.traces().size() == 1 && !restored.points().isEmpty());
}

void multiAsyncAtomicity(ProjectState &project) {
  checks::MultiHistoryFixture f;
  CHECK(f.create(project, QStringLiteral("multi-atomic")));
  HistoryView view(&project);
  CHECK(view.open(f.database, f.context.runId));
  idle(view);
  CHECK(view.select(f.index(view, 1)));
  CHECK(view.addSeries(f.index(view, 2)));
  idle(view);
  CHECK(view.viewport(1, 8));
  idle(view);
  CHECK(view.cursor(4, "obsolete"));
  CHECK(view.viewport(3, 6));
  CHECK(view.cursor(5, "latest"));
  idle(view);
  CHECK(view.cursorResult().value("token") == QStringLiteral("latest"));
  CHECK(view.viewportMinimum() == 3 && view.viewportMaximum() == 6);
  CHECK(view.open(f.database, f.otherRun));
  idle(view);
  CHECK(view.traces().size() == 1);
  CHECK(view.series()[view.selectedIndex()].toMap().value("runId") == f.otherRun);
  CHECK(view.cursorResult().isEmpty());
  CHECK(view.open(f.database, f.context.runId));
  idle(view);
  CHECK(view.select(f.index(view, 1)));
  CHECK(view.addSeries(f.index(view, 2)));
  idle(view);
  const auto oldTraces = view.traces();
  const auto yMinimum = view.yMinimum(), yMaximum = view.yMaximum(), scale = view.valueScale();
  auto *reader = view.findChild<RecordingHistory *>();
  CHECK(reader);
  bool corrupted = false;
  QObject receiver;
  if (reader) QObject::connect(reader, &RecordingHistory::changed, &receiver, [&] {
    if (!corrupted && !reader->busy()) {
      corrupted = true;
      // complete() emits reader.changed before reader.finished: the first
      // trace succeeds, the second deterministically fails schema validation.
      CHECK(f.sql(QStringLiteral("DROP TABLE samples")));
    }
  });
  CHECK(view.viewport(3, 7));
  CHECK(waitFor([&] { return !view.busy(); }));
  CHECK(corrupted && !view.error().isEmpty());
  CHECK(view.traces() == oldTraces);
  CHECK(view.yMinimum() == yMinimum && view.yMaximum() == yMaximum && view.valueScale() == scale);
  CHECK(view.restore({}));
  CHECK(!view.hasDatabase() && view.traces().isEmpty() && view.points().isEmpty());
  CHECK(waitFor([&] { return !view.busy(); }));
}

void queryAdmissionReentrancy(ProjectState &project, const Fixture &source) {
  HistoryView view(&project);
  CHECK(view.open(source.database));
  idle(view);
  auto *reader = view.findChild<RecordingHistory *>();
  CHECK(reader);
  if (!reader) return;
  bool entered = false, inAdmission = false, finishedInAdmission = false;
  QObject receiver;
  QObject::connect(reader, &RecordingHistory::finished, &receiver, [&](const HistoryResult &) {
    finishedInAdmission |= inAdmission;
  });
  QObject::connect(reader, &RecordingHistory::changed, &receiver, [&] {
    if (!reader->busy() || entered) return;
    entered = inAdmission = true;
    // Admission publishes changed() before query() returns its token. A host
    // observer may process events and receive the result inside that signal.
    CHECK(waitFor([&] { return !reader->busy(); }));
    inAdmission = false;
  });
  CHECK(view.viewport(0, 8));
  CHECK(waitFor([&] { return !view.busy(); }));
  CHECK(entered && finishedInAdmission && view.error().isEmpty());
}

void displayTransforms(ProjectState &project) {
  checks::MultiHistoryFixture f;
  CHECK(f.create(project, QStringLiteral("affine")));
  HistoryView view(&project);
  CHECK(view.open(f.database, f.context.runId));
  idle(view);
  CHECK(view.select(f.index(view, 1)) && view.addSeries(f.index(view, 2)));
  idle(view);
  const auto key = f.key(view, f.index(view, 1));
  const auto other = f.key(view, f.index(view, 2));
  CHECK(view.cursor(4, QStringLiteral("before-transform")));
  idle(view);
  const auto original = view.cursorResult().value("samples").toList().first().toMap().value("text");
  auto *reader = view.findChild<RecordingHistory *>();
  int queries = 0;
  QObject receiver;
  if (reader) QObject::connect(reader, &RecordingHistory::changed, &receiver, [&] {
    if (reader->busy()) ++queries;
  });
  const auto source = view.sourceKey();
  const double low = view.viewportMinimum(), high = view.viewportMaximum();
  CHECK(view.configureSeries(key, QStringLiteral("#ABCDEF"), -2, 100));
  auto trace = f.trace(view, key);
  CHECK(trace.value("color") == QStringLiteral("#abcdef"));
  CHECK(trace.value("multiplier").toDouble() == -2 && trace.value("offset").toDouble() == 100);
  CHECK(trace.value("points").toList().first().toMap().value("y").toDouble() == 78);
  CHECK(f.trace(view, other).value("points").toList().first().toMap().value("y").toDouble() == 23);
  CHECK(view.cursorResult().value("samples").toList().first().toMap().value("text") == original);
  CHECK(view.sourceKey() == source && view.viewportMinimum() == low && view.viewportMaximum() == high);
  CHECK(queries == 0 && !view.busy());
  const auto configured = view.capture();
  for (const double invalid : {std::numeric_limits<double>::infinity(),
                               -std::numeric_limits<double>::infinity(),
                               std::numeric_limits<double>::quiet_NaN()}) {
    CHECK(!view.configureSeries(key, QStringLiteral("#123456"), invalid, 0));
    CHECK(!view.configureSeries(key, QStringLiteral("#123456"), 1, invalid));
    CHECK(view.capture() == configured);
  }
  CHECK(!view.configureSeries(key, QStringLiteral("red"), 1, 0));
  CHECK(!view.configureSeries(QStringLiteral("absent"), QStringLiteral("#123456"), 1, 0));
  CHECK(view.capture() == configured && queries == 0);
  CHECK(view.configureSeries(key, QStringLiteral("#123456"), 0, 7));
  for (const auto &point : f.trace(view, key).value("points").toList())
    if (point.toMap().value("valid").toBool()) CHECK(point.toMap().value("y").toDouble() == 7);
  CHECK(view.configureSeries(key, QStringLiteral("#123456"), std::numeric_limits<double>::max(), 0));
  for (const auto &point : f.trace(view, key).value("points").toList())
    CHECK(!point.toMap().value("valid").toBool());
  CHECK(view.cursorResult().value("samples").toList().first().toMap().value("displayText") ==
        QStringLiteral("Display result is not finite."));
  CHECK(view.configureSeries(key, QStringLiteral("#abcdef"), -2, 100));
  const auto state = view.capture();
  HistoryView restored(&project);
  CHECK(restored.restore(state));
  idle(restored);
  CHECK(restored.capture() == state);
  CHECK(restored.cursor(4, QStringLiteral("after-transform")));
  idle(restored);
  const auto row = restored.cursorResult().value("samples").toList().first().toMap();
  CHECK(row.value("text") == original);
  CHECK(row.value("displayText").toString().contains(QStringLiteral("72")));
  auto corrupt = state;
  auto members = state.value("traces").toList();
  auto member = members.first().toMap();
  member["multiplier"] = QStringLiteral("NaN");
  members[0] = member;
  corrupt["traces"] = members;
  CHECK(!restored.restore(corrupt) && restored.capture() == state);
  auto version2 = state;
  version2["version"] = 2;
  auto oldMembers = version2.value("traces").toList();
  for (auto &entry : oldMembers) {
    auto old = entry.toMap();
    old.remove("multiplier");
    old.remove("offset");
    entry = old;
  }
  version2["traces"] = oldMembers;
  CHECK(restored.restore(version2));
  idle(restored);
  CHECK(f.trace(restored, key).value("multiplier").toDouble() == 1 &&
        f.trace(restored, key).value("offset").toDouble() == 0);
  CHECK(restored.addSeries(f.index(restored, 3)));
  idle(restored);
  const auto u64Key = f.key(restored, f.index(restored, 3));
  CHECK(restored.configureSeries(u64Key, QStringLiteral("#123456"), 2, 0));
  CHECK(restored.cursor(4, QStringLiteral("finite-u64")));
  idle(restored);
  bool found = false;
  for (const auto &entry : restored.cursorResult().value("samples").toList()) {
    const auto sample = entry.toMap();
    if (sample.value("key") != u64Key) continue;
    found = true;
    CHECK(sample.value("text").toString().contains(QStringLiteral("18446744073709551615")));
    CHECK(sample.value("displayState") == QStringLiteral("notPlottable"));
    CHECK(sample.value("displayText") == QStringLiteral("Value is not plottable."));
  }
  CHECK(found);
}

void multiLiveTail(ProjectState &project, const Fixture &source) {
  checks::MultiHistoryFixture f;
  f.context = source.context;
  auto &context = f.context;
  context.relativeDatabase = QStringLiteral("devices/source_1/recordings/multi-live.sqlite");
  context.runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
  context.initialSession.fields = {
      {1, "measure", "Early", RecordedScalar::F64, false},
      {2, "measure", "Late", RecordedScalar::F64, false}};
  RecordingStore store;
  CHECK(store.start(context));
  CHECK(f.ready(store));
  CHECK(f.append(store, 1, 1, {1}));
  CHECK(f.append(store, 1, 4, {2}));
  CHECK(waitFor([&] { return store.progress().committed == 2; }));
  HistoryView view(&project);
  CHECK(view.open(f.database));
  idle(view);
  CHECK(view.select(f.index(view, 1)));
  CHECK(view.addSeries(f.index(view, 2)));
  idle(view);
  const auto first = f.key(view, f.index(view, 1)), second = f.key(view, f.index(view, 2));
  const auto sourceKey = view.sourceKey();
  view.setFollow(true);
  idle(view);
  CHECK(f.append(store, 1, 20, {2}));
  CHECK(waitFor([&] { return store.progress().committed == 3; }));
  CHECK(waitFor([&] { return !view.busy() && view.viewportMaximum() >= 20; }));
  CHECK(view.follow() && view.sourceKey() == sourceKey);
  CHECK(view.viewportMinimum() >= 10 && view.viewportMaximum() == 20);
  CHECK(f.trace(view, first).value("points").toList().isEmpty());
  const auto tail = f.trace(view, second).value("points").toList();
  CHECK(tail.size() == 1);
  if (!tail.isEmpty()) CHECK(tail.first().toMap().value("x").toDouble() == 20);
  CHECK(f.append(store, 1, 22, {1}));
  CHECK(waitFor([&] { return store.progress().committed == 4; }));
  CHECK(waitFor([&] { return !view.busy() && view.viewportMaximum() >= 22; }));
  CHECK(!f.trace(view, first).value("points").toList().isEmpty());
  CHECK(!f.trace(view, second).value("points").toList().isEmpty());
  view.setFollow(false);
  idle(view);
  const auto fixedEnd = view.viewportMaximum();
  CHECK(f.append(store, 1, 25, {2}));
  CHECK(waitFor([&] { return store.progress().committed == 5; }));
  CHECK(view.viewportMaximum() == fixedEnd && !view.follow());
  CHECK(f.finish(store));
}
void categoricalHistory(ProjectState &project, const Fixture &source) {
  auto c = source.context;
  c.relativeDatabase = QStringLiteral("devices/source_1/recordings/states.sqlite");
  c.runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
  c.initialSession.fields = {{1, "state", "Enabled", RecordedScalar::Boolean, false},
      {2, "state", "Mode", RecordedScalar::S64, true}, {3, "state", "Huge", RecordedScalar::U64, true}};
  c.initialSession.fields[1].labels = {{QByteArray::fromHex("0100000000000000"), "Ready"},
      {QByteArray::fromHex("ffffffffffffffff"), "Fault"}};
  c.initialSession.fields[1].labelsComplete = true;
  c.initialSession.fields[2].labels = {{QByteArray::fromHex("ffffffffffffffff"), "Full"}};
  c.initialSession.fields[2].labelsComplete = true;
  RecordingStore store; CHECK(store.start(c));
  CHECK(waitFor([&] { return store.progress().state == RecordingStore::State::Recording; }));
  for (int i = 1; i <= 3; ++i) {
    RecordedFrame f; f.sequence = f.cycle = i; f.session = 1; f.count = 3;
    f.completedNs = c.monotonicOriginNs + (2 * i - 1) * 1000000000LL; f.startedNs = f.completedNs - 1; f.utcMs = 1000 + i;
    f.rows[0].field = 1; f.rows[0].width = 1; f.rows[0].raw[0] = i == 1 ? 0 : 1;
    f.rows[1].field = 2; f.rows[1].width = 8;
    if (i == 2) f.rows[1].raw.fill(0xff); else f.rows[1].raw[0] = i == 1 ? 1 : 2;
    f.rows[2].field = 3; f.rows[2].width = 8; f.rows[2].raw.fill(0xff);
    CHECK(store.submit(f) == RecordingStore::Submission::Queued);
  }
  CHECK(store.stop() && waitFor([&] { return store.progress().state == RecordingStore::State::Finished; }));
  HistoryView view(&project); CHECK(view.open(store.progress().databasePath)); idle(view);
  const auto index = [&](quint32 id) { return checks::MultiHistoryFixture::index(view, c.runId, 1, id); };
  CHECK(view.select(index(2))); idle(view);
  CHECK(view.traces().size() == 1 && view.traces()[0].toMap().value("step").toBool());
  CHECK(view.viewport(1.5, 2.5)); idle(view);
  const auto held = view.points();
  CHECK(held.size() == 2);
  if (held.size() == 2) {
    CHECK(held.front().toMap().value("x").toDouble() == 1 && held.front().toMap().value("y").toDouble() == 1);
    CHECK(held.back().toMap().value("x").toDouble() == 3 && held.back().toMap().value("y").toDouble() == -1);
  }
  CHECK(view.cursor(2.5, "held-ready")); idle(view);
  CHECK(view.cursorResult().value("text").toString().startsWith("Ready (1)"));
  CHECK(view.cursorResult().value("sampleX").toDouble() == 1);
  CHECK(view.cursor(3, "fault")); idle(view);
  CHECK(view.cursorResult().value("text").toString().startsWith("Fault (-1)"));
  CHECK(view.setSeriesTransform(view.focusedKey(), 3, 4));
  CHECK(view.cursorResult().value("displayText").toString() == "1");
  CHECK(view.cursorResult().value("text").toString().startsWith("Fault (-1)"));
  CHECK(view.cursor(5, "unknown")); idle(view);
  CHECK(view.cursorResult().value("text").toString().startsWith("Unknown (2)"));
  CHECK(view.select(index(1))); idle(view); CHECK(view.cursor(2.5, "false")); idle(view);
  CHECK(view.cursorResult().value("text").toString().startsWith("false (0)"));
  CHECK(view.cursor(3, "true")); idle(view);
  CHECK(view.cursorResult().value("text").toString().startsWith("true (1)"));
  CHECK(view.select(index(3))); idle(view); CHECK(view.cursor(2.5, "huge")); idle(view);
  CHECK(view.cursorResult().value("text").toString().startsWith("Full (18446744073709551615)"));
  CHECK(view.cursorResult().value("displayState").toString() == "notPlottable");
}
void categoricalSharedTail(ProjectState &project, const Fixture &source) {
  auto c = source.context;
  c.relativeDatabase = QStringLiteral("devices/source_1/recordings/states-tail.sqlite");
  c.runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
  c.initialSession.fields = {{1, "state", "Early", RecordedScalar::Boolean, false},
                            {2, "state", "Late", RecordedScalar::U8, true}};
  RecordingStore store; CHECK(store.start(c));
  CHECK(waitFor([&] { return store.progress().state == RecordingStore::State::Recording; }));
  for (int i = 0; i < 4; ++i) {
    RecordedFrame frame; frame.sequence = frame.cycle = i + 1; frame.session = 1; frame.count = 1;
    const qint64 seconds = i == 0 ? 0 : i == 1 ? 95 : i == 2 ? 100 : 108;
    frame.completedNs = c.monotonicOriginNs + seconds * 1000000000LL;
    frame.startedNs = frame.completedNs; frame.utcMs = 1000 + i;
    frame.rows[0].field = i == 3 ? 2 : 1; frame.rows[0].width = 1;
    frame.rows[0].raw[0] = i == 1 || i == 3 ? 1 : 0;
    CHECK(store.submit(frame) == RecordingStore::Submission::Queued);
  }
  CHECK(store.stop() && waitFor([&] { return store.progress().state == RecordingStore::State::Finished; }));
  HistoryView view(&project); CHECK(view.open(store.progress().databasePath)); idle(view);
  const auto first = checks::MultiHistoryFixture::index(view, c.runId, 1, 1);
  const auto second = checks::MultiHistoryFixture::index(view, c.runId, 1, 2);
  CHECK(view.select(first)); CHECK(view.addSeries(second)); idle(view);
  view.setFollow(true); idle(view);
  CHECK(view.viewportMinimum() == 98 && view.viewportMaximum() == 108);
  const auto points = view.points();
  CHECK(points.size() == 2);
  if (points.size() == 2) {
    CHECK(points.front().toMap().value("x").toDouble() == 95 && points.front().toMap().value("y").toDouble() == 1);
    CHECK(points.back().toMap().value("x").toDouble() == 100 && points.back().toMap().value("y").toDouble() == 0);
  }
  CHECK(view.cursor(99, "shared-held")); idle(view);
  CHECK(view.cursorResult().value("text").toString().startsWith("true (1)") && view.cursorResult().value("sampleX").toDouble() == 95);
}

} // namespace
// A value inside a struct or array Field is named by its path and saved by its
// 64-bit key, which a 32-bit identity could not hold.
void memberNames() {
  HistorySeries gain;
  gain.runId = QStringLiteral("074ce1ba-0000-4000-8000-000000000000");
  gain.session = 1;
  gain.group = QStringLiteral("device");
  gain.name = QStringLiteral("Config");
  gain.member = QStringLiteral("Gain");
  gain.endpoint = 9;
  gain.field = qint64(9 | quint64{1} << 32);
  CHECK(HistoryView::label(gain) == QStringLiteral("device.Config.Gain · session 1 · run 074ce1ba"));
  CHECK(HistoryView::identity(gain).endsWith(QStringLiteral("/1/4294967305")));
  auto sample = gain;
  sample.group = QStringLiteral("data");
  sample.name = QStringLiteral("Samples");
  sample.member = QStringLiteral("[3]");
  CHECK(HistoryView::label(sample).startsWith(QStringLiteral("data.Samples[3] · ")));
}

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  qInstallMessageHandler(messages);
  QTemporaryDir folder;
  CHECK(folder.isValid());
  ProjectState project;
  CHECK(project.create(folder.path() + "/project/project.tproj"));
  const auto f = create(project);
  memberNames();
  basic(project, f);
  persistence(project, f);
  liveTail(project, f);
  numericAxes(project, f);
  asynchronous(project, f);
  multipleSeries(project);
  multiPersistence(project);
  multiAsyncAtomicity(project);
  queryAdmissionReentrancy(project, f);
  displayTransforms(project);
  multiLiveTail(project, f);
  categoricalHistory(project, f);
  categoricalSharedTail(project, f);
  CHECK(warnings == 0);
  std::printf("HistoryView: %d checks, %d failures, %d Qt warnings\n", checkCount,
              failures, warnings);
  return failures ? 1 : 0;
}
