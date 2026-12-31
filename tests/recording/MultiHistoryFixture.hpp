// Real, exact SQLite recordings shared by host and native history checks. MIT.
#ifndef TELEMETRY_CLIENT_MULTI_HISTORY_FIXTURE_HPP
#define TELEMETRY_CLIENT_MULTI_HISTORY_FIXTURE_HPP
#pragma once
#include "project/ProjectState.hpp"
#include "recording/Recording.hpp"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QThread>
#include <QUuid>
#include <cstring>
#include <functional>

namespace telemetry_client::checks {
inline bool waitHistory(const std::function<bool()> &done, int timeout = 10000) {
  QElapsedTimer clock;
  clock.start();
  while (!done() && clock.elapsed() < timeout) {
    QCoreApplication::processEvents();
    QThread::msleep(1);
  }
  return done();
}
struct MultiHistoryFixture {
  // Two states beside the eighteen numbers: measure/Ready, measure/Mode.
  static constexpr quint32 readyField = 19, modeField = 20;
  RecordingContext context;
  QString database, otherRun, error;
  qint64 sequence = 0;

  bool ready(RecordingStore &store) {
    if (!waitHistory([&] {
          const auto state = store.progress().state;
          return state == RecordingStore::State::Recording ||
                 state == RecordingStore::State::Failed;
        }) || store.progress().state != RecordingStore::State::Recording) {
      error = store.progress().error;
      return false;
    }
    database = store.progress().databasePath;
    return true;
  }
  bool finish(RecordingStore &store) {
    if (!store.stop() || !waitHistory([&] {
          const auto state = store.progress().state;
          return state == RecordingStore::State::Finished ||
                 state == RecordingStore::State::Failed;
        }) || store.progress().state != RecordingStore::State::Finished) {
      error = store.progress().error;
      return false;
    }
    return true;
  }
  bool append(RecordingStore &store, qint64 session, int second,
              std::initializer_list<quint32> fields, bool gap = false) {
    RecordedFrame frame;
    frame.sequence = frame.cycle = ++sequence;
    frame.session = session;
    frame.startedNs = context.monotonicOriginNs + second * 1000000000LL - 1;
    frame.completedNs = frame.startedNs + 1;
    frame.utcMs = context.startedUtcMs + second * 1000;
    for (const auto field : fields) {
      auto &row = frame.rows[frame.count++];
      row.field = field;
      row.width = 8;
      quint64 bits = 0;
      if (field == readyField || field == modeField) {
        // A bool true on odd seconds; an enum Idle, Running, Fault in turn.
        row.width = 1;
        row.raw[0] = quint8(field == readyField ? second % 2 : second % 3);
        continue;
      }
      if (field == 3)
        bits = Q_UINT64_C(0xffffffffffffffff);
      else if (field == 4)
        bits = Q_UINT64_C(0x8000000000000000);
      else {
        const double value = field * 10.0 + second;
        std::memcpy(&bits, &value, sizeof(bits));
      }
      for (int n = 0; n < 8; ++n)
        row.raw[n] = quint8(bits >> (n * 8));
      if (gap && field == 2) {
        row.width = 0;
        row.valueStatus = 3;
      }
    }
    return store.submit(frame) == RecordingStore::Submission::Queued;
  }
  // The run was of two connections, eight seconds of readings and one more of the second. apart: that one is a
  // run of its own, for the checks that look at one run's readings and choose among three.
  bool create(ProjectState &project, const QString &name, bool apart = false) {
    context.folder = project.rootPath();
    context.file = QStringLiteral("devices/multi/recordings/%1.sqlite").arg(name);
    context.runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    context.sourceId = QStringLiteral("multi");
    context.sourceConfidence = QStringLiteral("connection-local");
    context.startedUtcMs = 1000;
    context.monotonicOriginNs = 1000000000;
    auto &session = context.initialSession;
    session.key = 1;
    session.nativeSession = QStringLiteral("native/first");
    session.admission = QStringLiteral("admission/first");
    session.fingerprint = QByteArray(8, 'm');
    session.utcMs = 1000;
    session.monotonicNs = context.monotonicOriginNs;
    for (quint32 field = 1; field <= 18; ++field)
      session.fields.append({field, QStringLiteral("measure/Signal %1").arg(field, 2, 10, QLatin1Char('0')),
                             field == 3 ? RecordedScalar::U64 : field == 4 ? RecordedScalar::S64
                                                                         : RecordedScalar::F64,
                             false});
    // What the device declared (CL-3): volts 0 to 300, amperes 0 to 25 - which
    // its readings pass - and a bound no double holds; the rest declare nothing.
    const auto number = [](double value) {
      QByteArray raw(8, Qt::Uninitialized);
      std::memcpy(raw.data(), &value, sizeof(value));
      return raw;
    };
    session.fields[0].unit = QStringLiteral("V");
    session.fields[0].low = number(0);
    session.fields[0].high = number(300);
    session.fields[1].unit = QStringLiteral("A");
    session.fields[1].low = number(0);
    session.fields[1].high = number(25);
    session.fields[2].low = QByteArray(8, '\0');
    session.fields[2].high = QByteArray(8, '\xff');
    session.fields.append({readyField, QStringLiteral("measure/Ready"), RecordedScalar::Boolean, false});
    RecordedField states{modeField, QStringLiteral("measure/Mode"), RecordedScalar::U8, true};
    states.labels = {{QByteArray(1, '\0'), QStringLiteral("Idle")}, {QByteArray(1, '\1'), QStringLiteral("Running")},
                     {QByteArray(1, '\2'), QStringLiteral("Fault")}};
    states.labelsComplete = true;
    session.fields.append(states);
    {
      RecordingStore store;
      if (!store.start(context) || !ready(store)) return false;
      // Unequal extents are deliberate: one common recorded origin must align
      // field 1 at x=1 and field 2 at x=3 instead of shifting both to zero.
      for (int second = 1; second <= 8; ++second) {
        if (second <= 6 && !append(store, 1, second, {1})) return false;
        if (second >= 3 && !append(store, 1, second, {2}, second == 5)) return false;
        if (!append(store, 1, second, {readyField, modeField})) return false;
      }
      if (!append(store, 1, 4, {3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18})) return false;
      auto next = session;
      next.key = 2;
      next.nativeSession = QStringLiteral("native/second");
      next.monotonicNs += 9000000000LL;
      next.utcMs += 9000;
      if (!apart && (!store.beginSession(next) || !append(store, 2, 10, {1}))) return false;
      if (!finish(store)) return false;
    }
    if (apart) {
      auto between = context;
      between.runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
      between.startedUtcMs += 10000;
      sequence = 0;
      RecordingStore store;
      if (!store.start(between) || !ready(store) || !append(store, 1, 1, {1}) || !finish(store)) return false;
    }
    // A second run shares the file, not the graph's time/admission domain.
    auto other = context;
    other.runId = otherRun = QUuid::createUuid().toString(QUuid::WithoutBraces);
    other.startedUtcMs += 20000;
    other.initialSession.fields.resize(1);
    // The same unit, another range: another firmware.
    other.initialSession.fields[0].high = number(400);
    sequence = 0;
    RecordingStore store;
    if (!store.start(other) || !ready(store) || !append(store, 1, 1, {1}) || !finish(store)) return false;
    return true;
  }
  bool sql(const QString &statement, const QVariantList &values = {}) {
    const auto connection = QStringLiteral("multi-fixture-%1").arg(QUuid::createUuid().toString());
    bool ok = false;
    {
      auto db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
      db.setDatabaseName(database);
      db.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=1000"));
      if (db.open()) {
        QSqlQuery query(db);
        ok = query.prepare(statement);
        for (const auto &value : values) query.addBindValue(value);
        ok = ok && query.exec();
        if (!ok) error = query.lastError().text();
      } else error = db.lastError().text();
      db.close();
    }
    QSqlDatabase::removeDatabase(connection);
    return ok;
  }
};
} // namespace telemetry_client::checks
#endif
