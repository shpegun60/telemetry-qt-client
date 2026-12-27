// The Serial method's settings, labels, refusals and words. No port, no window. MIT.
#include "Checks.hpp"
#include "App.hpp"
#include "connection/serial/SerialMethod.hpp"

#include <integration/qt/ConnectionSession.hpp>
#include <integration/qt/SerialWords.hpp>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <limits>

namespace telemetry_client::checks {
namespace {
QVariantMap at(const QVariant& port, const QVariant& baud)
{
    return {{QStringLiteral("port"), port}, {QStringLiteral("baud"), baud}};
}
} // namespace

void checkMethod(Tally& check)
{
    using serial::PortFault;
    using serial::PortNames;
    using PortWords = telemetry::integration::qt::SerialWords;
    ConnectionMethod::Session session;
    SerialMethod method(session);
    const auto first = ownNamed("com6", "ttyACM0"), name = ownNamed("COM6", "/dev/ttyACM0");

    check(method.id() == QStringLiteral("serial") && method.title() == QStringLiteral("Serial") &&
              method.description() == QStringLiteral("Port and baud rate"))
          .says(QStringLiteral("the method's id, title and description"));
    const auto defaults = method.defaults();
    check(!defaults.contains(QStringLiteral("port")) && defaults.value(QStringLiteral("baud")) == 115200)
          .says(QStringLiteral("no port and 115,200 baud to begin with"));

    // One port, however it is spelt.
    const auto windows = [](const char* typed) { return serial::portName(QString::fromLatin1(typed), PortNames::Windows); };
    const auto elsewhere = [](const char* typed) { return serial::portName(QString::fromLatin1(typed), PortNames::Unix); };
    check(windows("com6") == QStringLiteral("COM6") && windows(" COM6 ") == QStringLiteral("COM6") &&
              windows("\\\\.\\com12") == QStringLiteral("COM12") && windows("").isEmpty())
          .says(QStringLiteral("com6, COM6 and the device path are one port on Windows"));
    check(elsewhere("ttyACM0") == QStringLiteral("/dev/ttyACM0") && elsewhere(" /dev/ttyACM0") == QStringLiteral("/dev/ttyACM0") &&
              elsewhere("/dev/serial/by-id/usb-ST_Link-if02") == QStringLiteral("/dev/serial/by-id/usb-ST_Link-if02") &&
              elsewhere("ttyacm0") != elsewhere("ttyACM0") && elsewhere("  ").isEmpty())
          .says(QStringLiteral("a path keeps its case on Linux, a bare name gets /dev/"));

    check(method.label(at(first, 115200)) == name + QStringLiteral(" at 115,200 baud")).says(QStringLiteral("the label"));
    check(method.label(at(first, 115200)) == method.label(at(name, 115200.0)))
          .says(QStringLiteral("two spellings of a port have one label, the baud an int or JSON's double"));
    check(method.label(at(QString(), 115200)).isEmpty()).says(QStringLiteral("no port, no label"));
    check(method.folderName(at(name, 9600)) == ownNamed("Serial COM6", "Serial ttyACM0")).says(QStringLiteral("the folder's name"));

    // Recent: the second spelling replaces the first.
    ConnectionHistory history{QString()};
    for (const auto& port : {first, name})
        history.remember(method.id(), at(port, 115200), method.label(at(port, 115200)), true);
    check(history.recent().size() == 1).says(QStringLiteral("two spellings are one entry in Recent"));
    // What a project or Recent stores comes back the same.
    const auto stored = QJsonDocument::fromJson(QJsonDocument(QJsonObject::fromVariantMap(at(name, 921600))).toJson())
                            .object().toVariantMap();
    check(method.problem(stored).isEmpty() && method.label(stored) == name + QStringLiteral(" at 921,600 baud"))
          .says(QStringLiteral("settings read back from JSON connect"));

    const auto noPort = QStringLiteral("Choose a port"), noBaud = QStringLiteral("Enter a baud rate from 1,200 to 4,000,000");
    check(method.problem(at(name, 115200)).isEmpty()).says(QStringLiteral("a port and a rate are enough"));
    for (const QVariant& wrong : {QVariant(), QVariant(QString()), QVariant(QStringLiteral("  ")), QVariant(6), QVariant(6.0),
                                  QVariant(true), QVariant(QVariantList{name}), QVariant(QVariantMap{})})
        check(method.problem(at(wrong, 115200)) == noPort)
              .says(QStringLiteral("a port of a wrong kind is refused: %1").arg(QString::fromLatin1(wrong.typeName())));
    for (const QVariant& wrong : {QVariant(), QVariant(QStringLiteral("115200")), QVariant(true), QVariant(0), QVariant(-9600),
                                  QVariant(1199), QVariant(4000001), QVariant(9600.5), QVariant(1e100), QVariant(-1e100),
                                  QVariant(std::numeric_limits<double>::infinity()),
                                  QVariant(std::numeric_limits<double>::quiet_NaN()), QVariant(QVariantList{9600})})
        check(method.problem(at(name, wrong)) == noBaud)
              .says(QStringLiteral("a baud rate of a wrong kind or out of range is refused: %1 %2")
                  .arg(QString::fromLatin1(wrong.typeName()), wrong.toString()));
    check(method.problem(at(name, 1200)).isEmpty() && method.problem(at(name, 4000000)).isEmpty())
          .says(QStringLiteral("both ends of the range connect"));
    // open() refuses the same way, before any port is touched.
    check(method.open(at(name, QStringLiteral("115200"))) == noBaud && !session.connecting())
          .says(QStringLiteral("open() refuses in words and starts nothing"));

    // Every failure names the port at its start, where the header's chip shows it.
    for (const auto fault : {PortFault::Absent, PortFault::Taken, PortFault::NotPermitted, PortFault::BadRate, PortFault::Slow,
                             PortFault::Failed, PortFault::Gone, PortFault::Stopped}) {
        const auto words = PortWords::failure({fault, QStringLiteral("detail")}, name, 115200);
        std::printf("  %s\n", qPrintable(words));
        check(words.left(40).contains(name)).says(QStringLiteral("a failure names its port first: %1").arg(words));
    }
    for (const auto& words : {PortWords::noAnswer(name, 115200), PortWords::notTelemetry(name, 115200),
                              PortWords::fellSilent(name), PortWords::wrongAnswer(name),
                              PortWords::stoppedAnswering(name) + QStringLiteral(" exchange timed out")}) {
        std::printf("  %s\n", qPrintable(words));
        check(words.left(45).contains(name)).says(QStringLiteral("a silence names its port first: %1").arg(words));
    }
    check(PortWords::failure({PortFault::NotPermitted, {}}, name, 115200).contains(QStringLiteral("dialout")) &&
              PortWords::failure({PortFault::NotPermitted, QStringLiteral("uucp")}, name, 115200).contains(QStringLiteral("-aG uucp")))
          .says(QStringLiteral("no permission names the group that has it, dialout when it is not known"));

    // The list: the likely device first, COM10 after COM9.
    QList<serial::PortEntry> ports{{QStringLiteral("COM10"), {}, false}, {QStringLiteral("COM9"), {}, false},
                                   {QStringLiteral("COM12"), {}, true}, {QStringLiteral("COM1"), {}, false}};
    serial::sortPorts(ports);
    QStringList order;
    for (const auto& port : ports)
        order += port.name;
    check(order == QStringList{QStringLiteral("COM12"), QStringLiteral("COM1"), QStringLiteral("COM9"), QStringLiteral("COM10")})
          .says(QStringLiteral("USB ports first, then in the order of their numbers"));
}
} // namespace telemetry_client::checks
