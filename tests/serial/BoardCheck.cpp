// A real board on a real port, used as a person would: a NUCLEO-H7S3L8 with
// the SDK's examples/nucleo_h7s3l8/my_device as it is in the repository. It
// writes the board's own settings and puts them back; it flashes nothing. Run
// only when a port is named: telemetry-serial-checks board --port COM6. MIT.
//
// The line is broken here by letting the port go in the middle of a write: the
// board keeps its power and the request it got, which a pulled ST-LINK cable
// would take away with it.
#include "Checks.hpp"
#include "App.hpp"
#include "connection/serial/SerialMethod.hpp"

#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <integration/qt/SerialLink.hpp>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QMutex>
#include <QtCore/QTemporaryDir>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>

namespace telemetry_client::checks {
namespace {
namespace ux = telemetry::ux;
using Computer = telemetry::integration::qt::SerialComputer;
using Port = telemetry::integration::qt::SerialPort;
using PortFault = telemetry::integration::qt::SerialFault;
using PortProblem = telemetry::integration::qt::SerialProblem;

// The computer's own port, with a way to lose it.
class BreakablePort final : public Port {
public:
    // The open one, if any: broken from the window's thread.
    struct Current {
        QMutex mutex;
        BreakablePort* port = nullptr;
        bool breakNow()
        {
            const QMutexLocker locker(&mutex);
            return port && QMetaObject::invokeMethod(port, [port = port] {
                port->real_->close();
                Q_EMIT port->failed({PortFault::Gone, {}});
            }, Qt::QueuedConnection);
        }
    };

    BreakablePort(std::unique_ptr<Port> real, std::shared_ptr<Current> current)
        : real_(std::move(real)), current_(std::move(current))
    {
        QObject::connect(real_.get(), &Port::failed, this, &Port::failed);
    }
    ~BreakablePort() override { forget(); }

    PortProblem open(const QString& name, qint32 baud) override
    {
        const auto problem = real_->open(name, baud);
        if (problem.fault == PortFault::None) {
            const QMutexLocker locker(&current_->mutex);
            current_->port = this;
        }
        return problem;
    }
    void close() override
    {
        forget();
        real_->close();
    }
    QIODevice& device() override { return real_->device(); }
    QString identity() const override { return real_->identity(); }

private:
    void forget()
    {
        const QMutexLocker locker(&current_->mutex);
        if (current_->port == this)
            current_->port = nullptr;
    }

