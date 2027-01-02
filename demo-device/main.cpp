// telemetry-demo-device: the demo device without a window, in a process of its
// own: for a client written against it, and for the client's checks (a peer that
// exits after a Command, a second TCP client). MIT.
#include "DemoDevice.hpp"
#include "Device.hpp"
#include "DeviceServer.hpp"

#include <QtCore/QCommandLineParser>
#include <QtCore/QCoreApplication>
#include <QtCore/QTextStream>
#include <QtCore/QTimer>

#include <cstdint>
#include <utility>

// The load profile comes with the checks (CMakeLists.txt). Without it there is no
// --watch-load, and the summary still gives loadReads, as 0.
#ifdef TELEMETRY_DEMO_LOAD_PROFILE
#include "LoadProfile.hpp"
constexpr bool hasLoadProfile = true;
#else
constexpr bool hasLoadProfile = false;
namespace emulator::load {
void install() noexcept {}
std::uint64_t reads() noexcept { return 0; }
bool selfTest() { return false; }
} // namespace emulator::load
#endif

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("telemetry-demo-device"));
    QCommandLineParser options;
    options.setApplicationDescription(QStringLiteral("The client's demo device served on 127.0.0.1, without a window"));
    options.addHelpOption();
    options.addOption({QStringLiteral("port"), QStringLiteral("Localhost TCP port; 0 chooses a free port"), QStringLiteral("number"), QStringLiteral("0")});
    options.addOption({QStringLiteral("quit-after"), QStringLiteral("Exit after this many milliseconds (0: disabled)"), QStringLiteral("milliseconds"), QStringLiteral("0")});
    options.addOption({QStringLiteral("self-test"), QStringLiteral("Check device validation without opening a network listener")});
    options.addOption({QStringLiteral("profile"), QStringLiteral(
        "The model it serves: rich (the default), basic (the one the checks count) or large (about 1,000 Fields)"),
        QStringLiteral("model"), QStringLiteral("rich")});
    options.addOption({QStringLiteral("read-many-only"), QStringLiteral("Advertise ReadMany without Mixed Batch")});
    options.addOption({QStringLiteral("no-read-many"), QStringLiteral(
        "Advertise neither ReadMany nor Mixed Batch: one Field per read, the session bound by the first request "
        "(--profile basic only)")});
    if (hasLoadProfile)
        options.addOption({QStringLiteral("watch-load"), QStringLiteral(
            "Serve the Watchlist load profile instead of the demo's: 8192 f32 values, 16 structs, 8 arrays and one 6 KiB array (checks only)")});
    options.addOption({QStringLiteral("pause"), QStringLiteral("Start with the simulated Counter paused")});
    options.addOption({QStringLiteral("push-frame-bytes"),
                       QStringLiteral("Push frames of at most this many bytes (at least 34), though subscribe.bin "
                                      "still names every Field; for the Watchlist's checks"),
                       QStringLiteral("bytes"), QStringLiteral("0")});
    options.addOption({QStringLiteral("trace-encoded"), QStringLiteral("Print bounded-test Encoded reply summaries to stdout")});
    options.addOption({QStringLiteral("config-file"), QStringLiteral("Opt in to explicit configuration persistence at this path"), QStringLiteral("path")});
    options.addOption({QStringLiteral("files"), QStringLiteral(
        "What its files answer to a write: take, no-room (beyond 16 KiB) or busy (for five seconds, then it takes them)"),
        QStringLiteral("answer"), QStringLiteral("take")});
    options.addOption({QStringLiteral("device-id"), QStringLiteral("The id its identity file gives (default: derived from this computer)"), QStringLiteral("id")});
    options.addOption({QStringLiteral("device-name"), QStringLiteral("The name its identity file gives"), QStringLiteral("name"), QStringLiteral("Emulated device")});
    options.process(app);
    const bool watchLoad = hasLoadProfile && options.isSet(QStringLiteral("watch-load"));
    if (options.isSet(QStringLiteral("self-test"))) {
        const bool passed = watchLoad ? emulator::load::selfTest() : emulator::modelSelfTest();
        // Each model's size, as a client receives it.
        if (!watchLoad)
            for (const auto& [model, name] : {std::pair{emulator::Profile::Basic, "basic"},
                                              std::pair{emulator::Profile::Rich, "rich"},
                                              std::pair{emulator::Profile::Large, "large"}}) {
                emulator::setProfile(model);
                QTextStream(stdout) << name << ": " << emulator::fieldCount(model) << " Fields, descriptor "
                                    << emulator::descriptor().size() << " bytes" << Qt::endl;
            }
        QTextStream(stdout) << "emulator-model " << (passed ? "PASS" : "FAIL") << Qt::endl;
        return passed ? 0 : 1;
    }
    bool portOk = false, timeoutOk = false;
    const auto port = options.value(QStringLiteral("port")).toUInt(&portOk);
    const auto quitAfter = options.value(QStringLiteral("quit-after")).toInt(&timeoutOk);
    // A model is a profile of its own: the load profile takes Basic's place
    // and a configuration file needs it.
    const auto model = options.value(QStringLiteral("profile"));
    const bool modelChosen = options.isSet(QStringLiteral("profile"));
    const bool modelKnown = model == QStringLiteral("rich") || model == QStringLiteral("basic") ||
                            model == QStringLiteral("large");
    const bool noReadMany = options.isSet(QStringLiteral("no-read-many"));
    if (!modelKnown || (modelChosen && watchLoad) ||
        (options.isSet(QStringLiteral("config-file")) && model != QStringLiteral("basic")) ||
        (noReadMany && (model != QStringLiteral("basic") || options.isSet(QStringLiteral("read-many-only"))))) {
        QTextStream(stderr) << "--profile takes rich, basic or large; "
                            << (hasLoadProfile ? "it does not combine with --watch-load; " : "")
                            << "--config-file and --no-read-many need --profile basic; --no-read-many does not "
                               "combine with --read-many-only" << Qt::endl;
        return 2;
    }
    if (!portOk || port > 65535 || !timeoutOk || quitAfter < 0 ||
        (options.isSet(QStringLiteral("config-file")) && watchLoad) ||
        (options.isSet(QStringLiteral("config-file")) && options.value(QStringLiteral("config-file")).isEmpty())) {
        QTextStream(stderr) << "Invalid port/timeout/configuration path or conflicting profiles" << Qt::endl;
        return 2;
    }
    const auto files = options.value(QStringLiteral("files"));
    if (files != QStringLiteral("take") && files != QStringLiteral("no-room") && files != QStringLiteral("busy")) {
        QTextStream(stderr) << "--files takes take, no-room or busy" << Qt::endl;
        return 2;
    }
    if (watchLoad)
        emulator::load::install();
    demo::DemoDevice device;
    demo::DemoDevice::Options settings;
    settings.port = static_cast<quint16>(port);
    settings.profile = model == QStringLiteral("basic")   ? emulator::Profile::Basic
                       : model == QStringLiteral("large") ? emulator::Profile::Large
                                                          : emulator::Profile::Rich;
    settings.batch = !options.isSet(QStringLiteral("read-many-only"));
    settings.readMany = !noReadMany;
    settings.trace = options.isSet(QStringLiteral("trace-encoded"));
    settings.paused = options.isSet(QStringLiteral("pause"));
    settings.pushFrameBytes = options.value(QStringLiteral("push-frame-bytes")).toULongLong();
    settings.configFile = options.value(QStringLiteral("config-file"));
    settings.files = files == QStringLiteral("no-room") ? emulator::FileAnswer::NoRoom
                     : files == QStringLiteral("busy")  ? emulator::FileAnswer::Busy
                                                        : emulator::FileAnswer::Takes;
    settings.deviceId = options.value(QStringLiteral("device-id"));
    settings.deviceName = options.value(QStringLiteral("device-name"));
    // No window here: the device stays on the main thread, as the checks that drive this process expect.
    settings.ownThread = false;
    if (!device.start(settings)) {
        QTextStream(stderr) << device.error() << Qt::endl;
        return 1;
    }
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &device, [&device] {
        const auto& model = emulator::device();
        QTextStream(stdout) << "{\"summary\":true,\"writes\":" << model.writes
            << ",\"commands\":" << model.commands << ",\"services\":" << model.services
            << ",\"signalReads\":" << model.signalReads << ",\"loadReads\":" << emulator::load::reads()
            << ",\"requests\":" << device.requests()
            << ",\"pushes\":" << device.stats().pushes.load() << "}" << Qt::endl;
    });
    if (quitAfter > 0)
        QTimer::singleShot(quitAfter, &app, &QCoreApplication::quit);
    QTextStream(stdout) << "{\"ready\":true,\"host\":\"127.0.0.1\",\"port\":" << device.port() << "}" << Qt::endl;
    return app.exec();
}
