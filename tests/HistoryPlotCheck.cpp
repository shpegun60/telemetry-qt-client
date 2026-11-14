// Native checks over the actual client history QML and style. MIT.
#include "NativeWarnings.hpp"
#include <Telemetry/UX/QmlTypes.hpp>
#include <QElapsedTimer>
#include <QFile>
#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QImage>
#include <QJSValue>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QThread>
#include <QVariantMap>
#include <QWheelEvent>
#include <QtGraphs/QLineSeries>
#include <QtGraphs/QScatterSeries>
#include <QtGraphs/QValueAxis>
#include <QtTest/QTest>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>
#include <memory>

static bool await(const std::function<bool()>& test, int timeout = 7000)
{
    QElapsedTimer time;
    time.start();
    while (!test() && time.elapsed() < timeout) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(2);
    }
    return test();
}
static bool invoke(QObject* object, const char* method)
{
    QVariant result;
    return QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result)) && result.toBool();
}
int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    // As the program does: the plot's pictograms are the library's C++ types.
    telemetry::ux::registerQmlTypes();
    QFont font = app.font();
    font.setPointSizeF(10.);
    app.setFont(font);
    telemetry_client::checks::NativeWarnings warnings;
    QQuickStyle::setStyle(QStringLiteral("TelemetryDark"));
    QQuickStyle::setFallbackStyle(QStringLiteral("Basic"));
    auto ownedEngine = std::make_unique<QQmlApplicationEngine>();
    auto& engine = *ownedEngine;
    engine.addImportPath(QStringLiteral("qrc:/"));
    int failures = 0;
    QJsonArray results;
    const auto check = [&](bool pass, const char* name) {
        printf("%s %s\n", pass ? "PASS" : "FAIL", name);
        fflush(stdout);
        results.append(QJsonObject{{"passed", pass}, {"name", QString::fromUtf8(name)}});
        if (!pass)
            ++failures;
        return pass;
    };
    engine.load(QUrl(QStringLiteral("qrc:/HistoryPlotFixture.qml")));
    if (!check(!engine.rootObjects().empty(), "Host-token HistoryPlot QML loads"))
        return 2;
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    if (!check(window != nullptr, "History fixture owns a real Quick window"))
        return 3;
    auto* plot = window->findChild<QQuickItem*>(QStringLiteral("historyPlot"));
    if (!check(plot != nullptr, "Actual client history component exists"))
        return 3;
    check(await([&] { return plot->property("rendererReady").toBool(); }),
          "Renderer initial geometry settles before native controls");
    auto* pointer = window->findChild<QQuickItem*>(QStringLiteral("historyPlotPointer"));
    auto* series = window->findChild<QLineSeries*>(QStringLiteral("historyPlotLine"));
    auto* scatter = window->findChild<QScatterSeries*>(QStringLiteral("historyPlotIsolatedSamples"));
    auto* cursor = window->findChild<QObject*>(QStringLiteral("historyPlotCursor"));
    if (!check(window && plot && pointer && series && scatter && cursor,
               "Real QtGraphs series and pointer controls exist"))
        return 3;
    QVariantList data;
    for (int i = 0; i <= 200; ++i) {
        const double t = i / 20.;
        data.append(QVariantMap{{"x", t}, {"y", std::sin(t * 2.1)}, {"valid", !(i >= 80 && i <= 100)}});
    }
    check(plot->setProperty("points", data), "QVariantList point input is accepted");
    check(await([&] { return series->count() == 201 && plot->property("validPointCount").toInt() == 180; }),
          "One bulk series owns201points and180valid values");
    check(plot->property("gapCount").toInt() == 1 && std::isnan(series->at(90).y()),
          "Continuous missing run is one NaN gap");
    check(await([&] { return window->isExposed() && pointer->width() > 100 && pointer->height() > 100; }),
          "Native plot has positive interactive geometry");
    int frames = 0;
    QObject::connect(window, &QQuickWindow::frameSwapped, &app, [&] { ++frames; });
    window->requestUpdate();
    check(await([&] { return frames > 0; }), "Actual scene graph frame presented");
    const QString prefix = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("history");
    check(window->grabWindow().save(prefix + QStringLiteral("-normal.png")),
          "Normal native screenshot saved");
    window->requestActivate();
    check(await([&] { return QGuiApplication::focusWindow() == window; }),
          "Native window active before pointer/key actions");
    QSignalSpy viewport(plot, SIGNAL(viewportRequested(double, double)));
    QSignalSpy requests(plot, SIGNAL(cursorRequested(double, QString)));
    check(viewport.isValid() && requests.isValid(), "Public debounced request signals exist");
    const QPointF anchor = pointer->mapToScene(QPointF(pointer->width() * 0.25, pointer->height() * 0.5));
    const double oldMin = plot->property("viewportMinimum").toDouble(),
                 oldMax = plot->property("viewportMaximum").toDouble();
    const double oldAnchor = oldMin + (oldMax - oldMin) * 0.25;
    QWheelEvent wheel(anchor, window->mapToGlobal(anchor.toPoint()), QPoint(), QPoint(0, 120), Qt::NoButton,
                      Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(window, &wheel);
    check(await([&] {
              return plot->property("viewportMaximum").toDouble() -
                         plot->property("viewportMinimum").toDouble() <
                     oldMax - oldMin;
          }),
          "Wheel zooms recorded time range");
    double min = plot->property("viewportMinimum").toDouble(),
           max = plot->property("viewportMaximum").toDouble();
    check(std::abs(min + (max - min) * 0.25 - oldAnchor) < 1e-7,
          "Wheel zoom is anchored at the actual cursor");
    check(await([&] { return viewport.count() == 1; }), "Gesture emits one viewport request after debounce");
    // Display updates are independent of the user's viewport.
    plot->setProperty("points", data);
    check(plot->property("viewportMinimum").toDouble() == min &&
              plot->property("viewportMaximum").toDouble() == max,
          "New display data preserves the user's viewport");
    const QPoint start =
        pointer->mapToScene(QPointF(pointer->width() * 0.5, pointer->height() * 0.5)).toPoint();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
    for (int i = 1; i <= 10; ++i)
        QTest::mouseMove(window, start + QPoint(i * 4, 0), 8);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, start + QPoint(40, 0));
    check(await([&] { return plot->property("viewportMinimum").toDouble() != min; }),
          "Native left drag pans without changing data");
    const double pannedSpan =
        plot->property("viewportMaximum").toDouble() - plot->property("viewportMinimum").toDouble();
    check(std::abs(pannedSpan - (max - min)) < 1e-7, "Pan preserves visible span");
    check(invoke(plot, "fit") && await([&] {
              return plot->property("viewportMinimum").toDouble() == 0. &&
                     plot->property("viewportMaximum").toDouble() == 10.;
          }),
          "Fit restores full extent");
    // Match the new hover request, not an earlier request emitted during pan/Fit.
    const int requestsBeforeHover = requests.count();
    QTest::mouseMove(window,
                     pointer->mapToScene(QPointF(pointer->width() * 0.7, pointer->height() * 0.3)).toPoint());
    check(await([&] { return requests.count() > requestsBeforeHover; }), "Native hover requests nearest raw sample");
    const double request = plot->property("requestedCursorX").toDouble();
    const QString token = plot->property("requestedCursorToken").toString();
    plot->setProperty("cursorResult", QVariantMap{{"token", token},
                                                  {"requestX", request},
                                                  {"sampleX", 7.},
                                                  {"text", QStringLiteral("18446744073709551615")},
                                                  {"state", QStringLiteral("value")}});
    check(
        await([&] { return cursor->property("text").toString() == QStringLiteral("18446744073709551615"); }),
        "Exact U64 cursor string is shown without rounding");
    plot->setProperty("cursorResult", QVariantMap{{"token", token},
                                                  {"requestX", request - 1},
                                                  {"sampleX", 7.},
                                                  {"text", QStringLiteral("obsolete")},
                                                  {"state", QStringLiteral("value")}});
    check(cursor->property("text").toString() != QStringLiteral("obsolete"),
          "Obsolete async cursor result is not published");
    plot->setProperty("cursorResult", QVariantMap{{"token", token},
                                                  {"requestX", request},
                                                  {"sampleX", 7.},
                                                  {"text", QString{}},
                                                  {"state", QStringLiteral("gap")}});
    check(cursor->property("text").toString().contains(QStringLiteral("gap")),
          "Gap cursor has explicit no-value text");
    const QString gapStatus = QStringLiteral("Unavailable | item status 5 | value status -1");
    plot->setProperty("cursorResult", QVariantMap{{"token", token},
                                                  {"requestX", request},
                                                  {"sampleX", 7.},
                                                  {"text", gapStatus},
                                                  {"state", QStringLiteral("gap")}});
    check(cursor->property("text").toString() == gapStatus,
          "Gap cursor preserves the reader's exact failure status text");
    plot->setProperty("cursorResult", QVariantMap{{"token", token},
                                                  {"requestX", request},
                                                  {"sampleX", 7.},
                                                  {"text", QStringLiteral("18446744073709551615")},
                                                  {"state", QStringLiteral("value")}});
    check(window->grabWindow().save(prefix + QStringLiteral("-cursor.png")),
          "Exact-value native cursor screenshot saved");
    plot->setProperty("sourceKey", QStringLiteral("run13.voltage"));
    check(!plot->property("currentCursor").toBool() &&
              cursor->property("text").toString() != QStringLiteral("18446744073709551615"),
          "Run change invalidates even a cursor reply at the same relative time");
    plot->setProperty("sourceKey", QStringLiteral("run12.voltage"));
    QVariantList revised = data;
    auto revisedFirst = revised.first().toMap();
    revisedFirst["y"] = 0.1;
    revised[0] = revisedFirst;
    plot->setProperty("points", revised);
    check(!plot->property("currentCursor").toBool(), "Point revision invalidates the old exact cursor reply");
    plot->setProperty("points", data);
    viewport.clear();
    requests.clear();
    plot->forceActiveFocus();
    QTest::keyClick(window, Qt::Key_Plus);
    plot->setVisible(false);
    QTest::qWait(150);
    check(viewport.count() == 0 && requests.count() == 0,
          "Hidden plot cancels pending viewport and cursor queries");
    plot->setVisible(true);
    check(await([&] { return plot->property("rendererReady").toBool(); }),
          "Renderer reappears without a device query");
    series = window->findChild<QLineSeries*>(QStringLiteral("historyPlotLine"));
    scatter = window->findChild<QScatterSeries*>(QStringLiteral("historyPlotIsolatedSamples"));
    invoke(plot, "fit");
    plot->forceActiveFocus();
    const double span =
        plot->property("viewportMaximum").toDouble() - plot->property("viewportMinimum").toDouble();
    QTest::keyClick(window, Qt::Key_Plus);
    check(await([&] {
              return plot->property("viewportMaximum").toDouble() -
                         plot->property("viewportMinimum").toDouble() <
                     span;
          }),
          "Local plus key zooms focused plot");
    QTest::keyClick(window, Qt::Key_Home);
    check(await([&] {
              return plot->property("viewportMinimum").toDouble() == 0 &&
                     plot->property("viewportMaximum").toDouble() == 10;
          }),
          "Local Home resets focused plot");
    window->resize(480, 360);
    window->requestUpdate();
    const int previousFrame = frames;
    check(await([&] {
              return frames > previousFrame && pointer->width() > 100 &&
                     plot->property("rendererReady").toBool();
          }),
          "Compact plot lays out with valid axes and controls");
    series = window->findChild<QLineSeries*>(QStringLiteral("historyPlotLine"));
    scatter = window->findChild<QScatterSeries*>(QStringLiteral("historyPlotIsolatedSamples"));
    auto* graphItem = window->findChild<QQuickItem*>(QStringLiteral("historyPlotGraph"));
    window->contentItem()->ensurePolished();
    graphItem->ensurePolished();
    const int polishedFrame = frames;
    window->requestUpdate();
    check(await([&] { return frames > polishedFrame; }), "Compact geometry is polished before final capture");
    auto* yAxis = window->findChild<QValueAxis*>(QStringLiteral("historyPlotValueAxis"));
    fprintf(stdout, "Y AXIS min=%g max=%g zoom=%g pan=%g visual=%g..%g\n", yAxis->min(), yAxis->max(),
            yAxis->zoom(), yAxis->pan(), yAxis->visualMin(), yAxis->visualMax());
    check(yAxis->min() == -1.4 && yAxis->max() == 1.4 && yAxis->zoom() == 1. && yAxis->pan() == 0.,
          "Time-only gestures preserve the host Y scale");
    const QImage rendered = window->grabWindow();
    const QRectF bounds = graphItem->property("plotArea").toRectF();
    const QPointF sample = series->at(15);
    const QPointF expected = graphItem->mapToScene(
        QPointF(bounds.x() + (sample.x() - plot->property("viewportMinimum").toDouble()) /
                                 (plot->property("viewportMaximum").toDouble() -
                                  plot->property("viewportMinimum").toDouble()) *
                                 bounds.width(),
                bounds.y() + (yAxis->visualMax() - sample.y()) / (yAxis->visualMax() - yAxis->visualMin()) *
                                 bounds.height()));
    const double dpr = double(rendered.width()) / window->width();
    const QPoint pixel = (expected * dpr).toPoint();
    bool pixelCorrect = false;
    fprintf(stdout,
            "PIX sample=(%g,%g) area=(%g,%g %gx%g) graph=%gx%g expected=(%g,%g) "
            "px=(%d,%d)\n",
            sample.x(), sample.y(), bounds.x(), bounds.y(), bounds.width(), bounds.height(),
            graphItem->width(), graphItem->height(), expected.x(), expected.y(), pixel.x(), pixel.y());
    for (int dx = -5; dx <= 5; ++dx)
        for (int dy = -5; dy <= 5; ++dy) {
            if (!rendered.rect().contains(pixel + QPoint(dx, dy)))
                continue;
            QColor c = rendered.pixelColor(pixel + QPoint(dx, dy));
            if (c.green() > 140 && c.red() < 150 && c.green() > c.red() * 1.4 && c.blue() > 120)
                pixelCorrect = true;
        }
    check(pixelCorrect, "Compact rendered curve matches actual sample/axis coordinates");
    const double tickValue = yAxis->min() + 2 * yAxis->tickInterval();
    const QPointF gridExpected = graphItem->mapToScene(
        QPointF(bounds.x() + 0.37 * bounds.width(),
                bounds.y() + (yAxis->visualMax() - tickValue) / (yAxis->visualMax() - yAxis->visualMin()) *
                                 bounds.height()));
    const QPoint gridPixel = (gridExpected * dpr).toPoint();
    bool gridCorrect = false;
    for (int dx = -2; dx <= 2; ++dx)
        for (int dy = -2; dy <= 2; ++dy) {
            if (!rendered.rect().contains(gridPixel + QPoint(dx, dy)))
                continue;
            QColor c = rendered.pixelColor(gridPixel + QPoint(dx, dy));
            if (c.blue() > 40 && c.blue() < 100 && c.green() > 30 && c.green() < 85 && c.red() > 20 &&
                c.red() < 70)
                gridCorrect = true;
        }
    check(gridCorrect, "Compact horizontal grid matches the tick's actual Y value");
    check(window->grabWindow().save(prefix + QStringLiteral("-compact.png")),
          "Compact native screenshot saved");
    plot->setProperty("points", QVariantList{});
    check(await([&] { return (series->count() == 1 && std::isnan(series->at(0).y())) && !plot->property("hasData").toBool(); }),
          "Empty history has no line and disables gestures");
    auto* fitButton = window->findChild<QQuickItem*>(QStringLiteral("historyPlotFit"));
    check(fitButton && !fitButton->isEnabled() && !graphItem->isVisible(),
          "Empty history hides irrelevant axes and disables Fit");
    check(window->grabWindow().save(prefix + QStringLiteral("-empty.png")), "Empty native screenshot saved");
    plot->setProperty(
        "points",
        QVariantList{
            QVariantMap{{"x", 0.}, {"y", std::numeric_limits<double>::quiet_NaN()}, {"valid", false}},
            QVariantMap{{"x", 10.}, {"y", std::numeric_limits<double>::quiet_NaN()}, {"valid", false}}});
    check(!plot->property("hasData").toBool() && plot->property("canInspect").toBool(),
          "All-gap series remains inspectable without claiming finite graph data");
    const int oldCursorRequests = requests.count();
    QTest::mouseMove(window,
                     pointer->mapToScene(QPointF(pointer->width() * 0.2, pointer->height() * 0.5)).toPoint());
    check(await([&] { return requests.count() > oldCursorRequests; }),
          "Gap-only unsafe64 series can request exact raw cursor");
    plot->setProperty("cursorResult",
                      QVariantMap{{"token", plot->property("requestedCursorToken").toString()},
                                  {"requestX", plot->property("requestedCursorX").toDouble()},
                                  {"sampleX", 2.},
                                  {"text", QStringLiteral("18446744073709551615")},
                                  {"state", QStringLiteral("value")}});
    check(cursor->property("text").toString() == QStringLiteral("18446744073709551615"),
          "Gap-only graph displays exact raw U64 without conversion");
    const int oldViewportRequests = viewport.count();
    QVariant applied;
    check(QMetaObject::invokeMethod(plot, "setViewport", Q_RETURN_ARG(QVariant, applied), Q_ARG(QVariant, 2.),
                                    Q_ARG(QVariant, 7.)) &&
              applied.toBool(),
          "Host can apply a committed viewport directly");
    QTest::qWait(120);
    check(viewport.count() == oldViewportRequests, "Host viewport publication has no query feedback loop");
    invoke(plot, "fit");
    QVariantList single{QVariantMap{{"x", 5.}, {"y", .5}, {"valid", true}}};
    plot->setProperty("points", single);
    check(await([&] { return series->count() == 1 && scatter->count() == 1; }),
          "An isolated finite sample has a native marker");
    plot->setProperty("step", true);
    plot->setProperty("points", QVariantList{
        QVariantMap{{"x",0.},{"y",0.},{"valid",true}},
        QVariantMap{{"x",2.},{"y",1.},{"valid",true}},
        QVariantMap{{"x",3.},{"y",0.},{"valid",false}},
        QVariantMap{{"x",4.},{"y",0.},{"valid",true}},
        QVariantMap{{"x",4.5},{"y",1.},{"valid",true}}});
    check(await([&] { return series->count() == 8; }), "Categorical curve adds only bounded hold corners");
    check(series->at(1) == QPointF(2,0) && series->at(2) == QPointF(2,1),
          "Boolean transition holds the old code until the next received sample");
    check(series->at(3) == QPointF(3,1) && std::isnan(series->at(4).y()) && series->at(5) == QPointF(4,0),
          "A categorical path never connects across the recorded gap");
    check(plot->property("validPointCount").toInt() == 4 && plot->property("gapCount").toInt() == 1,
          "Synthetic corners do not count as extra observations");
    check(window->grabWindow().save(prefix + QStringLiteral("-step.png")), "Categorical native screenshot saved");
    QVariantList maximumStep;
    for (int i = 0; i < 4096; ++i)
        maximumStep.append(QVariantMap{{"x", double(i)}, {"y", double(i % 2)}, {"valid", true}});
    plot->setProperty("points", maximumStep);
    check(await([&] { return series->count() == 8191; }), "4096 categorical observations expand to at most8191 vertices");
    plot->setProperty("step", false);
    QVariantList tooMany;
    for (int i = 0; i < 4097; ++i)
        tooMany.append(QVariantMap{{"x", double(i)}, {"y", 0.}, {"valid", true}});
    plot->setProperty("points", tooMany);
    check(await([&] { return (series->count() == 1 && std::isnan(series->at(0).y())) && !plot->property("inputError").toString().isEmpty(); }),
          "Oversized display input is rejected boundedly");
    tooMany.removeLast();
    plot->setProperty("points", tooMany);
    check(await([&] { return series->count() == 4096 && plot->property("hasData").toBool(); }),
          "Exactly4096 display points are accepted in one series");
    plot->setProperty("points", QVariantList{QVariantMap{{"x", 2.}, {"y", 0.}, {"valid", true}},
                                             QVariantMap{{"x", 1.}, {"y", 0.}, {"valid", true}}});
    check((series->count() == 1 && std::isnan(series->at(0).y())) && !plot->property("inputError").toString().isEmpty(),
          "Non-monotonic display input is rejected");
    plot->setProperty("points", data);
    plot->setProperty("xMaximum", std::numeric_limits<double>::infinity());
    check(!plot->property("inputError").toString().isEmpty() && (series->count() == 1 && std::isnan(series->at(0).y())),
          "Nonfinite range never reaches Graphs axes");
    plot->setProperty("xMaximum", 10.);
    check(await([&] { return series->count() == 201 && plot->property("hasData").toBool(); }),
          "Valid data recovers after invalid input");

    plot->setProperty("points", QVariantList{QVariantMap{{"x", 5.}, {"y", 0.}, {"valid", true}}});
    plot->setProperty("yMinimum", -1.);
    plot->setProperty("yMaximum", 1.);
    const int beforeZeroFrame = frames;
    window->requestUpdate();
    check(await([&] { return frames > beforeZeroFrame && scatter->count() == 1; }),
          "Constant zero has a visible isolated sample and ordinary axis extent");
    check(yAxis->labelFormat().isEmpty(), "Ordinary zero extent keeps short decimal tick labels");
    check(window->grabWindow().save(prefix + QStringLiteral("-zero.png")),
          "Constant-zero native screenshot saved");
    plot->setProperty("yMinimum", -1e-9);
    plot->setProperty("yMaximum", 1e-9);
    const int beforeTinyFrame = frames;
    window->requestUpdate();
    check(await([&] { return frames > beforeTinyFrame && yAxis->labelFormat().endsWith('g'); }),
          "Genuinely tiny values use public scientific label formatting");
    const QByteArray format = yAxis->labelFormat().toLatin1();
    const QString tinyLabel = QString::asprintf(format.constData(), yAxis->min());
    const QRectF tinyArea = graphItem->property("plotArea").toRectF();
    check(tinyLabel.size() <= 9 && tinyArea.x() > QFontMetricsF(font).horizontalAdvance(tinyLabel),
          "Tiny tick labels fit their automatic axis margin without long zero runs");
    check(window->grabWindow().save(prefix + QStringLiteral("-tiny.png")),
          "Tiny-range native screenshot saved");
    window->close();
    ownedEngine.reset();
    QCoreApplication::processEvents();
    check(warnings.count() == 0, "Zero Qt/QML/native warnings including history renderer teardown");
    QFile file(prefix + QStringLiteral("-receipt.json"));
    if (!file.open(QIODevice::WriteOnly))
        return 4;
    file.write(QJsonDocument(QJsonObject{{"checks", results},
                                         {"failures", failures},
                                         {"warnings", int(warnings.count())},
                                         {"qtVersion", qVersion()}})
                   .toJson());
    file.close();
    return failures ? 1 : 0;
}
