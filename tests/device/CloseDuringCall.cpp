// The window closed while the device has not answered a Command, a Service or a Batch: it waits,
// says so when that takes long, and closes only when it is known to be done. MIT.
#include "CloseDuringCall.hpp"
#include "App.hpp"
#include "DemoDevice.hpp"
#include "Device.hpp"
#include "DeviceServer.hpp"
#include "HeldLink.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <kddockwidgets/core/DockWidget.h>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QHash>
#include <QtCore/QThread>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QSignalSpy>
#include <cstdio>
#include <functional>

namespace {
namespace ux = telemetry::ux;
bool await(const std::function<bool()>& ready, int timeout = 20000)
{
    QElapsedTimer clock; clock.start();
    while (!ready() && clock.elapsed() < timeout) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
    return ready();
}
void settle(int milliseconds = 150) { (void)await([] { return false; }, milliseconds); }
QModelIndex endpoint(QAbstractItemModel* model, const QString& path)
{
    auto* tree = qobject_cast<ux::EndpointModel*>(model);
    return tree ? tree->indexOfPath(path) : QModelIndex{};
}
} // namespace

bool runCloseDuringCallCheck(telemetry_client::App& app, QQuickWindow& window, const QString& screenshot)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool good, const char* text) {
        if (!good) ++failed;
        std::printf("Close during call %s %u: %s\n", good ? "PASS" : "FAIL", ++checks, text);
        std::fflush(stdout);
        return good;
    };
