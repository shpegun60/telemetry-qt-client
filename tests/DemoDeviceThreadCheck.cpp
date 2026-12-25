// The emulated device keeps producing while the GUI thread is busy. A real
// device does: nothing the window does can stop it. Here a client watches two
// Fields pushed every 20 ms, and the GUI thread (this one) sleeps for 500 ms in
// the middle of the run. The client lives on a thread of its own, as a real
// client's link reader does, so its arrival times are the arrival times. The
// device's own record of itself (DeviceStats, read from this thread without
// touching the device) and what the client received are held to:
//   1. no step over 50 ms: no two pushes more than 50 ms apart on the device's
//      clock, and none on the client's (its arrival times); the Counter, which
//      steps every 100 ms, keeps its own limit of 150 ms between steps. It
//      must also have stepped (at least 12 times in the run), its last step
//      must be within 150 ms of the end of the watch, and the last push's
//      Counter must be above the first's: a frozen simulation fails here;
//   2. no loss: every push the device sent reaches the client, and there is no
//      hole in the sequence numbers. The device's count and the client's may
//      differ by up to two pushes at the end of the watch: those are in flight,
//      not proven lost or delivered;
//   3. no reordering, no duplicate: the sequence rises by exactly one, the
//      arrival times and the Counter never go backwards;
//   4. every push complete: both Fields, Ok, of the sizes they have;
//   5. a name a client gives the device, still waiting to be noticed by the
//      window, does not overwrite the name the window gave it afterwards;
//   6. a sample period a client writes holds from that write on, not from the
//      end of a step begun under the one before, which may be a minute long.
// A device whose timers and server live on the GUI thread produces nothing
// during the stall. MIT.
#include "DemoDevice.hpp"
#include "Device.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <Telemetry/UX/QtConnectionBinding.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QMetaObject>
#include <QtCore/QTextStream>
#include <QtCore/QThread>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <vector>

