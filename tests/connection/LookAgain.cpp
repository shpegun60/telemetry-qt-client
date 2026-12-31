// A connection that breaks off while its device is recorded is looked for by itself, in the real window: which device and
// where stands in the header and at the foot, with Stop looking beside it, and the recording goes on when it is back. Not
// after Stop or Disconnect, not for a device that nobody records, and no longer than somebody wants it. Another device, and
// one that does not say which one it is, end the looking. A device that comes and goes fills neither the Log nor the wire,
// and nothing that was written is ever written again. MIT.
#include "LookAgain.hpp"
#include "App.hpp"
#include "DemoDevice.hpp"
#include "device/HeldLink.hpp"
#include <Telemetry/UX/DynamicModels.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QThread>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <algorithm>
#include <cstdio>
#include <functional>

namespace ux = telemetry::ux;
using Identity = telemetry::integration::qt::ConnectionSession::IdentityState;

namespace {
bool await(const std::function<bool()>& done, int milliseconds = 15000)
{
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < milliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return done();
}
QModelIndex endpoint(const QAbstractItemModel& model, const QString& name, const QModelIndex& parent = {})
{
    for (int row = 0; row < model.rowCount(parent); ++row) {
        const auto index = model.index(row, 0, parent);
        if (index.data(ux::EndpointModel::IsEndpointRole).toBool() && index.data(ux::EndpointModel::NameRole).toString() == name)
            return index;
        if (const auto child = endpoint(model, name, index); child.isValid())
            return child;
    }
    return {};
}
QQuickItem* item(QQuickItem* parent, const QString& name)
{
    if (!parent || !parent->isVisible()) return nullptr;
    if (parent->objectName() == name) return parent;
    for (auto* child : parent->childItems())
        if (auto* found = item(child, name)) return found;
    return nullptr;
}
} // namespace

