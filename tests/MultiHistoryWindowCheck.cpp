// The Trend's analysis in a native window (TR-2): a real recording read by
// RecordedTraces into the production Trend, everything the Plot has used on
// it - values added with + Value, numbers and lanes, the cursor and the
// reference, the end pin and Measure, copy and CSV, box zoom and Back, find,
// the curve dialog, points, the axis switch, × - and the saved Trend restored
// after the window closes. MIT.
#include "MultiHistoryFixture.hpp"
#include "NativeWarnings.hpp"
#include "RecordedTraces.hpp"
#include "WatchRecording.hpp"
#include <Telemetry/UX/QmlTypes.hpp>
#include <Telemetry/UX/WatchTraces.hpp>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest/QTest>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>

using namespace telemetry_client;
namespace {
int checkCount = 0, failures = 0;
bool check(bool value, const char* description)
{
    ++checkCount;
    if (!value) {
        ++failures;
        std::fprintf(stderr, "Multi-history check %d: %s\n", checkCount, description);
    }
    return value;
}
// A shown item by its objectName, through the scene as the pointer finds it.
QQuickItem* item(QQuickWindow* window, const QString& name, QQuickItem* from = nullptr)
{
    const std::function<QQuickItem*(QQuickItem*)> find = [&](QQuickItem* node) -> QQuickItem* {
        if (!node->isVisible())
            return nullptr;
        if (node->objectName() == name)
            return node;
        for (auto* child : node->childItems())
            if (auto* found = find(child))
                return found;
        return nullptr;
    };
    return window ? find(from ? from : window->contentItem()) : nullptr;
}
// A part of the chip of path: its value, its ×, its settings.
QQuickItem* chipPart(QQuickWindow* window, const QString& path, const QString& part)
{
    QQuickItem* found = nullptr;
    const std::function<void(QQuickItem*)> walk = [&](QQuickItem* node) {
        if (found || !node->isVisible())
            return;
        if (node->objectName() == QStringLiteral("plotChip")) {
            auto* name = item(window, QStringLiteral("plotChipName"), node);
            if (name && name->property("path").toString() == path)
                found = item(window, part, node);
            return;
        }
        for (auto* child : node->childItems())
            walk(child);
    };
    walk(window->contentItem());
    return found;
}
bool click(QQuickWindow* window, QQuickItem* control)
{
    if (!control || !control->isVisible() || !control->isEnabled() || control->width() <= 0 || control->height() <= 0)
        return false;
    // A menu is a window of its own (TelemetryDark's Popup.Window).
    if (control->window())
        window = control->window();
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      control->mapToScene(QPointF(control->width() / 2, control->height() / 2)).toPoint());
    return true;
}
} // namespace

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    telemetry::ux::registerQmlTypes();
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
    if (!check(folder.isValid() && project.create(folder.path() + "/project/project.tproj") && fixture.create(project, QStringLiteral("native-multi")),
               "Real independent SQLite fixture is committed"))
        return 2;
    RecordedTraces history(&project);
    WatchRecording recorder(&project, nullptr, nullptr);
    const auto settled = [&] { return checks::waitHistory([&] { return !history.busy() && !history.loading(); }) && history.error().isEmpty(); };
    if (!check(history.open(fixture.database, fixture.context.runId) && settled(), "The recording's runs are read"))
        return 2;
    int first = -1;
    for (int i = 0; i < history.runs().size(); ++i) {
        const auto row = history.runs()[i].toMap();
        if (row.value("runId").toString() == fixture.context.runId && row.value("session").toLongLong() == 1)
            first = i;
    }
    check(history.selectRun(first), "Session 1 is chosen");
    auto engine = std::make_unique<QQmlApplicationEngine>();
    engine->addImportPath(QStringLiteral("qrc:/"));
    engine->setInitialProperties({{"historyController", QVariant::fromValue(&history)},
                                  {"recordingController", QVariant::fromValue(&recorder)}});
    engine->load(QUrl(QStringLiteral("qrc:/MultiHistoryWindowFixture.qml")));
    if (!check(!engine->rootObjects().isEmpty(), "Production Trend window loads"))
        return 3;
    auto* window = qobject_cast<QQuickWindow*>(engine->rootObjects().first());
    auto* plot = window ? window->findChild<QObject*>(QStringLiteral("trendPlot")) : nullptr;
    auto* view = window ? window->findChild<QQuickItem*>(QStringLiteral("plotView")) : nullptr;
    if (!check(window && plot && view && QTest::qWaitForWindowExposed(window), "The Trend is a TracePlot in a real window"))
        return 3;
    window->requestActivate();
    check(checks::waitHistory([&] { return QGuiApplication::focusWindow() == window; }), "Native window has keyboard focus");

    // + Value, four times: two numbers and two states.
    const QStringList chosen{QStringLiteral("measure/Signal 01"), QStringLiteral("measure/Signal 02"), QStringLiteral("measure/Ready"),
                             QStringLiteral("measure/Mode")};
    for (const auto& path : chosen) {
        check(click(window, item(window, QStringLiteral("trendAddValue"))) &&
                  checks::waitHistory([&] { return item(window, QStringLiteral("trendValueFilter")) != nullptr; }),
              "+ Value opens the run's values");
        auto* filter = item(window, QStringLiteral("trendValueFilter"));
        if (filter)
            filter->setProperty("text", path.section(QLatin1Char('/'), 1));
        auto* list = item(window, QStringLiteral("trendValues"));
        const bool listed = list && checks::waitHistory([&] { return list->property("count").toInt() == 1; });
        // The list is a window of its own (TelemetryDark's Popup.Window): the
        // first time it opens, its count is 1 before the row's delegate is
        // made - the window is not drawn yet - and a click then hits nothing;
        // in the full suite only. The tick waits for the row and its window,
        // and goes again if it did not land.
        bool plotted = false;
        for (int attempt = 0; listed && !plotted && attempt < 3; ++attempt) {
            QQuickItem* value = nullptr;
            checks::waitHistory([&] {
                // A ListView makes its delegates when it is polished, with a
                // frame: lay it out now, and ask for the frame.
                QMetaObject::invokeMethod(list, "forceLayout");
                window->requestUpdate();
                value = item(window, QStringLiteral("trendValue_0"));
                return value && value->width() > 0 && value->height() > 0;
            }, 5000);
            if (value && value->window() && value->window() != window)
                QTest::qWaitForWindowExposed(value->window(), 3000);
            plotted = click(window, value) && checks::waitHistory([&] { return history.watchTraces().isPlotted(path); }, 2000);
        }
        if (!plotted) {
            QStringList children;
            if (list)
                if (auto* content = list->property("contentItem").value<QQuickItem*>())
                    for (auto* child : content->childItems())
                        children << child->objectName() + (child->isVisible() ? QString() : QStringLiteral("(hidden)"));
            std::fprintf(stderr, "+ Value %s: listed=%d row=%d exposed=%d list=%.0fx%.0f content=%.0f count=%d children=[%s]\n",
                         qPrintable(path), int(listed), int(item(window, QStringLiteral("trendValue_0")) != nullptr),
                         int(window->isExposed()), list ? list->width() : -1.0, list ? list->height() : -1.0,
                         list ? list->property("contentHeight").toDouble() : -1.0,
                         list ? list->property("count").toInt() : -1, qPrintable(children.join(QLatin1Char(','))));
        }
        check(listed && plotted, "A tick in + Value plots the value");
        QTest::keyClick(window, Qt::Key_Escape);
        checks::waitHistory([&] { return item(window, QStringLiteral("trendValueFilter")) == nullptr; });
    }
    check(settled() && history.watchTraces().plotted() == chosen, "Four values plotted, in the order chosen");
    QMetaObject::invokeMethod(view, "choosePreset", Q_ARG(int, 0));
    check(checks::waitHistory([&] { return view->property("showAll").toBool(); }), "All: the whole run in view");
    check(checks::waitHistory([&] {
              return view->property("drawnCurves").toInt() == 4 &&
                     view->property("laneLabels").toStringList() == (QStringList{QStringLiteral("Ready"), QStringLiteral("Mode")});
          }),
          "Two numbers on the value axis, the bool and the enum in lanes of their own");
    check(checks::waitHistory([&] { return view->property("laneStates").toStringList().contains(QStringLiteral("Running")); }),
          "The enum's lane names its states");

    // The cursor, the reference and the end: All runs from 1 s to 8 s.
    const auto at = [&](double second) {
        const auto area = view->property("plotArea").toRectF();
        return view->mapToScene(QPointF(area.left() + (second - 1) / 7 * area.width(), area.top() + area.height() * 0.3)).toPoint();
    };
    QTest::mouseMove(window, at(2));
    check(checks::waitHistory([&] { return view->property("cursorShown").toBool(); }), "The pointer shows the cursor");
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, at(2));
    check(checks::waitHistory([&] { return view->property("referenceShown").toBool(); }), "A click pins the reference");
    QTest::mouseMove(window, at(5));
    QTest::mouseClick(window, Qt::LeftButton, Qt::ShiftModifier, at(5));
    check(checks::waitHistory([&] { return view->property("endShown").toBool(); }), "Shift and a click pin the end");
    check(checks::waitHistory([&] {
              auto* delta = chipPart(window, QStringLiteral("measure/Signal 01"), QStringLiteral("plotChipDelta"));
              return delta && delta->property("text").toString() == QStringLiteral("Δ +3");
          }),
          "The chip gives the difference from the reference");
    view->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_M);
    check(checks::waitHistory([&] { return item(window, QStringLiteral("plotMeasure")) != nullptr; }), "M shows the Measure table");
    auto* range = item(window, QStringLiteral("plotMeasureRange"));
    check(range && checks::waitHistory([&] { return range->property("text").toString().startsWith(QStringLiteral("Reference to end")); }),
          "Measure measures from the reference to the end");
    QVariantMap stats;
    QMetaObject::invokeMethod(view, "statistics", Q_RETURN_ARG(QVariantMap, stats), Q_ARG(QString, QStringLiteral("measure/Signal 01")));
    check(stats.value("count").toInt() == 4 && stats.value("min").toDouble() == 12 && stats.value("max").toDouble() == 15 &&
              stats.value("mean").toDouble() == 13.5,
          "Its statistics come from the readings as recorded");
    QMetaObject::invokeMethod(view, "statistics", Q_RETURN_ARG(QVariantMap, stats), Q_ARG(QString, QStringLiteral("measure/Signal 02")));
    check(stats.value("count").toInt() == 2 && stats.value("failed").toInt() == 1, "A failed read counts as failed, not as a number");
    check(window->grabWindow().save(prefix + QStringLiteral("-measure.png")), "Measure screenshot saved");

    // Copy and save the range.
    view->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
    const auto copied = QGuiApplication::clipboard()->text().split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    check(copied.size() == 5 && copied.first() == QStringLiteral("Time of day\tSeconds from start\tmeasure/Signal 01\tmeasure/Signal 02\t"
                                                                 "measure/Ready\tmeasure/Mode"),
          "Copy values: the range's readings, a row per time, with tabs");
    check(copied.size() == 5 && copied[1].endsWith(QStringLiteral("\tfalse\tFault")) && copied[2].contains(QStringLiteral("\t23\t")),
          "States in words, numbers as read");
    const auto csv = QDir(folder.path()).filePath(QStringLiteral("trend.csv"));
    QVariant saved;
    QMetaObject::invokeMethod(plot, "saveValuesTo", Q_RETURN_ARG(QVariant, saved), Q_ARG(QVariant, QUrl::fromLocalFile(csv)));
    QFile written(csv);
    check(saved.toBool() && written.open(QIODevice::ReadOnly) &&
              written.readAll().startsWith("Time of day,Seconds from start,measure/Signal 01,measure/Signal 02"),
          "Save values as CSV writes the range");
    QTest::keyClick(window, Qt::Key_M);
    QTest::keyClick(window, Qt::Key_Escape);
    QTest::keyClick(window, Qt::Key_Escape);
    check(checks::waitHistory([&] { return !view->property("endShown").toBool() && !view->property("referenceShown").toBool(); }),
          "Esc takes the end, then the reference away");

    // Box zoom and Back: a gesture of its own, past the 600 ms that join
    // quick moves of the view into one step back.
    QTest::qWait(700);
    QTest::mousePress(window, Qt::LeftButton, Qt::ControlModifier, at(3));
    QTest::mouseMove(window, at(3.5));
    QTest::mouseMove(window, at(4.2));
    QTest::qWait(100);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::ControlModifier, at(4.2));
    QTest::qWait(100);
    check(checks::waitHistory([&] {
              return !view->property("showAll").toBool() && view->property("spanSeconds").toDouble() < 1.5 && view->property("valueAuto").toBool() &&
                     view->property("canGoBack").toBool();
          }),
          "Ctrl and a level drag zoom the time to the box, the values left fitted");
    view->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_Backspace);
    check(checks::waitHistory([&] { return view->property("showAll").toBool(); }), "Back returns to the whole run");
    // Find: the next change of a lane.
    QTest::mouseMove(window, at(2.5));
    checks::waitHistory([&] { return view->property("cursorShown").toBool(); });
    QTest::keyClick(window, Qt::Key_Right, Qt::ControlModifier);
    check(checks::waitHistory([&] {
              const double second = (view->property("cursorUtcMs").toDouble() - double(fixture.context.startedUtcMs)) / 1000;
              return std::abs(second - 3) < 0.01;
          }),
          "Ctrl+Right puts the cursor on the next change of a lane");
    QTest::mouseMove(window, QPoint(2, 2));

    // The curve dialog: colour, k and b, for display only.
    check(click(window, chipPart(window, QStringLiteral("measure/Signal 01"), QStringLiteral("plotChipSettings"))) &&
              checks::waitHistory([&] { return item(window, QStringLiteral("plotCurveMultiplier")) != nullptr; }),
          "The chip's colour mark opens the curve dialog");
    auto* multiplier = item(window, QStringLiteral("plotCurveMultiplier"));
    auto* offset = item(window, QStringLiteral("plotCurveOffset"));
    if (multiplier && offset) {
        multiplier->setProperty("text", QStringLiteral("2"));
        offset->setProperty("text", QStringLiteral("-5"));
    }
    check(click(window, item(window, QStringLiteral("plotCurveApply"))) &&
              checks::waitHistory([&] { return history.watchTraces().multiplier(QStringLiteral("measure/Signal 01")) == 2; }),
          "Apply draws the curve as 2 x reading - 5");
    check(history.watchTraces().offset(QStringLiteral("measure/Signal 01")) == -5 &&
              history.watchTraces().readings(QStringLiteral("measure/Signal 01"))->front().value == 11,
          "The readings stay as recorded");
    // Points.
    history.watchTraces().setShowPoints(true);
    check(checks::waitHistory([&] { return view->property("drawnDots").toInt() > 0; }), "Measurement points are drawn on the readings");
    // The axis switch.
    auto* axisMenu = window->findChild<QObject*>(QStringLiteral("plotAxisMenu"));
    check(click(window, item(window, QStringLiteral("plotTimeTitle"))) && axisMenu &&
              checks::waitHistory([&] { return axisMenu->property("opened").toBool(); }) &&
              click(window, window->findChild<QQuickItem*>(QStringLiteral("plotAxisTimeOfDay"))) &&
              checks::waitHistory([&] { return !history.fromStart(); }),
          "The axis switches to the time of day, and the Trend keeps it");
    check(window->grabWindow().save(prefix + QStringLiteral("-analysis.png")), "Analysis screenshot saved");
    // ×: off the Trend, the recording unchanged.
    check(click(window, chipPart(window, QStringLiteral("measure/Signal 02"), QStringLiteral("plotChipRemove"))) &&
              checks::waitHistory([&] { return history.watchTraces().plotted().size() == 3; }),
          "× takes a curve off the Trend");

    const auto savedState = history.capture();
    window->close();
    engine.reset();
    QCoreApplication::processEvents();
    check(history.capture() == savedState, "Closing the window leaves the Trend's state intact");
    RecordedTraces reopened(&project);
    // The restore is asynchronous and its parts land in turn: waited for as
    // a whole, not compared once the curves are back (it failed 1 run in 6).
    check(reopened.restore(savedState) &&
              checks::waitHistory([&] {
                  return !reopened.busy() && !reopened.loading() && reopened.watchTraces().plotted().size() == 3 &&
                         reopened.capture() == savedState &&
                         reopened.watchTraces().multiplier(QStringLiteral("measure/Signal 01")) == 2 && !reopened.fromStart();
              }),
          "The saved Trend restores from the recording after the window closes");
    check(warnings.count() == 0, "No Qt, QML or SQL warning");
    QFile receipt(prefix + QStringLiteral(".json"));
    const bool opened = receipt.open(QIODevice::WriteOnly);
    check(opened, "Native receipt can be saved");
    if (opened) {
        const QJsonObject json{{"checks", checkCount}, {"failures", failures}, {"qtWarnings", int(warnings.count())},
                               {"sqlBacked", true}, {"native", true}, {"qtVersion", QString::fromLatin1(qVersion())}};
        receipt.write(QJsonDocument(json).toJson(QJsonDocument::Indented));
    }
    std::printf("History multi native: %d checks, %d failures, %u warnings\n", checkCount, failures, warnings.count());
    return failures ? 1 : 0;
}
