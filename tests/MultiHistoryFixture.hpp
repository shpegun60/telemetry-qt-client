// Real, exact SQLite recordings shared by host and native history checks. MIT.
#ifndef TELEMETRY_CLIENT_MULTI_HISTORY_FIXTURE_HPP
#define TELEMETRY_CLIENT_MULTI_HISTORY_FIXTURE_HPP
#pragma once
#include "HistoryView.hpp"
#include "ProjectState.hpp"
#include "RecordingStore.hpp"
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
  RecordingContext context;
  QString database, otherRun, error;
  qint64 sequence = 0;

  static int index(const HistoryView &view, const QString &run, qint64 session,
                   quint32 field) {
    const auto catalog = view.series();
    for (int i = 0; i < catalog.size(); ++i) {
      const auto row = catalog[i].toMap();
      if (row.value("runId").toString() == run &&
          row.value("session").toString() == QString::number(session) &&
          row.value("field").toString() == QString::number(field))
        return i;
    }
    return -1;
  }
  int index(const HistoryView &view, quint32 field) const {
    return index(view, context.runId, 1, field);
  }
  static QString key(const HistoryView &view, int index) {
    for (const auto &entry : view.traces()) {
      const auto trace = entry.toMap();
      if (trace.value("index").toInt() == index)
        return trace.value("key").toString();
    }
    return {};
  }
  static QVariantMap trace(const HistoryView &view, const QString &key) {
    for (const auto &entry : view.traces())
      if (entry.toMap().value("key").toString() == key)
        return entry.toMap();
    return {};
  }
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
  bool create(ProjectState &project, const QString &name) {
    context.projectRoot = project.rootPath();
    context.relativeDatabase = QStringLiteral("devices/multi/recordings/%1.sqlite").arg(name);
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
      session.fields.append({field, QStringLiteral("measure"),
                             QStringLiteral("Signal %1").arg(field, 2, 10, QLatin1Char('0')),
                             field == 3 ? RecordedScalar::U64 : field == 4 ? RecordedScalar::S64
                                                                         : RecordedScalar::F64,
                             false});
    {
      RecordingStore store;
      if (!store.start(context) || !ready(store)) return false;
      // Unequal extents are deliberate: one common recorded origin must align
      // field 1 at x=1 and field 2 at x=3 instead of shifting both to zero.
      for (int second = 1; second <= 8; ++second) {
        if (second <= 6 && !append(store, 1, second, {1})) return false;
        if (second >= 3 && !append(store, 1, second, {2}, second == 5)) return false;
      }
      if (!append(store, 1, 4, {3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18})) return false;
      auto next = session;
      next.key = 2;
      next.nativeSession = QStringLiteral("native/second");
      next.monotonicNs += 9000000000LL;
      next.utcMs += 9000;
      if (!store.beginSession(next) || !append(store, 2, 10, {1}) || !finish(store)) return false;
    }
    // A second run shares the file, not the graph's time/admission domain.
    auto other = context;
    other.runId = otherRun = QUuid::createUuid().toString(QUuid::WithoutBraces);
    other.startedUtcMs += 20000;
    other.initialSession.fields.resize(1);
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
