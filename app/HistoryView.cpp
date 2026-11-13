#include "HistoryView.hpp"
#include "ProjectState.hpp"
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QSet>
#include <QtCore/QUuid>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
namespace telemetry_client {
HistoryView::HistoryView(ProjectState *project, QObject *parent)
    : QObject(parent), project_(project), reader_(this) {
  setObjectName(QStringLiteral("historyView"));
  timer_.setInterval(500);
  QObject::connect(&timer_, &QTimer::timeout, this, [this] {
    if (follow_ && selected())
      plot(false);
  });
  QObject::connect(&reader_, &RecordingHistory::finished, this,
                   &HistoryView::completed);
  if (project) {
    QObject::connect(project, &ProjectState::stateChanged, this, [this] {
      if (!root_.isEmpty() &&
          (!project_ || !project_->active() || project_->rootPath() != root_))
        clear();
    });
    QObject::connect(project, &QObject::destroyed, this, [this] { clear(); });
  }
}
bool HistoryView::publish() {
  QPointer<HistoryView> alive(this);
  Q_EMIT changed();
  return bool(alive);
}
QString HistoryView::identity(const HistorySeries &definition) {
  return definition.runId + u'/' + QString::number(definition.session) + u'/' +
         QString::number(definition.field);
}
QString HistoryView::sourceKey() const {
  return selected() ? QString::number(context_) + u'/' + identity(*selected())
                    : QString();
}
const HistorySeries *HistoryView::selected() const {
  return selected_ >= 0 && selected_ < definitions_.size()
             ? &definitions_[selected_]
             : nullptr;
}
QString HistoryView::status() const {
  return catalogTruncated_ ? status_ + tr(" Catalogue limited to 4096 series.")
                           : status_;
}
QString HistoryView::valueCaption() const {
  return scale_ == 1 ? tr("Value")
                     : tr("Value × %1").arg(QString::number(scale_, 'g', 17));
}
double HistoryView::seconds(qint64 ns, qint64 origin) {
  return double(ns - origin) / 1000000000.0;
}
std::optional<qint64> HistoryView::nanos(double value, qint64 origin) {
  if (!std::isfinite(value))
    return {};
  const long double absolute =
      std::round(static_cast<long double>(value) * 1000000000.0L + origin);
  if (absolute < 0 ||
      absolute > static_cast<long double>((std::numeric_limits<qint64>::max)()))
    return {};
  return qint64(absolute);
}
bool HistoryView::bumpRevision() {
  if (revision_ == (std::numeric_limits<quint64>::max)()) {
    error_ = tr("History view identities exhausted.");
    return false;
  }
  ++revision_;
  return true;
}
void HistoryView::clear() {
  timer_.stop();
  follow_ = false;
  reader_.cancel();
  main_.reset();
  cursorIntent_.reset();
  if (context_ != (std::numeric_limits<quint64>::max)())
    ++context_;
  root_.clear();
  relative_.clear();
  database_.clear();
  preferred_.clear();
  desired_.clear();
  error_.clear();
  status_.clear();
  catalogTruncated_ = false;
  definitions_.clear();
  series_.clear();
  points_.clear();
  cursor_.clear();
  lastCursorToken_.clear();
  selected_ = -1;
  xMin_ = viewMin_ = 0;
  xMax_ = viewMax_ = 1;
  yMin_ = -1;
  yMax_ = 1;
  scale_ = 1;
  publish();
}
bool HistoryView::open(const QString &absolute, const QString &preferredRun) {
  return openChecked(absolute, preferredRun, {});
}
bool HistoryView::openChecked(const QString &absolute,
                              const QString &preferredRun,
                              const QString &desired) {
  if (!project_ || !project_->active()) {
    error_ = tr("Open a project before its history.");
    publish();
    return false;
  }
  const auto relative = project_->relativePath(absolute);
  const auto checked =
      relative.isEmpty() ? QString() : project_->filePath(relative);
  const QFileInfo file(checked);
  const auto uuid = QUuid::fromString(preferredRun);
  if (checked.isEmpty() || !file.isFile() ||
      file.canonicalFilePath().isEmpty() ||
      (!preferredRun.isEmpty() && uuid.isNull()) ||
      context_ == (std::numeric_limits<quint64>::max)() ||
      revision_ == (std::numeric_limits<quint64>::max)()) {
    error_ = tr("Choose an existing recording inside the current project.");
    publish();
    return false;
  }
  reader_.cancel();
  timer_.stop();
  follow_ = false;
  ++context_;
  ++revision_;
  root_ = project_->rootPath();
  relative_ = relative;
  database_ = checked;
  preferred_ =
      preferredRun.isEmpty() ? QString() : uuid.toString(QUuid::WithoutBraces);
  desired_ = desired;
  catalogTruncated_ = false;
  definitions_.clear();
  series_.clear();
  points_.clear();
  cursor_.clear();
  lastCursorToken_.clear();
  selected_ = -1;
  cursorIntent_.reset();
  xMin_ = viewMin_ = 0;
  xMax_ = viewMax_ = 1;
  yMin_ = -1;
  yMax_ = 1;
  scale_ = 1;
  error_.clear();
  status_ = tr("Reading history catalogue…");
  Intent intent;
  intent.kind = Kind::Catalog;
  intent.context = context_;
  intent.revision = revision_;
  intent.request = request();
  intent.request.mode = HistoryRequest::Mode::Catalog;
  intent.request.maximumSeries = 4096;
  main_ = std::move(intent);
  if (publish())
    pump();
  return true;
}
HistoryRequest HistoryView::request() const {
  HistoryRequest result;
  result.projectRoot = root_;
  result.relativeDatabase = relative_;
  result.generation = context_;
  result.maximumPoints = 2048;
  result.maximumScannedRows = 1000000;
  if (const auto *definition = selected()) {
    result.runId = definition->runId;
    result.session = definition->session;
    result.field = definition->field;
  }
  return result;
}
void HistoryView::extents(const HistorySeries &definition) {
  xMin_ = definition.hasSamples ? seconds(definition.firstSampleNs,
                                          definition.runMonotonicOriginNs)
                                : 0;
  xMax_ = definition.hasSamples ? seconds(definition.lastSampleNs,
                                          definition.runMonotonicOriginNs)
                                : 1;
  if (xMin_ == xMax_) {
    xMin_ -= 0.5;
    xMax_ += 0.5;
  }
  xMin_ = (std::max)(xMin_, seconds(0, definition.runMonotonicOriginNs));
  xMax_ = (std::min)(xMax_, seconds((std::numeric_limits<qint64>::max)(),
                                    definition.runMonotonicOriginNs));
}
bool HistoryView::select(int index) {
  if (index < 0 || index >= definitions_.size())
    return false;
  if (index == selected_)
    return true;
  if (!bumpRevision()) {
    publish();
    return false;
  }
  selected_ = index;
  desired_.clear();
  reader_.cancel();
  points_.clear();
  cursor_.clear();
  lastCursorToken_.clear();
  cursorIntent_.reset();
  extents(*selected());
  viewMin_ = xMin_;
  viewMax_ = xMax_;
  yMin_ = -1;
  yMax_ = 1;
  scale_ = 1;
  error_.clear();
  plot(false);
  return true;
}
void HistoryView::plot(bool newView) {
  if (!selected() || database_.isEmpty())
    return;
  if (newView && !bumpRevision()) {
    publish();
    return;
  }
  Intent intent;
  intent.kind = Kind::Plot;
  intent.context = context_;
  intent.revision = revision_;
  intent.source = sourceKey();
  intent.request = request();
  if (follow_)
    intent.request.mode = HistoryRequest::Mode::LatestPlot;
  else {
    const auto from = nanos(viewMin_, selected()->runMonotonicOriginNs),
               through = nanos(viewMax_, selected()->runMonotonicOriginNs);
    if (!from || !through || *through < *from) {
      error_ = tr("History range is outside the supported clock.");
      publish();
      return;
    }
    intent.request.mode = HistoryRequest::Mode::PlotRange;
    intent.request.fromNs = *from;
    intent.request.throughNs = *through;
  }
  // Follow ticks keep only one latest desire and let the current useful read
  // complete. Interactive changes cancel obsolete work immediately.
  if (main_ && main_->kind == Kind::Catalog && main_->revision == revision_ &&
      !newView)
    return;
  main_ = std::move(intent);
  if (newView)
    reader_.cancel();
  status_ = tr("Reading history…");
  if (publish())
    pump();
}
bool HistoryView::viewport(double minimum, double maximum) {
  if (!selected() || !std::isfinite(minimum) || !std::isfinite(maximum) ||
      minimum >= maximum || !nanos(minimum, selected()->runMonotonicOriginNs) ||
      !nanos(maximum, selected()->runMonotonicOriginNs))
    return false;
  if (!bumpRevision()) {
    publish();
    return false;
  }
  reader_.cancel();
  timer_.stop();
  follow_ = false;
  viewMin_ = minimum;
  viewMax_ = maximum;
  cursor_.clear();
  cursorIntent_.reset();
  lastCursorToken_.clear();
  plot(false);
  return true;
}
void HistoryView::setFollow(bool enabled) {
  if (follow_ == enabled)
    return;
  if (selected() && !bumpRevision()) {
    publish();
    return;
  }
  if (selected())
    reader_.cancel();
  follow_ = enabled && hasDatabase();
  if (follow_)
    timer_.start();
  else
    timer_.stop();
  if (selected())
    plot(false);
  else
    publish();
}
void HistoryView::refresh() {
  if (!hasDatabase())
    return;
  if (!bumpRevision()) {
    publish();
    return;
  }
  Intent intent;
  intent.kind = Kind::Catalog;
  intent.context = context_;
  intent.revision = revision_;
  intent.request = request();
  intent.request.mode = HistoryRequest::Mode::Catalog;
  intent.request.maximumSeries = 4096;
  main_ = std::move(intent);
  reader_.cancel();
  error_.clear();
  status_ = tr("Reading history catalogue…");
  if (publish())
    pump();
}
QVariantMap HistoryView::capture() const {
  if (!hasDatabase() || !project_ || !project_->active() ||
      project_->rootPath() != root_)
    return {};
  QVariantMap value = {{"version", 1}, {"database", relative_}};
  const auto selectedIdentity = selected() ? identity(*selected()) : desired_;
  if (!selectedIdentity.isEmpty()) {
    const auto parts = selectedIdentity.split(u'/');
    if (parts.size() == 3) {
      value["runId"] = parts[0];
      value["session"] = parts[1];
      value["field"] = parts[2];
    }
  }
  return value;
}
bool HistoryView::restore(const QVariantMap &value) {
  if (value.isEmpty()) {
    clear();
    return true;
  }
  const QSet<QString> allowed = {
      QStringLiteral("version"), QStringLiteral("database"),
      QStringLiteral("runId"), QStringLiteral("session"),
      QStringLiteral("field")};
  for (auto at = value.begin(); at != value.end(); ++at)
    if (!allowed.contains(at.key()))
      return false;
  if (value.value("version").toInt() != 1 ||
      value.value("database").metaType().id() != QMetaType::QString ||
      !project_ || !project_->active())
    return false;
  const auto relative = value.value("database").toString();
  if (relative.isEmpty() || relative.size() > 512)
    return false;
  QString desired, run;
  const int present = int(value.contains("runId")) +
                      int(value.contains("session")) +
                      int(value.contains("field"));
  if (present) {
    if (present != 3 ||
        value.value("runId").metaType().id() != QMetaType::QString ||
        value.value("session").metaType().id() != QMetaType::QString ||
        value.value("field").metaType().id() != QMetaType::QString)
      return false;
    bool sessionOk = false, fieldOk = false;
    const auto session =
        value.value("session").toString().toLongLong(&sessionOk);
    const auto field = value.value("field").toString().toULongLong(&fieldOk);
    const auto uuid = QUuid::fromString(value.value("runId").toString());
    if (!sessionOk || session <= 0 || !fieldOk ||
        field > (std::numeric_limits<quint32>::max)() || uuid.isNull())
      return false;
    run = uuid.toString(QUuid::WithoutBraces);
    desired =
        run + u'/' + QString::number(session) + u'/' + QString::number(field);
  }
  const auto path = project_->filePath(relative);
  if (path.isEmpty() || !QFileInfo(path).isFile()) {
    error_ =
        tr("The saved history database is missing or outside this project.");
    publish();
    return false;
  }
  return openChecked(path, run, desired);
}
bool HistoryView::cursor(double x, const QString &token) {
  if (!selected() || token.isEmpty() || token.size() > 2048)
    return false;
  const auto position = nanos(x, selected()->runMonotonicOriginNs);
  if (!position)
    return false;
  Intent intent;
  intent.kind = Kind::Cursor;
  intent.context = context_;
  intent.revision = revision_;
  intent.source = sourceKey();
  intent.cursorX = x;
  intent.cursorToken = QString(token.constData(), token.size());
  intent.request = request();
  intent.request.mode = HistoryRequest::Mode::Nearest;
  intent.request.cursorNs = *position;
  lastCursorToken_ = intent.cursorToken;
  cursorIntent_ = std::move(intent);
  if (flight_ && flight_->kind == Kind::Cursor)
    reader_.cancel();
  if (publish())
    pump();
  return true;
}
void HistoryView::pump() {
  if (reader_.busy() || flight_ || !hasDatabase())
    return;
  auto &next = main_ ? main_ : cursorIntent_;
  if (!next) {
    publish();
    return;
  }
  Intent intent = std::move(*next);
  next.reset();
  if (!current(intent)) {
    pump();
    return;
  }
  flight_ = intent;
  QPointer<HistoryView> alive(this);
  const auto token = reader_.query(intent.request);
  if (!alive)
    return;
  if (!token) {
    flight_.reset();
    error_ = reader_.error();
    status_ = tr("History query refused.");
    publish();
    return;
  }
  flight_->token = token;
}
bool HistoryView::current(const Intent &intent) const {
  return intent.context == context_ && intent.revision == revision_ &&
         !database_.isEmpty() &&
         (intent.kind == Kind::Catalog ||
          (intent.source == sourceKey() &&
           (intent.kind == Kind::Cursor ? intent.cursorToken == lastCursorToken_
                                        : intent.revision == revision_)));
}
QString HistoryView::exact(const HistorySeries &definition,
                           const HistoryPoint &point) {
  QString text;
  if (point.raw.isEmpty())
    text = tr("No value");
  else {
    quint64 bits = 0;
    for (int i = 0; i < point.raw.size(); ++i)
      bits |= quint64(quint8(point.raw[i])) << (i * 8);
    switch (definition.scalar) {
    case RecordedScalar::F32:
    case RecordedScalar::F64: {
      double value;
      if (definition.scalar == RecordedScalar::F32) {
        const auto narrow = quint32(bits);
        float f;
        std::memcpy(&f, &narrow, 4);
        value = f;
      } else
        std::memcpy(&value, &bits, 8);
      text = std::isnan(value)       ? QStringLiteral("NaN")
             : !std::isfinite(value) ? (value < 0 ? QStringLiteral("-Infinity")
                                                  : QStringLiteral("Infinity"))
             : value == 0 && std::signbit(value)
                 ? QStringLiteral("-0")
                 : QString::number(value, 'g', 17);
      break;
    }
    case RecordedScalar::Boolean:
      text = bits == 0   ? QStringLiteral("false")
             : bits == 1 ? QStringLiteral("true")
                         : tr("Invalid Boolean");
      break;
    default: {
      const bool signedValue = definition.scalar == RecordedScalar::S8 ||
                               definition.scalar == RecordedScalar::S16 ||
                               definition.scalar == RecordedScalar::S32 ||
                               definition.scalar == RecordedScalar::S64;
      if (signedValue && (bits & (quint64(1) << (point.raw.size() * 8 - 1)))) {
        const quint64 mask = point.raw.size() == 8
                                 ? (std::numeric_limits<quint64>::max)()
                                 : (quint64(1) << (point.raw.size() * 8)) - 1;
        text = u'-' + QString::number(((~bits) & mask) + 1);
      } else
        text = QString::number(bits);
      if (definition.enumeration)
        text += tr(" (enum)");
      break;
    }
    }
    text += tr("\nraw 0x%1").arg(QString::fromLatin1(point.raw.toHex()));
  }
  return text + tr("\nsample %1 ns; UTC %2 ms\nclient=%3 dispatch=%4 "
                   "endpoint=%5 codec=%6 value=%7 item=%8 itemValue=%9")
                    .arg(point.key.monotonicNs)
                    .arg(point.utcMs)
                    .arg(point.status)
                    .arg(point.dispatch)
                    .arg(point.endpointStatus)
                    .arg(point.codec)
                    .arg(point.valueStatus)
                    .arg(point.itemStatus)
                    .arg(point.itemValueStatus);
}
void HistoryView::completed(HistoryResult result) {
  if (!flight_ || flight_->token != result.token)
    return;
  auto intent = std::move(*flight_);
  flight_.reset();
  if (!current(intent) || result.cancelled) {
    pump();
    return;
  }
  if (!result.error.isEmpty()) {
    error_ = result.error;
    status_ = tr("History unavailable.");
    if (intent.kind == Kind::Cursor)
      cursor_ = {{"token", intent.cursorToken},
                 {"requestX", intent.cursorX},
                 {"state", "gap"},
                 {"text", result.error}};
    else
      points_.clear();
    if (publish())
      pump();
    return;
  }
  error_.clear();
  if (intent.kind == Kind::Catalog) {
    const auto previous = selected() ? identity(*selected()) : QString();
    definitions_ = std::move(result.seriesList);
    series_.clear();
    selected_ = -1;
    catalogTruncated_ = result.truncated;
    for (int i = 0; i < definitions_.size(); ++i) {
      const auto &item = definitions_[i];
      series_.push_back(QVariantMap{
          {"label", tr("%1 / %2 — %3 · session %4")
                        .arg(item.group)
                        .arg(item.name)
                        .arg(item.runId.left(8))
                        .arg(item.session)},
          {"runId", item.runId},
          {"session", QString::number(item.session)},
          {"field", QString::number(item.field)},
          {"group", item.group},
          {"name", item.name},
          {"source", item.sourceId},
          {"fingerprint", QString::fromLatin1(item.fingerprint.toHex())},
          {"hasSamples", item.hasSamples}});
      if (identity(item) == (desired_.isEmpty() ? previous : desired_))
        selected_ = i;
    }
    if (selected_ < 0 && desired_.isEmpty() && !preferred_.isEmpty())
      for (int i = 0; i < definitions_.size(); ++i)
        if (definitions_[i].runId == preferred_) {
          selected_ = i;
          break;
        }
    if (selected_ < 0 && desired_.isEmpty() && !definitions_.isEmpty())
      selected_ = 0;
    if (!desired_.isEmpty()) {
      if (selected_ >= 0)
        desired_.clear();
      else
        error_ =
            tr("The saved history series is not in this bounded catalogue.");
    }
    status_ = result.truncated
                  ? tr("History catalogue is truncated at 4096 series.")
              : definitions_.isEmpty() ? tr("No recorded series.")
                                       : tr("History ready.");
    if (selected()) {
      const bool changedSource = identity(*selected()) != previous;
      extents(*selected());
      if (changedSource) {
        viewMin_ = xMin_;
        viewMax_ = xMax_;
        points_.clear();
        cursor_.clear();
        lastCursorToken_.clear();
        cursorIntent_.reset();
      }
      const auto context = context_, revision = revision_;
      if (publish() && context_ == context && revision_ == revision)
        plot(false);
      return;
    }
  } else if (intent.kind == Kind::Plot) {
    const auto definition = result.series;
    if (selected()) {
      definitions_[selected_] = definition;
      auto row = series_[selected_].toMap();
      row["hasSamples"] = definition.hasSamples;
      series_[selected_] = row;
    }
    extents(definition);
    if (follow_ && definition.hasSamples) {
      viewMin_ = seconds(result.fromNs, definition.runMonotonicOriginNs);
      viewMax_ = seconds(result.throughNs, definition.runMonotonicOriginNs);
      if (viewMin_ == viewMax_)
        viewMax_ = viewMin_ + 1;
    }
    double maximum = 0;
    for (const auto &point : result.points)
      if (point.plot && point.gap == HistoryPoint::Gap::None)
        maximum = (std::max)(maximum, std::abs(*point.plot));
    scale_ =
        (maximum > 1e150 || (maximum > 0 && maximum < 1e-150)) ? maximum : 1;
    points_.clear();
    bool prior = false;
    double minimum = std::numeric_limits<double>::infinity(),
           highest = -minimum;
    for (const auto &point : result.points) {
      const double x =
          seconds(point.key.monotonicNs, definition.runMonotonicOriginNs);
      const bool valid =
          point.plot.has_value() && point.gap == HistoryPoint::Gap::None;
      if (valid && prior && point.breakBefore)
        points_.push_back(QVariantMap{{"x", x}, {"y", 0.0}, {"valid", false}});
      const double y = valid ? *point.plot / scale_ : 0;
      points_.push_back(QVariantMap{{"x", x}, {"y", y}, {"valid", valid}});
      prior = valid;
      if (valid) {
        minimum = (std::min)(minimum, y);
        highest = (std::max)(highest, y);
      }
    }
    if (!std::isfinite(minimum)) {
      yMin_ = -1;
      yMax_ = 1;
    } else {
      const double padding = minimum == highest
                                 ? (std::max)(1.0, std::abs(minimum) * 0.05)
                                 : (highest - minimum) * 0.05;
      yMin_ = minimum - padding;
      yMax_ = highest + padding;
    }
    status_ = result.truncated ? tr("Partial history: query limit reached.")
              : result.points.isEmpty()
                  ? tr("No committed samples in this range.")
                  : tr("%1 history points.").arg(points_.size());
  } else {
    QVariantMap value = {{"token", intent.cursorToken},
                         {"requestX", intent.cursorX},
                         {"state", "empty"},
                         {"text", tr("No recorded sample.")}};
    if (!result.points.isEmpty()) {
      const auto &point = result.points.front();
      const bool measured = !point.raw.isEmpty() &&
                            (point.gap == HistoryPoint::Gap::None ||
                             point.gap == HistoryPoint::Gap::NonPlottable);
      value["state"] =
          measured ? QStringLiteral("value") : QStringLiteral("gap");
      value["sampleX"] =
          seconds(point.key.monotonicNs, result.series.runMonotonicOriginNs);
      value["text"] = exact(result.series, point);
    }
    cursor_ = std::move(value);
  }
  if (publish())
    pump();
}
} // namespace telemetry_client
