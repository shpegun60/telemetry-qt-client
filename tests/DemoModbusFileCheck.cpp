// Which models of the emulated device list /telemetry/modbus.bin. The SDK
// contract (ModbusMap.md, DeviceFileConventions.md): a map that is not declared
// has no file; an empty file is only for a map switched off at run time. Basic
// publishes its map; Rich and Large declare none, so they list no such file.
// A real localhost device and a real session, no window. MIT.
#include "DemoDevice.hpp"
#include "Device.hpp"
#include "DeviceServer.hpp"
#include <Telemetry/UX/DeviceFilesModel.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QTextStream>
#include <QtCore/QThread>
#include <cstdlib>
#include <functional>

namespace {
int checks = 0;
void check(bool good, const char* condition, const QString& what, int line)
{
    ++checks;
    if (!good) {
        QTextStream(stderr) << "Demo device modbus.bin FAIL " << line << " (" << what << "): " << condition << Qt::endl;
        std::abort();
    }
}
#define CHECK(what, condition) check(bool(condition), #condition, what, __LINE__)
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

struct Listing {
    bool descriptor = false, modbus = false;
    qulonglong modbusSize = 0;
};

Listing listed(emulator::Profile profile, const QString& what)
{
    demo::DemoDevice device;
    demo::DemoDevice::Options options;
    options.paused = true;
    options.profile = profile;
    CHECK(what, device.start(options));
    telemetry::integration::qt::ConnectionSession session;
    telemetry::ux::DeviceFilesModel files(&session);
    CHECK(what, session.connectTcpReference(QStringLiteral("127.0.0.1"), device.server()->port()));
    CHECK(what, await([&] { return session.ready() && files.fileCount() > 0; }));
    Listing result;
    const auto descriptor = files.indexOfPath(QStringLiteral("/telemetry/descriptor.bin"));
    const auto modbus = files.indexOfPath(QStringLiteral("/telemetry/modbus.bin"));
    result.descriptor = descriptor.isValid();
    result.modbus = modbus.isValid();
    if (result.modbus) {
        // The size comes with the second read, after the list.
        const auto sized = [&] { return files.fileAt(modbus).value(QStringLiteral("size")).toULongLong() > 0; };
        await(sized, 3000);
        result.modbusSize = files.fileAt(modbus).value(QStringLiteral("size")).toULongLong();
    }
    session.disconnect();
    device.stop();
    return result;
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const auto basic = listed(emulator::Profile::Basic, QStringLiteral("Basic"));
    CHECK("Basic", basic.descriptor);
    CHECK("Basic", basic.modbus);
    CHECK("Basic", basic.modbusSize > 0);
    for (const auto& [profile, name] : {std::pair{emulator::Profile::Rich, "Rich"}, std::pair{emulator::Profile::Large, "Large"}}) {
        const auto what = QString::fromLatin1(name);
        const auto none = listed(profile, what);
        CHECK(what, none.descriptor);
        CHECK(what, !none.modbus);
    }
    QTextStream(stdout) << "Demo device modbus.bin: " << checks << " checks" << Qt::endl;
    return 0;
}
