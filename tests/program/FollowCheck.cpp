// The models on the client's own connection, over the emulated device and without a window: its
// description, name and firmware, and every value its Watchlist can hold by the name the real
// script knows it by. MIT.
#include "DemoDevice.hpp"
#include "Device.hpp"

#include "FakeComputer.hpp"

#include "program/ProgramMaker.hpp"
#include "program/ProgramMemory.hpp"

#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/QtConnectionBinding.hpp>
#include <Telemetry/UX/WatchTraces.hpp>
#include <integration/qt/ConnectionSession.hpp>

#include <QtCore/QFileInfo>

using namespace telemetry_client;
namespace program_checks {
void followChecks()
{
    demo::DemoDevice device;
    demo::DemoDevice::Options options;
    options.paused = true;
    options.profile = emulator::Profile::Rich;
    CHECK(device.start(options));
    telemetry::integration::qt::ConnectionSession session;
    telemetry::ux::QtConnectionBinding binding(&session);
    QObject owner;
    auto* provider = binding.createProvider(&owner);
    auto* traces = qobject_cast<telemetry::ux::WatchTraces*>(provider->watchTraces());

    Fake computer;
    computer.whole();
    auto real = computer.computer();
    if (!python.isEmpty()) {
        real.places = [places = real.places(), where = QFileInfo(python).absolutePath()] {
            auto with = places;
            with.pythons = {where};
            return with;
        };
        real.run = &ProgramComputer::runHere;
    }
    ProgramMemory memory(computer.at("own-programs.json"));
    ProgramSource source;
    ProgramNeeds needs(&memory, nullptr, real);
    ProgramMaker maker(&source, &needs, &memory);
    source.follow(&session);
    maker.follow(provider);
    maker.setFolder(computer.native("Projects"));
    CHECK(source.state() == "none" && maker.watched() == 0);

    CHECK(session.connectTcpReference("127.0.0.1", device.port()));
    CHECK(await([&] { return session.ready() && provider->connected() && !source.firmware().isEmpty(); }));
    source.setLink({{"method", "tcp"}, {"host", "127.0.0.1"}, {"port", device.port()}});
    CHECK_SAID(source.state() == "device" && source.name() == session.deviceName() && source.fieldCount() > 20 && source.commandCount() > 0, source.name());

    // Everything the Watchlist takes, as the boxes of the tree's groups do.
    QVariantList groups;
    for (int row = 0; row < provider->endpoints()->rowCount(); ++row)
        groups.append(QVariant::fromValue(provider->endpoints()->index(row, 0)));
    const auto taken = provider->setWatchMany(groups, true);
    CHECK_SAID(await([&] { return provider->watchCount() > 40 && maker.watched() == provider->watchCount(); }),
               taken.value("status").toString() + QString::number(provider->watchCount()));
    const auto watched = provider->watchPaths();
    (void)traces->plot(watched.value(1));
    CHECK(maker.plottedCount() == 1);

    if (!python.isEmpty()) {
        maker.setActive(true);
        needs.lookAgain();
        CHECK(await([&] { return needs.complete() && !maker.planning(); }, 60000));
        QStringList strange;
        for (const auto& row : maker.fields()->rows())
            if (row.becomes.isEmpty() || row.why == "absent")
                strange.append(row.path);
        CHECK_SAID(strange.isEmpty() && maker.fields()->count() + maker.leftOut() == watched.size(), strange.join(u'\n'));
        CHECK(maker.placedCount() == ProgramMaker::placesMost && maker.fields()->rows().value(1).curve == 0 && maker.writable() > 0);
        CHECK_SAID(maker.canCreate(), maker.problems().value(0).toMap().value("detail").toString());
    }

    // The connection ends: the client keeps its Watchlist, and there is no device to make a program for.
    session.disconnect();
    CHECK(await([&] { return source.state() == "none"; }));
    device.stop();
}
} // namespace program_checks
