// Client-owned presentation adapter over one bounded readonly history reader.
// MIT.
#ifndef TELEMETRY_CLIENT_HISTORY_VIEW_HPP
#define TELEMETRY_CLIENT_HISTORY_VIEW_HPP
#pragma once
#include "RecordingHistory.hpp"
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtCore/QVariantList>
#include <QtCore/QVariantMap>
#include <optional>
namespace telemetry_client {
class ProjectState;
class HistoryView final : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantList series READ series NOTIFY changed)
  Q_PROPERTY(QVariantList traces READ traces NOTIFY tracesChanged)
  Q_PROPERTY(QString focusedKey READ focusedKey NOTIFY changed)
  Q_PROPERTY(int selectedIndex READ selectedIndex WRITE setSelectedIndex NOTIFY
                 changed)
  Q_PROPERTY(QVariantList points READ points NOTIFY pointsChanged)
  Q_PROPERTY(double xMinimum READ xMinimum NOTIFY changed)
  Q_PROPERTY(double xMaximum READ xMaximum NOTIFY changed)
  Q_PROPERTY(double yMinimum READ yMinimum NOTIFY changed)
  Q_PROPERTY(double yMaximum READ yMaximum NOTIFY changed)
  Q_PROPERTY(double viewportMinimum READ viewportMinimum NOTIFY changed)
  Q_PROPERTY(double viewportMaximum READ viewportMaximum NOTIFY changed)
  Q_PROPERTY(double valueScale READ valueScale NOTIFY changed)
  Q_PROPERTY(QString valueCaption READ valueCaption NOTIFY changed)
  Q_PROPERTY(QString sourceKey READ sourceKey NOTIFY changed)
  Q_PROPERTY(QVariantMap cursorResult READ cursorResult NOTIFY changed)
  Q_PROPERTY(bool busy READ busy NOTIFY changed)
  Q_PROPERTY(QString error READ error NOTIFY changed)
  Q_PROPERTY(QString status READ status NOTIFY changed)
  Q_PROPERTY(bool follow READ follow WRITE setFollow NOTIFY changed)
  Q_PROPERTY(QString databasePath READ databasePath NOTIFY changed)
  Q_PROPERTY(bool hasDatabase READ hasDatabase NOTIFY changed)
public:
  explicit HistoryView(ProjectState *project, QObject *parent = nullptr);
  // Reads through a reader shared with the program's other views; it must
  // outlive this view. Without one, the view has a reader of its own.
  HistoryView(ProjectState *project, HistoryReader *reader, QObject *parent = nullptr);
  ~HistoryView() override = default;
  QVariantList series() const { return series_; }
  QVariantList traces() const;
  QString focusedKey() const { return focusKey_; }
  int selectedIndex() const { return selected_; }
  void setSelectedIndex(int value) { (void)select(value); }
  QVariantList points() const { return points_; }
  double xMinimum() const { return xMin_; }
  double xMaximum() const { return xMax_; }
  double yMinimum() const { return yMin_; }
  double yMaximum() const { return yMax_; }
  double viewportMinimum() const { return viewMin_; }
  double viewportMaximum() const { return viewMax_; }
  double valueScale() const { return scale_; }
  QString valueCaption() const;
  QString sourceKey() const;
  QVariantMap cursorResult() const { return cursor_; }
  bool busy() const {
    return reader_.busy() || flight_.has_value() || main_.has_value() ||
           cursorIntent_.has_value();
  }
  QString error() const { return error_; }
  QString status() const;
  bool follow() const { return follow_; }
  QString databasePath() const { return database_; }
  bool hasDatabase() const { return !database_.isEmpty(); }
  Q_INVOKABLE bool open(const QString &absoluteProjectDatabase,
                        const QString &preferredRun = {});
  Q_INVOKABLE bool select(int index);
  Q_INVOKABLE bool addSeries(int index);
  Q_INVOKABLE bool removeSeries(const QString &key);
  Q_INVOKABLE bool setSeriesVisible(const QString &key, bool visible);
  Q_INVOKABLE bool focusSeries(const QString &key);
  Q_INVOKABLE bool configureSeries(const QString &key, const QString &color,
                                  double multiplier, double offset);
  Q_INVOKABLE bool setSeriesTransform(const QString &key, double multiplier,
                                     double offset);
  Q_INVOKABLE bool setSeriesColor(const QString &key, const QString &color);
  Q_INVOKABLE bool viewport(double minimum, double maximum);
  Q_INVOKABLE bool cursor(double x, const QString &token);
  Q_INVOKABLE void setFollow(bool enabled);
  Q_INVOKABLE void refresh();
  // Lets go of the database, as when its project closes: before its file is
  // removed. Its saved selection is not touched.
  Q_INVOKABLE void closeDatabase();
  Q_INVOKABLE QVariantMap capture() const;
  Q_INVOKABLE bool restore(const QVariantMap &state);
  // A series by its path, session and run: "device.Config.Gain · session 1 ·
  // run 074ce1ba"; and its saved identity, "run/session/series".
  static QString label(const HistorySeries &definition);
  static QString identity(const HistorySeries &definition);