#define REQUIRE(condition, text) do { if (!check(bool(condition), text)) return false; } while (false)
    auto* root = app.root();
    auto& connection = app.connection();
    auto& provider = app.device();
    const auto evaluate = [&](const char* text) {
        QQmlExpression code(qmlContext(root), root, QString::fromLatin1(text));
        return code.evaluate();
    };
    // The rich model: its Service actions/Sweep is answered after 2.5 s.
    demo::DemoDevice peer;
    HeldLink link;
    demo::DemoDevice::Options options;
    options.paused = true;
    options.profile = emulator::Profile::Rich;
    options.deviceId = QStringLiteral("CLOSE-DURING-CALL");
    const auto connects = [&] {
        return connection.connectTcpReference(QStringLiteral("127.0.0.1"), link.port()) &&
               await([&] { return connection.ready() && provider.connected() && !connection.busy() && !provider.busy(); });
    };
    REQUIRE(peer.start(options) && link.listen(peer.port()) && connects(), "a real localhost device is connected");
    evaluate("workspaceActions.allowChangesAction.trigger()");
    REQUIRE(provider.allowMutations(), "changes and calls are allowed");
    auto* asked = root->findChild<QObject*>(QStringLiteral("closeDuringCallDialog"));
    const auto text = [&](const char* name) {
        auto* label = root->findChild<QObject*>(QString::fromLatin1(name));
        return label ? label->property("text").toString() : QString();
    };
    const auto shown = [&] { return asked && asked->property("visible").toBool(); };
    const auto choose = [&](const char* name) {
        auto* button = root->findChild<QObject*>(QString::fromLatin1(name));
        return button && QMetaObject::invokeMethod(button, "clicked");
    };
    const auto front = [](const char* dock) {
        auto* found = KDDockWidgets::Core::DockWidget::byName(QString::fromLatin1(dock));
        return found && found->isOpen() && found->isCurrentTab();
    };
    const QString slowService = QStringLiteral("actions/Sweep"), command = QStringLiteral("control/Reset");
    const auto callsWith = [&](ux::DynamicConfiguratorProvider& by, const QString& service, const QHash<QString, QString>& request) {
        if (!by.selectEndpoint(endpoint(by.endpoints(), service)) || !await([&] { return !by.busy(); })) return false;
        auto* values = by.values();
        const auto top = values->index(0, 0);
        if (values->canFetchMore(top)) values->fetchMore(top);
        for (int row = 0; row < values->rowCount(top); ++row) {
            const auto index = values->index(row, 0, top);
            const auto text = request.value(values->data(index, ux::ValueModel::NameRole).toString());
            if (!text.isEmpty() && !by.setScalarText(index, text)) return false;
        }
        return by.callService() && by.busy();
    };
    const QHash<QString, QString> slowRequest{{QStringLiteral("FromHz"), QStringLiteral("10")}, {QStringLiteral("ToHz"), QStringLiteral("1000")},
                                              {QStringLiteral("Steps"), QStringLiteral("100")}};
    const auto callSlow = [&] { return callsWith(provider, slowService, slowRequest); };

    // A Service that takes 2.5 s: refused, asked about after a moment, with a way out.
    REQUIRE(callSlow(), "a Service that takes 2.5 s is called");
    const bool refused = !window.close() && window.isVisible();
    REQUIRE(check(refused, "closing the window is refused while it is not answered") && asked, "and there is a question for it");
    check(!shown(), "nothing is asked in the first moment");
    const bool came = await(shown, 1500);
    if (!came)
        std::printf("calling %d, waiting %d, busy %d, last %s\n", int(root->property("calling").toBool()),
                    int(root->property("closingAfterCall").toBool()), int(provider.busy()),
                    qPrintable(evaluate("JSON.stringify(sent)").toString()));
    REQUIRE(came && provider.busy(), "it is asked when the answer takes longer");
    std::printf("%s\n%s\n%s\n", qPrintable(asked->property("title").toString()), qPrintable(text("closeDuringCallText")),
                qPrintable(text("closeDuringCallNote")));
    check(asked->property("title").toString() == QStringLiteral("Waiting for a Service") &&
              text("closeDuringCallText") == QStringLiteral("The device has not answered %1 yet. The window closes when it does.").arg(slowService) &&
              text("closeDuringCallNote") ==
                  QStringLiteral("The device may have run it already. Closing now does not take it back and loses the answer."),
          "it says what is not answered, and that the device may have done it already");
    auto* wait = root->findChild<QObject*>(QStringLiteral("closeDuringCallWait"));
    check(wait && wait->property("accented").toBool() && wait->property("focus").toBool() &&
              wait->property("text").toString() == QStringLiteral("Wait for it to end"), "its default is to wait");
    if (!screenshot.isEmpty()) {
        settle();
        check(window.grabWindow().save(screenshot), "the question captured");
    }
    REQUIRE(choose("closeDuringCallCancel") && await([&] { return !shown(); }), "Cancel");
    REQUIRE(await([&] { return !provider.busy(); }), "the answer comes");
    settle(300);
    check(window.isVisible() && !root->property("quitting").toBool() && !root->property("closingAfterCall").toBool(),
          "and the window stays open");
    // Closed twice in the first moment it asks at once, and does not come back after Cancel.
    REQUIRE(callSlow() && !window.close() && !window.close() && shown() && choose("closeDuringCallCancel") && await([&] { return !shown(); }),
            "called again, closed twice, and Cancel");
    REQUIRE(!await(shown, 900) && provider.busy() && window.isVisible(), "the question does not come back by itself");
    REQUIRE(await([&] { return !provider.busy(); }), "the answer comes");
    // Refused, at once: not done, so the window stays, with why on the screen.
    evaluate("showDock(problemsDock); endpointDock.close()");
    REQUIRE(callsWith(provider, QStringLiteral("actions/Calibrate"), {}) && !window.close() && root->property("closingAfterCall").toBool(),
            "a Service the device refuses is called, and the window closed");
    REQUIRE(await([&] { return !provider.busy(); }), "the refusal comes");
    settle(300);
    check(window.isVisible() && !root->property("quitting").toBool() && !root->property("closingAfterCall").toBool() && !shown() &&
              front("telemetry.endpoint"), "the window stays open, with Details in front");
    // The answer is lost: the window stays too, with what is known of it.
    REQUIRE(callSlow() && !window.close() && await(shown, 1500) && choose("closeDuringCallWait") && await([&] { return !shown(); }) &&
            root->property("closingAfterCall").toBool() && window.isVisible(), "called again, and the user waits");
    REQUIRE(!window.close() && shown(), "closing once more shows the question at once");
    evaluate("showDock(problemsDock); endpointDock.close()");
    connection.disconnect();
    REQUIRE(await([&] { return !provider.busy(); }), "the connection ends before the answer");
    settle(300);
    check(window.isVisible() && !root->property("quitting").toBool() && !root->property("closingAfterCall").toBool() && !shown(),
          "nobody knows whether it was done: the window does not close");
    check(front("telemetry.endpoint"), "Details, where it says so, is in front");
    REQUIRE(connects(), "connected again");
    if (!provider.allowMutations()) evaluate("workspaceActions.allowChangesAction.trigger()");
    // A Batch with a Command in it, in the queue behind another panel's slow Service.
    QObject owner;
    auto* another = app.binding().createProvider(&owner);
    another->setAllowMutations(true);
    REQUIRE(await([&] { return another->connected(); }) && callsWith(*another, slowService, slowRequest), "another panel's Service takes 2.5 s");
    const auto added = provider.addBatchPaths({command});
    if (added.value(QStringLiteral("status")) != QStringLiteral("ok"))
        std::printf("%s\n", qPrintable(added.value(QStringLiteral("message")).toString()));
    REQUIRE(added.value(QStringLiteral("status")).toString() == QStringLiteral("ok") &&
            provider.executeBatch() && provider.batchPending(), "a Batch with a Command is executed after it");
    REQUIRE(check(!window.close() && window.isVisible(), "closing is refused while the Batch is not done") && await(shown, 1500),
            "and asked about");
    check(asked->property("title").toString() == QStringLiteral("Waiting for the Batch") &&
              text("closeDuringCallText") == QStringLiteral("The Batch is not done yet. The window closes when it is."), "in the Batch's words");
    REQUIRE(choose("closeDuringCallCancel") && await([&] { return !provider.batchPending(); }), "Cancel; it ends");
    settle(300);
    check(window.isVisible(), "the window is open");
    REQUIRE(provider.clearBatch(), "the Batch is emptied");
    // Values are written: from Details, from the Watchlist, and by a Batch of writes alone, and the
    // device's answer does not come. It may have them or not, so each is waited for.
    const auto gain = [&](const char* text) {
        auto* values = provider.values();
        const auto top = values->index(0, 0);
        if (values->canFetchMore(top)) values->fetchMore(top);
        for (int row = 0; row < values->rowCount(top); ++row)
            if (const auto index = values->index(row, 0, top); values->data(index, ux::ValueModel::NameRole).toString() == QStringLiteral("Gain"))
                return provider.setScalarText(index, QString::fromLatin1(text));
        return false;
    };
    const auto asksOf = [&](const char* title, const QString& words) {
        const bool kept = !window.close() && window.isVisible(), came = await(shown, 1500);
        std::printf("%s | %s | %s\n", qPrintable(asked->property("title").toString()), qPrintable(text("closeDuringCallText")),
                    qPrintable(text("closeDuringCallNote")));
        return kept && came && asked->property("title").toString() == QLatin1String(title) && text("closeDuringCallText") == words;
    };
    const QString config = QStringLiteral("device/Config"), member = config + QStringLiteral(".Gain");
    const auto writeWords = QStringLiteral("The device has not answered the write to %1 yet. The window closes when it does.").arg(member);
    REQUIRE(provider.selectEndpoint(endpoint(provider.endpoints(), config)) && await([&] { return !provider.busy(); }) && provider.refresh() &&
            await([&] { return !provider.busy(); }) && gain("3"), "a value is typed in Details");
    link.hold();
    REQUIRE(provider.apply() && provider.busy(), "and applied");
    REQUIRE(check(asksOf("Waiting for a write", writeWords) &&
                      text("closeDuringCallNote") == QStringLiteral("The device may have taken the value already, or not. Closing now does not take it "
                                                                    "back and loses the answer."),
                  "closing asks about the write") && choose("closeDuringCallCancel"), "Cancel");
    link.letGo();
    REQUIRE(await([&] { return !shown() && !provider.busy(); }), "it is answered");
    settle(300);
    check(window.isVisible() && !root->property("calling").toBool(), "and the window stays open");
    REQUIRE(provider.addWatchPaths({member}).value(QStringLiteral("added")).toInt() == 1, "the value is in the Watchlist");
    link.hold();
    REQUIRE(provider.writeWatch(0, QStringLiteral("4")) && provider.watchWriting(), "a value is written from the Watchlist");
    REQUIRE(check(asksOf("Waiting for a write", writeWords), "closing asks about that write too") && choose("closeDuringCallCancel"), "Cancel");
    link.letGo();
    REQUIRE(await([&] { return !shown() && !provider.watchWriting(); }), "it is answered");
    settle(300);
    const auto write = provider.addBatchPaths({config + QStringLiteral(" Gain=5 Enabled=true SamplePeriodMs=1000")});
    link.hold();
    REQUIRE(write.value(QStringLiteral("added")).toInt() == 1 && provider.executeBatch() && provider.batchPending(), "a Batch of one write is executed");
    REQUIRE(check(asksOf("Waiting for the Batch", QStringLiteral("The Batch is not done yet. The window closes when it is.")), "closing asks about the Batch") &&
            choose("closeDuringCallCancel"), "Cancel");
    link.letGo();
    REQUIRE(await([&] { return !shown() && !provider.batchPending(); }), "it ends");
    settle(300);
    REQUIRE(window.isVisible() && provider.clearBatch(), "the window is open, the Batch emptied");
    // A read is no Command: it does not keep the window, as before.
    REQUIRE(!root->property("calling").toBool() && provider.selectEndpoint(endpoint(provider.endpoints(), QStringLiteral("actions/Speed"))) &&
            await([&] { return !provider.busy(); }) && provider.refresh() && provider.busy(), "a Field is being read");
    check(!root->property("calling").toBool(), "which is nothing the device does");
    REQUIRE(await([&] { return !provider.busy(); }), "it is read");
    // A Command is answered at once: the window closes by itself, with no question.
    QSignalSpy questions(asked, SIGNAL(aboutToShow()));
    const auto commands = peer.commands();
    REQUIRE(provider.selectEndpoint(endpoint(provider.endpoints(), command)) && await([&] { return !provider.busy(); }) &&
            provider.executeCommand() && provider.busy(), "a Command that is answered at once is sent");
    const bool kept = !window.close() && window.isVisible();
    check(kept, "the window waits for its answer");
    REQUIRE(await([&] { return !window.isVisible(); }), "and closes when it has come");
    check(root->property("quitting").toBool() && !provider.busy() && peer.commands() == commands + 1 && questions.isEmpty(),
          "the Command was executed and answered, and nothing was asked");
    std::printf("Close during call: %u checks, %u failed\n", checks, failed);
    return failed == 0;
#undef REQUIRE
}