namespace {
using Session = telemetry::integration::qt::ConnectionSession;

bool await(const std::function<bool()>& ready, int timeoutMs = 15000)
{
    QElapsedTimer time;
    time.start();
    while (!ready() && time.elapsed() < timeoutMs) {
        QCoreApplication::processEvents();
        QThread::msleep(1);
    }
    return ready();
}

std::uint64_t steadyNowNs()
{
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

namespace ux = telemetry::ux;
QModelIndex endpoint(QAbstractItemModel* model, const QString& path, const QModelIndex& parent = {})
{
    for (int row = 0; row < model->rowCount(parent); ++row) {
        const auto index = model->index(row, 0, parent);
        if (index.data(ux::EndpointModel::IsEndpointRole).toBool() && index.data(ux::EndpointModel::PathRole).toString() == path)
            return index;
        if (const auto found = endpoint(model, path, index); found.isValid())
            return found;
    }
    return {};
}

struct Push {
    std::uint32_t sequence = 0, missed = 0;
    bool complete = false;
    std::uint64_t counter = 0;
    qint64 arrivalNs = 0;
};
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    int failed = 0;
    const auto verdict = [&](const char* what, bool good) {
        QTextStream(stdout) << what << ": " << (good ? "ok" : "FAIL") << Qt::endl;
        failed += good ? 0 : 1;
        return good;
    };

    demo::DemoDevice device;
    demo::DemoDevice::Options options;
    options.profile = emulator::Profile::Basic;
    if (!device.start(options) || device.samplePeriodMs() != 100) {
        QTextStream(stderr) << "the device did not start" << Qt::endl;
        return 2;
    }
    // The client: a session on a thread of its own, called through blocking queued calls.
    QThread clientThread;
    clientThread.start();
    QObject home;
    home.moveToThread(&clientThread);
    const auto onClient = [&](const std::function<void()>& call) {
        QMetaObject::invokeMethod(&home, call, Qt::BlockingQueuedConnection);
    };
    Session* session = nullptr;
    bool connected = false;
    onClient([&] {
        session = new Session; // no parent: it lives on the client thread
        connected = session->connectTcpReference(QStringLiteral("127.0.0.1"), device.port());
    });
    const auto clientReady = [&] {
        bool ready = false;
        onClient([&] { ready = session->ready() && session->pushSupported() && session->renamable(); });
        return ready;
    };
    if (!connected || !await(clientReady)) {
        QTextStream(stderr) << "the client did not connect" << Qt::endl;
        return 2;
    }

    std::mutex lock;
    std::vector<Push> pushes;
    const std::array<std::uint32_t, 2> ids{0, 3}; // measure/Voltage (f32), measure/Counter (u64)
    device.stats().reset();
    bool watching = false;
    onClient([&] {
        watching = session->watch(ids, Session::WatchOptions::every(20), [&](const auto& event, qint64 arrival) {
            Push push;
            push.sequence = event.sequence;
            push.missed = event.missed;
            push.arrivalNs = arrival;
            bool complete = true;
            std::size_t n = 0;
            for (const auto item : event.items) {
                const bool counter = n == 1;
                complete = complete && n < 2 && item.id == ids[n] &&
                           item.status == telemetry::protocol::encoded::read_many::ItemStatus::Ok &&
                           item.payload.size() == (counter ? 8u : 4u);
                if (counter && item.payload.size() == 8)
                    std::memcpy(&push.counter, item.payload.data(), 8);
                ++n;
            }
            push.complete = complete && n == 2;
            const std::lock_guard guard(lock);
            pushes.push_back(push);
        });
    });
    const auto taken = [&] {
        const std::lock_guard guard(lock);
        return pushes.size();
    };
    if (!watching || !await([&] { return taken() >= 5; })) {
        QTextStream(stderr) << "the watch did not start" << Qt::endl;
        return 2;
    }
    // A normal run, then the stall, then a normal run again. The window's events
    // keep running in the normal parts, as a window's do.
    const auto runFor = [&](int ms) {
        QElapsedTimer run;
        run.start();
        while (run.elapsed() < ms)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    };
    runFor(500);
    QThread::msleep(500); // the window busy: a project opening, five Plots under a drag
    runFor(500);

    const auto stoppedAt = steadyNowNs();
    const auto lastTick = device.stats().lastTickNs.load();
    const auto lastTickBeforeStop = lastTick < stoppedAt ? stoppedAt - lastTick : 0;
    onClient([&] { session->stopWatching(); });
    // The device stops pushing: its count holds for a quarter of a second.
    auto last = device.stats().pushes.load();
    QElapsedTimer quiet;
    quiet.start();
    while (quiet.elapsed() < 250) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        if (const auto now = device.stats().pushes.load(); now != last) {
            last = now;
            quiet.restart();
        }
    }
    const auto sent = device.stats().pushes.load();
    const auto ticks = device.stats().ticks.load();
    const auto pushGapMs = device.stats().pushGapMaxNs.load() / 1e6;
    const auto tickGapMs = device.stats().tickGapMaxNs.load() / 1e6;
    std::vector<Push> got;
    {
        const std::lock_guard guard(lock);
        got = pushes;
    }
    double arrivalGapMs = 0;
    for (std::size_t i = 1; i < got.size(); ++i)
        arrivalGapMs = std::max(arrivalGapMs, static_cast<double>(got[i].arrivalNs - got[i - 1].arrivalNs) / 1e6);
    QTextStream(stdout) << "Device sent " << sent << " pushes, the client took " << got.size() << "; Counter stepped "
                        << ticks << " times, the last " << lastTickBeforeStop / 1e6 << " ms before the watch stopped\n"
                        << "Longest gap between pushes: " << pushGapMs << " ms on the device's clock, " << arrivalGapMs
                        << " ms on the client's (limit 50 ms); between Counter steps " << tickGapMs
                        << " ms (they are 100 ms apart: limit 150 ms); a 500 ms stall of the GUI thread in the run"
                        << Qt::endl;