Q_SIGNALS:
  void changed();
  void tracesChanged();
  void pointsChanged();

private:
  enum class Kind { Catalog, Plot, Cursor };
  struct RecordedPoint {
    double x = 0;
    std::optional<double> value = std::nullopt;
    bool breakBefore = false;
  };
  struct Trace {
    HistorySeries definition;
    QString color, caption;
    QVariantList points;
    int index = -1;
    bool visible = true;
    double multiplier = 1, offset = 0;
    QVector<RecordedPoint> recorded{};
    bool truncated = false, cursorMeasured = false;
    std::optional<double> cursorValue = std::nullopt;
  };
  struct Intent {
    Kind kind = Kind::Plot;
    quint64 context = 0, revision = 0, token = 0;
    QString source, cursorToken;
    double cursorX = 0;
    HistoryRequest request;
    QVector<HistorySeries> targets;
    QVector<HistoryResult> results;
    bool follow = false;
  };
  bool publish();
  bool openChecked(const QString &absolute, const QString &preferredRun,
                   const QString &desired, QVector<Trace> restored = {},
                   bool explicitSelection = false);
  void clear();
  bool bumpRevision();
  void resetPlot();
  void syncFocus();
  void syncCursorFocus();
  void updateCursorDisplay();
  void updateExtents();
  static std::optional<double> displayValue(const Trace &trace, double value);
  static void project(QVector<Trace> &traces, double &scale, double &minimum,
                      double &maximum);
  void finishPlot(const Intent &intent);
  void finishCursor(const Intent &intent, const QString &error = {});
  void plot(bool newView);
  void pump();
  void completed(HistoryResult result);
  bool current(const Intent &intent) const;
  HistoryRequest request() const;
  const HistorySeries *selected() const;
  int traceIndex(const QString &key) const;
  int catalogIndex(const QString &key) const;
  QString nextColor() const;
  static double seconds(qint64 ns, qint64 origin);
  static std::optional<qint64> nanos(double seconds, qint64 origin);
  static QString exact(const HistorySeries &definition,
                       const HistoryPoint &point);
  QPointer<ProjectState> project_;
  RecordingHistory reader_;
  QTimer timer_;
  QString root_, relative_, database_, preferred_, focusKey_, error_, status_,
      lastCursorToken_;
  QVector<HistorySeries> definitions_;
  QVector<Trace> traces_;
  QVariantList series_, points_;
  QVariantList publishedTraces_, publishedPoints_;
  QVariantMap cursor_;
  int selected_ = -1;
  quint64 context_ = 0, revision_ = 0;
  bool follow_ = false, catalogTruncated_ = false, selectionInitialized_ = false;
  bool submitting_ = false;
  double xMin_ = 0, xMax_ = 1, yMin_ = -1, yMax_ = 1, viewMin_ = 0,
         viewMax_ = 1, scale_ = 1;
  std::optional<Intent> main_, cursorIntent_, flight_;
  std::optional<HistoryResult> earlyCompletion_ = std::nullopt;
};
} // namespace telemetry_client
#endif
