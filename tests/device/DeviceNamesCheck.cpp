// Rename the device, and what the header says (ID-1). One name and one dialog, which finds the place for it and says it
// before the press: a board whose name is its firmware's is called so on this computer and hears nothing of it, one
// that keeps its name has it written into itself. Never both, never without an ID, and never over a list that is
// broken or in another program's hands. The sign stands beside a name that does not tell which one it is. MIT.
// Before Qt, whose `emit` is a word.
#include <telemetry/Telemetry.hpp>
#include <integration/tcp/DeviceServer.hpp>
#include <integration/telemetry/v3/IdentityFile.hpp>
#include "DeviceNamesCheck.hpp"
#include "App.hpp"
#include "DemoDevice.hpp"
#include <Telemetry/UX/DeviceNames.hpp>
#include <integration/qt/DeviceListener.hpp>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QLockFile>
#include <QtCore/QStandardPaths>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <cstdio>
#include <functional>

namespace ux = telemetry::ux;
namespace {
using Identity = telemetry::integration::qt::ConnectionSession::IdentityState;
const auto Nucleo = QStringLiteral("1D003F001251333239353333"), Other = QStringLiteral("2A004B001251333239353333");

// A board as the SDK's examples make it: the name is in the firmware.
float gain = 1;
constexpr telemetry::Model model{telemetry::group("room", telemetry::field("Gain", gain))};
struct Board {
    resource::telemetry::v3::IdentityFile identity;
    telemetry::integration::tcp::DeviceServer<model, {.files = 1, .pushFields = 4}> server{resource::file(telemetry::protocol::identity::path, identity)};
    telemetry::integration::qt::DeviceListener listener{server};
    explicit Board(const QString& id, const char* name = "NUCLEO-H7S3L8")
    {
        (void)identity.set(id.toStdString(), name, "Example", "1.0");
        (void)listener.listen(0);
    }
    quint16 port() const { return listener.port(); }
};

bool await(const std::function<bool()>& done, int milliseconds = 15000)
{
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < milliseconds)
        QTest::qWait(5);
    return done();
}
QByteArray read(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
bool put(const QString& path, const QByteArray& bytes)
{
    QFile file(path);
    return QDir().mkpath(QFileInfo(path).absolutePath()) && file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
}
QQuickItem* find(QQuickItem* under, const QString& name)
{
    if (!under || !under->isVisible())
        return nullptr;
    if (under->objectName() == name)
        return under;
    for (auto* child : under->childItems())
        if (auto* item = find(child, name))
            return item;
    return nullptr;
}
} // namespace

