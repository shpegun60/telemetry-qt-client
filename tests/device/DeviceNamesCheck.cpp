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
#include <Telemetry/UX/ModbusMap.hpp>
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
    // Nor are the descriptions that his client has read, and ours are kept nowhere.
    const auto cache = QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)).absolutePath();
    if (!check([&] { const QFileInfo kept(app.connection().descriptionFolder()); return !kept.filePath().isEmpty() && !kept.filePath().startsWith(cache) && !kept.isDir() && qEnvironmentVariableIsSet("TELEMETRY_DESCRIPTIONS"); },
               [&] { return QStringLiteral("no description is kept by it: %1").arg(app.connection().descriptionFolder()); }))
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
    // The header's width follows its words by a frame: until then a name that has grown stands there alone. So it is what comes, and stays.
    const auto says = [&](const QString& wanted) {
        const bool comes = await([&] { return header() == wanted; }, 2000);
        QTest::qWait(60);
        return comes && header() == wanted;
    };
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
    check([&] { return says(QStringLiteral("Connected \u00b7 NUCLEO-H7S3L8 | ") + sign); }, [&] { return QStringLiteral("the sign stands beside that name: \"%1\"").arg(header()); });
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
    // A short name has its sign as well: two boards that are both called so.
    for (const auto* brief : {"P", "H7", "Fan", "Pump"}) {
        const auto name = QString::fromLatin1(brief);
        // As it stands once the header has its width, and not on the way there.
        const bool both = names.setName(Nucleo, name).isEmpty() && names.setName(Other, name).isEmpty();
        QTest::qWait(150);
        check([&] { return both && says(QStringLiteral("Connected \u00b7 %1 | ").arg(name) + sign); },
              [&] { return QStringLiteral("one of two that are called %1: \"%2\"").arg(name, header()); });
    }
    (void)names.setName(Other, {});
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
                           // Without the sign the word may have the room that it took, if that is enough.
                           (mark || state->property("text").toString() == QStringLiteral("NUCLEO-H7S3L8") || state->width() + 0.5 >= state->implicitWidth()) &&
                           chip->property("words").toString() == QStringLiteral("Connected \u00b7 NUCLEO-H7S3L8"); },
                  [&] { return QStringLiteral("asked for %1 px it is %2: \"") .arg(width).arg(window.width()) + state->property("text").toString() + QStringLiteral("\" has %1 of %2, the sign %3, and the last button ends at %4").arg(state->width()).arg(state->implicitWidth()).arg(mark ? QStringLiteral("whole") : QStringLiteral("gone")).arg(end); });
            if (busy && width <= 1000)
                shot(width == 900 ? "-busy-900.png" : "-busy-1000.png");
        }
        // At the narrowest two that were given names here are told apart: the word gives way before the name.
        window.resize(wide > 1280 ? 1280 : 900, 720);
        for (const auto* given : {"Pump 3", "Pump 4"}) {
            (void)names.setName(Nucleo, QString::fromLatin1(given));
            check([&] { const auto* state = inWindow("connectionState"); return await([&] { return state->property("text").toString().endsWith(QString::fromLatin1(given)) && state->width() + 0.5 >= state->implicitWidth(); }, 2000); },
                  [&] { return QStringLiteral("%1 px: \"%2\"").arg(window.width()).arg(header()); });
        }
        if (busy && wide == 1280)
            shot("-busy-named.png");
        (void)names.setName(Nucleo, {});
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
    check([&] { return shut() && says(QStringLiteral("Connected \u00b7 Pump 3")); }, [&] { return QStringLiteral("and called so, without the sign: \"%1\"").arg(header()); });
    check([&] { return window.title().startsWith(QStringLiteral("Pump 3 \u2014 ")) && tip() == QStringLiteral("Calls itself NUCLEO-H7S3L8 | ID %1 | %2").arg(Nucleo, place); },
          [&] { return QStringLiteral("the title, and the tip: \"%1\" \"%2\"").arg(window.title(), tip()); });
    shot("-named-1280.png");
    check([&] { return names.name(Nucleo) == QStringLiteral("Pump 3") && read(list).contains("\"Pump 3\""); }, [&] { return QStringLiteral("it is in the list"); });
    check([&] { return board.identity.name() == "NUCLEO-H7S3L8" && connection.deviceName() == QStringLiteral("NUCLEO-H7S3L8") && app.fileTransfers().deviceFolderName() == folderBefore; },
          [&] { return QStringLiteral("the device has heard nothing of it, and its folder is called as it was: %1").arg(folderBefore); });
    const auto line = app.eventLog().index(0, 0).data(ux::LogModel::LineRole).toString();
    check([&] { return line.contains(QStringLiteral("NUCLEO-H7S3L8 (%1) is called Pump 3 on this computer").arg(Nucleo)); }, [&] { return QStringLiteral("the Log has whose name that is: \"%1\"").arg(line); });
    // The file that is offered for its Modbus map keeps the letters of every script; what an address or a file system takes for its own goes.
    auto* exported = qobject_cast<ux::ModbusMap*>(root->findChild<QObject*>(QStringLiteral("deviceModbusExport"))->property("modbusMap").value<QObject*>());
    const auto today = QDate::currentDate().toString(Qt::ISODate);
    for (const auto& [name, file] : {std::pair{QStringLiteral("\u041D\u0430\u0441\u043E\u0441 3"), QStringLiteral("\u043D\u0430\u0441\u043E\u0441-3")}, {QStringLiteral("\u0407\u0436\u0430\u043A #1/%2"), QStringLiteral("\u0457\u0436\u0430\u043A-1-2")},
                                     {QStringLiteral("\u30DD\u30F3\u30D7 7"), QStringLiteral("\u30DD\u30F3\u30D7-7")}, {QStringLiteral("Pump 3"), QStringLiteral("pump-3")}})
        check([&] { return exported && names.setName(Nucleo, name).isEmpty() && exported->exportName(QStringLiteral("xlsx")) == QStringLiteral("%1-modbus-%2.xlsx").arg(file, today); },
              [&] { return QStringLiteral("the map of \"%1\" goes into \"%2\"").arg(name, exported ? exported->exportName(QStringLiteral("xlsx")) : QString()); });
    // A name with signs of a sentence in it, and one of which nothing can be seen.
    const auto odd = QStringLiteral("&Pump %1 %2");
    check([&] { return open(); }, [&] { return QStringLiteral("once more"); });
    inWindow("renameDeviceName")->setProperty("text", QStringLiteral("\u200B\u2800"));
    check([&] { return !pressable() && text("renameDeviceProblem") == QStringLiteral("Nothing of it can be seen."); }, [&] { return QStringLiteral("nothing to be seen: \"%1\"").arg(text("renameDeviceProblem")); });
    type(odd);
    QTest::keyClick(&window, Qt::Key_Return);
    check([&] { return shut() && says(QStringLiteral("Connected \u00b7 ") + odd) && window.title() == odd + QStringLiteral(" \u2014 Telemetry Client"); }, [&] { return QStringLiteral("whatever signs are in it: \"%1\" \"%2\"").arg(header(), window.title()); });
    const auto renamed = app.eventLog().index(0, 0).data(ux::LogModel::LineRole).toString();
    check([&] { return renamed.contains(QStringLiteral("NUCLEO-H7S3L8 (%1) is called %2 on this computer").arg(Nucleo, odd)); }, [&] { return QStringLiteral("and in the Log: \"%1\"").arg(renamed); });
    // The list is in somebody's hands as Rename is pressed: why not, and as soon as it is free it can be pressed.
    {
        const auto bytes = read(list);
        check([&] { return open(); }, [&] { return QStringLiteral("and again"); });
        type(QStringLiteral("Pump 8"));
        check([&] { return pressable() && QFile::remove(list) && QDir().mkdir(list); }, [&] { return QStringLiteral("nobody can read the list now"); });
        QTest::keyClick(&window, Qt::Key_Return);
        check([&] { return !pressable() && text("renameDeviceOutcome").contains(QStringLiteral("cannot be read")); }, [&] { return QStringLiteral("it is said: \"%1\"").arg(text("renameDeviceOutcome")); });
        check([&] { return QDir().rmdir(list) && put(list, bytes) && await([&] { return pressable(); }, 3000) && text("renameDeviceName") == QStringLiteral("Pump 8"); }, [&] { return QStringLiteral("free again, and Rename can be pressed"); });
        QTest::keyClick(&window, Qt::Key_Return);
        check([&] { return shut() && names.name(Nucleo) == QStringLiteral("Pump 8") && names.setName(Nucleo, odd).isEmpty(); }, [&] { return QStringLiteral("renamed"); });
    }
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
    check([&] { return shut() && says(QStringLiteral("Connected \u00b7 NUCLEO-H7S3L8 | ") + sign) && names.name(Nucleo).isEmpty(); }, [&] { return QStringLiteral("and takes it away: \"%1\"").arg(header()); });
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
              says(QStringLiteral("Connected \u00b7 Pump 3")); }, [&] { return QStringLiteral("a name given in another program: \"%1\"").arg(header()); });
    check([&] { return close(); }, [&] { return QStringLiteral("away"); });
    demo::DemoDevice keeps;
    demo::DemoDevice::Options options;
    options.paused = true;
    options.deviceId = Other;
    options.deviceName = QStringLiteral("Pump 3");
    check([&] { return keeps.start(options) && connectTo(keeps.port()) && says(QStringLiteral("Connected \u00b7 Pump 3 | 2A004B0012\u20263333")); },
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
    check([&] { return shut() && says(QStringLiteral("Connected \u00b7 Mixer 2")); }, [&] { return QStringLiteral("called so, and nobody else is: \"%1\"").arg(header()); });
    check([&] { return close(); }, [&] { return QStringLiteral("away"); });
    // Values of a project that the device does not have: the line stays in Problems, of this device by the name that it has now.
    {
        QVariantList fields;
        for (const auto* name : {"Gain", "Lost", "Gone"})
            fields << QVariantMap{{QStringLiteral("group"), QStringLiteral("room")}, {QStringLiteral("name"), QString::fromLatin1(name)}};
        const auto said = [&] {
            auto& problems = app.problems();
            for (int row = 0; row < problems.count(); ++row)
                if (problems.index(row).data(ux::ProblemsModel::KeyRole).toString() == QStringLiteral("project.watch"))
                    return problems.index(row).data(ux::ProblemsModel::TextRole).toString();
            return QStringLiteral("(nothing)");
        };
        const auto broken = QStringLiteral("Q%1Q %2Q");
        QVariant done;
        QMetaObject::invokeMethod(root, "activateProject", Q_RETURN_ARG(QVariant, done), Q_ARG(QVariant, QDir(folder).filePath(QStringLiteral("Bench/Bench.tproj"))), Q_ARG(QVariant, true));
        check([&] { return await([&] { return app.project().active(); }, 5000); }, [&] { return QStringLiteral("a project"); });
        QTest::qWait(300); // it takes over the Watchlist that is there, in a turn of its own
        check([&] { return names.setName(Nucleo, broken).isEmpty() && app.projectPresentation().restore({{QStringLiteral("watchlist"), QVariantMap{{QStringLiteral("version"), 1}, {QStringLiteral("intervalMs"), 1000}, {QStringLiteral("mode"), QStringLiteral("readMany")}, {QStringLiteral("fields"), fields}}}}); },
              [&] { return QStringLiteral("three values wait: \"%1\"").arg(said()); });
        check([&] { return connectTo(board.port()) && await([&] { return said() == QStringLiteral("2 watched values are not on ") + broken; }, 5000); }, [&] { return QStringLiteral("two of them are not there: \"%1\"").arg(said()); });
        check([&] { return app.eventLog().text().contains(QStringLiteral("  1 of 3 found on ")) && app.eventLog().text().contains(QStringLiteral(" \u00b7 2 are not on it")); }, [&] { return QStringLiteral("and the Log has it: \"%1\"").arg(app.eventLog().text().section(QStringLiteral("  Watch  "), -1).section(QLatin1Char('\n'), 0, 0)); });
        // The same words where the device has said its name before.
        QObject* owner = nullptr;
        for (auto* each : root->findChildren<QObject*>())
            owner = each->property("watchKey").isValid() && each->property("missingOn").isValid() ? each : owner;
        check([&] { return owner && owner->setProperty("watchState", QStringLiteral("waiting")) &&
                           QMetaObject::invokeMethod(owner, "placed", Q_ARG(QVariant, 1), Q_ARG(QVariant, 3), Q_ARG(QVariant, (QStringList{QStringLiteral("room/Lost"), QStringLiteral("room/Gone")}))) &&
                           app.eventLog().text().contains(QStringLiteral("  1 of 3 found on Q%1Q %2Q \u00b7 2 are not on it")) && said() == QStringLiteral("2 watched values are not on ") + broken; },
              [&] { return QStringLiteral("the name as it is, among the numbers: \"%1\"").arg(app.eventLog().text().section(QStringLiteral("  Watch  "), -1).section(QLatin1Char('\n'), 0, 0)); });
        check([&] { return names.setName(Nucleo, QStringLiteral("Pump 4")).isEmpty() && said() == QStringLiteral("2 watched values are not on Pump 4"); }, [&] { return QStringLiteral("called otherwise: \"%1\"").arg(said()); });
        check([&] { return close() && names.setName(Nucleo, QStringLiteral("Pump 3")).isEmpty() && said() == QStringLiteral("2 watched values are not on Pump 3"); }, [&] { return QStringLiteral("and while it is away: \"%1\"").arg(said()); });
    }
    // Without an ID there is no name: it would be the next board's at that port.
    demo::DemoDevice nameless;
    options = {};
    options.paused = true;
    options.withoutId = true;
    check([&] { return nameless.start(options) && connectTo(nameless.port()) && !item->property("enabled").toBool() &&
              item->property("text").toString() == QStringLiteral("Re&name the device\u2026 (it does not say which one it is)"); }, [&] { return QStringLiteral("one without an ID: \"%1\"").arg(item->property("text").toString()); });
    check([&] { return says(QStringLiteral("Connected")) && tip() == QStringLiteral("127.0.0.1:%1").arg(nameless.port()); }, [&] { return QStringLiteral("and the header: \"%1\", \"%2\"").arg(header(), tip()); });
    (void)close();
    check([&] { return !item->property("enabled").toBool() && item->property("text").toString() == QStringLiteral("Re&name the device\u2026"); }, [&] { return QStringLiteral("and without a device"); });
    names.setFile({});
    std::printf("device names: %u checks, %u failed\n", checks, failed);
    return failed == 0;
}
