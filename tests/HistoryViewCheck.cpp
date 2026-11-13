#include "HistoryView.hpp"
#include "ProjectState.hpp"
#include "RecordingStore.hpp"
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
int checks = 0, failures = 0, warnings = 0;
#define CHECK(x)                                                               \
  do {                                                                         \
    ++checks;                                                                  \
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
  CHECK(project.setName(QStringLiteral("A display name")));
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
  CHECK(project.create(other.path() + "/second"));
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

} // namespace
int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  qInstallMessageHandler(messages);
  QTemporaryDir folder;
  CHECK(folder.isValid());
  ProjectState project;
  CHECK(project.create(folder.path() + "/project"));
  const auto f = create(project);
  basic(project, f);
  persistence(project, f);
  liveTail(project, f);
  numericAxes(project, f);
  asynchronous(project, f);
  CHECK(warnings == 0);
  std::printf("HistoryView: %d checks, %d failures, %d Qt warnings\n", checks,
              failures, warnings);
  return failures ? 1 : 0;
}