bool runLookAgainCheck(telemetry_client::App& app, QQuickWindow& window, const QString& artifactRoot, const QString& screenshot)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool right, const QString& what) {
        ++checks;
        failed += right ? 0 : 1;
        std::printf("look again %s: %s\n", right ? "PASS" : "FAIL", qPrintable(what));
        std::fflush(stdout);
        return right;
    };
    auto* root = app.root();
    auto* controller = root->findChild<QObject*>(QStringLiteral("connectionController"));
    auto& connection = app.connection();
    auto& provider = app.device();
    auto& recording = app.watchRecording();
    if (!check(controller != nullptr, QStringLiteral("the connection's controller is there"))) return false;
    demo::DemoDevice peer;
    demo::DemoDevice::Options options;
    options.paused = true;
    options.deviceId = QStringLiteral("LOOK-AGAIN");
    options.deviceName = QStringLiteral("Pump 3");
    if (!check(peer.start(options), QStringLiteral("a device listens"))) return false;
    const auto same = options;
    HeldLink link;
    if (!check(link.listen(peer.port()), QStringLiteral("and a link to it"))) return false;
    const auto where = QStringLiteral("127.0.0.1:%1").arg(link.port());
    const auto looked = QStringLiteral("Pump 3 on ") + where;

    const auto tcp = QStringLiteral("tcp");
    const QVariantMap at{{QStringLiteral("host"), QStringLiteral("127.0.0.1")}, {QStringLiteral("port"), int(link.port())}};
    const auto select = [&](const QVariantMap& settings) {
        QVariant done;
        QMetaObject::invokeMethod(controller, "select", Q_RETURN_ARG(QVariant, done), Q_ARG(QVariant, tcp), Q_ARG(QVariant, settings));
        return done.toBool();
    };
    const auto connectNow = [&] {
        QVariant done;
        QMetaObject::invokeMethod(controller, "connectSelected", Q_RETURN_ARG(QVariant, done));
        return done.toBool();
    };
    const auto known = [&] { return connection.ready() && provider.connected() && connection.identityState() != Identity::Reading && !app.deviceFiles().loading(); };
    const auto looking = [&] { return controller->property("looking").toBool(); };
    const auto lines = [&] { return app.eventLog().rowCount(); };
    const auto newest = [&](int count) {
        QStringList out;
        for (int row = count - 1; row >= 0; --row) out << app.eventLog().index(row, 0).data(ux::LogModel::LineRole).toString();
        return out;
    };
    auto* top = window.contentItem()->parentItem() ? window.contentItem()->parentItem() : window.contentItem();
    const auto text = [&](const char* name) {
        auto* found = item(top, QLatin1String(name));
        return found ? found->property("text").toString().remove(QLatin1Char('&')) : QString();
    };
    const auto press = [&](const char* name) {
        auto* found = item(top, QLatin1String(name));
        if (!found || !found->isEnabled() || found->width() <= 0) return false;
        window.requestActivate();
        if (!QTest::qWaitForWindowActive(&window)) return false;
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, found->mapToScene({found->width() / 2, found->height() / 2}).toPoint());
        return true;
    };
    // How often a connection was asked for, and whether the words ever went away between two tries.
    int tries = 0;
    bool wasConnecting = false, flickered = false, watched = false;
    QObject wired;
    QObject::connect(&connection, &telemetry::integration::qt::ConnectionSession::stateChanged, &wired, [&] {
        tries += connection.connecting() && !wasConnecting;
        wasConnecting = connection.connecting();
        flickered = flickered || (watched && !connection.ready() && (!looking() || !text("connectionState").startsWith(QStringLiteral("Looking for "))));
    });
    const auto goes = [&] {
        peer.stop();
        return await([&] { return !connection.ready() && !recording.busy(); });
    };
    const auto comes = [&] {
        const bool there = peer.start(options);
        link.leadTo(peer.port());
        return there;
    };
    const auto records = [&](int more, int milliseconds = 30000) {
        const auto saved = recording.committed().toLongLong();
        return await([&] { return recording.busy() && provider.watchActive() && recording.committed().toLongLong() >= saved + more; }, milliseconds);
    };
    // Nothing is asked for in a while in which it would have been.
    const auto still = [&] {
        const auto before = tries;
        return !await([&] { return tries != before || looking() || recording.busy(); }, 3500);
    };
    const auto picture = [&](const char* name) {
        if (screenshot.isEmpty()) return;
        QTest::qWait(150);
        check(window.grabWindow().save(QFileInfo(screenshot).absolutePath() + QStringLiteral("/looks-%1.png").arg(QLatin1String(name))), QStringLiteral("a picture"));
    };
    if (!check(select(at) && connectNow() && await(known), QStringLiteral("connected to Pump 3"))) return false;
    QVariant opened;
    QMetaObject::invokeMethod(root, "activateProject", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, QDir(artifactRoot).filePath(QStringLiteral("Looks/Looks.tproj"))), Q_ARG(QVariant, true));
    check(opened.toBool() && await([&] { return app.project().active() && known() && !root->property("projectChanging").toBool(); }), QStringLiteral("a project is open"));
    const auto writes = peer.writes(), commands = peer.commands(), services = peer.services();
    for (const auto& name : {QStringLiteral("Voltage"), QStringLiteral("Counter")})
        check(provider.addWatchMany({QVariant::fromValue(endpoint(*provider.endpoints(), name))}).value(QStringLiteral("added")).toInt() == 1, name + QStringLiteral(" is watched"));
    provider.setWatchIntervalMs(20);
    // Not recorded: nobody looks for it.
    check(goes() && still() && recording.awaiting().isEmpty(), QStringLiteral("a device that nobody records goes, and is not looked for"));
    check(comes() && connectNow() && await(known), QStringLiteral("connected by hand"));
    const auto start = [&] { return QMetaObject::invokeMethod(root, "startRecordedWatch", Q_ARG(QVariant, true)) && records(5); };
    if (!check(start(), QStringLiteral("it is recorded: %1; %2 watched").arg(recording.status()).arg(provider.watchCount()))) return false;
    const auto run = recording.runId();

    // Three seconds.
    auto before = lines();
    tries = 0;
    check(goes() && await(looking), QStringLiteral("it goes, and is looked for"));
    watched = true;
    check(await([&] { return recording.awaiting() == QStringLiteral("Looking for %1… The recording goes on when the device is back.").arg(looked); }) &&
              text("statusRecordingText") == recording.awaiting(), QStringLiteral("the foot says for which one, and where: ") + recording.awaiting());
    check(text("connectionState") == QStringLiteral("Looking for %1…").arg(looked) && text("connectButton") == QStringLiteral("Stop looking") &&
              text("statusStopLooking") == QStringLiteral("Stop looking"), QStringLiteral("so does the header, and both offer to stop it"));
    check(recording.error().endsWith(QStringLiteral(" It goes on when the device is back.")), QStringLiteral("and Problems: ") + recording.error());
    picture("wide");
    const auto size = window.size();
    window.resize(900, size.height());
    picture("900");
    auto* stop = item(top, QStringLiteral("statusStopLooking"));
    auto* letGo = item(top, QStringLiteral("statusRecordingLetGo"));
    check(stop && letGo && letGo->mapToItem(top, {letGo->width(), 0}).x() <= 900, QStringLiteral("both links are there at 900 px"));
    window.resize(size);
    // Start, pressed meanwhile: whoever pressed is answered, and Problems keeps what the recording says of itself.
    const auto problem = [&] {
        auto& problems = app.problems();
        for (int row = 0; row < problems.rowCount(); ++row)
            if (problems.index(row, 0).data(ux::ProblemsModel::KeyRole).toString() == QStringLiteral("recording.storage"))
                return problems.index(row, 0).data(ux::ProblemsModel::TextRole).toString();
        return QString();
    };
    QMetaObject::invokeMethod(root, "startRecordedWatch", Q_ARG(QVariant, true));
    auto* answer = root->findChild<QObject*>(QStringLiteral("projectErrorDialog"));
    check(answer && await([&] { return answer->property("opened").toBool(); }) && answer->property("message").toString() == QStringLiteral("Connect to a device first."),
          QStringLiteral("Start is answered"));
    check(problem() == recording.error() && problem().endsWith(QStringLiteral(" It goes on when the device is back.")), QStringLiteral("and Problems still says: ") + problem());
    if (answer) QMetaObject::invokeMethod(answer, "close");
    // What somebody types into the panel meanwhile is his: no try writes over it.
    check(select({{QStringLiteral("host"), QStringLiteral("10.0.0.9")}, {QStringLiteral("port"), 4711}}), QStringLiteral("another address is being typed"));
    (void)await([] { return false; }, 3000);
    check(comes() && records(5) && recording.runId() == run, QStringLiteral("it is back, and the same run goes on"));
    watched = false;
    check(!flickered && !looking() && tries >= 1 && tries <= 4, QStringLiteral("after %1 tries, and the words never went away").arg(tries));
    check(controller->property("selectedSettings").value<QJSValue>().toVariant().toMap().value(QStringLiteral("port")).toInt() == 4711,
          QStringLiteral("what was typed stands as it was"));
    std::printf("  %s\n", qPrintable(newest(lines() - before).join(QStringLiteral("\n  "))));
    check(lines() - before <= 5, QStringLiteral("%1 lines in the Log").arg(lines() - before));
    check(select(at), QStringLiteral("the device's address again"));

    // Ten times, as fast as it is found again.
    before = lines();
    tries = 0;
    QElapsedTimer clock;
    clock.start();
    bool all = true;
    quint64 most = 0; // requests of one return, from the connection to the first reading: the device counts from its start
    for (int i = 0; i < 10; ++i) {
        all = all && goes() && comes() && records(1, 60000) && recording.runId() == run;
        most = std::max(most, quint64(peer.requests()));
    }
    std::printf("  ten times in %.0f s, %d tries\n  %s\n", double(clock.elapsed()) / 1000, tries, qPrintable(newest(lines() - before).join(QStringLiteral("\n  "))));
    check(all, QStringLiteral("it comes and goes ten times, and the run is one"));
    check(most > 0 && most < 60, QStringLiteral("each time it is back it is asked %1 requests at most before its first reading").arg(most));
    // The pauses do not begin anew with a connection that does not hold: 1, 2, 5, then 10 s.
    check(clock.elapsed() > 60000 && tries <= 25, QStringLiteral("it is not asked for more often than every ten seconds in the end"));
    check(lines() - before <= 3, QStringLiteral("the Log has %1 lines of it").arg(lines() - before));
    check(app.recordedTraces().runs().size() == 1, QStringLiteral("and the list one run"));

    // Another one is there, with an ID of its own: it is connected, nothing goes on, and nobody looks any more.
    options.deviceId = QStringLiteral("ANOTHER-ONE");
    options.deviceName = QStringLiteral("Pump 4");
    check(goes() && comes() && await(known, 30000) && await([&] { return !looking() && recording.awaiting().isEmpty(); }) && still() && connection.ready(),
          QStringLiteral("another device is there: connected, not recorded"));
    check(app.eventLog().newest().contains(QStringLiteral("this is Pump 4, ID ANOTHER-ONE, and what was recorded is Pump 3")), app.eventLog().newest());
    check(problem().contains(QStringLiteral(" It does not go on: this is Pump 4, ID ANOTHER-ONE, and what was recorded is Pump 3")), QStringLiteral("Problems says why, too: ") + problem());
    // One that does not say which one it is: it is asked.
    options = same;
    QMetaObject::invokeMethod(controller, "endConnection");
    check(await([&] { return !connection.ready() && !connection.busy(); }) && still(), QStringLiteral("Disconnect: nothing is looked for"));
    peer.stop();
    check(comes() && connectNow() && await(known) && start(), QStringLiteral("Pump 3 is recorded again"));
    options.withoutId = true;
    check(goes() && comes() && await([&] { return recording.asks(); }, 30000) && !looking() && !provider.watchActive(), QStringLiteral("one without an ID is there: connected, and asked about"));
    check(recording.awaiting().startsWith(QStringLiteral("Is this the device that was recorded until ")), recording.awaiting());
    QMetaObject::invokeMethod(controller, "endConnection");
    check(await([&] { return !connection.ready() && !connection.busy(); }) && still() && !recording.awaiting().isEmpty(), QStringLiteral("Disconnect under the question: nothing is looked for, and the recording waits"));
    check(connectNow() && await([&] { return recording.asks(); }), QStringLiteral("connected by hand it is asked about again"));
    // It goes while it is asked about: the recording waits still, so it is looked for.
    options = same;
    check(goes() && await(looking), QStringLiteral("it goes under the question, and is looked for"));
    check(comes() && records(5), QStringLiteral("Pump 3 is found"));
    // And before the recording has gone on, as soon as it is connected.
    QMetaObject::Connection cut;
    cut = QObject::connect(&connection, &telemetry::integration::qt::ConnectionSession::stateChanged, &wired, [&] {
        if (!connection.ready()) return;
        QObject::disconnect(cut);
        QMetaObject::invokeMethod(&wired, [&] { peer.stop(); }, Qt::QueuedConnection);
    });
    check(goes() && comes() && await([&] { return !cut; }, 30000) && await([&] { return !connection.ready(); }) && await(looking), QStringLiteral("it goes the moment it is connected, and is looked for still"));
    check(comes() && records(5), QStringLiteral("and found"));

    // Ended by a person: between two tries, in the middle of one, by the recording's own Stop, and by Don't go on.
    // The connection is still gone then: nothing was resolved.
    const auto resolved = [&] {
        int count = 0;
        for (const auto& line : newest(lines())) count += line.contains(QStringLiteral("Resolved: "));
        return count;
    };
    int before_it = 0;
    const auto ended = [&](const char* what) {
        const bool good = await([&] { return !looking() && !connection.connecting(); }) && still();
        check(good, QString::fromUtf8(what) + QStringLiteral(": nothing is looked for any more"));
        check(resolved() == before_it, QString::fromUtf8(what) + QStringLiteral(": and nothing is said to be resolved"));
    };
    const auto again = [&] { return comes() && connectNow() && await(known) && await([&] { return recording.busy(); }, 1000) ? records(1) : start(); };
    before_it = resolved();
    check(goes() && await(looking) && press("connectButton"), QStringLiteral("Stop looking in the header"));
    ended("between two tries");
    check(recording.awaiting() == QStringLiteral("The recording goes on once you connect to the device again."), recording.awaiting());
    check(again() && recording.runId() != run, QStringLiteral("connected by hand it goes on"));
    const auto second = recording.runId();
    before_it = resolved();
    check(goes() && await(looking), QStringLiteral("it goes once more"));
    check(await([&] { return connection.connecting(); }) && press("statusStopLooking"), QStringLiteral("Stop looking at the foot, in the middle of a try"));
    ended("in the middle of a try");
    check(again() && recording.runId() == second, QStringLiteral("and by hand it goes on"));
    before_it = resolved();
    check(goes() && await(looking) && QMetaObject::invokeMethod(root, "stopRecordedWatch"), QStringLiteral("the recording is stopped"));
    ended("Stop");
    check(recording.awaiting().isEmpty() && again() && recording.runId() != second, QStringLiteral("the next one is another run"));
    // A person connects elsewhere while a try is under way: the try gives way, and that one is looked for no more.
    demo::DemoDevice other;
    auto another = same;
    another.deviceId = QStringLiteral("OTHER-PUMP");
    another.deviceName = QStringLiteral("Pump 5");
    check(other.start(another) && goes() && await([&] { return looking() && connection.connecting(); }) && text("connectionState") == QStringLiteral("Looking for %1…").arg(looked), QStringLiteral("a try is under way"));
    check(select({{QStringLiteral("host"), QStringLiteral("127.0.0.1")}, {QStringLiteral("port"), int(other.port())}}) && connectNow() && await(known) && connection.deviceName() == another.deviceName && !looking(),
          QStringLiteral("Connect to Pump 5 in the middle of it"));
    check(await([&] { return recording.awaiting().isEmpty(); }) && !recording.busy() && app.eventLog().newest().contains(QStringLiteral("this is Pump 5")), app.eventLog().newest());
    QMetaObject::invokeMethod(controller, "endConnection");
    check(await([&] { return !connection.ready() && !connection.busy(); }) && select(at) && again(), QStringLiteral("back at Pump 3, recorded"));
    before_it = resolved();
    check(goes() && await(looking) && press("statusRecordingLetGo"), QStringLiteral("Don't go on"));
    ended("Don't go on");
    check(again(), QStringLiteral("recorded again"));
    before_it = resolved();
    check(goes() && await([&] { return looking() && connection.connecting(); }) && QMetaObject::invokeMethod(root, "stopRecordedWatch") && comes(),
          QStringLiteral("the recording is stopped in the middle of a try, and the device is there a moment later"));
    ended("Stop in the middle of a try");
    check(!connection.ready() && connectNow() && await(known) && start(), QStringLiteral("connected by hand, and recorded once more"));

    // For good, or nearly so: half a minute more says the same as an hour, for the pauses are ten seconds by then.
    before = lines();
    tries = 0;
    check(goes() && await(looking), QStringLiteral("it goes for good"));
    (void)await([] { return false; }, 40000);
    std::printf("  %d tries in 40 s\n  %s\n", tries, qPrintable(newest(lines() - before).join(QStringLiteral("\n  "))));
    check(looking() && tries >= 3 && tries <= 6 && lines() - before <= 3, QStringLiteral("it is looked for still, with %1 lines in the Log").arg(lines() - before));
    check(comes() && records(5, 20000), QStringLiteral("after forty seconds it is back, and recorded"));
    check(peer.writes() == writes && peer.commands() == commands && peer.services() == services, QStringLiteral("nothing was written or called in all of this"));
    QMetaObject::invokeMethod(root, "stopRecordedWatch");
    check(await([&] { return !recording.busy(); }), QStringLiteral("stopped"));
    check(app.warnings() == 0, QStringLiteral("no QML warnings"));
    std::printf("Look again: %u checks, %u failures\n", checks, failed);
    return failed == 0;
}
