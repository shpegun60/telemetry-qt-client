// The Trend's composition in a native window (TR-2): the production
// HistoryContent and TracePlot over a real recording read by RecordedTraces -
// the header row and its run picker, + Value, the Trend's words, its empty
// states, a run switched, and the share of the dock the graph gets. MIT.
#include "FullListsFixture.hpp"
#include "MultiHistoryFixture.hpp"
#include "NativeWarnings.hpp"
#include "recording/ProjectTraces.hpp"
#include <Telemetry/UX/QmlTypes.hpp>
#include <Telemetry/UX/WatchTraces.hpp>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QFont>
#include <QGuiApplication>
#include <QClipboard>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQmlIncubationController>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QThread>
#include <QWheelEvent>
#include <QtQml/private/qqmlengine_p.h>
#include <QtTest/QTest>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>

using namespace telemetry_client;
namespace {
bool await(const std::function<bool()>& p, int timeout = 10000)
{
    QElapsedTimer e;
    e.start();
    while (!p() && e.elapsed() < timeout) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(2);
    }
    return p();
}
// A shown item by its objectName, through the scene as the pointer finds it.
QQuickItem* item(QQuickWindow* window, const QString& name)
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
    return window ? find(window->contentItem()) : nullptr;
}
// A frame begun after the change: what just appeared has been placed by its layout.
void settle(QQuickWindow* w)
{
    QSignalSpy polished(w, &QQuickWindow::afterAnimating);
    w->update();
    polished.wait(1000);
}
bool click(QQuickWindow* w, QQuickItem* target, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
    settle(w);
    if (!target || !target->isVisible() || !target->isEnabled() || target->width() <= 0 || target->height() <= 0)
        return false;
    QTest::mouseClick(w, Qt::LeftButton, modifiers, target->mapToScene(QPointF(target->width() / 2, target->height() / 2)).toPoint());
    return true;
}
double centreY(QQuickItem* target)
{
    return target ? target->mapToScene(QPointF(0, target->height() / 2)).y() : -1;
}
// A chip's value by its curve's path.
QString chipValue(QQuickWindow* window, const QString& path)
{
    QString shown;
    const std::function<void(QQuickItem*)> walk = [&](QQuickItem* node) {
        if (node->objectName() == QStringLiteral("plotChip") && node->isVisible()) {
            QString name, value;
            for (auto* child : node->findChildren<QQuickItem*>()) {
                if (child->objectName() == QStringLiteral("plotChipName"))
                    name = child->property("path").toString();
                if (child->objectName() == QStringLiteral("plotChipValue"))
                    value = child->property("text").toString();
            }
            if (name == path)
                shown = value;
        }
        for (auto* child : node->childItems())
            walk(child);
    };
    walk(window->contentItem());
    return shown;
}
} // namespace

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    // As the program does: the plot's own types are the library's C++ types.
    telemetry::ux::registerQmlTypes();
    QFont f = app.font();
    f.setPointSizeF(10);
    app.setFont(f);
    telemetry_client::checks::NativeWarnings warnings;
    QQuickStyle::setStyle(QStringLiteral("TelemetryDark"));
    QQuickStyle::setFallbackStyle(QStringLiteral("Basic"));
    QJsonArray results;
    int failures = 0;
    auto check = [&](bool p, const char* s) {
        printf("%s %s\n", p ? "PASS" : "FAIL", s);
        fflush(stdout);
        results.append(QJsonObject{{"passed", p}, {"name", QString::fromUtf8(s)}});
        if (!p)
            ++failures;
        return p;
    };
    const QString prefix = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("composite");

    QTemporaryDir folder;
    ProjectState project;
    checks::MultiHistoryFixture fixture;
    if (!check(folder.isValid() && project.create(folder.path() + QStringLiteral("/project/project.tproj")) &&
                   fixture.create(project, QStringLiteral("content")),
               "A real recording of two runs is committed"))
        return 2;
    telemetry::recording::HistoryReader reader;
    ProjectTraces history(&project, &reader);
    // The recording's file moved away while nothing has it open, or back.
    const auto moves = [&](bool away) {
        const auto here = history.databasePath(), there = here + QStringLiteral(".away");
        int moved = -1;
        reader.release(project.rootPath(), [&] { moved = away ? QFile::rename(here, there) : QFile::rename(there, here); });
        const bool good = await([&] { return moved >= 0; }) && moved == 1;
        QTest::qWait(20); // and read again from now on
        return good;
    };
    check(history.open(fixture.database, fixture.context.runId) &&
              await([&] { return !history.busy() && history.runIndex() >= 0; }),
          "RecordedTraces opens the recording at the run asked for");
    int first = -1;
    for (int i = 0; i < history.runs().size(); ++i) {
        const auto row = history.runs()[i].toMap();
        if (row.value("runId").toString() == fixture.context.runId && row.value("session").toLongLong() == 1)
            first = i;
    }
    check(history.selectRun(first), "Session 1 of the run is chosen");

    auto ownedEngine = std::make_unique<QQmlApplicationEngine>();
    auto& engine = *ownedEngine;
    engine.addImportPath(QStringLiteral("qrc:/"));
    engine.setInitialProperties({{"historyController", QVariant::fromValue(&history)}});
    engine.load(QUrl(QStringLiteral("qrc:/HistoryContentFixture.qml")));
    if (!check(!engine.rootObjects().isEmpty(), "The Trend loads over the real adapter"))
        return 2;
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    auto* content = window ? window->findChild<QQuickItem*>(QStringLiteral("historyContent")) : nullptr;
    if (!check(window && content && QTest::qWaitForWindowExposed(window), "The fixture is a real exposed Quick window"))
        return 3;
    auto* plot = window->findChild<QObject*>(QStringLiteral("trendPlot"));
    auto* view = window->findChild<QQuickItem*>(QStringLiteral("plotView"));
    check(plot && view && history.view() == view, "The Trend is a TracePlot, and the adapter reads its view");

    // One header row: the run, + Value, then the Plot's own controls.
    auto* picker = item(window, QStringLiteral("trendRunPicker"));
    auto* addValue = item(window, QStringLiteral("trendAddValue"));
    auto* presets = item(window, QStringLiteral("plotPresets"));
    check(await([&] { return item(window, QStringLiteral("trendRunPicker")) && item(window, QStringLiteral("trendAddValue")) &&
                             item(window, QStringLiteral("plotPresets")); }) &&
              std::abs(centreY(picker) - centreY(presets)) < 4 && std::abs(centreY(addValue) - centreY(presets)) < 4 &&
              picker->mapToScene(QPointF()).x() < addValue->mapToScene(QPointF()).x() &&
              addValue->mapToScene(QPointF()).x() < presets->mapToScene(QPointF()).x(),
          "Run picker and + Value head the Plot's header row");
    check(picker && picker->property("text").toString() == history.run().value("label").toString() &&
              picker->width() >= 100 && picker->width() <= 262,
          "The run picker says the run in 120 to 260 px");
    check(!item(window, QStringLiteral("plotFollow")) && !item(window, QStringLiteral("plotBehind")),
          "A finished run offers no Follow");
    check(await([&] { return item(window, QStringLiteral("plotEmpty")) != nullptr; }) &&
              plot->property("emptyText").toString() == QStringLiteral("Choose + Value to plot a value recorded in this run."),
          "Nothing plotted: the Trend says how to plot");
    // The counts are in the tag's detail, exact, grouped in thousands.
    auto* counters = window->findChild<QObject*>(QStringLiteral("historyRecordingProgress"));
    const auto digits = counters ? counters->property("detail").toString().remove(QLocale().groupSeparator()) : QString();
    check(digits.contains(QStringLiteral("18446744073709551615")) && digits.contains(QStringLiteral("18446744073709551614")),
          "Accepted and committed counts keep their twenty digits");
    // While it records, the reads waiting for the next commit are on their
    // way, not lost: the tag says Recording. Once it has stopped, the same gap
    // is reads not saved.
    if (auto* fixture = window->findChild<QObject*>(QStringLiteral("recordingFixture")); fixture && counters) {
        const auto accepted = fixture->property("accepted"), committed = fixture->property("committed");
        fixture->setProperty("accepted", QStringLiteral("1005"));
        fixture->setProperty("committed", QStringLiteral("1000"));
        fixture->setProperty("busy", true);
        check(await([&] { return counters->property("text").toString() == QStringLiteral("Recording"); }),
              "Reads waiting for the next commit are not counted as lost while recording");
        fixture->setProperty("busy", false);
        check(await([&] { return counters->property("text").toString() == QStringLiteral("Reads not saved"); }),
              "After the recording, reads accepted but not saved are counted");
        fixture->setProperty("accepted", accepted);
        fixture->setProperty("committed", committed);
    } else {
        check(false, "The recording fixture and its tag are found");
    }

    // + Value: filter, tick, plotted.
    check(click(window, addValue) && await([&] { return item(window, QStringLiteral("trendValueFilter")) != nullptr; }),
          "+ Value opens the run's values");
    auto* filter = item(window, QStringLiteral("trendValueFilter"));
    if (filter) {
        filter->forceActiveFocus();
        for (const auto c : QStringLiteral("signal 01"))
            QTest::keyClick(window, c.toLatin1());
    }
    auto* list = item(window, QStringLiteral("trendValues"));
    check(filter && list && await([&] { return list->property("count").toInt() == 1; }), "The filter narrows the values");
    check(click(window, item(window, QStringLiteral("trendValue_0"))) &&
              await([&] { return history.watchTraces().isPlotted(QStringLiteral("measure/Signal 01")); }),
          "A tick plots the value");
    QTest::keyClick(window, Qt::Key_Escape);
    check(history.add(QStringLiteral("measure/Ready")).isEmpty() &&
              await([&] { return !history.loading() && view->property("laneLabels").toStringList() == QStringList{QStringLiteral("Ready")}; }),
          "A bool is drawn in a lane of its own");
    check(await([&] { return view->isVisible() && view->property("drawnCurves").toInt() == 2; }), "Both are drawn from the recording");
    check(await([&] { return chipValue(window, QStringLiteral("measure/Ready")) == QStringLiteral("false"); }),
          "A bool's chip says its state in words, never \"not read\"");
    std::printf("ready chip: %s, watched %d\n", qPrintable(chipValue(window, QStringLiteral("measure/Ready"))),
                int(history.watchTraces().watched(QStringLiteral("measure/Ready"))));
    auto* axis = item(window, QStringLiteral("plotTimeTitle"));
    check(axis && axis->property("text").toString().startsWith(QStringLiteral("From run start (s)")),
          "The axis counts from the run's start");
    check(await([&] { return chipValue(window, QStringLiteral("measure/Signal 01")) == QStringLiteral("16"); }),
          "The chip gives the reading at the right edge");
    // The cursor: from the run's start, then the time of day.
    const auto area = view->property("plotArea").toRectF();
    QTest::mouseMove(window, view->mapToScene(QPointF(area.left() + area.width() * 0.5, area.top() + area.height() * 0.3)).toPoint());
    auto* cursor = window->findChild<QQuickItem*>(QStringLiteral("plotCursorText"));
    check(cursor && await([&] { return cursor->property("text").toString().contains(QStringLiteral(" s · ")); }),
          "The cursor chip says the time from the run's start and the time of day");
    QTest::mouseMove(window, QPoint(2, 2));
    // Zoomed to where nothing was read: the Trend says so.
    QMetaObject::invokeMethod(view, "choosePreset", Q_ARG(int, 10));
    QMetaObject::invokeMethod(view, "zoom", Q_ARG(qreal, 0.01), Q_ARG(qreal, 0.85));
    check(await([&] { return item(window, QStringLiteral("plotMessage")) != nullptr; }) &&
              plot->property("message").toString() == QStringLiteral("No readings here. Press All to see the whole run."),
          "No readings in the view: press All");
    QMetaObject::invokeMethod(view, "choosePreset", Q_ARG(int, 0));
    check(await([&] { return item(window, QStringLiteral("plotMessage")) == nullptr; }), "All brings the run back");
    int frames = 0;
    QObject::connect(window, &QQuickWindow::frameSwapped, &app, [&] { ++frames; });
    window->requestUpdate();
    check(await([&] { return frames > 0; }), "A native frame is presented");
    check(window->grabWindow().save(prefix + QStringLiteral("-normal.png")), "Normal screenshot saved");

    // The run picker: every run, its file, another run chosen.
    check(click(window, picker) && await([&] { return item(window, QStringLiteral("trendRuns")) != nullptr; }),
          "The run picker opens the recording's runs");
    auto* runs = item(window, QStringLiteral("trendRuns"));
    auto* path = item(window, QStringLiteral("trendRunPath"));
    check(runs && await([&] { return runs->property("count").toInt() == 3; }) && path &&
              path->property("text").toString() == history.databasePath(),
          "Three runs and sessions, and the file's path at the foot");
    check(window->grabWindow().save(prefix + QStringLiteral("-runs.png")), "Run picker screenshot saved");
    check(click(window, item(window, QStringLiteral("trendCopyPath"))) &&
              await([&] { return QGuiApplication::clipboard()->text() == history.databasePath(); }),
          "Copy path puts the file's path on the clipboard");
    check(click(window, picker) && await([&] { return item(window, QStringLiteral("trendRun_0")) != nullptr; }) &&
              click(window, item(window, QStringLiteral("trendRun_0"))) &&
              await([&] { return history.runIndex() == 0 && !history.loading(); }),
          "Another run is chosen from its row");
    check(history.watchTraces().plotted() == QStringList{QStringLiteral("measure/Signal 01")} &&
              await([&] { return history.watchTraces().count(QStringLiteral("measure/Signal 01")) == 1; }),
          "The value it recorded stays plotted; the one it did not leaves");
    check(await([&] { return picker->property("text").toString() == history.run().value("label").toString(); }),
          "The picker says the new run");
    // All runs (TR-4): above the runs in the picker; every run on the time of
    // day, the picker saying so, + Value without From another run.
    check(click(window, picker) && await([&] { return item(window, QStringLiteral("trendAllRuns")) != nullptr; }),
          "The run picker offers All runs above the runs");
    check(window->grabWindow().save(prefix + QStringLiteral("-all-runs-entry.png")), "All runs entry screenshot saved");
    check(click(window, item(window, QStringLiteral("trendAllRuns"))) &&
              await([&] { return history.allRuns() && !history.loading() && !history.busy(); }) &&
              await([&] { return picker->property("text").toString() == QStringLiteral("All runs"); }),
          "All runs is chosen and the picker says so");
    check(await([&] { return view->property("drawnCurves").toInt() == 1 && view->property("drawnGaps").toInt() == 1; }) &&
              !view->property("fromStart").toBool(),
          "Every run drawn on the time of day, the time between them a band");
    check(item(window, QStringLiteral("plotWaiting")) == nullptr, "And nothing says that there are no readings");
    check(window->grabWindow().save(prefix + QStringLiteral("-all-runs.png")), "All runs screenshot saved");
    check(click(window, addValue) && await([&] { return item(window, QStringLiteral("trendValues")) != nullptr; }) &&
              item(window, QStringLiteral("trendFromAnotherRun")) == nullptr,
          "+ Value offers no From another run while every run is shown");
    QTest::keyClick(window, Qt::Key_Escape);
    check(await([&] { return item(window, QStringLiteral("trendValues")) == nullptr; }), "+ Value closes");
    // The label, the highlighted index and the drawn run are one run, also across a re-read.
    {
        int runsSignals = 0;
        const auto link = QObject::connect(&history, &RecordedTraces::runsChanged, [&] { ++runsSignals; });
        // The index at once, the signal from a turn of the event loop of its own.
        check(history.selectRun(first) && history.runIndex() == first && await([&] { return runsSignals > 0; }),
              "Choosing a run announces the run and its index");
        const auto drawn = history.runs()[first].toMap().value("runId").toString();
        history.refresh();
        await([&] { return !history.busy() && !history.loading(); });
        check(history.runIndex() == first && history.run().value("runId").toString() == drawn &&
                  history.runs()[history.runIndex()].toMap().value("runId").toString() == drawn &&
                  picker->property("text").toString() == history.runs()[first].toMap().value("label").toString(),
              "After the catalogue is read again the picker, its highlighted row and the drawn run name the chosen run");
        QObject::disconnect(link);
    }
    history.selectRun(first);
    history.add(QStringLiteral("measure/Ready"));
    await([&] { return !history.loading(); });

    // The same with the keys alone: From another run..., the runs, one's values
    // and back; and a second click on either button closes what the first opened.
    {
        const auto focused = [&](const char* name) {
            auto* target = item(window, QString::fromLatin1(name));
            return target && target->hasActiveFocus();
        };
        const auto press = [&](Qt::Key code, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
            QTest::keyClick(window, code, modifiers);
            settle(window);
        };
        const auto tabTo = [&](const char* name) {
            for (int i = 0; i < 12 && !focused(name); ++i)
                press(Qt::Key_Tab);
            return focused(name);
        };
        const auto currentRun = [&] {
            auto* row = item(window, QStringLiteral("trendOtherRuns"));
            auto* at = row ? row->property("currentItem").value<QQuickItem*>() : nullptr;
            return at && at->property("highlighted").toBool() ? at->objectName() : QStringLiteral("(none)");
        };
        window->requestActivate();
        addValue->forceActiveFocus(Qt::TabFocusReason);
        press(Qt::Key_Space);
        check(await([&] { return focused("trendValueFilter"); }, 3000), "Space on + Value opens the values, the filter has the keyboard");
        press(Qt::Key_Tab);
        const auto framed = [&](const char* row) {
            auto* box = item(window, QString::fromLatin1(row));
            return box && box->hasActiveFocus() && box->property("visualFocus").toBool();
        };
        check(focused("trendValues") && framed("trendValue_0"), "Tab goes to the values, the first one framed");
        press(Qt::Key_Down);
        check(framed("trendValue_1"), "Down goes to the second one, framed");
        check(tabTo("trendFromAnotherRun"), "Tab reaches From another run");
        press(Qt::Key_Space);
        check(await([&] { return focused("trendOtherRuns") && currentRun() == QStringLiteral("trendOtherRun_0"); }, 3000),
              "Space on it: the list of runs has the keyboard, its first one marked");
        check(window->grabWindow().save(prefix + QStringLiteral("-other-runs-keys.png")), "Other runs by keyboard screenshot saved");
        press(Qt::Key_Down);
        check(currentRun() == QStringLiteral("trendOtherRun_1"), "Down goes to the second run");
        press(Qt::Key_Backtab, Qt::ShiftModifier);
        const bool back = focused("trendOtherBack");
        press(Qt::Key_Tab);
        check(back && focused("trendOtherRuns") && currentRun() == QStringLiteral("trendOtherRun_1"),
              "Shift+Tab goes to Back above the list, Tab into the list again");
        press(Qt::Key_Return);
        check(await([&] { return focused("trendValueFilter") && addValue->property("stage").toInt() == 2; }, 3000) &&
                  addValue->property("source").toInt() == (first == 1 ? 2 : 1),
              "Enter shows the values of that run, the filter has the keyboard");
        press(Qt::Key_Backtab, Qt::ShiftModifier);
        press(Qt::Key_Space);
        check(focused("trendOtherRuns") && addValue->property("stage").toInt() == 1, "Back shows the runs again, with the keyboard");
        press(Qt::Key_Backtab, Qt::ShiftModifier);
        press(Qt::Key_Space);
        check(focused("trendValueFilter") && addValue->property("stage").toInt() == 0, "Back once more: this run's values, the keyboard in the filter");
        press(Qt::Key_Escape);
        check(await([&] { return item(window, QStringLiteral("trendValueFilter")) == nullptr; }, 3000), "Escape closes it");

        const struct {
            QQuickItem* button;
            const char* popup;
            const char* inside;
        } pickers[]{{addValue, "+ Value", "trendValues"}, {picker, "The run picker", "trendRuns"}};
        for (const auto& [button, popup, inside] : pickers) {
            const auto shown = [&] { return item(window, QString::fromLatin1(inside)) != nullptr; };
            const bool opened = click(window, button) && await(shown, 3000);
            QTest::qWait(300);
            const bool clicked = click(window, button);
            QTest::qWait(500);
            check(opened && clicked && !shown(), qPrintable(QStringLiteral("%1: a second click closes it").arg(QString::fromLatin1(popup))));
            if (shown())
                QTest::keyClick(window, Qt::Key_Escape);
            check(await([&] { return !shown(); }, 3000) && click(window, button) && await(shown, 3000),
                  qPrintable(QStringLiteral("%1: a third one opens it").arg(QString::fromLatin1(popup))));
            QTest::keyClick(window, Qt::Key_Escape);
            await([&] { return !shown(); }, 3000);
        }
    }

    // + Value > From another run...: another run, then its values, plotted beside
    // this run's with the run's start as the chip's suffix, and lined up by the
    // axis the Trend is on.
    {
        const int other = 0; // the second run of the file, newest first
        check(history.runIndex() == first && history.runs()[other].toMap().value("runId").toString() == fixture.otherRun,
              "Session 1 is shown and the other run is the file's newest");
        check(click(window, addValue) && await([&] { return item(window, QStringLiteral("trendFromAnotherRun")) != nullptr; }),
              "+ Value offers From another run");
        check(click(window, item(window, QStringLiteral("trendFromAnotherRun"))) &&
                  await([&] { return item(window, QStringLiteral("trendOtherRuns")) != nullptr; }),
              "From another run lists the other runs");
        auto* others = item(window, QStringLiteral("trendOtherRuns"));
        check(others && await([&] { return others->property("count").toInt() == 2; }),
              "The runs but the one shown, both with readings");
        check(window->grabWindow().save(prefix + QStringLiteral("-other-runs.png")), "Other runs screenshot saved");
        check(click(window, item(window, QStringLiteral("trendOtherRun_0"))) &&
                  await([&] { return item(window, QStringLiteral("trendValues")) != nullptr &&
                                     item(window, QStringLiteral("trendValues"))->property("count").toInt() == 1; }),
              "A run is chosen: its values");
        const auto suffix = QDateTime::fromMSecsSinceEpoch(21000).toString(QStringLiteral("HH:mm:ss"));
        const auto key = QStringLiteral("measure/Signal 01 \u00b7 ") + suffix;
        check(click(window, item(window, QStringLiteral("trendValue_0"))) &&
                  await([&] { return history.watchTraces().isPlotted(key) && !history.loading(); }),
              "A tick plots the other run's value");
        QTest::keyClick(window, Qt::Key_Escape);
        check(await([&] { return chipValue(window, key) == QStringLiteral("11"); }) &&
                  history.watchTraces().colorIndex(key) != history.watchTraces().colorIndex(QStringLiteral("measure/Signal 01")),
              "Its chip carries the run's start as a suffix, with a colour of its own, and reads its value");
        check(await([&] { return view->property("drawnCurves").toInt() == 3; }), "All three are drawn");
        // Lined up on the start: the same seconds. At its own time of day: 20 s on.
        const auto* mine = history.watchTraces().readings(QStringLiteral("measure/Signal 01"));
        const auto* theirs = history.watchTraces().readings(key);
        check(mine && theirs && !theirs->empty() && history.fromStart() &&
                  theirs->front().ns - history.watchTraces().anchor().monotonicNs == 1'000'000'000,
              "From run start the value counts from its own run's start");
        history.setFromStart(false);
        check(await([&] { return !history.watchTraces().axisFromStart(); }) && theirs->front().ns - mine->front().ns == 20'000'000'000,
              "On Time of day it sits at its own clock time");
        check(window->grabWindow().save(prefix + QStringLiteral("-overlay.png")), "Overlay screenshot saved");
        // The gestures on an overlaid Trend, by real mouse and wheel events
        // through the window. All is a starting view, never a lock: the first
        // drag moves the time at once, by the time dragged (the owner's case),
        // and leaves All; the wheel then narrows the span about the pointer;
        // a drag on the time labels moves the time too. A data update never
        // undoes any of it: the 500 ms follow, the 3 s catalogue refresh and
        // the range read pass. A double-click shows everything again.
        {
            // Another run is being written, so the follow and catalogue timers run.
            history.setLiveRunId(fixture.context.runId);
            const auto xState = [&] {
                return QList<double>{view->property("spanSeconds").toDouble(), view->property("rightUtcMs").toDouble()};
            };
            const auto right = [&] { return view->property("rightUtcMs").toDouble(); };
            const auto inView = [&] {
                QVariantMap range;
                QMetaObject::invokeMethod(view, "measureRange", Q_RETURN_ARG(QVariantMap, range));
                return range.value(QStringLiteral("seconds")).toDouble() * 1000;
            };
            // At All, from its segment.
            if (!click(window, item(window, QStringLiteral("plotPreset_0"))))
                QMetaObject::invokeMethod(view, "choosePreset", Q_ARG(int, 0));
            check(await([&] { return view->property("showAll").toBool(); }), "The overlaid Trend is at All");
            QTest::qWait(100);
            const auto area = view->property("plotArea").toRectF();
            const auto at = [&](double across) {
                return view->mapToScene(QPointF(area.left() + area.width() * across, view->property("valuesArea").toRectF().center().y()))
                    .toPoint();
            };
            const double allMs = inView(), before = right();
            const auto from = at(0.5);
            QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
            QTest::mouseMove(window, from + QPoint(100, 0));
            QTest::mouseMove(window, from + QPoint(200, 0));
            QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, from + QPoint(200, 0));
            QTest::qWait(100);
            const double expected = 200 / area.width() * allMs;
            check(std::abs(before - right() - expected) <= expected * 0.02 && !view->property("showAll").toBool() &&
                      view->property("preset").toInt() != 0,
                  "At All a drag moves the time at once, by the time dragged, and leaves All");
            // The wheel at a quarter of the width: the span narrows, the time there stays.
            const auto quarter = at(0.25);
            const double part = (view->mapFromScene(QPointF(quarter)).x() - area.left()) / area.width();
            const double spanMs = inView(), timeAt = right() - spanMs + spanMs * part;
            QWheelEvent wheel(QPointF(quarter), window->mapToGlobal(QPointF(quarter)), QPoint(), QPoint(0, 120), Qt::NoButton,
                              Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(window, &wheel);
            QTest::qWait(100);
            const double narrowed = inView();
            check(std::abs(narrowed - spanMs * 0.8) < spanMs * 0.001 && std::abs(right() - narrowed + narrowed * part - timeAt) <= spanMs / area.width(),
                  "The wheel narrows the span about the pointer");
            // Along the time labels: the time moves.
            const auto labels = view->mapToScene(QPointF(area.left() + area.width() * 0.3, area.bottom() + 6)).toPoint();
            const double beforeLabels = right();
            QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, labels);
            QTest::mouseMove(window, labels + QPoint(50, 0));
            QTest::mouseMove(window, labels + QPoint(100, 0));
            QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, labels + QPoint(100, 0));
            QTest::qWait(100);
            check(right() < beforeLabels && std::abs(inView() - narrowed) < 1, "A drag on the time labels moves the time");
            const auto moved = xState();
            QTest::qWait(3600);
            check(xState() == moved, "The X move and zoom stand through the follow, catalogue and range reads");
            history.setLiveRunId(QString());
            QTest::mouseDClick(window, Qt::LeftButton, Qt::NoModifier, at(0.4));
            check(await([&] { return view->property("showAll").toBool() && view->property("valueAuto").toBool(); }) &&
                      !view->property("referenceShown").toBool(),
                  "A double-click shows everything again and pins nothing");
            QTest::mouseMove(window, QPoint(2, 2));
            QTest::qWait(100);
        }
        history.setFromStart(true);
        await([&] { return history.watchTraces().axisFromStart(); });
        history.remove(key);
        check(await([&] { return !history.watchTraces().isPlotted(key) && !history.isOverlay(key); }),
              "The overlaid value is taken off");
    }

    // The graph's share of the dock, and the narrow rules.
    const auto share = [&] { return view->height() / content->height(); };
    // A window minimized from outside - someone at the desk - keeps its old
    // layout whatever size it is given, and the narrow rules would be read
    // from the wide one. Shown normally again, and said, so it stays visible.
    if (window->windowStates() & Qt::WindowMinimized) {
        std::printf("note: the window was minimized from outside; shown normally again\n");
        window->showNormal();
        QTest::qWait(200);
    }
    window->resize(760, 520);
    await([&] { return std::abs(content->width() - 760) < 1; });
    QTest::qWait(300);
    const double wide = share();
    std::printf("graph share: %.1f %% at 760x520\n", wide * 100);
    check(wide >= 0.85, "The graph takes most of a 760 x 520 dock");
    window->resize(420, 320);
    await([&] { return std::abs(content->width() - 420) < 1; });
    QTest::qWait(300);
    const double narrow = share();
    std::printf("graph share: %.1f %% at 420x320\n", narrow * 100);
    check(narrow >= 0.75, "The graph takes most of a 420 x 320 dock");
    check(item(window, QStringLiteral("plotSpanButton")) && !item(window, QStringLiteral("plotPresets")) &&
              item(window, QStringLiteral("plotMeasureToggle")) &&
              std::abs(centreY(item(window, QStringLiteral("trendRunPicker"))) - centreY(item(window, QStringLiteral("plotSpanButton")))) < 4,
          "A narrow dock keeps one header row, the spans folded into one button");
    check(window->grabWindow().save(prefix + QStringLiteral("-compact.png")), "Compact screenshot saved");
    window->resize(960, 570);

    // Full Watchlists: the run picker offers every run and session, and + Value the values of one
    // that is not among the newest: they are read when it is chosen there.
    {
        checks::FullListsFixture full;
        auto* picker = item(window, QStringLiteral("trendRunPicker"));
        auto* addValue = item(window, QStringLiteral("trendAddValue"));
        check(full.create(project) && history.open(full.database) && await([&] { return !history.busy() && !history.loading(); }),
              "Three recordings are open, two of full Watchlists");
        check(click(window, picker) && await([&] {
                  auto* runs = item(window, QStringLiteral("trendRuns"));
                  return runs && runs->property("count").toInt() == 4;
              }),
              "The run picker lists every run and session");
        QTest::keyClick(window, Qt::Key_Escape);
        check(click(window, addValue) && await([&] { return item(window, QStringLiteral("trendFromAnotherRun")) != nullptr; }) &&
                  click(window, item(window, QStringLiteral("trendFromAnotherRun"))) &&
                  await([&] { return item(window, QStringLiteral("trendOtherRun_2")) != nullptr; }),
              "From another run lists the three others");
        check(click(window, item(window, QStringLiteral("trendOtherRun_2"))) && await([&] {
                  auto* values = item(window, QStringLiteral("trendValues"));
                  return values && values->property("count").toInt() == 3 && !item(window, QStringLiteral("trendValuesNone"));
              }),
              "The oldest one's three values come into the open popup once they are read");
        check(click(window, item(window, QStringLiteral("trendValue_0"))) &&
                  await([&] { return history.watchTraces().plotted().size() == 1 && !history.loading(); }) &&
                  history.isOverlay(history.watchTraces().plotted().first()),
              "One of them is laid over the newest run");
        QTest::keyClick(window, Qt::Key_Escape);
        await([&] { return !item(window, QStringLiteral("trendValues")); });
        // Another run whose values can't be read: the popup says why, and once they can it lists them.
        const auto fromTheNext = [&] {
            return click(window, addValue) && await([&] { return item(window, QStringLiteral("trendFromAnotherRun")) != nullptr; }) &&
                   click(window, item(window, QStringLiteral("trendFromAnotherRun"))) &&
                   await([&] { return item(window, QStringLiteral("trendOtherRun_1")) != nullptr; }) &&
                   click(window, item(window, QStringLiteral("trendOtherRun_1")));
        };
        check(moves(true) && fromTheNext() && await([&] { return !history.busy() && !history.problem().isEmpty(); }) && await([&] {
                  auto* none = item(window, QStringLiteral("trendValuesNone"));
                  return none && none->property("text").toString() == history.problem();
              }),
              "+ Value says why another run's values can't be read");
        QTest::keyClick(window, Qt::Key_Escape);
        await([&] { return !item(window, QStringLiteral("trendValues")); });
        check(moves(false) && fromTheNext() && await([&] {
                  auto* values = item(window, QStringLiteral("trendValues"));
                  return values && values->property("count").toInt() == checks::FullListsFixture::values;
              }) && await([&] { return !history.busy() && history.problem().isEmpty(); }),
              "The file back, it lists them, and nothing says that they can't be read");
        QTest::keyClick(window, Qt::Key_Escape);
        await([&] { return !item(window, QStringLiteral("trendValues")); });
    }
    // The readings of a run can't be read: why stands where the graph would be, not "Reading..." for
    // good; the run picker reads the runs again as it opens, and what was missing with them.
    {
        const auto says = [&](const char* place) {
            const std::function<bool(QQuickItem*)> has = [&](QQuickItem* node) {
                if (node->isVisible() && node->property("text").toString() == history.problem())
                    return true;
                const auto inside = node->childItems();
                return std::any_of(inside.begin(), inside.end(), has);
            };
            auto* found = item(window, QString::fromLatin1(place));
            return !history.problem().isEmpty() && found && has(found);
        };
        const auto signal = QStringLiteral("measure/Signal 01");
        check(history.open(fixture.database, fixture.context.runId) && await([&] { return !history.busy() && !history.loading(); }),
              "The recording of two runs is open again");
        for (const auto& path : history.watchTraces().plotted())
            history.remove(path);
        check(history.selectRun(first) && await([&] { return !history.busy(); }) && history.watchTraces().plotted().isEmpty() && moves(true),
              "Nothing is plotted, and the file is gone");
        history.refresh();
        check(await([&] { return !history.busy() && says("plotEmpty"); }), "With nothing plotted it says why it can't be read");
        history.add(signal);
        check(await([&] { return !history.busy() && says("plotWaiting"); }), "And why in place of the graph's words when a value is");
        check(window->grabWindow().save(prefix + QStringLiteral("-unreadable.png")), "Unreadable screenshot saved");
        check(moves(false) && click(window, item(window, QStringLiteral("trendRunPicker"))) && await([&] {
                  return !history.busy() && history.problem().isEmpty() && history.watchTraces().count(signal) > 0 &&
                         item(window, QStringLiteral("plotWaiting")) == nullptr;
              }),
              "The file back, opening the run picker brings the curve");
        QTest::keyClick(window, Qt::Key_Escape);
        await([&] { return !item(window, QStringLiteral("trendRuns")); });
    }

    // The Trend's empty states.
    content->setProperty("projectOpen", false);
    history.closeDatabase();
    auto* emptyText = window->findChild<QQuickItem*>(QStringLiteral("trendEmptyText"));
    check(emptyText && await([&] {
              return emptyText->isVisible() && emptyText->property("text").toString() == QStringLiteral("Open a project to see its recordings.");
          }),
          "No project: open one");
    content->setProperty("projectOpen", true);
    auto* openWatch = window->findChild<QQuickItem*>(QStringLiteral("historyOpenWatchlist"));
    QSignalSpy watchRequested(content, SIGNAL(showWatchlistRequested()));
    check(await([&] {
              return emptyText->property("text").toString() == QStringLiteral("Nothing recorded yet. Polling the Watchlist records its values.") &&
                     openWatch && openWatch->isVisible() && !item(window, QStringLiteral("trendPlot"));
          }),
          "Nothing recorded: what records, and no empty graph");
    check(click(window, openWatch) && await([&] { return watchRequested.count() == 1; }), "Open Watchlist asks the host");
    check(window->grabWindow().save(prefix + QStringLiteral("-empty.png")), "Empty screenshot saved");
    // A finished check can leave a delegate being made. Complete it while the
    // engine and the history still exist, as the client's main checks do,
    // rather than call Qt's engine-destruction warning harmless: the gate is
    // the count that warning reports, at zero for five turns of 16 ms, and the
    // wait is bounded. A creation that never ends - a control's part whose
    // binding reads another deferred part, as + Value's rows once did - fails
    // here by name instead of as a warning at teardown.
    QElapsedTimer creations;
    creations.start();
    const auto inProgress = [&] { return QQmlEnginePrivate::get(&engine)->inProgressCreations; };
    for (int quiet = 0; quiet < 5 && creations.elapsed() < 2000;) {
        if (auto* controller = engine.incubationController())
            controller->incubateFor(5);
        QElapsedTimer turn;
        turn.start();
        while (turn.elapsed() < 16)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 16);
        quiet = inProgress() == 0 ? quiet + 1 : 0;
    }
    check(inProgress() == 0, "Every QML creation completes before teardown");
    window->close();
    ownedEngine.reset();
    QCoreApplication::processEvents();
    check(warnings.count() == 0, "No Qt, QML or native warning, teardown included");
    QFile out(prefix + QStringLiteral("-receipt.json"));
    if (!out.open(QIODevice::WriteOnly))
        return 4;
    out.write(QJsonDocument(QJsonObject{{"checks", results}, {"failures", failures}, {"warnings", int(warnings.count())},
                                        {"graphShare760x520", wide}, {"graphShare420x320", narrow}})
                  .toJson());
    return failures ? 1 : 0;
}
