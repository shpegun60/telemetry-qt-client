// Native user journeys over RecordingStore -> SQLite -> HistoryView -> real QML. MIT.
#include "MultiHistoryFixture.hpp"
#include "NativeWarnings.hpp"
#include "WatchRecording.hpp"
#include <QFile>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QtTest/QTest>
#include <QtGraphs/QLineSeries>
#include <QtGraphs/QValueAxis>
#include <cmath>
#include <cstdio>
#include <memory>

using namespace telemetry_client;
namespace {
int checkCount = 0, failures = 0;
bool check(bool value, const char *description) {
  ++checkCount;
  if (!value) {
    ++failures;
    std::fprintf(stderr, "Multi-history check %d: %s\n", checkCount, description);
  }
  return value;
}
bool idle(HistoryView &history) {
  return checks::waitHistory([&] { return !history.busy(); }) && history.error().isEmpty();
}
QQuickItem *item(QQuickWindow *window, const QString &name) {
  // Repeater delegates have visual parents that need not be their QObject
  // parents. Follow the actual scene, as the user's pointer does.
  const std::function<QQuickItem *(QQuickItem *)> find = [&](QQuickItem *node) -> QQuickItem * {
    if (node->objectName() == name) return node;
    for (auto *child : node->childItems())
      if (auto *found = find(child)) return found;
    return nullptr;
  };
  return window ? find(window->contentItem()) : nullptr;
}
bool click(QQuickWindow *window, QQuickItem *control) {
  QList<QQuickItem *> chain;
  for (auto *parent = control; parent; parent = parent->parentItem()) chain.prepend(parent);
  for (auto *parent : chain) parent->ensurePolished();
  if (!control || !control->isVisible() || !control->isEnabled() ||
      control->width() <= 0 || control->height() <= 0)
    return false;
  const auto point = control->mapToScene(QPointF(control->width() / 2, control->height() / 2));
  if (!QRectF(0, 0, window->width(), window->height()).contains(point)) return false;
  QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point.toPoint());
  return true;
}
bool choose(QQuickWindow *window, QQuickItem *choice, int index) {
  if (!choice || index < 0 || index >= choice->property("count").toInt()) return false;
  choice->forceActiveFocus();
  QTest::keyClick(window, Qt::Key_Home);
  for (int i = 0; i < index; ++i) QTest::keyClick(window, Qt::Key_Down);
  return checks::waitHistory([&] { return choice->property("currentIndex").toInt() == index; });
}
bool moveCursor(QQuickWindow *window, QQuickItem *pointer, HistoryView &history,
                double second) {
  if (!pointer || history.viewportMaximum() <= history.viewportMinimum()) return false;
  const auto fraction = (second - history.viewportMinimum()) /
                        (history.viewportMaximum() - history.viewportMinimum());
  if (fraction <= 0 || fraction >= 1) return false;
  const QPoint position = pointer->mapToScene(QPointF(pointer->width() * fraction,
                                                     pointer->height() * .35)).toPoint();
  QTest::mouseMove(window, position);
  return checks::waitHistory([&] {
    return !history.busy() &&
           std::abs(history.cursorResult().value("requestX").toDouble() - second) < .1;
  });
}
bool curvePixel(QQuickWindow *window, QQuickItem *plot, QLineSeries *series,
                const QImage &image) {
  auto *graph = item(window, QStringLiteral("historyPlotGraph"));
  auto *axis = graph ? qobject_cast<QValueAxis *>(graph->property("axisY").value<QObject *>()) : nullptr;
  if (!graph || !axis || !series || !series->isVisible()) return false;
  const auto bounds = graph->property("plotArea").toRectF();
  const double low = plot->property("viewportMinimum").toDouble();
  const double span = plot->property("viewportMaximum").toDouble() - low;
  if (span <= 0 || axis->visualMax() <= axis->visualMin()) return false;
  const auto color = series->color();
  for (qsizetype i = 0; i < series->count(); ++i) {
    const auto point = series->at(i);
    if (!std::isfinite(point.y()) || point.x() <= low || point.x() >= low + span) continue;
    const auto scene = graph->mapToScene(QPointF(
        bounds.x() + (point.x() - low) / span * bounds.width(),
        bounds.y() + (axis->visualMax() - point.y()) /
          (axis->visualMax() - axis->visualMin()) * bounds.height()));
    const auto pixel = (scene * (double(image.width()) / window->width())).toPoint();
    for (int dx = -5; dx <= 5; ++dx)
      for (int dy = -5; dy <= 5; ++dy) {
        const auto p = pixel + QPoint(dx, dy);
        if (!image.rect().contains(p)) continue;
        const auto actual = image.pixelColor(p);
        if (std::abs(actual.red() - color.red()) < 45 &&
            std::abs(actual.green() - color.green()) < 45 &&
            std::abs(actual.blue() - color.blue()) < 45) return true;
      }
  }
  return false;
}
} // namespace