    verdict("1. no step over 50 ms (pushes, both clocks; Counter 150 ms), the Counter running",
            pushGapMs <= 50.0 && arrivalGapMs <= 50.0 && tickGapMs <= 150.0 && ticks >= 12 &&
                lastTickBeforeStop <= 150000000ull && !got.empty() && got.back().counter > got.front().counter);
    verdict("2. no loss, no hole (a tail of at most 2 pushes is in flight, not proven)",
            got.size() > 40 && got.size() <= sent && sent - got.size() <= 2);
    bool order = true, complete = true;
    for (std::size_t i = 0; i != got.size(); ++i) {
        order = order && got[i].sequence == i + 1 && got[i].missed == 0;
        if (i)
            order = order && got[i].arrivalNs >= got[i - 1].arrivalNs && got[i].counter >= got[i - 1].counter;
        complete = complete && got[i].complete;
    }
    verdict("3. no reordering, no duplicate, time and Counter never backwards", order);
    verdict("4. every push complete", complete);

    // A rename by a client whose notice is still queued for the window, then the
    // window's own name. The client is on its own thread and this one handles no
    // events until the device serves the client's name, so the notice is waiting
    // when the window sets the next.
    const QString clientName = QStringLiteral("Named by a client");
    const QString windowName = QStringLiteral("Named by the window");
    bool renaming = false;
    onClient([&] { renaming = session->rename(clientName); });
    QElapsedTimer waited;
    waited.start();
    while (renaming && device.servedName() != clientName && waited.elapsed() < 10000)
        QThread::msleep(2);
    const bool servedClientName = device.servedName() == clientName;
    device.setDeviceName(windowName);
    runFor(500);
    verdict("5. a queued rename does not overwrite a newer name",
            renaming && servedClientName && device.deviceName() == windowName && device.servedName() == windowName);

    onClient([&] {
        session->disconnect();
        delete session;
        session = nullptr;
    });
    clientThread.quit();
    clientThread.wait();

    // Two writes of the period, a minute and then 5 ms, as Details makes them.
    {
        Session second;
        ux::QtConnectionBinding binding(&second);
        binding.setMutationsAllowed(true);
        auto& provider = *binding.createProvider(&binding);
        const auto setPeriod = [&](int milliseconds) {
            int finished = 0;
            bool confirmed = false;
            const auto link = QObject::connect(&provider, &ux::DynamicConfiguratorProvider::applyFinished, &provider, [&](bool good) {
                ++finished;
                confirmed = good;
            });
            const auto config = endpoint(provider.endpoints(), QStringLiteral("device/Config"));
            bool good = provider.selectEndpoint(config) && provider.refresh() && await([&] { return !provider.busy(); });
            provider.setAllowMutations(true);
            good = good && provider.beginEdit();
            auto* values = provider.values();
            const auto whole = values->index(0, 0);
            if (values->canFetchMore(whole))
                values->fetchMore(whole);
            for (int row = 0; good && row < values->rowCount(whole); ++row)
                if (const auto at = values->index(row, 0, whole); at.data(ux::ValueModel::NameRole).toString() == QStringLiteral("SamplePeriodMs"))
                    good = provider.setScalarText(at, QString::number(milliseconds));
            good = good && provider.apply() && await([&] { return finished == 1; }) && confirmed;
            if (!good)
                QTextStream(stderr) << "the period was not written: " << provider.selection() << ", " << provider.statusText() << Qt::endl;
            QObject::disconnect(link);
            return good && device.samplePeriodMs() == milliseconds;
        };
        const bool ready = second.connectTcpReference(QStringLiteral("127.0.0.1"), device.port()) &&
                           await([&] { return second.ready() && provider.connected() && !provider.busy(); });
        const bool slow = ready && setPeriod(60000);
        runFor(300); // the step under way, a tenth of a second long, ends
        const auto before = device.stats().ticks.load();
        const bool fast = slow && setPeriod(5);
        runFor(500);
        const auto steps = device.stats().ticks.load() - before;
        QTextStream(stdout) << "The period written, 60000 ms and then 5: " << steps << " steps in the half second after" << Qt::endl;
        verdict("6. a shorter sample period holds at once", slow && fast && steps >= 20);
        second.disconnect();
        runFor(100);
    }
    device.stop();
    QTextStream(stdout) << "Demo device thread: " << (failed ? "FAIL" : "PASS") << Qt::endl;
    return failed ? 1 : 0;
}
