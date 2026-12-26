// The device in the window's header: connected, a file, a file that is none. MIT.
#include "ProgramChecks.hpp"

#include <wire/IdentityWire.hpp>

#include <QtCore/QDir>
#include <QtCore/QTemporaryDir>

using telemetry_client::ProgramSource;
namespace program_checks {
namespace {
QByteArray identity(std::string_view name, std::string_view firmware)
{
    namespace wire = telemetry::protocol::identity;
    std::array<std::byte, wire::writtenBytes> bytes{};
    const auto size = wire::write({"unit-1", name, "M", firmware}, bytes);
    return {reinterpret_cast<const char*>(bytes.data()), qsizetype(size)};
}
} // namespace

void sourceChecks()
{
    const QTemporaryDir folder;
    const QDir in(folder.path());
    ProgramSource source;
    CHECK(source.state() == "none" && !source.device() && source.place().isEmpty());

    // Connected, and what it says of itself.
    source.setLink({{"method", "serial"}, {"port", "COM6"}, {"baud", 115200}});
    source.setConnected(true, drive140());
    CHECK(source.state() == "device" && source.name() == "Motor drive" && source.firmware() == "1.4.0");
    CHECK_SAID(source.fieldCount() == 7 && source.commandCount() == 2 && source.serviceCount() == 0,
               QStringLiteral("%1 %2").arg(source.fieldCount()).arg(source.commandCount()));
    CHECK(source.place() == "COM6" && source.overSerial());
    CHECK(source.writable("motor/Target") && !source.writable("motor/Speed") && source.writable("motor/Gains.Kd"));
    CHECK(!source.writable("signals/Samples[3]") && !source.writable("motor/Nothing") && !source.writable(""));
    source.setLink({{"method", "tcp"}, {"host", "192.168.1.5"}, {"port", 5577}});
    CHECK(source.place() == "192.168.1.5:5577" && !source.overSerial());
    source.setLink({{"method", "tcp"}, {"host", "::1"}, {"port", 5577}});
    CHECK(source.place() == "[::1]:5577");

    // It says "changed" only when something is otherwise.
    int said = 0;
    QObject::connect(&source, &ProgramSource::changed, &source, [&] { ++said; });
    source.setConnected(true, drive140());
    CHECK(said == 0);

    // Something without a description.
    source.setConnected(true, {});
    CHECK(source.state() == "undescribed" && source.linked() && !source.device());
    source.setConnected(true, drive140());

    // A file, with who it is beside it, and without.
    write(in.filePath("a/descriptor.bin"), drive130().descriptor);
    write(in.filePath("a/identity.bin"), identity("Motor on the stand", "1.3.0"));
    write(in.filePath("b/descriptor.bin"), drive130().descriptor);
    source.useFile(url(in.filePath("a/descriptor.bin")));
    // While it is read, on a drive that may never answer, the device is the way back.
    CHECK(source.reading() && source.state() == "device" && source.canUseDevice());
    CHECK(await([&] { return !source.reading(); }));
    CHECK(source.state() == "file" && source.name() == "Motor on the stand" && source.firmware() == "1.3.0" && source.canUseDevice());
    CHECK(source.fieldCount() == 8 && source.place().isEmpty() && source.fileDate().isValid());
    CHECK(source.file() == QDir::toNativeSeparators(in.filePath("a/descriptor.bin")));
    source.useFile(url(in.filePath("b/descriptor.bin")));
    CHECK(await([&] { return !source.reading(); }));
    CHECK(source.state() == "file" && source.name().isEmpty() && source.firmware().isEmpty());

    // What is no description, by the names the script has.
    auto older = drive130().descriptor, newer = older, damaged = older;
    older[6] = 0;
    newer[4] = 4;
    damaged.truncate(damaged.size() / 2);
    const QList<QPair<QByteArray, const char*>> none{{"a letter to a friend", "not-one"}, {"", "not-one"}, {older, "older"}, {newer, "newer"}, {damaged, "damaged"}};
    for (const auto& [bytes, why] : none) {
        write(in.filePath("c/descriptor.bin"), bytes);
        source.useFile(url(in.filePath("c/descriptor.bin")));
        CHECK(await([&] { return !source.reading(); }));
        CHECK_SAID(source.state() == "not-a-description" && source.why() == QLatin1StringView(why) && !source.device(), source.why());
    }
    source.useFile(url(in.filePath("nothing/descriptor.bin")));
    CHECK(await([&] { return !source.reading(); }));
    CHECK(source.why() == "unread");

    // The device again; a file still being read then does not come after it.
    source.useFile(url(in.filePath("a/descriptor.bin")));
    source.useDevice();
    turn(200);
    CHECK(source.state() == "device" && source.name() == "Motor drive" && !source.canUseDevice());
    source.setConnected(false, {});
    source.useFile(url(in.filePath("a/descriptor.bin")));
    CHECK(source.reading() && !source.canUseDevice());
    source.useDevice();
    CHECK(source.state() == "none" && !source.linked());
}
} // namespace program_checks
