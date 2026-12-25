// Looking for the serial ports while a driver does not answer: the list comes
// from the next look, a late answer does not replace a newer one, and neither
// the method's end nor the program's waits for the driver. No window. MIT.
#include "Checks.hpp"
#include "SerialBench.hpp"
#include "connection/serial/SerialMethod.hpp"

#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QProcess>
#include <QtCore/QThread>
#include <memory>

namespace telemetry_client::checks {
namespace {
using Session = ConnectionMethod::Session;

QStringList names(const SerialMethod& method)
{
    QStringList names;
    for (const auto& port : method.ports())
        names += port.toMap().value(QStringLiteral("name")).toString();
    return names;
}

// The form asks every 2 s and whenever its list opens; here more often.
bool askUntil(SerialMethod& method, const std::function<bool()>& done, int milliseconds)
{
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < milliseconds) {
        method.findPorts();
        settle(50);
    }
    return done();
}
} // namespace

void checkLooking(Tally& check)
{
    const auto first = ownNamed("COM3", "/dev/ttyS0"), second = ownNamed("COM6", "/dev/ttyACM0");
    SerialBench bench;
    Session session;
    auto method = std::make_unique<SerialMethod>(session, bench.system());
    bench.plug({first, QStringLiteral("Communications Port"), false});

    // The first look sees one port and does not come back.
    bench.holdLooks(1);
    QElapsedTimer clock;
    clock.start();
    const bool early = askUntil(*method, [&] { return method->portsKnown(); }, 1000);
    check(!early && bench.listCount() == 1).says(QStringLiteral("a look the driver holds is waited for, not doubled (%1 looks in 1 s)").arg(bench.listCount()));
    bench.plug({second, QStringLiteral("STMicroelectronics STLink Virtual COM Port"), true});
    check(askUntil(*method, [&] { return method->portsKnown(); }, 15000) && names(*method) == QStringList{second, first} &&
          bench.listCount() == 2)
          .says(QStringLiteral("then the next look finds the ports: %1, after %2 ms and %3 looks")
                    .arg(names(*method).join(QStringLiteral(", "))).arg(clock.elapsed()).arg(bench.listCount()));
    bench.letLooksGo();
    settle(300);
    check(names(*method) == QStringList{second, first})
          .says(QStringLiteral("the first one's late answer does not replace the newer list: %1").arg(names(*method).join(QStringLiteral(", "))));
    bench.unplug(first);
    check(askUntil(*method, [&] { return names(*method) == QStringList{second}; }, 3000))
          .says(QStringLiteral("and the ports are looked for as before: %1").arg(names(*method).join(QStringLiteral(", "))));

    // The method goes while the driver holds a look; its answer finds nobody.
    bench.holdLooks(1);
    const auto looks = bench.listCount();
    method->findPorts();
    (void)await([&] { return bench.listCount() > looks; }, 3000);
    clock.restart();
    method.reset();
    check(clock.elapsed() < 1000).says(QStringLiteral("the method ends without waiting for the driver (%1 ms)").arg(clock.elapsed()));
    bench.letLooksGo();
    settle(300);

    // The same for the whole program, the driver answering just after its end,
    // and never.
    for (const auto* driver : {"answered", "silent"}) {
        QProcess program;
        clock.restart();
        program.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--end-while-looking"), QString::fromLatin1(driver)});
        const bool ended = program.waitForFinished(8000);
        const auto took = clock.elapsed();
        if (!ended) {
            program.kill();
            (void)program.waitForFinished(5000);
        }
        check(ended && program.exitStatus() == QProcess::NormalExit && program.exitCode() == 0)
              .says(QStringLiteral("the program ends while it looks for the ports, the driver %1 (%2 ms, exit %3)")
                        .arg(QString::fromLatin1(driver)).arg(took).arg(program.exitCode()));
    }
}

int endWhileLooking(int& argc, char** argv, bool driverAnswers)
{
    SerialBench bench;
    bench.holdLooks(1);
    bool looks = false;
    {
        QCoreApplication application(argc, argv);
        Session session;
        SerialMethod method(session, bench.system());
        method.findPorts();
        looks = await([&] { return bench.listCount() == 1; }, 3000);
    }
    if (driverAnswers) {
        bench.letLooksGo();
        QThread::msleep(300);
    }
    return looks ? 0 : 1;
}
} // namespace telemetry_client::checks