bool runDeviceNamesCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder, const QString& screenshot)
{
    unsigned checks = 0, failed = 0;
    // The words after what they are of: two arguments are made in any order.
    const auto check = [&](const std::function<bool()>& done, const std::function<QString()>& words) {
        const bool right = done();
        const auto what = words();
        ++checks;
        failed += right ? 0 : 1;
        std::printf("device names %s: %s\n", right ? "PASS" : "FAIL", qPrintable(what));
        std::fflush(stdout);
        return right;
    };
    auto& names = ux::DeviceNames::instance();
    // The list of whoever runs this is not touched.
    const auto mine = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)).filePath(QStringLiteral("Telemetry/device-names.json"));
    if (!check([&] { return !names.file().isEmpty() && QFileInfo(names.file()).absoluteFilePath() != QFileInfo(mine).absoluteFilePath() && qEnvironmentVariableIsSet("TELEMETRY_DEVICE_NAMES"); },
               [&] { return QStringLiteral("the list of names is this check's own: %1").arg(names.file()); }))
        return false;
    const auto list = QDir(folder).filePath(QStringLiteral("names/device-names.json"));
    names.setFile(list);

    auto& connection = app.connection();
    auto& device = app.device();
    auto* root = app.root();
    auto* controller = root->findChild<QObject*>(QStringLiteral("connectionController"));
    auto* item = root->findChild<QObject*>(QStringLiteral("renameDeviceItem"));
    auto* dialog = root->findChild<QObject*>(QStringLiteral("renameDeviceDialog"));
    auto* chip = root->findChild<QQuickItem*>(QStringLiteral("connectionChip"));
    if (!check([&] { return controller && item && dialog && chip; }, [&] { return QStringLiteral("the window has the menu, the dialog and the chip"); }))
        return false;
    // Where all of the header has its place, also with the text at twice its size.
    const int wide = 1280 * std::max(1, qRound(chip->implicitHeight() / 24));
    window.resize(wide, 720);
    const auto inWindow = [&](const char* name) {
        auto* found = find(window.contentItem(), QString::fromLatin1(name));
        return found ? found : find(dialog->property("contentItem").value<QQuickItem*>(), QString::fromLatin1(name));
    };
    const auto text = [&](const char* name) {
        const auto* found = inWindow(name);
        return found ? found->property("text").toString() : QStringLiteral("(not there)");
    };
    const auto shot = [&](const char* suffix) {
        if (screenshot.isEmpty())
            return;
        const QFileInfo file(screenshot);
        QTest::qWait(250);
        window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QString::fromLatin1(suffix)));
    };
    const auto connectTo = [&](quint16 port) {
        QVariant done;
        QMetaObject::invokeMethod(controller, "select", Q_RETURN_ARG(QVariant, done), Q_ARG(QVariant, QStringLiteral("tcp")),
                                  Q_ARG(QVariant, (QVariantMap{{QStringLiteral("host"), QStringLiteral("127.0.0.1")}, {QStringLiteral("port"), int(port)}})));
        QMetaObject::invokeMethod(controller, "connectSelected", Q_RETURN_ARG(QVariant, done));
        const bool there = done.toBool() && await([&] { return connection.ready() && connection.identityState() != Identity::Reading && !connection.busy(); });
        QTest::qWait(50);
        return there;
    };
    const auto close = [&] {
        QMetaObject::invokeMethod(controller, "closeConnection");
        return await([&] { return !connection.ready() && !connection.connecting(); });
    };
    const auto header = [&] { return text("connectionState") + (inWindow("deviceSign") ? QStringLiteral(" | ") + text("deviceSign") : QString()); };
    const auto tip = [&] { return chip->property("idText").toString().replace(QLatin1Char('\n'), QStringLiteral(" | ")); };
    const auto open = [&] {
        QMetaObject::invokeMethod(item, "triggered");
        return await([&] { return dialog->property("opened").toBool(); }, 3000);
    };
    const auto shut = [&] { return await([&] { return !dialog->property("visible").toBool(); }, 3000); };
    const auto type = [&](const QString& name) {
        auto* field = inWindow("renameDeviceName");
        if (!field)
            return;
        QTest::keyClick(&window, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClick(&window, Qt::Key_Delete);
        for (const auto each : name)
            QTest::keyClick(&window, each.toLatin1());
        QTest::qWait(20);
    };
    const auto pressable = [&] { const auto* button = dialog->property("canRename").toBool() ? inWindow("renameDeviceName") : nullptr; return button != nullptr; };

    Board board(Nucleo);
    if (!check([&] { return connectTo(board.port()); }, [&] { return QStringLiteral("connected to a board whose name is its firmware's"); }))
        return false;
    const auto sign = QStringLiteral("1D003F0012\u20263333"), place = QStringLiteral("127.0.0.1:%1").arg(board.port());
    check([&] { return header() == QStringLiteral("Connected \u00b7 NUCLEO-H7S3L8 | ") + sign; }, [&] { return QStringLiteral("the sign stands beside that name: \"%1\"").arg(header()); });
    check([&] { return window.title().startsWith(QStringLiteral("NUCLEO-H7S3L8 ") + sign + QStringLiteral(" \u2014 ")); }, [&] { return QStringLiteral("and in the title: \"%1\"").arg(window.title()); });
    check([&] { return tip() == QStringLiteral("ID %1 | %2").arg(Nucleo, place); }, [&] { return QStringLiteral("its tip has the whole ID and the place: \"%1\"").arg(tip()); });
    for (const int width : {1000, 1280}) {
        window.resize(width, 720);
        QTest::qWait(60);
        const auto* signLabel = inWindow("deviceSign");
        const auto right = signLabel ? signLabel->mapToItem(chip, QPointF(signLabel->width(), 0)).x() : 0;
        check([&] { return (signLabel || wide > width) && (!signLabel || signLabel->width() + 0.5 >= signLabel->implicitWidth()) && right <= chip->width() + 0.5 && window.title().contains(sign); },
              [&] { return QStringLiteral("%1 px: the sign is %2, and in the title").arg(width).arg(signLabel ? QStringLiteral("whole and in the chip") : QStringLiteral("gone whole")); });
        shot(width == 1000 ? "-firmware-1000.png" : "-firmware-1280.png");
    }
    window.resize(wide, 720);
    // Neither a name nor its sign makes the window wider, whatever else stands in the header: the name gives way first, and
    // where it has no more to give the sign goes, whole. The title and the tip have both.
    const auto least = [&] { QTest::qWait(60); return window.minimumWidth(); };
    const auto longest = QString(64, u'W');
    for (const bool busy : {false, true}) {
        device.setAllowMutations(busy);
        if (busy) {
            (void)device.addWatchPaths({QStringLiteral("room/Gain")});
            QTest::qWait(50);
            check([&] { device.startWatch(); return await([&] { return device.watchActive(); }); }, [&] { return QStringLiteral("polled, and changes allowed"); });
        }
        const int plain = [&] { (void)names.setName(Nucleo, QStringLiteral("P")); return least(); }();
        check([&] { return names.setName(Nucleo, longest).isEmpty() && least() == plain; }, [&] { return QStringLiteral("with a name of 64 letters the window needs %1 px, and with one of one letter %2").arg(window.minimumWidth()).arg(plain); });
        check([&] { return names.setName(Nucleo, {}).isEmpty() && least() == plain; }, [&] { return QStringLiteral("with the sign %1 px").arg(window.minimumWidth()); });
        for (const int width : {900, 1000, 1100, 1280}) {
            window.resize(width, 720);
            QTest::qWait(80);
            const auto* state = inWindow("connectionState");
            const auto* mark = inWindow("deviceSign");
            const auto* lock = inWindow("allowChanges");
            const auto end = lock->mapToItem(window.contentItem(), QPointF(lock->width(), 0)).x();
            const auto over = mark ? state->mapToItem(chip, QPointF(state->width(), 0)).x() - mark->x() : 0;
            check([&] { return window.width() == std::max(width, plain) && end <= window.width() + 0.5 && over <= 0.5 && state->width() > 40 && (!mark || mark->width() + 0.5 >= mark->implicitWidth()) &&
                           (mark || state->width() + 1 < state->implicitWidth()); },
                  [&] { return QStringLiteral("asked for %1 px it is %2: the state has %3 of %4, the sign %5, and the last button ends at %6").arg(width).arg(window.width()).arg(state->width()).arg(state->implicitWidth()).arg(mark ? QStringLiteral("whole") : QStringLiteral("gone")).arg(end); });
            if (busy && width <= 1000)
                shot(width == 900 ? "-busy-900.png" : "-busy-1000.png");
        }
        if (busy)
            device.stopWatch();
    }
    device.setAllowMutations(false);
    window.resize(wide, 720);
    (void)QFile::remove(list);
    names.reload();
    QTest::qWait(60);
    // Every connection begins Read-only: a name that stays here changes nothing of the device.
    const auto folderBefore = app.fileTransfers().deviceFolderName();
    check([&] { return !device.allowMutations() && item->property("enabled").toBool() && item->property("text").toString() == QStringLiteral("Re&name the device\u2026"); },
          [&] { return QStringLiteral("it is offered, also Read-only"); });
    check([&] { return open() && text("renameDevicePlace") == QStringLiteral("This device keeps no name, so it stays on this computer.") && text("renameDeviceId") == QStringLiteral("ID ") + Nucleo; },
          [&] { return QStringLiteral("where the name goes is said first: \"%1\" \"%2\"").arg(text("renameDevicePlace"), text("renameDeviceId")); });
    const auto spoken = [](QObject* item, const char* what) { return QQmlExpression(qmlContext(item), item, QStringLiteral("Accessible.") + QLatin1String(what)).evaluate().toString(); };
    check([&] { return spoken(inWindow("renameDeviceName"), "description") == QStringLiteral("This device keeps no name, so it stays on this computer. ID ") + Nucleo; },
          [&] { return QStringLiteral("and to who hears the field alone: \"%1\"").arg(spoken(inWindow("renameDeviceName"), "description")); });
    check([&] { return text("renameDeviceName") == QStringLiteral("NUCLEO-H7S3L8") && !pressable(); }, [&] { return QStringLiteral("it begins with the name it has, and there is nothing to do yet"); });
    type(QStringLiteral(" Pump"));
    check([&] { return !pressable() && text("renameDeviceProblem") == QStringLiteral("It starts or ends with a space."); }, [&] { return QStringLiteral("what is no name is said as it is typed: \"%1\"").arg(text("renameDeviceProblem")); });
    type(QStringLiteral("Pump 3"));
    check([&] { return pressable() && text("renameDeviceBytes") == QStringLiteral("6 of 64 bytes"); }, [&] { return QStringLiteral("a name: %1").arg(text("renameDeviceBytes")); });
    shot("-dialog-here.png");
    // Another program has its turn with the list: nothing is written, and it can be tried again.
    (void)QDir().mkpath(QFileInfo(list).absolutePath());
    {
        QLockFile turn(list + QStringLiteral(".turn"));
        check([&] { return turn.lock(); }, [&] { return QStringLiteral("another program writes the names"); });
        QTest::keyClick(&window, Qt::Key_Return);
        QTest::qWait(50);
        check([&] { return dialog->property("visible").toBool() && !QFileInfo::exists(list) && text("renameDeviceOutcome") == QStringLiteral("Not renamed: another program is writing the names, try again."); },
              [&] { return QStringLiteral("it is said, and the dialog stays: \"%1\"").arg(text("renameDeviceOutcome")); });
        shot("-dialog-refused.png");
    }
    QTest::keyClick(&window, Qt::Key_Return);
    check([&] { return shut() && header() == QStringLiteral("Connected \u00b7 Pump 3"); }, [&] { return QStringLiteral("and called so at once, without the sign: \"%1\"").arg(header()); });
    check([&] { return window.title().startsWith(QStringLiteral("Pump 3 \u2014 ")) && tip() == QStringLiteral("Calls itself NUCLEO-H7S3L8 | ID %1 | %2").arg(Nucleo, place); },
          [&] { return QStringLiteral("the title, and the tip: \"%1\" \"%2\"").arg(window.title(), tip()); });
    shot("-named-1280.png");
    check([&] { return names.name(Nucleo) == QStringLiteral("Pump 3") && read(list).contains("\"Pump 3\""); }, [&] { return QStringLiteral("it is in the list"); });
    check([&] { return board.identity.name() == "NUCLEO-H7S3L8" && connection.deviceName() == QStringLiteral("NUCLEO-H7S3L8") && app.fileTransfers().deviceFolderName() == folderBefore; },
          [&] { return QStringLiteral("the device has heard nothing of it, and its folder is called as it was: %1").arg(folderBefore); });
    const auto line = app.eventLog().index(0, 0).data(ux::LogModel::LineRole).toString();
    check([&] { return line.contains(QStringLiteral("NUCLEO-H7S3L8 (%1) is called Pump 3 on this computer").arg(Nucleo)); }, [&] { return QStringLiteral("the Log has whose name that is: \"%1\"").arg(line); });
    // A name with signs of a sentence in it, and one of which nothing can be seen.
    const auto odd = QStringLiteral("&Pump %1 %2");
    check([&] { return open(); }, [&] { return QStringLiteral("once more"); });
    inWindow("renameDeviceName")->setProperty("text", QStringLiteral("\u200B\u2800"));
    check([&] { return !pressable() && text("renameDeviceProblem") == QStringLiteral("Nothing of it can be seen."); }, [&] { return QStringLiteral("nothing to be seen: \"%1\"").arg(text("renameDeviceProblem")); });
    type(odd);
    QTest::keyClick(&window, Qt::Key_Return);
    check([&] { return shut() && header() == QStringLiteral("Connected \u00b7 ") + odd && window.title() == odd + QStringLiteral(" \u2014 Telemetry Client"); }, [&] { return QStringLiteral("whatever signs are in it: \"%1\" \"%2\"").arg(header(), window.title()); });
    const auto renamed = app.eventLog().index(0, 0).data(ux::LogModel::LineRole).toString();
    check([&] { return renamed.contains(QStringLiteral("NUCLEO-H7S3L8 (%1) is called %2 on this computer").arg(Nucleo, odd)); }, [&] { return QStringLiteral("and in the Log: \"%1\"").arg(renamed); });
    // While it is away it is called as it is called now.
    const auto held = [&] { return controller->property("held").toMap().value(QStringLiteral("text")).toString(); };
    check([&] { return held() == QStringLiteral("%1 on %2").arg(odd, place); }, [&] { return QStringLiteral("what is looked for: \"%1\"").arg(held()); });
    board.listener.disconnectClient();
    check([&] { return await([&] { return !connection.ready(); }) && names.setName(Nucleo, QStringLiteral("Pump 3")).isEmpty() && held() == QStringLiteral("Pump 3 on %1").arg(place); }, [&] { return QStringLiteral("called otherwise while it is away: \"%1\"").arg(held()); });
    check([&] { return connectTo(board.port()); }, [&] { return QStringLiteral("there again"); });
    // Empty, it has its firmware's again.
    check([&] { return open() && text("renameDeviceName") == QStringLiteral("Pump 3"); }, [&] { return QStringLiteral("opened again, it has the name from here"); });
    type({});
    check([&] { return pressable() && text("renameDeviceProblem").isEmpty(); }, [&] { return QStringLiteral("an empty field is an answer"); });
    shot("-dialog-empty.png");
    QTest::keyClick(&window, Qt::Key_Return);
    check([&] { return shut() && await([&] { return header() == QStringLiteral("Connected \u00b7 NUCLEO-H7S3L8 | ") + sign; }, 2000) && names.name(Nucleo).isEmpty(); }, [&] { return QStringLiteral("and takes it away: \"%1\"").arg(header()); });
    // A list that is not understood is left alone, and that is said before anything is typed.
    for (const auto& [bytes, why] : {std::pair<const char*, const char*>{"{", "is no list of names"}, {"{\"format\":2}", "was written by a newer version of the program"}}) {
        check([&] { return put(list, bytes) && open() && !pressable() && text("renameDeviceProblem").contains(QLatin1String(why)); }, [&] { return QStringLiteral("\"%1\"").arg(text("renameDeviceProblem")); });
        type(QStringLiteral("Pump 3"));
        check([&] { return !pressable(); }, [&] { return QStringLiteral("nothing can be pressed"); });
        QTest::keyClick(&window, Qt::Key_Escape);
        check([&] { return shut() && read(list) == bytes; }, [&] { return QStringLiteral("and the file is as it was"); });
    }
    check([&] { return QFile::remove(list); }, [&] { return QStringLiteral("the list goes"); });
    // The same once more from another program, heard at the next connection; and another device with that name.
    check([&] { return close() && put(list, QStringLiteral("{\"format\":1,\"names\":{\"%1\":{\"name\":\"Pump 3\"}}}").arg(Nucleo).toUtf8()) && connectTo(board.port()) &&
              header() == QStringLiteral("Connected \u00b7 Pump 3"); }, [&] { return QStringLiteral("a name given in another program: \"%1\"").arg(header()); });
    check([&] { return close(); }, [&] { return QStringLiteral("away"); });
    demo::DemoDevice keeps;
    demo::DemoDevice::Options options;
    options.paused = true;
    options.deviceId = Other;
    options.deviceName = QStringLiteral("Pump 3");
    check([&] { return keeps.start(options) && connectTo(keeps.port()) && header() == QStringLiteral("Connected \u00b7 Pump 3 | 2A004B0012\u20263333"); },
          [&] { return QStringLiteral("one that keeps its name, the same as another one in Recent: \"%1\"").arg(header()); });
    // It keeps its name: one from here waits for it in the field, and goes once the device has it.
    check([&] { return names.setName(Other, QStringLiteral("Mixer 2")).isEmpty() && header().startsWith(QStringLiteral("Connected \u00b7 Pump 3")); }, [&] { return QStringLiteral("its own name stands, whatever the list has"); });
    check([&] { return !item->property("enabled").toBool(); }, [&] { return QStringLiteral("Read-only locks a change of the device"); });
    device.setAllowMutations(true);
    QTest::qWait(20);
    check([&] { return item->property("enabled").toBool() && open() && text("renameDevicePlace") == QStringLiteral("Written into the device: every program sees it.") &&
              text("renameDeviceName") == QStringLiteral("Mixer 2") && pressable(); }, [&] { return QStringLiteral("the one from here is in the field: \"%1\", \"%2\"").arg(text("renameDeviceName"), text("renameDevicePlace")); });
    shot("-dialog-device.png");
    QTest::keyClick(&window, Qt::Key_Return);
    check([&] { return await([&] { return dialog->property("done").toBool(); }) && connection.deviceName() == QStringLiteral("Mixer 2") && names.name(Other).isEmpty() && names.name(Nucleo) == QStringLiteral("Pump 3"); },
          [&] { return QStringLiteral("the device has it, and the list has it no more: \"%1\"").arg(text("renameDeviceOutcome")); });
    QMetaObject::invokeMethod(dialog, "close");
    check([&] { return shut() && header() == QStringLiteral("Connected \u00b7 Mixer 2"); }, [&] { return QStringLiteral("called so, and nobody else is: \"%1\"").arg(header()); });
    check([&] { return close(); }, [&] { return QStringLiteral("away"); });
    // Without an ID there is no name: it would be the next board's at that port.
    demo::DemoDevice nameless;
    options = {};
    options.paused = true;
    options.withoutId = true;
    check([&] { return nameless.start(options) && connectTo(nameless.port()) && !item->property("enabled").toBool() &&
              item->property("text").toString() == QStringLiteral("Re&name the device\u2026 (it does not say which one it is)"); }, [&] { return QStringLiteral("one without an ID: \"%1\"").arg(item->property("text").toString()); });
    check([&] { return header() == QStringLiteral("Connected") && tip() == QStringLiteral("127.0.0.1:%1").arg(nameless.port()); }, [&] { return QStringLiteral("and the header: \"%1\", \"%2\"").arg(header(), tip()); });
    (void)close();
    check([&] { return !item->property("enabled").toBool() && item->property("text").toString() == QStringLiteral("Re&name the device\u2026"); }, [&] { return QStringLiteral("and without a device"); });
    names.setFile({});
    std::printf("device names: %u checks, %u failed\n", checks, failed);
    return failed == 0;
}
