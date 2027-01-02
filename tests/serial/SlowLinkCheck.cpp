// What the window says when the line is the slow part: a model of about 1,000
// Fields over 115,200 baud, so its descriptor takes seconds to come, a cycle of
// the Watchlist longer than its interval, and a file minutes. MIT.
#include "Checks.hpp"
#include "EmulatedBench.hpp"
#include "App.hpp"

#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <Telemetry/UX/TraceView.hpp>
#include <Telemetry/UX/WatchTraces.hpp>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QRegularExpression>
#include <QtCore/QTemporaryDir>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <algorithm>
#include <cmath>

namespace telemetry_client::checks {
namespace {
namespace ux = telemetry::ux;

// The line's own speed: ten bits a byte.
constexpr double lineBytesPerSecond = 11520;

bool near(double said, double measured, double part) { return std::abs(said - measured) <= part * measured; }
} // namespace

bool checkSlowLink(Tally& check, const QString& pictures)
{
    const auto port = ownNamed("COM6", "/dev/ttyACM0");
    const PortEntry stlink{port, QStringLiteral("STMicroelectronics STLink Virtual COM Port"), true};
    QTemporaryDir home;
    SerialBench bench;
    bench.plug(stlink, {.peer = {.device = emulated(emulator::Profile::Large)}});

    Options options;
    options.saveLayoutOnClose = false;
    options.startMethod = QStringLiteral("serial");
    options.startSettings = {{QStringLiteral("port"), port}, {QStringLiteral("baud"), 115200}};
    App app(options);
    if (!check(app.load()).says(QStringLiteral("the window opens")))
        return false;
    app.window()->resize(1500, 860);
    app.window()->show();
    settle(500);
    auto& connection = app.connection();
    auto& device = app.device();
    const auto picture = [&](const char* name) {
        if (pictures.isEmpty())
            return;
        settle(150);
        (void)app.window()->grabWindow().save(QDir(pictures).filePath(QString::fromLatin1(name) + QStringLiteral(".png")));
    };

    // Connecting: what the header and the start card say while the descriptor comes.
    QStringList said;
    QString onCard;
    const auto listen = [&] {
        const auto text = textOf(QStringLiteral("connectionState"));
        if (said.isEmpty() || said.last() != text)
            said += text;
        if (const auto card = textOf(QStringLiteral("startProgress")); !card.isEmpty())
            onCard = card;
    };
    QElapsedTimer clock;
    clock.start();
    check(click(QStringLiteral("connectButton"))).says(QStringLiteral("Connect"));
    (void)await([&] { listen(); return clock.elapsed() > 2500 || !connection.connecting(); }, 3000);
    picture("ua1-connecting");
    check(await([&] { listen(); return !connection.connecting(); }, 120000) && connection.ready())
          .says(QStringLiteral("connects in %1 s, the descriptor %2 bytes %3")
              .arg(double(clock.elapsed()) / 1000, 0, 'f', 1).arg(connection.descriptorTotal()).arg(connection.lastError()));
    std::printf("  the header said: %s\n", qPrintable(said.join(QStringLiteral(" | "))));
    check(std::count_if(said.cbegin(), said.cend(), [](const QString& text) {
              return text.contains(QRegularExpression(QStringLiteral("^Connecting… \\d+ %")));
          }) >= 3).says(QStringLiteral("the header shows how much of the descriptor is in"));
    check(onCard.contains(QRegularExpression(QStringLiteral("\\d+ of \\d+ KiB"))))
          .says(QStringLiteral("the start card shows it in numbers: \"%1\"").arg(onCard));
    check(await([&] { return !connection.busy() && !device.busy() && app.deviceFiles().available() && !app.deviceFiles().loading(); }, 60000))
          .says(QStringLiteral("the first reads end after %1 s").arg(double(clock.elapsed()) / 1000, 0, 'f', 1));

    // The Watchlist: more and more values, asked for every 100 ms.
    QStringList paths;
    for (int bank = 0; bank < 11; ++bank)
        for (int value = 0; value < 64; ++value)
            paths += QStringLiteral("scale/bank%1/V%2").arg(bank, 2, 10, QLatin1Char('0')).arg(value, 2, 10, QLatin1Char('0'));
    device.setWatchIntervalMs(100);
    for (const int count : {16, 128, 704}) {
        device.clearWatch();
        const auto added = device.addWatchPaths(paths.first(count));
        if (!check(device.watchCount() == count).says(QStringLiteral("%1 values watched (%2)").arg(count).arg(added.value(QStringLiteral("status")).toString())))
            continue;
        device.startWatch();
        const auto pace = [&] { return device.watchPace(); };
        const auto cycles = [&] { return pace().value(QStringLiteral("cycles")).toInt(); };
        // From the end of one cycle to the end of another.
        (void)await([&] { return cycles() >= 8; }, 30000);
        const auto from = cycles();
        (void)await([&] { return cycles() > from; }, 10000);
        const auto bytes = bench.bytesToClient(port) + bench.bytesToDevice(port);
        const auto first = cycles();
        clock.restart();
        settle(5000);
        const auto running = cycles();
        (void)await([&] { return cycles() > running; }, 10000);
        const auto elapsed = double(clock.elapsed());
        const auto measured = elapsed / std::max(1, cycles() - first);
        const auto words = textOf(QStringLiteral("watchStatusLabel")), chip = textOf(QStringLiteral("pollingText"));
        std::printf("  %4d values: a cycle each %.0f ms measured, %.0f %% of the line; \"%s\"; \"%s\"\n", count, measured,
                    double(bench.bytesToClient(port) + bench.bytesToDevice(port) - bytes) / (elapsed / 1000) / lineBytesPerSecond * 100,
                    qPrintable(words), qPrintable(chip));
        const bool behind = pace().value(QStringLiteral("behind")).toBool();
        check(measured > 0 && near(pace().value(QStringLiteral("achievedPeriodMs")).toDouble(), measured, 0.25) &&
                  behind == (measured > 125) && words.contains(QStringLiteral("not 100 ms")) == behind)
              .says(QStringLiteral("%1 values: the period shown is the measured one").arg(count));
        if (count == 704) {
            // The Plot draws the readings at their own times, a cycle apart,
            // and takes the pace of the line for no break. The stops between
            // the counts above are this check's own, bands of about a pixel
            // that a busy computer makes wide enough to be drawn.
            auto* traces = device.plot()->traces();
            check(traces->plotMany({paths.first(), paths.last()}).value(QStringLiteral("added")).toInt() == 2)
                  .says(QStringLiteral("two of them on the Plot"));
            const auto stops = traces->pauses().size();
            settle(6000);
            const auto* readings = traces->readings(paths.last());
            const auto drawn = readings ? readings->size() : 0;
            const auto apart = drawn > 4 ? double(readings->back().ns - (*readings)[drawn - 5].ns) / 4e6 : 0;
            auto* view = qobject_cast<ux::TraceView*>(findItem(QStringLiteral("plotView")));
            const auto gaps = qint64(traces->pauses().size()) - qint64(stops);
            check(near(apart, measured, 0.25) && gaps == 0 && view && view->drawnGaps() <= qint64(stops))
                  .says(QStringLiteral("the Plot has a reading each %1 ms and %2 gaps").arg(apart, 0, 'f', 0).arg(gaps));
            picture("ua1-slow-watchlist");
        }
        device.stopWatch();
        (void)await([&] { return !device.watchPending() && !connection.busy(); }, 10000);
    }
    device.clearWatch();

    // One value longer than a frame: 1,536 numbers, 6 KiB.
    const auto large = device.addWatchPaths({QStringLiteral("scale/Big")});
    std::printf("  scale/Big in the Watchlist: %s\n", qPrintable(large.value(QStringLiteral("status")).toString()));
    device.refreshWatch();
    (void)await([&] { return !device.watchPending(); }, 20000);
    std::printf("  read once: \"%s\"\n", qPrintable(device.watchStatus()));
    device.clearWatch();
    auto* tree = device.endpoints();
    QModelIndex scale;
    for (int row = 0; row < tree->rowCount(); ++row)
        if (const auto index = tree->index(row, 0); index.data(ux::EndpointModel::NameRole).toString() == QStringLiteral("scale"))
            scale = index;
    const bool chosen = device.selectEndpoint(endpoint(tree, QStringLiteral("Big"), scale));
    settle(100);
    (void)await([&] { return !device.busy(); }, 20000);
    const auto asked = device.refresh();
    (void)await([&] { return !device.busy(); }, 20000);
    std::printf("  in Details (%d, %d): \"%s\", \"%s\"\n", int(chosen), int(asked), qPrintable(device.statusText()),
                qPrintable(connection.lastError()));
    picture("ua1-slow-details");

    // Batch: more reads than a frame of the line has room for.
    bool batched = false;
    QObject::connect(&device, &ux::DynamicConfiguratorProvider::batchFinished, app.window(), [&] { batched = true; });
    const auto queued = device.addBatchPaths(paths);
    const bool accepted = device.executeBatch();
    if (accepted)
        (void)await([&] { return batched && !device.batchPending(); }, 60000);
    std::printf("  Batch of %d reads (limits %s): %s; \"%s\"\n", queued.value(QStringLiteral("added")).toInt(),
                qPrintable(QVariant(device.batchLimits()).toMap().keys().join(QLatin1Char(','))),
                accepted ? "accepted" : "refused", qPrintable(device.batchStatus()));
    check(connection.ready()).says(QStringLiteral("the connection outlives a Batch too long for it: %1").arg(connection.lastError()));

    // A file of 1 MiB: its rate and the time left.
    auto& transfers = app.fileTransfers();
    const auto file = app.deviceFiles().fileAt(app.deviceFiles().indexOfPath(QStringLiteral("/data/capture.bin")));
    const auto size = file.value(QStringLiteral("size")).toULongLong();
    const auto row = transfers.download(QStringLiteral("/data/capture.bin"), file.value(QStringLiteral("fileIndex")).toInt(), size,
                                        home.filePath(QStringLiteral("capture.bin")));
    if (check(row >= 0 && size > 100000).says(QStringLiteral("a file of %1 bytes starts").arg(size))) {
        clock.restart();
        settle(8000);
        const auto at = transfers.index(row, 0);
        const auto received = at.data(ux::DeviceFileTransfers::ReceivedRole).toULongLong();
        const auto figures = at.data(ux::DeviceFileTransfers::FiguresRole).toString();
        const auto rate = double(received) / (double(clock.elapsed()) / 1000);
        std::printf("  the file: %llu bytes in 8 s, %.1f KiB/s; \"%s\"; \"%s\"\n", static_cast<unsigned long long>(received),
                    rate / 1024, qPrintable(figures), qPrintable(transfers.summary()));
        const auto match = QRegularExpression(QStringLiteral("([0-9.,]+)[^0-9]KiB/s")).match(figures);
        check(match.hasMatch() && near(match.captured(1).replace(QLatin1Char(','), QLatin1Char('.')).toDouble() * 1024, rate, 0.25) &&
                  figures.contains(QStringLiteral("left")))
              .says(QStringLiteral("the file's row says its rate and the time left: \"%1\"").arg(figures));
        transfers.cancel(row);
        check(await([&] { return transfers.activeCount() == 0; }, 10000) && connection.ready()).says(QStringLiteral("cancelled at once"));
    }

    // The same device once more, as after a cable out and in: its description is known by the first piece, and nobody waits for the rest of it.
    device.stopWatch();
    const auto whole = connection.descriptorTotal();
    check(await([&] { return !device.watchPending() && !connection.busy(); }, 20000) && click(QStringLiteral("connectButton")) &&
              await([&] { return !connection.ready() && !connection.connecting(); }, 10000))
        .says(QStringLiteral("Disconnect"));
    const auto sent = bench.bytesToClient(port);
    clock.restart();
    check(click(QStringLiteral("connectButton")) && await([&] { return connection.ready(); }, 30000)).says(QStringLiteral("Connect again"));
    const auto took = clock.elapsed();
    const auto came = bench.bytesToClient(port) - sent;
    check(whole > 30000 && quint64(came) < whole / 4 && connection.descriptorReceived() == whole && device.endpoints()->rowCount() > 1)
        .says(QStringLiteral("connected again in %1 s over %2 bytes, its description is %3").arg(double(took) / 1000, 0, 'f', 2).arg(came).arg(whole));
    check(app.warnings() == 0).says(QStringLiteral("no QML warning: %1").arg(app.errors().join(QLatin1Char('\n'))));
    return true;
}
} // namespace telemetry_client::checks
