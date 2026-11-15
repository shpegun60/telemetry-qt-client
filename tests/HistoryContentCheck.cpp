// Native checks over the actual client history QML and style. MIT.
#include "NativeWarnings.hpp"
#include <Telemetry/UX/QmlTypes.hpp>
#include <QElapsedTimer>
#include <QFile>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QThread>
#include <QVariantList>
#include <QVariantMap>
#include <QWheelEvent>
#include <QtTest/QTest>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
static bool await(const std::function<bool()>& p, int timeout = 5000)
{
    QElapsedTimer e;
    e.start();
    while (!p() && e.elapsed() < timeout) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(2);
    }
    return p();
}
static bool click(QQuickWindow* w, QQuickItem* item)
{
    if (!item || !item->isVisible() || !item->isEnabled() || item->width() <= 0 || item->height() <= 0)
        return false;
    QTest::mouseClick(w, Qt::LeftButton, Qt::NoModifier,
                      item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint());
    return true;
}
int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    // As the program does: the plot's pictograms are the library's C++ types.
    telemetry::ux::registerQmlTypes();
    QFont f = app.font();
    f.setPointSizeF(10);
    app.setFont(f);
    telemetry_client::checks::NativeWarnings warnings;
    QQuickStyle::setStyle(QStringLiteral("TelemetryDark"));
    QQuickStyle::setFallbackStyle(QStringLiteral("Basic"));
    auto ownedEngine = std::make_unique<QQmlApplicationEngine>();
    auto& engine = *ownedEngine;
    engine.addImportPath(QStringLiteral("qrc:/"));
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
    engine.load(QUrl(QStringLiteral("qrc:/HistoryContentFixture.qml")));
    if (!check(!engine.rootObjects().isEmpty(), "Composite loads current HistoryView/recorder contract"))
        return 2;
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    if (!check(window != nullptr, "Composite fixture owns a real Quick window"))
        return 3;
    auto* content = window->findChild<QQuickItem*>(QStringLiteral("historyContent"));
    auto* history = window->findChild<QObject*>(QStringLiteral("historyFixture"));
    auto* recorder = window->findChild<QObject*>(QStringLiteral("recordingFixture"));
    auto* plot = window->findChild<QQuickItem*>(QStringLiteral("historyPlot"));
    auto* pointer = window->findChild<QQuickItem*>(QStringLiteral("historyPlotPointer"));
    if (!check(window && content && history && recorder && plot && pointer,
               "Host composite exposes graph and two borrowed adapters"))
        return 3;
    QVariantList data;
    for (int i = 0; i <= 200; ++i)
        data.append(
            QVariantMap{{"x", i / 20.}, {"y", std::sin(i / 20. * 2.1)}, {"valid", !(i >= 80 && i <= 100)}});
    history->setProperty("points", data);
    QMetaObject::invokeMethod(history, "changed");
    check(await([&] {
              return window->isExposed() && plot->property("plottedPointCount").toInt() == 201 &&
                     pointer->width() > 100;
          }),
          "Composite renders real bounded graph points");
    check(history->property("selectionCalls").toInt() == 0 && history->property("viewportCalls").toInt() == 0,
          "Opening composite does not select or request a range automatically");
    // The counts moved into the recording tag's detail (its tooltip and its
    // accessible description): grouped in thousands, every digit kept.
    auto* counters = window->findChild<QObject*>(QStringLiteral("historyRecordingProgress"));
    const auto digits = counters->property("detail").toString().remove(QLocale().groupSeparator());
    check(digits.contains(QStringLiteral("18446744073709551615")) &&
              digits.contains(QStringLiteral("18446744073709551614")),
          "Accepted and committed counts retain exact20digit strings");
    int frames = 0;
    QObject::connect(window, &QQuickWindow::frameSwapped, &app, [&] { ++frames; });
    window->requestUpdate();
    check(await([&] { return frames > 0; }), "Native composite frame is presented");
    const QString prefix = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("composite");
    check(window->grabWindow().save(prefix + QStringLiteral("-normal.png")),
          "Normal composite screenshot saved");
    window->requestActivate();
    check(await([&] { return QGuiApplication::focusWindow() == window; }), "Native composite receives focus");
    const QPointF p = pointer->mapToScene(QPointF(pointer->width() * .5, pointer->height() * .5));
    QWheelEvent wheel(p, window->mapToGlobal(p.toPoint()), QPoint(), QPoint(0, 120), Qt::NoButton,
                      Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(window, &wheel);
    QMetaObject::invokeMethod(history, "changed");
    check(await([&] { return history->property("viewportCalls").toInt() == 1; }),
          "Unrelated sharedchanged signal does not erase pending user zoom");
    check(!history->property("follow").toBool(),
          "User range request pauses Follow through authoritative adapter");
    auto* follow = window->findChild<QQuickItem*>(QStringLiteral("historyFollow"));
    const int followCalls = history->property("followCalls").toInt();
    check(click(window, follow) && await([&] {
              return history->property("followCalls").toInt() == followCalls + 1 &&
                     history->property("follow").toBool();
          }),
          "Native Follow checkbox invokes adapter exactlyonce");
    // Refresh lives in the series' ⋯ menu.
    const int beforeRefresh = history->property("refreshCalls").toInt();
    auto* refresh = window->findChild<QObject*>(QStringLiteral("historyRefresh"));
    check(refresh && QMetaObject::invokeMethod(refresh, "triggered") &&
              await([&] { return history->property("refreshCalls").toInt() == beforeRefresh + 1; }),
          "Native Refresh invokes one existing adapter request");
    const int beforeViewport = history->property("viewportCalls").toInt();
    history->setProperty("viewportMinimum", 2.);
    history->setProperty("viewportMaximum", 7.);
    QMetaObject::invokeMethod(history, "changed");
    check(await([&] {
              return plot->property("viewportMinimum").toDouble() == 2. &&
                     plot->property("viewportMaximum").toDouble() == 7.;
          }),
          "Committed host viewport applies without resettingglobal extent");
    QTest::qWait(120);
    check(history->property("viewportCalls").toInt() == beforeViewport,
          "Committed viewport does not feed back another query");
    QTest::mouseMove(window,
                     pointer->mapToScene(QPointF(pointer->width() * .7, pointer->height() * .3)).toPoint());
    auto* cursor = window->findChild<QObject*>(QStringLiteral("historyPlotCursor"));
    check(
        await([&] { return cursor->property("text").toString() == QStringLiteral("18446744073709551615"); }),
        "Composite cursor uses exact host text and stringtoken");
    const int previous = frames;
    window->resize(480, 400);
    window->requestUpdate();
    check(await([&] { return frames > previous && pointer->width() > 100; }),
          "Compact composite keeps usable chart geometry");
    window->contentItem()->ensurePolished();
    window->requestUpdate();
    const int polished = frames;
    await([&] { return frames > polished; });
    check(window->grabWindow().save(prefix + QStringLiteral("-compact.png")),
          "Compact composite screenshot saved");
    history->setProperty("hasDatabase", false);
    history->setProperty("points", QVariantList{});
    history->setProperty("series", QVariantList{});
    history->setProperty("selectedIndex", -1);
    history->setProperty("databasePath", QString{});
    history->setProperty("status", QString{});
    recorder->setProperty("databasePath", QString{});
    QMetaObject::invokeMethod(history, "changed");
    auto* openWatch = window->findChild<QQuickItem*>(QStringLiteral("historyOpenWatchlist"));
    QSignalSpy watchRequested(content, SIGNAL(showWatchlistRequested()));
    check(await([&] { return openWatch->isVisible() && !plot->property("canInspect").toBool(); }),
          "Empty project has an explicit Watchlist action and no fake graph");
    check(click(window, openWatch) && await([&] { return watchRequested.count() == 1; }),
          "Empty-state action only asks host to showWatchlist");
    check(window->grabWindow().save(prefix + QStringLiteral("-empty.png")),
          "Empty project native screenshot saved");
    window->close();
    ownedEngine.reset();
    QCoreApplication::processEvents();
    check(warnings.count() == 0, "Composite strict Qt/QML/native warning count "
                                 "including teardown is zero");
    QFile out(prefix + QStringLiteral("-receipt.json"));
    if (!out.open(QIODevice::WriteOnly))
        return 4;
    out.write(
        QJsonDocument(
            QJsonObject{{"checks", results}, {"failures", failures}, {"warnings", int(warnings.count())}})
            .toJson());
    return failures ? 1 : 0;
}