int main(int argc, char **argv) {
  QGuiApplication app(argc, argv);
  const QString prefix = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("history-multi");
  checks::NativeWarnings warnings;
  auto font = app.font();
  font.setPointSizeF(10);
  app.setFont(font);
  QQuickStyle::setStyle(QStringLiteral("TelemetryDark"));
  QQuickStyle::setFallbackStyle(QStringLiteral("Basic"));
  QTemporaryDir folder;
  ProjectState project;
  checks::MultiHistoryFixture fixture;
  if (!check(folder.isValid() && project.create(folder.path() + "/project/project.tproj") &&
                 fixture.create(project, QStringLiteral("native-multi")),
             "Real independent SQLite fixture is committed")) return 2;
  HistoryView history(&project);
  WatchRecording recorder(&project, nullptr, nullptr);
  if (!check(history.open(fixture.database, fixture.context.runId) && idle(history),
             "Real asynchronous SQL catalog opens") ||
      !check(history.select(fixture.index(history, 1)) && idle(history),
             "Initial trace reads actual stored values")) return 2;
  auto engine = std::make_unique<QQmlApplicationEngine>();
  engine->addImportPath(QStringLiteral("qrc:/"));
  engine->setInitialProperties({{"historyController", QVariant::fromValue(&history)},
                               {"recordingController", QVariant::fromValue(&recorder)}});
  engine->load(QUrl(QStringLiteral("qrc:/MultiHistoryWindowFixture.qml")));
  if (!check(!engine->rootObjects().isEmpty(), "Production history window loads")) return 3;
  auto *window = qobject_cast<QQuickWindow *>(engine->rootObjects().first());
  auto *plot = window ? item(window, QStringLiteral("historyPlot")) : nullptr;
  auto *pointer = window ? item(window, QStringLiteral("historyPlotPointer")) : nullptr;
  auto *choice = window ? item(window, QStringLiteral("historySeries")) : nullptr;
  if (!check(window && plot && pointer && choice, "Native controls expose real adapters")) return 3;
  check(checks::waitHistory([&] { return window->isExposed() && pointer->width() > 100; }),
        "Production graph has usable native geometry");
  window->requestActivate();
  check(checks::waitHistory([&] { return QGuiApplication::focusWindow() == window; }),
        "Native window has keyboard focus");
  const auto source = history.sourceKey();
  for (quint32 field = 2; field <= 4; ++field) {
    const auto previous = history.traces().size();
    check(choose(window, choice, fixture.index(history, field)),
          "Keyboard chooses another recorded Field without replacing basket");
    check(history.traces().size() == previous,
          "Picker navigation alone does not query or replace active traces");
    check(click(window, item(window, QStringLiteral("historyAddSeries"))) &&
              checks::waitHistory([&] { return history.traces().size() == previous + 1 && !history.busy(); }),
          "Native Add uses real controller and SQLite for one additional curve");
  }
  check(history.error().isEmpty() && history.traces().size() == 4 && history.sourceKey() == source,
        "Four real traces share one recorded domain and stable source identity");
  check(history.viewport(1, 8) && idle(history), "Common time window is committed");
  check(checks::waitHistory([&] { return plot->property("viewportMaximum").toDouble() == 8; }),
        "SQL controller window is applied to real renderer");
  const auto fullSpan = history.viewportMaximum() - history.viewportMinimum();
  pointer->forceActiveFocus();
  QTest::keyClick(window, Qt::Key_Plus);
  check(checks::waitHistory([&] {
    return !history.busy() && history.viewportMaximum() - history.viewportMinimum() < fullSpan;
  }), "Native keyboard zoom requests a bounded real SQL window");
  const auto zoomMin = history.viewportMinimum(), zoomMax = history.viewportMaximum();
  const auto secondKey = fixture.key(history, fixture.index(history, 2));
  check(click(window, item(window, QStringLiteral("historyTraceVisible_1"))) && idle(history),
        "Native legend hides the second curve");
  check(!fixture.trace(history, secondKey).value("visible").toBool(),
        "Visibility is stored authoritatively in controller");
  check(click(window, item(window, QStringLiteral("historyTraceFocus_1"))) && idle(history),
        "Native legend focuses a hidden trace");
  check(history.selectedIndex() == fixture.index(history, 2) &&
            !fixture.trace(history, secondKey).value("visible").toBool() &&
            history.viewportMinimum() == zoomMin && history.viewportMaximum() == zoomMax &&
            history.sourceKey() == source,
        "Focus neither unhides the trace nor resets source or zoom");
  check(click(window, item(window, QStringLiteral("historyTraceVisible_1"))) && idle(history),
        "Native legend explicitly restores curve visibility");
  check(history.viewport(1, 8) && idle(history), "Cursor inspection uses common recorded time");
  check(checks::waitHistory([&] { return plot->property("viewportMinimum").toDouble() == 1; }),
        "Real chart has committed cursor range");
  check(moveCursor(window, pointer, history, 4), "Native pointer drives exact asynchronous cursor lookup");
  auto samples = history.cursorResult().value("samples").toList();
  bool u64 = false, s64 = false;
  for (const auto &entry : samples) {
    const auto row = entry.toMap();
    u64 |= row.value("text").toString().contains(QStringLiteral("18446744073709551615"));
    s64 |= row.value("text").toString().contains(QStringLiteral("-9223372036854775808"));
  }
  check(samples.size() == 4 && u64 && s64,
        "Visible SQL cursor rows keep exact U64/S64 strings outside JavaScript Number");
  check(checks::waitHistory([&] {
    auto *rows = item(window, QStringLiteral("historyPlotCursorSamples"));
    return rows && rows->isVisible();
  }), "Real QML shows bounded multi-series cursor rows");
  check(checks::waitHistory([&] {
    auto *scroll = item(window, QStringLiteral("historyCursorVerticalScroll"));
    return scroll && scroll->isVisible();
  }), "Overflowing exact cursor rows have a discoverable scrollbar at rest");
  check(window->grabWindow().save(prefix + QStringLiteral("-cursor.png")),
        "Exact multi-series cursor is captured from the real window");
  auto *reader = history.findChild<RecordingHistory *>();
  int queries = 0;
  if (reader) QObject::connect(reader, &RecordingHistory::changed, &app, [&] {
    if (reader->busy()) ++queries;
  });
  // With Follow off, a stationary pointer must not create another read cycle
  // just because a cursor response published ordinary controller state.
  const auto stableToken = history.cursorResult().value("token").toString();
  QTest::qWait(180);
  check(reader && queries == 0 && history.cursorResult().value("token").toString() == stableToken,
        "Stationary cursor has no query/publication feedback loop");
  check(moveCursor(window, pointer, history, 5), "Native pointer can inspect a status gap");
  bool gap = false;
  for (const auto &entry : history.cursorResult().value("samples").toList())
    gap |= entry.toMap().value("key") == secondKey &&
           entry.toMap().value("state") == QStringLiteral("gap");
  check(gap, "SQL gap status remains distinct from a numeric sample");
  for (int i = 0; i < 4; ++i)
    check(click(window, item(window, QStringLiteral("historyTraceVisible_%1").arg(i))) && idle(history),
          "Native legend permits hiding every trace");
  check(checks::waitHistory([&] { return !plot->property("canInspect").toBool(); }),
        "All-hidden chart has an explicit non-inspectable state");
  check(history.traces().size() == 4, "All-hidden keeps the basket available for recovery");
  for (int i = 0; i < 2; ++i)
    check(click(window, item(window, QStringLiteral("historyTraceVisible_%1").arg(i))) && idle(history),
          "Hidden chart recovers through ordinary native legend controls");
  const auto firstKey = fixture.key(history, fixture.index(history, 1));
  const auto initialSettings = history.capture();
  check(click(window, item(window, QStringLiteral("historyTraceSettings_0"))),
        "Native color swatch opens curve settings");
  auto *multiplier = item(window, QStringLiteral("historyTraceMultiplier"));
  auto *offset = item(window, QStringLiteral("historyTraceOffset"));
  auto *apply = item(window, QStringLiteral("historyTraceSettingsApply"));
  check(multiplier && offset && apply && checks::waitHistory([&] { return multiplier->isVisible(); }),
        "Curve settings expose multiplier, offset and explicit Apply");
  check(apply && apply->property("accented").toBool(),
        "Curve settings have a visibly primary Apply action");
  if (multiplier && offset && apply) {
    multiplier->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(window, Qt::Key_Plus);
    check(!apply->isEnabled() && history.capture() == initialSettings,
          "Incomplete coefficient is refused without changing the plotted data");
    check(click(window, item(window, QStringLiteral("historyTraceSettingsCancel"))),
          "Cancel abandons local curve settings");
    check(history.capture() == initialSettings, "Cancelled settings preserve saved state");
    check(click(window, item(window, QStringLiteral("historyTraceSettings_0"))),
          "Settings can be reopened through normal legend interaction");
    multiplier->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(window, Qt::Key_2);
    offset->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(window, Qt::Key_Minus);
    QTest::keyClick(window, Qt::Key_5);
    check(click(window, item(window, QStringLiteral("historyTraceColorPreset_2"))) &&
              history.capture() == initialSettings,
          "Color and coefficients remain local until explicit Apply");
    window->resize(320, 680);
    window->contentItem()->ensurePolished();
    check(checks::waitHistory([&] {
      const auto center = apply->mapToScene(QPointF(apply->width()/2, apply->height()/2));
      return window->width() == 320 && plot->width() <= 320 && apply->isVisible() &&
             apply->width() > 0 && QRectF(0, 0, 320, window->height()).contains(center);
    }) &&
              window->grabWindow().save(prefix + QStringLiteral("-settings.png")),
          "Real settings dialog remains usable in a narrow panel");
    check(click(window, apply) && idle(history), "Native Apply commits curve settings atomically");
    const auto configured = fixture.trace(history, firstKey);
    check(configured.value("multiplier").toDouble() == 2 && configured.value("offset").toDouble() == -5 &&
              configured.value("color") == QStringLiteral("#56c8a0"),
          "Actual keyboard and swatch input reach the history controller");
    check(configured.value("points").toList().first().toMap().value("y").toDouble() == 17,
          "Native curve projects stored eleven through 2*x-5 without replacing raw data");
  }
  const auto pool = window->findChildren<QLineSeries *>();
  for (int cycle = 0; cycle < 6; ++cycle) {
    check(history.setSeriesVisible(firstKey, false) && idle(history) &&
              history.setSeriesVisible(firstKey, true) && idle(history),
          "Repeated curve visibility survives ordinary asynchronous SQL cycles");
  }
  check(window->findChildren<QLineSeries *>() == pool && pool.size() == 17,
        "Renderer has one fixed bounded line pool with no visibility allocation churn");
  int frames = 0;
  QObject::connect(window, &QQuickWindow::frameSwapped, &app, [&] { ++frames; });
  for (const int width : {480, 320}) {
    window->resize(width, 680);
    window->contentItem()->ensurePolished();
    const int before = frames;
    window->requestUpdate();
    check(checks::waitHistory([&] {
      window->requestUpdate();
      return frames > before + 1 && pointer->width() > 100;
    }),
          "Compact native multi-series chart remains usable");
    QImage rendered;
    // Qt Graphs builds its curve shapes asynchronously. A presented grid or
    // populated QLineSeries is not evidence that both curve shapes are ready.
    // Wait for actual pixels at known sample coordinates, with a hard deadline.
    check(checks::waitHistory([&] {
      window->requestUpdate();
      rendered = window->grabWindow();
      int visibleLines = 0, drawnLines = 0;
      for (auto *line : window->findChildren<QLineSeries *>()) {
        if (!line->objectName().startsWith(QStringLiteral("historyPlotTraceLine_")) ||
            !line->isVisible()) continue;
        ++visibleLines;
        if (curvePixel(window, plot, line, rendered)) ++drawnLines;
      }
      return visibleLines == 2 && drawnLines == 2;
    }),
          "Both restored curves are actually rendered at their sample/axis coordinates");
    check(rendered.save(prefix + QStringLiteral("-%1.png").arg(width)),
          "Actual compact production chart screenshot is saved");
  }
  auto *remove = item(window, QStringLiteral("historyTraceRemove_0"));
  if (remove) remove->forceActiveFocus(Qt::TabFocusReason); // reveal a clipped legend entry
  QCoreApplication::processEvents();
  check(click(window, remove) && checks::waitHistory([&] {
    return history.traces().size() == 3 && !history.busy();
  }),
        "Native legend removes one member without replacing remaining curves");
  check(history.traces().size() == 3 && history.sourceKey() == source,
        "Removal preserves the recorded domain and remaining basket");
  const auto saved = history.capture();
  window->close();
  engine.reset();
  QCoreApplication::processEvents();
  check(history.capture() == saved, "Closing presentation leaves owned history state intact");
  HistoryView reopened(&project);
  check(reopened.restore(saved) && idle(reopened) && reopened.capture() == saved,
        "Saved multi-series state restores from real SQL after window closes");
  check(warnings.count() == 0, "Native journey has zero QML or SQL lifecycle warnings");
  QFile receipt(prefix + QStringLiteral(".json"));
  const bool opened = receipt.open(QIODevice::WriteOnly);
  check(opened, "Native receipt can be saved");
  if (opened) {
    const QJsonObject json{{"checks", checkCount}, {"failures", failures},
                           {"qtWarnings", int(warnings.count())},
                           {"sqlBacked", true}, {"native", true},
                           {"qtVersion", QString::fromLatin1(qVersion())}};
    const auto bytes = QJsonDocument(json).toJson(QJsonDocument::Indented);
    if (receipt.write(bytes) != bytes.size()) ++failures;
  }
  std::printf("History multi native: %d checks, %d failures, %u warnings\n", checkCount, failures, warnings.count());
  return failures ? 1 : 0;
}
