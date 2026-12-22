// The emulated device keeps producing while the GUI thread is busy. A real
// device does: nothing the window does can stop it. Here a client watches two
// Fields pushed every 20 ms, the GUI thread (this one) sleeps for 500 ms in the
// middle of the run, and the device's own record of itself (DeviceStats, read
// from this thread without touching the device) and what the client received
// are held to:
//   1. no step over 50 ms: no two pushes more than 70 ms apart on the
//      device's clock, no two Counter steps more than 150 ms apart (they are
//      100 ms apart);
//   2. no loss: every push the device sent reaches the client - the client's
//      count is the device's, to the one or two in flight when the watch ends -
//      and no hole in the sequence numbers;
//   3. no reordering, no duplicate: the sequence rises by exactly one, the
//      arrival times and the Counter never go backwards;
//   4. every push complete: both Fields, Ok, of the sizes they have.
// A device whose timers and server live on the GUI thread produces nothing
// during the stall. MIT.
#include "DemoDevice.hpp"
#include "Device.hpp"
#include "DeviceServer.hpp"
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QTextStream>
#include <QtCore/QThread>
#include <array>
#include <cstring>
#include <vector>
#include <cstdlib>
#include <functional>

namespace {
int checks = 0;
void check(bool good, const char* condition, int line)
{
    ++checks;
    if (!good) {
        QTextStream(stderr) << "Demo device thread FAIL " << line << ": " << condition << Qt::endl;
        std::abort();
    }
}
#define CHECK(condition) check(bool(condition), #condition, __LINE__)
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
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    demo::DemoDevice device;
    demo::DemoDevice::Options options;
    options.profile = emulator::Profile::Basic;
    CHECK(device.start(options));
    CHECK(device.samplePeriodMs() == 100);
    telemetry::integration::qt::ConnectionSession session;
    CHECK(session.connectTcpReference(QStringLiteral("127.0.0.1"), device.server()->port()));
    CHECK(await([&] { return session.ready() && session.pushSupported(); }));

    struct Push {
        std::uint32_t sequence = 0, missed = 0;
        std::size_t items = 0;
        bool complete = false;
        std::uint64_t counter = 0;
        qint64 arrivalNs = 0;
    };
    std::vector<Push> pushes;
    const std::array<std::uint32_t, 2> ids{0, 3}; // measure/Voltage (f32), measure/Counter (u64)
    device.stats().reset();
    CHECK(session.watch(ids, telemetry::integration::qt::ConnectionSession::WatchOptions::every(20),
                        [&](const auto& event, qint64 arrival) {
                            Push push;
                            push.sequence = event.sequence;
                            push.missed = event.missed;
                            push.arrivalNs = arrival;
                            bool complete = true;
                            std::size_t n = 0;
                            for (const auto item : event.items) {
                                const bool counter = n == 1;
                                complete = complete && item.id == ids[n < 2 ? n : 0] && n < 2 &&
                                           item.status == telemetry::protocol::encoded::read_many::ItemStatus::Ok &&
                                           item.payload.size() == (counter ? 8u : 4u);
                                if (counter && item.payload.size() == 8)
                                    std::memcpy(&push.counter, item.payload.data(), 8);
                                ++n;
                            }
                            push.items = n;
                            push.complete = complete && n == 2;
                            pushes.push_back(push);
                        }));
    CHECK(await([&] { return pushes.size() >= 5; }));
    // A normal run, then the stall, then a normal run again.
    QElapsedTimer run;
    run.start();
    while (run.elapsed() < 500)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    QThread::msleep(500); // the window busy: a project opening, five Plots under a drag
    run.restart();
    while (run.elapsed() < 500)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);

    session.stopWatching();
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
    const auto gapMs = device.stats().pushGapMaxNs.load() / 1000000.0;
    const auto tickMs = device.stats().tickGapMaxNs.load() / 1000000.0;
    QTextStream(stdout) << "Device sent " << sent << " pushes, the client took " << pushes.size()
                        << "; longest gap between pushes " << gapMs << " ms, between Counter steps " << tickMs
                        << " ms (a 500 ms stall of the GUI thread in the run)" << Qt::endl;

    // Each item is judged whole and reported, so a red run says which fail.
    bool steps = gapMs <= 70.0 && tickMs <= 150.0;
    bool loss = pushes.size() > 40 && pushes.size() <= sent && sent - pushes.size() <= 3;
    bool order = true, complete = true;
    for (std::size_t i = 0; i != pushes.size(); ++i) {
        order = order && pushes[i].sequence == i + 1 && pushes[i].missed == 0;
        if (i)
            order = order && pushes[i].arrivalNs >= pushes[i - 1].arrivalNs && pushes[i].counter >= pushes[i - 1].counter;
        complete = complete && pushes[i].complete;
    }
    const auto verdict = [](bool good) { return good ? "ok" : "FAIL"; };
    QTextStream(stdout) << "1. no step over 50 ms: " << verdict(steps) << "\n2. no loss, no hole: " << verdict(loss)
                        << "\n3. no reordering, no duplicate, time and Counter never backwards: " << verdict(order)
                        << "\n4. every push complete: " << verdict(complete) << Qt::endl;
    checks += 4;
    const bool good = steps && loss && order && complete;

    session.disconnect();
    device.stop();
    QTextStream(stdout) << "Demo device thread: " << (good ? "PASS" : "FAIL") << Qt::endl;
    return good ? 0 : 1;
}