    std::unique_ptr<Port> real_;
    std::shared_ptr<Current> current_;
};

QString milliseconds(qint64 value) { return QStringLiteral("%1 ms").arg(value); }
} // namespace

bool checkBoard(Tally& check, const QString& port, int baud, int watchSeconds, const QString& pictures)
{
    if (port.isEmpty())
        return check(false).says(QStringLiteral("a port to work on: --port COM6"));
    QTemporaryDir home;
    Options options;
    options.saveLayoutOnClose = false;
    options.recentProjectsFile = home.filePath(QStringLiteral("recent.ini"));
    options.settingsFile = home.filePath(QStringLiteral("settings.ini"));
    options.startMethod = QStringLiteral("serial");
    options.startSettings = {{QStringLiteral("port"), port}, {QStringLiteral("baud"), baud}};
    const auto line = std::make_shared<BreakablePort::Current>();
    {
        App app(options);
        auto* method = qobject_cast<SerialMethod*>(app.method(QStringLiteral("serial")));
        const auto computer = Computer::own();
        Computer::replace({computer.list, [make = computer.make, line]() -> std::unique_ptr<Port> {
                               return std::make_unique<BreakablePort>(make(), line);
                           }});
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
            settle(250);
            (void)app.window()->grabWindow().save(QDir(pictures).filePath(QString::fromLatin1(name) + QStringLiteral(".png")));
        };

        for (const auto& present : computer.list())
            std::printf("  port: %s, %s%s\n", qPrintable(present.name), qPrintable(present.description), present.usb ? ", USB" : "");

        // Connecting, and what the device is.
        QElapsedTimer clock;
        const auto connect = [&] {
            clock.start();
            return click(QStringLiteral("connectButton")) &&
                   await([&] { return connection.ready() || !connection.connecting(); }, 30000) && connection.ready();
        };
        const auto quiet = [&] { return await([&] { return !connection.busy() && !device.busy(); }, 20000); };
        if (!check(connect()).says(QStringLiteral("connects in %1 %2").arg(milliseconds(clock.elapsed()), connection.lastError())))
            return false;
        check(quiet()).says(QStringLiteral("the first reads end; the header: \"%1\"").arg(textOf(QStringLiteral("connectionState"))));

        const QStringList names{QStringLiteral("ChipTemperature"), QStringLiteral("BlinkPeriod"), QStringLiteral("ToggleLamp"),
                                QStringLiteral("BlinkPeriodWrites"), QStringLiteral("ToggleLampRuns")};
        for (const auto& name : names)
            if (!check(endpoint(device.endpoints(), name).isValid()).says(QStringLiteral("the tree has %1").arg(name)))
                return false;

        // Details, as it stands after its own read.
        const auto shown = [&] { return device.values()->index(0, 0).data(ux::ValueModel::ValueRole).toString(); };
        const auto read = [&](const QString& name) {
            if (!device.selectEndpoint(endpoint(device.endpoints(), name)))
                return QString();
            settle(50);
            if (!device.busy() && !device.refresh())
                return QString();
            return await([&] { return !device.busy(); }, 10000) ? shown() : QString();
        };
        const auto words = [&] { return device.detailsStatus().value(QStringLiteral("text")).toString(); };

        const auto warm = read(QStringLiteral("ChipTemperature"));
        settle(500);
        const auto again = read(QStringLiteral("ChipTemperature"));
        const double first = warm.toDouble(), second = again.toDouble();
        check(first > 5 && first < 85 && std::abs(first - second) < 5)
              .says(QStringLiteral("the chip's thermometer: %1 °C, then %2 °C").arg(warm, again));
        picture("board-temperature");

        // The setting: taken inside its range, refused outside, by the device.
        qint64 took = 0;
        struct Written { bool sent = false, confirmed = false; };
        const auto write = [&](const QString& value, const std::function<void()>& sentThen = {}) {
            Written result;
            bool ended = false;
            if (read(QStringLiteral("BlinkPeriod")).isEmpty())
                return result;
            const auto told = QObject::connect(&device, &ux::DynamicConfiguratorProvider::applyFinished, app.window(),
                                               [&](bool right) { result.confirmed = right; ended = true; });
            QElapsedTimer since;
            result.sent = device.beginEdit() && device.setScalarText(device.values()->index(0, 0), value) && device.apply();
            since.start();
            if (result.sent && sentThen)
                sentThen();
            (void)await([&] { return ended; }, result.sent ? 15000 : 0);
            took = since.elapsed();
            QObject::disconnect(told);
            // After a refusal it reads what the device holds.
            (void)await([&] { return !device.busy(); }, 10000);
            return result;
        };
        device.setAllowMutations(true);
        const auto writes = [&] { return read(QStringLiteral("BlinkPeriodWrites")).toULongLong(); };
        const auto before = read(QStringLiteral("BlinkPeriod"));
        const auto counted = writes();
        check(!before.isEmpty()).says(QStringLiteral("BlinkPeriod is %1 ms, written %2 times so far").arg(before).arg(counted));
        for (const auto* value : {"100", "5000"}) {
            const auto text = QString::fromLatin1(value);
            const bool right = write(text).confirmed && shown() == text;
            check(right).says(QStringLiteral("%1 is taken and read back in %2: \"%3\"").arg(text, milliseconds(took), words()));
        }
        // Asked before the refusals: how long this build's setter waits.
        const auto setterMs = took;
        picture("board-written");
        for (const auto* value : {"50", "5001"}) {
            const auto text = QString::fromLatin1(value);
            const auto result = write(text);
            const auto said = words();
            device.cancelEdit();
            check(!result.confirmed && read(QStringLiteral("BlinkPeriod")) == QStringLiteral("5000"))
                  .says(QStringLiteral("%1 is refused%2 and 5000 stays: \"%3\"")
                      .arg(text, result.sent ? QStringLiteral(" by the device") : QStringLiteral(" before it is sent"), said));
        }
        check(writes() == counted + 2).says(QStringLiteral("the board counted the two taken writes only"));

        // The Command.
        const auto ran = read(QStringLiteral("ToggleLampRuns")).toULongLong();
        for (int time = 1; time <= 2; ++time) {
            bool ended = false, executed = false;
            const auto told = QObject::connect(&device, &ux::DynamicConfiguratorProvider::commandFinished, app.window(),
                                               [&](bool did, bool) { executed = did; ended = true; });
            const bool sent = device.selectEndpoint(endpoint(device.endpoints(), QStringLiteral("ToggleLamp"))) && device.executeCommand();
            (void)await([&] { return ended; }, sent ? 10000 : 0);
            QObject::disconnect(told);
            const auto said = words();
            check(executed && read(QStringLiteral("ToggleLampRuns")).toULongLong() == ran + quint64(time))
                  .says(QStringLiteral("ToggleLamp ran once: \"%1\"").arg(said));
        }

        // The Watchlist and a Batch of the same values.
        const QStringList paths{QStringLiteral("board/ChipTemperature"), QStringLiteral("board/BlinkPeriod"),
                                QStringLiteral("board/BlinkPeriodWrites"), QStringLiteral("board/ToggleLampRuns")};
        check(device.addWatchPaths(paths).value(QStringLiteral("status")) == QStringLiteral("ok") && device.watchCount() == 4)
              .says(QStringLiteral("four Fields in the Watchlist"));
        device.setWatchIntervalMs(100);
        device.startWatch();
        settle(watchSeconds * 1000);
        const auto pace = device.watchPace();
        const auto status = device.watchStatus();
        const auto cycles = pace.value(QStringLiteral("cycles")).toInt();
        check(connection.ready() && cycles >= watchSeconds * 9)
              .says(QStringLiteral("the Watchlist runs every 100 ms: \"%1\", %2 cycles in %3 s").arg(status).arg(cycles).arg(watchSeconds));
        picture("board-watchlist");
        // The board's files while the Watchlist runs: listed again, which its firmware
        // would take for a new connection (LineFramer.hpp), and one read.
        auto& files = app.deviceFiles();
        const auto listed = files.fileCount();
        files.refresh();
        settle(100);
        check(await([&] { return !files.loading(); }, 10000) && files.available() && listed > 0 && files.fileCount() == listed)
              .says(QStringLiteral("its %1 files are listed again %2").arg(listed).arg(files.problem()));
        const auto version = files.fileAt(files.indexOfPath(QStringLiteral("/device/version.bin")));
        const auto local = home.filePath(QStringLiteral("version.bin"));
        auto& transfers = app.fileTransfers();
        const auto row = transfers.download(QStringLiteral("/device/version.bin"), version.value(QStringLiteral("fileIndex")).toInt(),
                                            version.value(QStringLiteral("size")).toULongLong(), local);
        check(row >= 0 && await([&] { return transfers.activeCount() == 0; }, 10000) && transfers.stateAt(row) == 2 &&
                  QFileInfo(local).size() > 0 && QFileInfo(local).size() == version.value(QStringLiteral("size")).toLongLong())
              .says(QStringLiteral("a file of %1 bytes is read").arg(QFileInfo(local).size()));
        const auto after = device.watchPace().value(QStringLiteral("cycles")).toInt();
        check(await([&] { return device.watchPace().value(QStringLiteral("cycles")).toInt() > after + 5; }, 5000) && connection.ready())
              .says(QStringLiteral("and the Watchlist goes on"));
        device.stopWatch();
        (void)await([&] { return !device.watchPending(); }, 10000);
        if (device.batchSupported()) {
            bool ended = false;
            const auto told = QObject::connect(&device, &ux::DynamicConfiguratorProvider::batchFinished, app.window(), [&] { ended = true; });
            check(device.addBatchPaths(paths).value(QStringLiteral("added")).toInt() == 4 && device.executeBatch() &&
                      await([&] { return ended && !device.batchPending(); }, 20000) && !device.batchAttention())
                  .says(QStringLiteral("a Batch of four reads: %1").arg(device.batchStatus()));
            QObject::disconnect(told);
        }

        // The line broken while the board's setter runs.
        const auto counts = writes();
        if (setterMs < 500) {
            std::printf("  the setter answers in %lld ms: a write cannot be broken in the middle. "
                        "Flash a build made with -SlowSetterMs 1000 for that.\n", static_cast<long long>(setterMs));
        } else {
            const auto lost = write(QStringLiteral("250"), [&] {
                settle(300);
                (void)line->breakNow();
            });
            check(lost.sent && !lost.confirmed && !connection.ready() && connection.recoveryRequired())
                  .says(QStringLiteral("the line broken 300 ms into a write: it is not said to be done: \"%1\"").arg(connection.lastError()));
            picture("board-broken-write");
            // At once, while the board is still in its setter and hears nothing.
            check(connect() && quiet()).says(QStringLiteral("connected again in %1 %2").arg(milliseconds(clock.elapsed()), connection.lastError()));
            const auto now = read(QStringLiteral("BlinkPeriod"));
            const auto done = writes();
            check(now == QStringLiteral("250") && done == counts + 1)
                  .says(QStringLiteral("the board took that write, once: BlinkPeriod %1 ms, %2 writes after %3").arg(now).arg(done).arg(counts));
            settle(1000);
            check(writes() == done).says(QStringLiteral("and it is not sent again by itself"));
            picture("board-after-broken-write");
        }

        // The line broken with nothing asked for, then many connections in turn.
        check(line->breakNow() && await([&] { return !connection.ready(); }, 5000) && !connection.lastError().isEmpty())
              .says(QStringLiteral("the line broken while idle: \"%1\"").arg(connection.lastError()));
        for (int time = 1; time <= 5; ++time) {
            const bool right = connect() && quiet() && !read(QStringLiteral("ChipTemperature")).isEmpty();
            check(right).says(QStringLiteral("connection %1 of 5 in %2 %3").arg(time).arg(milliseconds(clock.elapsed()), connection.lastError()));
            if (time == 5)
                break;
            check(click(QStringLiteral("connectButton")) && await([&] { return !connection.ready() && !connection.connecting(); }, 10000) &&
                      connection.lastError().isEmpty())
                  .says(QStringLiteral("and Disconnect"));
        }

        // As it was. A new connection only reads until it is told otherwise.
        check(!device.allowMutations()).says(QStringLiteral("connected again it only reads"));
        device.setAllowMutations(true);
        check((read(QStringLiteral("BlinkPeriod")) == before || write(before).confirmed) && read(QStringLiteral("BlinkPeriod")) == before)
              .says(QStringLiteral("BlinkPeriod is %1 ms again").arg(before));
        check(click(QStringLiteral("connectButton")) && await([&] { return !connection.ready() && !connection.connecting(); }, 10000))
              .says(QStringLiteral("Disconnect"));

        // The same board asked at another rate.
        const auto refused = method->open({{QStringLiteral("port"), port}, {QStringLiteral("baud"), baud == 57600 ? 38400 : 57600}});
        (void)await([&] { return !connection.connecting(); }, 30000);
        check(refused.isEmpty() && !connection.ready() && connection.lastError().contains(port))
              .says(QStringLiteral("another baud rate: \"%1\"").arg(connection.lastError()));
        check(app.warnings() == 0).says(QStringLiteral("no QML warning: %1").arg(app.errors().join(QLatin1Char('\n'))));
    }
    return check(telemetry::integration::qt::SerialLink::waitUntilClosed(3000)).says(QStringLiteral("the port is let go with the window"));
}
} // namespace telemetry_client::checks
