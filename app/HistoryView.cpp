#include "HistoryView.hpp"
#include "ProjectState.hpp"
#include <QtCore/QFileInfo>
#include <QtCore/QSet>
#include <QtCore/QUuid>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
namespace telemetry_client {
namespace {
constexpr int maximumTraces = 16;
constexpr qint64 followWindowNs = 10000000000LL;
const QStringList colors = {
    QStringLiteral("#58a6ff"), QStringLiteral("#f3b562"),
    QStringLiteral("#56c8a0"), QStringLiteral("#d49bff"),
    QStringLiteral("#ff7e8f"), QStringLiteral("#62d4e6"),
    QStringLiteral("#d8ce67"), QStringLiteral("#a3b8cc"),
    QStringLiteral("#9cc3ff"), QStringLiteral("#e98b55"),
    QStringLiteral("#a5d98c"), QStringLiteral("#ed9fce"),
    QStringLiteral("#b6a0ef"), QStringLiteral("#7ac7c4"),
    QStringLiteral("#cfaa85"), QStringLiteral("#c7cdd5")};
bool validColor(const QString &value) {
  if (value.size() != 7 || value.front() != u'#')
    return false;
  for (const auto character : QStringView(value).mid(1))
    if (!((character >= u'0' && character <= u'9') ||
          (character >= u'a' && character <= u'f') ||
          (character >= u'A' && character <= u'F')))
      return false;
  return true;
}
bool finiteText(const QVariant &value, double &number) {
  if (value.metaType().id() != QMetaType::QString)
    return false;
  const auto text = value.toString();
  if (text.isEmpty() || text.size() > 32 || text.trimmed() != text)
    return false;
  bool valid = false;
  const auto parsed = text.toDouble(&valid);
  if (!valid || !std::isfinite(parsed))
    return false;
  number = parsed;
  return true;
}
QString displayNumber(double value) {
  return value == 0 && std::signbit(value) ? QStringLiteral("-0")
                                         : QString::number(value, 'g', 17);
}
bool sameNumber(double left, double right) {
  return left == right && (left != 0 || std::signbit(left) == std::signbit(right));
}
bool savedIdentity(const QVariantMap &value, HistorySeries &definition) {
  for (const auto &key : {QStringLiteral("runId"), QStringLiteral("session"),
                          QStringLiteral("field")})
    if (value.value(key).metaType().id() != QMetaType::QString)
      return false;
  const auto run = value.value("runId").toString();
  const auto sessionText = value.value("session").toString();
  const auto fieldText = value.value("field").toString();
  // A series is a whole Field's id or a value's key (below 2^51).
  if (run.size() > 38 || sessionText.size() > 20 || fieldText.size() > 19)
    return false;
  const auto uuid = QUuid::fromString(run);
  bool sessionOk = false, fieldOk = false;
  const auto session = sessionText.toLongLong(&sessionOk);
  const auto field = fieldText.toLongLong(&fieldOk);
  if (uuid.isNull() || !sessionOk || session <= 0 || !fieldOk || field < 0 ||
      field >= (qint64{1} << 51))
    return false;
  definition.runId = uuid.toString(QUuid::WithoutBraces);
  definition.session = session;
  definition.field = field;
  return true;
}
QVariantMap savedIdentity(const HistorySeries &definition) {
  return {{"runId", definition.runId},
          {"session", QString::number(definition.session)},
          {"field", QString::number(definition.field)}};
}
} // namespace
HistoryView::HistoryView(ProjectState *project, QObject *parent)
    : HistoryView(project, nullptr, parent) {}
HistoryView::HistoryView(ProjectState *project, HistoryReader *reader, QObject *parent)
    : QObject(parent), project_(project), reader_(reader, this) {
  setObjectName(QStringLiteral("historyView"));
  timer_.setInterval(500);
  QObject::connect(&timer_, &QTimer::timeout, this, [this] {
    if (follow_ && !traces_.isEmpty())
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
  if (!alive)
    return false;
  // Cursor and busy notifications must not replace the QML series array:
  // doing so invalidates a stationary cursor and starts another lookup.
  // The nested point lists share their storage, so unchanged plots compare
  // without walking all recorded points.
  const auto nextTraces = traces();
  if (nextTraces != publishedTraces_) {
    publishedTraces_ = nextTraces;
    Q_EMIT tracesChanged();
    if (!alive)
      return false;
  }
  if (points_ != publishedPoints_) {
    publishedPoints_ = points_;
    Q_EMIT pointsChanged();
  }
  return bool(alive);
}
QString HistoryView::identity(const HistorySeries &definition) {
  return definition.runId + u'/' + QString::number(definition.session) + u'/' +
         QString::number(definition.field);
}
// The Field or the value by its path, as the Device tree and the Watchlist
// write it: "device.Config", "device.Config.Gain", "data.Samples[3]".
static QString pathOf(const HistorySeries &definition) {
  auto path = definition.group.isEmpty() ? definition.name : definition.group + u'.' + definition.name;
  if (!definition.member.isEmpty())
    path += (definition.member.startsWith(u'[') ? QString{} : QStringLiteral(".")) + definition.member;
  return path;
}
// The path, then which session and run: "measure.Signal 04 · session 1 · run 074ce1ba".
QString HistoryView::label(const HistorySeries &definition) {
  return tr("%1 · session %2 · run %3")
      .arg(pathOf(definition))
      .arg(definition.session)
      .arg(definition.runId.left(8));
}
QString HistoryView::sourceKey() const {
  if (traces_.isEmpty())
    return {};
  const auto &definition = traces_.front().definition;
  return QString::number(context_) + u'/' + definition.runId + u'/' +
         QString::number(definition.session);
}
int HistoryView::traceIndex(const QString &key) const {
  for (int i = 0; i < traces_.size(); ++i)
    if (identity(traces_[i].definition) == key)
      return i;
  return -1;
}
int HistoryView::catalogIndex(const QString &key) const {
  for (int i = 0; i < definitions_.size(); ++i)
    if (identity(definitions_[i]) == key)
      return i;
  return -1;
}
QVariantList HistoryView::traces() const {
  QVariantList value;
  value.reserve(traces_.size());
  for (const auto &trace : traces_)
    value.push_back(QVariantMap{{"key", identity(trace.definition)},
                                {"index", trace.index},
                                // Shown on the legend, the readout and the curve's dialog.
                                {"name", pathOf(trace.definition)},
                                {"label", label(trace.definition)},
                                {"color", trace.color},
                                {"visible", trace.visible},
                                {"multiplier", trace.multiplier},
                                {"offset", trace.offset},
                                {"step", trace.definition.enumeration || trace.definition.scalar == RecordedScalar::Boolean},
                                {"points", trace.points},
                                {"caption", trace.caption}});
  return value;
}
QString HistoryView::nextColor() const {
  for (const auto &color : colors) {
    bool used = false;
    for (const auto &trace : traces_)
      used = used || trace.color == color;
    if (!used)
      return color;
  }
  return colors[traces_.size() % colors.size()];
}
const HistorySeries *HistoryView::selected() const {
  return selected_ >= 0 && selected_ < definitions_.size()
             ? &definitions_[selected_]
             : nullptr;
}
void HistoryView::syncCursorFocus() {
  if (cursor_.isEmpty())
    return;
  cursor_["state"] = QStringLiteral("empty");
  cursor_["text"] = tr("No visible recorded sample for the focused series.");
  cursor_["displayText"] = tr("No visible recorded sample for the focused series.");
  cursor_["displayState"] = QStringLiteral("empty");
  cursor_.remove("sampleX");
  const auto samples = cursor_.value("samples").toList();
  for (const auto &entry : samples) {
    const auto sample = entry.toMap();
    if (sample.value("key").toString() != focusKey_)
      continue;
    cursor_["state"] = sample.value("state");
    cursor_["text"] = sample.value("text");
    cursor_["displayText"] = sample.value("displayText");
    cursor_["displayState"] = sample.value("displayState");
    if (sample.contains("sampleX"))
      cursor_["sampleX"] = sample.value("sampleX");
    break;
  }
}
void HistoryView::updateCursorDisplay() {
  if (cursor_.isEmpty())
    return;
  auto samples = cursor_.value("samples").toList();
  for (auto &entry : samples) {
    auto sample = entry.toMap();
    const auto index = traceIndex(sample.value("key").toString());
    if (index < 0)
      continue;
    const auto &trace = traces_[index];
    sample["color"] = trace.color;
    sample["displayState"] = sample.value("state");
    sample["displayText"] = sample.value("text");
    if (trace.cursorMeasured) {
      const auto value = trace.cursorValue ? displayValue(trace, *trace.cursorValue)
                                           : std::nullopt;
      sample["displayState"] = value ? QStringLiteral("value")
                                      : QStringLiteral("notPlottable");
      sample["displayText"] = !trace.cursorValue ? tr("Value is not plottable.")
          : !value ? tr("Display result is not finite.")
          : trace.multiplier == 1 && trace.offset == 0
              ? sample.value("text").toString().section(u'\n', 0, 0)
              : displayNumber(*value);
    }
    entry = sample;
  }
  cursor_["samples"] = samples;
  syncCursorFocus();
}
void HistoryView::syncFocus() {
  selected_ = catalogIndex(focusKey_);
  const auto index = traceIndex(focusKey_);
  points_ = index < 0 ? QVariantList() : traces_[index].points;
  syncCursorFocus();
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
void HistoryView::resetPlot() {
  for (auto &trace : traces_) {
    trace.points.clear();
    trace.caption.clear();
    trace.recorded.clear();
    trace.truncated = trace.cursorMeasured = false;
    trace.cursorValue.reset();
  }
  points_.clear();
  cursor_.clear();
  lastCursorToken_.clear();
  cursorIntent_.reset();
  yMin_ = -1;
  yMax_ = 1;
  scale_ = 1;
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
  focusKey_.clear();
  error_.clear();
  status_.clear();
  catalogTruncated_ = selectionInitialized_ = false;
  definitions_.clear();
  traces_.clear();
  series_.clear();
  resetPlot();
  selected_ = -1;
  xMin_ = viewMin_ = 0;
  xMax_ = viewMax_ = 1;
  publish();
}
void HistoryView::closeDatabase() {
  if (hasDatabase() || busy())
    clear();
}
bool HistoryView::open(const QString &absolute, const QString &preferredRun) {
  return openChecked(absolute, preferredRun, {});
}
bool HistoryView::openChecked(const QString &absolute,
                              const QString &preferredRun,
                              const QString &desired, QVector<Trace> restored,
                              bool explicitSelection) {
  if (!project_ || !project_->active()) {
    error_ = tr("Open a project before its history.");
    publish();
    return false;
  }
  const auto relative = project_->relativePath(absolute);
  const auto checked = relative.isEmpty() ? QString() : project_->filePath(relative);
  const QFileInfo file(checked);
  const auto uuid = QUuid::fromString(preferredRun);
  if (checked.isEmpty() || !file.isFile() || file.canonicalFilePath().isEmpty() ||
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
  preferred_ = preferredRun.isEmpty() ? QString() : uuid.toString(QUuid::WithoutBraces);
  focusKey_ = desired;
  selectionInitialized_ = explicitSelection;
  catalogTruncated_ = false;
  definitions_.clear();
  traces_ = std::move(restored);
  series_.clear();
  resetPlot();
  selected_ = -1;
  xMin_ = viewMin_ = 0;
  xMax_ = viewMax_ = 1;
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
void HistoryView::updateExtents() {
  bool samples = false;
  qint64 first = 0, last = 0;
  for (const auto &trace : traces_) {
    if (trace.index < 0 || !trace.definition.hasSamples)
      continue;
    if (!samples)
      first = trace.definition.firstSampleNs;
    samples = true;
    first = (std::min)(first, trace.definition.firstSampleNs);
    last = (std::max)(last, trace.definition.lastSampleNs);
  }
  const qint64 origin = traces_.isEmpty() ? 0 : traces_.front().definition.runMonotonicOriginNs;
  xMin_ = samples ? seconds(first, origin) : 0;
  xMax_ = samples ? seconds(last, origin) : 1;
  if (xMin_ == xMax_) {
    xMin_ -= 0.5;
    xMax_ += 0.5;
  }
  xMin_ = (std::max)(xMin_, seconds(0, origin));
  xMax_ = (std::min)(xMax_, seconds((std::numeric_limits<qint64>::max)(), origin));
}
bool HistoryView::select(int index) {
  if (index < 0 || index >= definitions_.size())
    return false;
  const auto key = identity(definitions_[index]);
  if (traces_.size() == 1 && focusKey_ == key && traces_.front().visible)
    return true;
  if (!bumpRevision()) {
    publish();
    return false;
  }
  const auto existing = traceIndex(key);
  const auto color = existing < 0 ? colors.front() : traces_[existing].color;
  const auto multiplier = existing < 0 ? 1 : traces_[existing].multiplier;
  const auto offset = existing < 0 ? 0 : traces_[existing].offset;
  traces_ = {Trace{definitions_[index], color, {}, {}, index, true}};
  traces_.front().multiplier = multiplier;
  traces_.front().offset = offset;
  focusKey_ = key;
  selected_ = index;
  selectionInitialized_ = true;
  reader_.cancel();
  resetPlot();
  updateExtents();
  viewMin_ = xMin_;
  viewMax_ = xMax_;
  error_.clear();
  plot(false);
  return true;
}
bool HistoryView::addSeries(int index) {
  if (index < 0 || index >= definitions_.size())
    return false;
  const auto definition = definitions_[index];
  if (traceIndex(identity(definition)) >= 0)
    return false;
  if (traces_.size() == maximumTraces ||
      (!traces_.isEmpty() &&
       (definition.runId != traces_.front().definition.runId ||
        definition.session != traces_.front().definition.session ||
        definition.runMonotonicOriginNs != traces_.front().definition.runMonotonicOriginNs))) {
    error_ = tr("Choose up to 16 series from the same recorded run and session.");
    publish();
    return false;
  }
  if (!bumpRevision()) {
    publish();
    return false;
  }
  const bool first = traces_.isEmpty();
  const auto color = nextColor();
  traces_.push_back(Trace{definition, color, {}, {}, index, true});
  selectionInitialized_ = true;
  if (first)
    focusKey_ = identity(definition);
  syncFocus();
  reader_.cancel();
  resetPlot();
  updateExtents();
  if (first) {
    viewMin_ = xMin_;
    viewMax_ = xMax_;
  }
  error_.clear();
  plot(false);
  return true;
}
bool HistoryView::removeSeries(const QString &key) {
  const auto index = traceIndex(key);
  if (index < 0)
    return false;
  if (!bumpRevision()) {
    publish();
    return false;
  }
  traces_.removeAt(index);
  selectionInitialized_ = true;
  if (focusKey_ == key)
    focusKey_ = traces_.isEmpty() ? QString() : identity(traces_.front().definition);
  reader_.cancel();
  resetPlot();
  syncFocus();
  updateExtents();
  error_.clear();
  plot(false);
  return true;
}
bool HistoryView::setSeriesVisible(const QString &key, bool visible) {
  const auto index = traceIndex(key);
  if (index < 0)
    return false;
  if (traces_[index].visible == visible)
    return true;
  if (!bumpRevision()) {
    publish();
    return false;
  }
  traces_[index].visible = visible;
  reader_.cancel();
  resetPlot();
  error_.clear();
  plot(false);
  return true;
}
bool HistoryView::focusSeries(const QString &key) {
  if (traceIndex(key) < 0)
    return false;
  if (focusKey_ == key)
    return true;
  focusKey_ = key;
  syncFocus();
  publish();
  return true;
}
bool HistoryView::configureSeries(const QString &key, const QString &color,
                                  double multiplier, double offset) {
  const auto index = traceIndex(key);
  if (index < 0 || !validColor(color) || !std::isfinite(multiplier) ||
      !std::isfinite(offset))
    return false;
  const auto normalizedColor = color.toLower();
  const auto &previous = traces_[index];
  if (previous.color == normalizedColor && sameNumber(previous.multiplier, multiplier) &&
      sameNumber(previous.offset, offset))
    return true;
  auto staged = traces_;
  staged[index].color = normalizedColor;
  staged[index].multiplier = multiplier;
  staged[index].offset = offset;
  double scale = 1, minimum = -1, maximum = 1;
  project(staged, scale, minimum, maximum);
  traces_ = std::move(staged);
  scale_ = scale;
  yMin_ = minimum;
  yMax_ = maximum;
  syncFocus();
  updateCursorDisplay();
  // These are presentation settings. An admitted SQL query still returns
  // original recorded values and uses the latest settings when published.
  publish();
  return true;
}
bool HistoryView::setSeriesTransform(const QString &key, double multiplier,
                                     double offset) {
  const auto index = traceIndex(key);
  return index >= 0 && configureSeries(key, traces_[index].color, multiplier, offset);
}
bool HistoryView::setSeriesColor(const QString &key, const QString &color) {
  const auto index = traceIndex(key);
  return index >= 0 && configureSeries(key, color, traces_[index].multiplier,
                                     traces_[index].offset);
}
void HistoryView::plot(bool newView) {
  if (database_.isEmpty())
    return;
  if (newView && !bumpRevision()) {
    publish();
    return;
  }
  if (!newView &&
      ((main_ && main_->kind == Kind::Catalog && main_->revision == revision_) ||
       (flight_ && flight_->kind == Kind::Catalog && flight_->revision == revision_)))
    return;
  Intent intent;
  intent.kind = Kind::Plot;
  intent.context = context_;
  intent.revision = revision_;
  intent.source = sourceKey();
  intent.request = request();
  intent.follow = follow_;
  for (const auto &trace : traces_) {
    if (!trace.visible)
      continue;
    if (trace.index < 0) {
      error_ = tr("A selected history series is not in this bounded catalogue.");
      status_ = tr("Remove the missing series or open its recording again.");
      publish();
      return;
    }
    intent.targets.push_back(trace.definition);
  }
  intent.request.mode = follow_ ? HistoryRequest::Mode::LatestPlot : HistoryRequest::Mode::PlotRange;
  // A curve needs each observation's time, plotted value and break: three
  // arrays, rather than every observation's exact bytes and statuses.
  intent.request.shape = HistoryRequest::Shape::Columns;
  if (!follow_ && !intent.targets.isEmpty()) {
    const auto origin = intent.targets.front().runMonotonicOriginNs;
    const auto from = nanos(viewMin_, origin), through = nanos(viewMax_, origin);
    if (!from || !through || *through < *from) {
      error_ = tr("History range is outside the supported clock.");
      publish();
      return;
    }
    intent.request.fromNs = *from;
    intent.request.throughNs = *through;
  }
  // One coalesced desire; a Follow tick never cancels a useful staged cycle.
  main_ = std::move(intent);
  if (newView)
    reader_.cancel();
  status_ = tr("Reading history…");
  if (publish())
    pump();
}
bool HistoryView::viewport(double minimum, double maximum) {
  if (traces_.isEmpty() || !std::isfinite(minimum) || !std::isfinite(maximum) ||
      minimum >= maximum ||
      !nanos(minimum, traces_.front().definition.runMonotonicOriginNs) ||
      !nanos(maximum, traces_.front().definition.runMonotonicOriginNs))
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
  const bool desired = enabled && hasDatabase();
  if (follow_ == desired)
    return;
  if (!bumpRevision()) {
    publish();
    return;
  }
  reader_.cancel();
  follow_ = desired;
  if (follow_)
    timer_.start();
  else
    timer_.stop();
  cursor_.clear();
  lastCursorToken_.clear();
  cursorIntent_.reset();
  if (selectionInitialized_)
    plot(false);
  else if (hasDatabase())
    refresh();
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
  cursorIntent_.reset();
  reader_.cancel();
  error_.clear();
  status_ = tr("Reading history catalogue…");
  if (publish())
    pump();
}
QVariantMap HistoryView::capture() const {
  if (!hasDatabase() || !project_ || !project_->active() || project_->rootPath() != root_)
    return {};
  QVariantMap value = {{"version", 3}, {"database", relative_}};
  const auto primary = traceIndex(focusKey_);
  if (primary >= 0) {
    const auto fields = savedIdentity(traces_[primary].definition);
    for (auto at = fields.begin(); at != fields.end(); ++at)
      value[at.key()] = at.value();
  }
  QVariantList selectedTraces;
  for (const auto &trace : traces_) {
    auto entry = savedIdentity(trace.definition);
    entry["color"] = trace.color;
    entry["visible"] = trace.visible;
    entry["multiplier"] = displayNumber(trace.multiplier);
    entry["offset"] = displayNumber(trace.offset);
    selectedTraces.push_back(entry);
  }
  value["traces"] = selectedTraces;
  return value;
}
bool HistoryView::restore(const QVariantMap &value) {
  if (value.isEmpty()) {
    clear();
    return true;
  }
  const QSet<QString> allowed = {QStringLiteral("version"), QStringLiteral("database"),
      QStringLiteral("runId"), QStringLiteral("session"), QStringLiteral("field"),
      QStringLiteral("traces")};
  for (auto at = value.begin(); at != value.end(); ++at)
    if (!allowed.contains(at.key()))
      return false;
  const auto savedVersion = value.value("version");
  const auto versionType = savedVersion.metaType().id();
  const bool numericVersion = versionType == QMetaType::Int || versionType == QMetaType::UInt ||
      versionType == QMetaType::LongLong || versionType == QMetaType::ULongLong ||
      versionType == QMetaType::Double;
  bool versionOk = false;
  const auto version = savedVersion.toInt(&versionOk);
  if (!numericVersion || !versionOk || savedVersion.toDouble() != version ||
      (version != 1 && version != 2 && version != 3) ||
      value.value("database").metaType().id() != QMetaType::QString ||
      !project_ || !project_->active())
    return false;
  const auto relative = value.value("database").toString();
  if (relative.isEmpty() || relative.size() > 512)
    return false;
  const int present = int(value.contains("runId")) + int(value.contains("session")) +
                      int(value.contains("field"));
  HistorySeries primary;
  if (present && (present != 3 || !savedIdentity(value, primary)))
    return false;
  QVector<Trace> restored;
  if (version == 1) {
    if (value.contains("traces"))
      return false;
    if (present)
      restored.push_back(Trace{primary, colors.front(), {}, {}, -1, true});
  } else {
    if (value.value("traces").metaType().id() != QMetaType::QVariantList)
      return false;
    const auto entries = value.value("traces").toList();
    if (entries.size() > maximumTraces || (entries.isEmpty() != (present == 0)))
      return false;
    QSet<QString> keys;
    QSet<QString> traceKeys = {QStringLiteral("runId"), QStringLiteral("session"),
        QStringLiteral("field"), QStringLiteral("color"), QStringLiteral("visible")};
    if (version == 3) {
      traceKeys.insert(QStringLiteral("multiplier"));
      traceKeys.insert(QStringLiteral("offset"));
    }
    for (const auto &entry : entries) {
      if (entry.metaType().id() != QMetaType::QVariantMap)
        return false;
      const auto fields = entry.toMap();
      if (fields.size() != traceKeys.size())
        return false;
      for (auto at = fields.begin(); at != fields.end(); ++at)
        if (!traceKeys.contains(at.key()))
          return false;
      HistorySeries definition;
      double multiplier = 1, offset = 0;
      if (!savedIdentity(fields, definition) ||
          fields.value("color").metaType().id() != QMetaType::QString ||
          !validColor(fields.value("color").toString()) ||
          fields.value("visible").metaType().id() != QMetaType::Bool ||
          (version == 3 && (!finiteText(fields.value("multiplier"), multiplier) ||
                            !finiteText(fields.value("offset"), offset))) ||
          definition.runId != primary.runId || definition.session != primary.session ||
          keys.contains(identity(definition)))
        return false;
      keys.insert(identity(definition));
      restored.push_back(Trace{definition, fields.value("color").toString().toLower(),
                               {}, {}, -1, fields.value("visible").toBool()});
      restored.back().multiplier = multiplier;
      restored.back().offset = offset;
    }
    if (present && !keys.contains(identity(primary)))
      return false;
  }
  const auto path = project_->filePath(relative);
  if (path.isEmpty() || !QFileInfo(path).isFile()) {
    error_ = tr("The saved history database is missing or outside this project.");
    publish();
    return false;
  }
  return openChecked(path, present ? primary.runId : QString(),
                     present ? identity(primary) : QString(), std::move(restored),
                     version >= 2 || present != 0);
}
bool HistoryView::cursor(double x, const QString &token) {
  if (traces_.isEmpty() || token.isEmpty() || token.size() > 2048)
    return false;
  const auto position = nanos(x, traces_.front().definition.runMonotonicOriginNs);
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
  for (const auto &trace : traces_)
    if (trace.visible && trace.index >= 0)
      intent.targets.push_back(trace.definition);
  lastCursorToken_ = intent.cursorToken;
  cursorIntent_ = std::move(intent);
  if (flight_ && flight_->kind == Kind::Cursor)
    reader_.cancel();
  if (publish())
    pump();
  return true;
}
bool HistoryView::current(const Intent &intent) const {
  return intent.context == context_ && intent.revision == revision_ && !database_.isEmpty() &&
         (intent.kind == Kind::Catalog ||
          (intent.source == sourceKey() &&
           (intent.kind != Kind::Cursor || intent.cursorToken == lastCursorToken_)));
}
void HistoryView::pump() {
  if (submitting_ || reader_.busy())
    return;
  if (flight_ && !current(*flight_))
    flight_.reset();
  if (!hasDatabase())
    return;
  if (!flight_) {
    // A cursor gets one turn between complete plot cycles; Follow cannot
    // starve it, and neither request class grows a queue.
    auto &next = main_ && main_->kind == Kind::Catalog ? main_
                 : cursorIntent_ ? cursorIntent_ : main_;
    if (!next) {
      publish();
      return;
    }
    flight_ = std::move(*next);
    next.reset();
    if (!current(*flight_)) {
      flight_.reset();
      pump();
      return;
    }
  }
  if (flight_->kind != Kind::Catalog && flight_->targets.isEmpty()) {
    auto intent = std::move(*flight_);
    flight_.reset();
    if (intent.kind == Kind::Plot)
      finishPlot(intent);
    else
      finishCursor(intent);
    if (publish())
      pump();
    return;
  }
  auto query = flight_->request;
  if (flight_->kind != Kind::Catalog) {
    const auto &target = flight_->targets[flight_->results.size()];
    query.runId = target.runId;
    query.session = target.session;
    query.field = target.field;
    if (flight_->kind == Kind::Cursor && (target.enumeration || target.scalar == RecordedScalar::Boolean))
      query.mode = HistoryRequest::Mode::AtOrBefore;
  }
  QPointer<HistoryView> alive(this);
  submitting_ = true;
  const auto token = reader_.query(std::move(query));
  if (!alive)
    return;
  submitting_ = false;
  if (!token) {
    auto intent = std::move(*flight_);
    flight_.reset();
    earlyCompletion_.reset();
    if (!current(intent)) {
      pump();
      return;
    }
    error_ = reader_.error();
    status_ = tr("History query refused.");
    if (intent.kind == Kind::Cursor)
      finishCursor(intent, error_);
    if (publish())
      pump();
    return;
  }
  flight_->token = token;
  if (earlyCompletion_) {
    auto result = std::move(*earlyCompletion_);
    earlyCompletion_.reset();
    completed(std::move(result));
  }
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
      text = std::isnan(value) ? QStringLiteral("NaN")
             : !std::isfinite(value) ? (value < 0 ? QStringLiteral("-Infinity")
                                                  : QStringLiteral("Infinity"))
             : value == 0 && std::signbit(value) ? QStringLiteral("-0")
                                                : QString::number(value, 'g', 17);
      break;
    }
    case RecordedScalar::Boolean:
      text = bits == 0 ? QStringLiteral("false (0)")
             : bits == 1 ? QStringLiteral("true (1)") : tr("Invalid Boolean");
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
      if (definition.enumeration) {
        const auto label = std::find_if(definition.labels.cbegin(), definition.labels.cend(),
            [&](const auto& entry) { return entry.raw == point.raw; });
        text = label != definition.labels.cend() ? label->name + QStringLiteral(" (") + text + u')'
             : definition.labelsComplete ? tr("Unknown (%1)").arg(text)
             : tr("%1 (enum; name unavailable)").arg(text);
      }
      break;
    }
    }
    text += tr("\nraw 0x%1").arg(QString::fromLatin1(point.raw.toHex()));
  }
  return text + tr("\nsample %1 ns; UTC %2 ms\nclient=%3 dispatch=%4 "
                   "endpoint=%5 codec=%6 value=%7 item=%8 itemValue=%9")
                    .arg(point.key.monotonicNs).arg(point.utcMs).arg(point.status)
                    .arg(point.dispatch).arg(point.endpointStatus).arg(point.codec)
                    .arg(point.valueStatus).arg(point.itemStatus).arg(point.itemValueStatus);
}
std::optional<double> HistoryView::displayValue(const Trace &trace, double value) {
  if (!std::isfinite(value))
    return {};
  const auto transformed = trace.multiplier == 1 && trace.offset == 0
      ? value : std::fma(trace.multiplier, value, trace.offset);
  return std::isfinite(transformed) ? std::optional<double>{transformed} : std::nullopt;
}
void HistoryView::project(QVector<Trace> &traces, double &scale, double &minimum,
                          double &maximum) {
  double magnitude = 0;
  for (const auto &trace : traces) {
    if (!trace.visible || trace.index < 0)
      continue;
    for (const auto &point : trace.recorded)
      if (point.value)
        if (const auto value = displayValue(trace, *point.value))
          magnitude = (std::max)(magnitude, std::abs(*value));
  }
  // One renderer scale for the displayed values of every visible curve.
  // This does not normalize units or change the original recording.
  scale = magnitude > 1e150 || (magnitude > 0 && magnitude < 1e-150) ? magnitude : 1;
  minimum = std::numeric_limits<double>::infinity();
  maximum = -minimum;
  for (auto &trace : traces) {
    trace.points.clear();
    if (!trace.visible || trace.index < 0)
      continue;
    bool prior = false;
    qsizetype notPlottable = 0;
    trace.points.reserve(trace.recorded.size() * 2);
    for (const auto &point : trace.recorded) {
      const auto value = point.value ? displayValue(trace, *point.value) : std::nullopt;
      if (point.value && !value)
        ++notPlottable;
      if (value && prior && point.breakBefore)
        trace.points.push_back(QVariantMap{{"x", point.x}, {"y", 0.0}, {"valid", false}});
      const double y = value ? *value / scale : 0;
      trace.points.push_back(QVariantMap{{"x", point.x}, {"y", y}, {"valid", bool(value)}});
      prior = value.has_value();
      if (value) {
        minimum = (std::min)(minimum, y);
        maximum = (std::max)(maximum, y);
      }
    }
    trace.caption = trace.truncated ? tr("Partial history: query limit reached.")
                                   : tr("%1 history points.").arg(trace.points.size());
    if (notPlottable)
      trace.caption += tr(" %1 display values are not finite.").arg(notPlottable);
  }
  if (!std::isfinite(minimum)) {
    minimum = -1;
    maximum = 1;
  } else {
    const double padding = minimum == maximum ? (std::max)(1.0, std::abs(minimum) * 0.05)
                                              : (maximum - minimum) * 0.05;
    minimum -= padding;
    maximum += padding;
  }
}
void HistoryView::finishPlot(const Intent &intent) {
  if (intent.targets.isEmpty()) {
    resetPlot();
    status_ = traces_.isEmpty() ? tr("Add a recorded series to the plot.")
                              : tr("All series are hidden.");
    return;
  }
  qint64 through = 0;
  bool samples = false;
  bool truncated = false;
  for (const auto &result : intent.results) {
    if (result.series.hasSamples) {
      samples = true;
      through = (std::max)(through, result.series.lastSampleNs);
    }
    truncated = truncated || result.truncated;
  }
  const qint64 from = (std::max)(qint64(0), through - followWindowNs);
  const auto included = [&](qint64 time) {
    return !intent.follow || !samples || (time >= from && time <= through);
  };
  auto staged = traces_;
  for (auto &trace : staged) {
    trace.points.clear();
    trace.recorded.clear();
    trace.truncated = false;
  }
  for (const auto &result : intent.results) {
    const auto index = traceIndex(identity(result.series));
    if (index < 0)
      return;
    auto &trace = staged[index];
    trace.definition = result.series;
    trace.truncated = result.truncated;
    // The plot asked for columns: a value is NaN exactly where the reader
    // found a gap or a value it cannot plot.
    const auto &columns = result.columns;
    trace.recorded.reserve(columns.size());
    int leading = -1, trailing = -1;
    const bool categorical = result.series.enumeration || result.series.scalar == RecordedScalar::Boolean;
    if (categorical && intent.follow && samples) {
      // Each LatestPlot used its own series tail. The common Follow viewport
      // may start later: retain its latest real predecessor, not an older
      // per-query anchor across an intervening observed state.
      for (int i = 0; i < columns.size(); ++i) {
        const auto time = columns.monotonicNs[i];
        if (time < from) leading = i;
        else if (time > through && trailing < 0) trailing = i;
      }
    }
    for (int i = 0; i < columns.size(); ++i) {
      const auto time = columns.monotonicNs[i];
      if (!included(time) && i != leading && i != trailing)
        continue;
      const double x = seconds(time, result.series.runMonotonicOriginNs);
      const double value = columns.values[i];
      trace.recorded.push_back(RecordedPoint{x, std::isnan(value) ? std::nullopt : std::optional<double>(value),
                                             bool(columns.flags[i] & HistoryColumns::BreakBefore)});
    }
  }
  double scale = 1, minimum = -1, maximum = 1;
  project(staged, scale, minimum, maximum);
  qsizetype count = 0;
  for (const auto &trace : staged)
    count += trace.points.size();
  // No signals or callbacks occur during staging. The basket, normalization,
  // axes and focused compatibility points are committed together below.
  traces_ = std::move(staged);
  for (const auto &trace : traces_)
    if (trace.index >= 0) {
      definitions_[trace.index] = trace.definition;
      auto row = series_[trace.index].toMap();
      row["hasSamples"] = trace.definition.hasSamples;
      series_[trace.index] = row;
    }
  scale_ = scale;
  updateExtents();
  if (intent.follow && samples) {
    const auto origin = intent.targets.front().runMonotonicOriginNs;
    viewMin_ = seconds(from, origin);
    viewMax_ = seconds(through, origin);
    if (viewMin_ == viewMax_)
      viewMax_ = viewMin_ + 1;
  }
  yMin_ = minimum;
  yMax_ = maximum;
  syncFocus();
  error_.clear();
  status_ = truncated ? tr("Partial history: query limit reached.")
            : !count ? tr("No committed samples in this range.")
                     : tr("%1 history points across %2 series.").arg(count).arg(intent.targets.size());
}
void HistoryView::finishCursor(const Intent &intent, const QString &error) {
  QVariantList samples;
  for (auto &trace : traces_) {
    trace.cursorMeasured = false;
    trace.cursorValue.reset();
  }
  for (int i = 0; i < intent.targets.size(); ++i) {
    const auto &target = intent.targets[i];
    const auto index = traceIndex(identity(target));
    if (index < 0)
      continue;
    QVariantMap sample = {{"key", identity(target)}, {"name", pathOf(target)},
        {"color", traces_[index].color}, {"state", error.isEmpty() ? "empty" : "gap"},
        {"text", error.isEmpty() ? tr("No recorded sample.") : error}};
    if (error.isEmpty() && i < intent.results.size() && !intent.results[i].points.isEmpty()) {
      const auto &result = intent.results[i];
      const auto &point = result.points.front();
      const bool measured = !point.raw.isEmpty() &&
          (point.gap == HistoryPoint::Gap::None || point.gap == HistoryPoint::Gap::NonPlottable);
      traces_[index].cursorMeasured = measured;
      traces_[index].cursorValue = measured ? point.plot : std::nullopt;
      sample["state"] = measured ? QStringLiteral("value") : QStringLiteral("gap");
      sample["sampleX"] = seconds(point.key.monotonicNs, result.series.runMonotonicOriginNs);
      // The PC's time of day when this sample arrived: the cursor's clock.
      sample["utcMs"] = QVariant::fromValue(point.utcMs);
      sample["text"] = exact(result.series, point);
      if (result.series.enumeration || result.series.scalar == RecordedScalar::Boolean)
        sample["text"] = sample["text"].toString() + tr("\nLast received sample at or before cursor");
    }
    samples.push_back(sample);
  }
  cursor_ = {{"token", intent.cursorToken}, {"requestX", intent.cursorX}, {"samples", samples}};
  updateCursorDisplay();
}
void HistoryView::completed(HistoryResult result) {
  // query() emits the reader's busy notification before returning its token.
  // A direct observer may process events and deliver this completion there.
  if (submitting_ && flight_ && flight_->token == 0) {
    earlyCompletion_ = std::move(result);
    return;
  }
  if (!flight_ || flight_->token != result.token)
    return;
  auto intent = std::move(*flight_);
  flight_.reset();
  if (!current(intent) || result.cancelled) {
    pump();
    return;
  }
  if (result.error.isEmpty() && intent.kind != Kind::Catalog) {
    const auto &target = intent.targets[intent.results.size()];
    if (identity(result.series) != identity(target) ||
        result.series.runMonotonicOriginNs != target.runMonotonicOriginNs)
      result.error = tr("Recorded series identity changed during the history query.");
  }
  if (!result.error.isEmpty()) {
    error_ = result.error;
    status_ = tr("History unavailable; the previous complete plot is retained.");
    if (intent.kind == Kind::Cursor)
      finishCursor(intent, error_);
    if (publish())
      pump();
    return;
  }
  if (intent.kind != Kind::Catalog) {
    intent.results.push_back(std::move(result));
    if (intent.results.size() < intent.targets.size()) {
      intent.token = 0;
      flight_ = std::move(intent);
      pump();
      return;
    }
    if (intent.kind == Kind::Plot)
      finishPlot(intent);
    else {
      finishCursor(intent);
    }
    if (publish())
      pump();
    return;
  }
  const auto priorSource = sourceKey();
  const bool firstCatalogue = definitions_.isEmpty();
  definitions_ = std::move(result.seriesList);
  series_.clear();
  catalogTruncated_ = result.truncated;
  for (const auto &item : definitions_)
    series_.push_back(QVariantMap{{"label", label(item)}, {"runId", item.runId},
        {"session", QString::number(item.session)}, {"field", QString::number(item.field)},
        {"group", item.group}, {"name", item.name}, {"member", item.member}, {"source", item.sourceId},
        {"fingerprint", QString::fromLatin1(item.fingerprint.toHex())}, {"hasSamples", item.hasSamples}});
  if (!selectionInitialized_ && !definitions_.isEmpty()) {
    int index = 0;
    if (!preferred_.isEmpty())
      for (int i = 0; i < definitions_.size(); ++i)
        if (definitions_[i].runId == preferred_) {
          index = i;
          break;
        }
    traces_ = {Trace{definitions_[index], colors.front(), {}, {}, index, true}};
    focusKey_ = identity(definitions_[index]);
    selectionInitialized_ = true;
  }
  bool missing = false;
  std::optional<qint64> origin = std::nullopt;
  for (auto &trace : traces_) {
    trace.index = catalogIndex(identity(trace.definition));
    if (trace.index < 0) {
      missing = true;
      continue;
    }
    trace.definition = definitions_[trace.index];
    if (origin && *origin != trace.definition.runMonotonicOriginNs) {
      missing = true;
      trace.index = -1;
    } else
      origin = trace.definition.runMonotonicOriginNs;
  }
  syncFocus();
  updateExtents();
  if (firstCatalogue || priorSource != sourceKey()) {
    viewMin_ = xMin_;
    viewMax_ = xMax_;
    resetPlot();
  }
  if (missing) {
    resetPlot();
    for (auto &trace : traces_)
      if (trace.index < 0)
        trace.caption = tr("Series missing from this bounded catalogue.");
    error_ = tr("A selected history series is not in this bounded catalogue.");
    status_ = tr("Remove the missing series or open its recording again.");
    publish();
    return;
  }
  error_.clear();
  status_ = definitions_.isEmpty() ? tr("No recorded series.") : tr("History ready.");
  const auto context = context_, revision = revision_;
  if (publish() && context_ == context && revision_ == revision)
    plot(false);
}
} // namespace telemetry_client
