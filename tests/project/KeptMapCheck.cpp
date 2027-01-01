// Whose map Device > Export Modbus Map saves without a device, and from when it is (ID-3): an address never
// stands for a device. With an ID it is "of Pump 3, as it was on 27 December", without one "of what was on
// COM6 on 27 December", and the same stands in the file that is saved. The day is the one on which the map was
// read, also in a project that was copied, and in one of an earlier version, which had written no note. MIT.
#include "KeptMapCheck.hpp"
#include "App.hpp"
#include "DemoDevice.hpp"
#include <Telemetry/UX/DeviceNames.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QUrl>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <cstdio>
#include <functional>

namespace {
using Map = telemetry::integration::qt::ConnectionSession::ModbusMapState;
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
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
}
bool aged(const QString& path, const QDateTime& when)
{
    QFile file(path);
    return file.open(QIODevice::ReadWrite) && file.setFileTime(when, QFileDevice::FileModificationTime);
}
} // namespace

bool runKeptMapCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder, const QString& screenshot)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool right, const QString& what) {
        ++checks;
        failed += right ? 0 : 1;
        std::printf("kept map %s: %s\n", right ? "PASS" : "FAIL", qPrintable(what));
        std::fflush(stdout);
        return right;
    };
    auto& connection = app.connection();
    auto* root = app.root();
    auto* controller = root->findChild<QObject*>(QStringLiteral("connectionController"));
    auto* item = root->findChild<QObject*>(QStringLiteral("exportModbusItem"));
    auto* dialog = root->findChild<QObject*>(QStringLiteral("deviceModbusExport"));
    auto* menus = root->property("menuBar").value<QObject*>();
    if (!check(controller && item && dialog && menus, QStringLiteral("the window has the menu and the export")))
        return false;
    const auto connectTo = [&](const demo::DemoDevice& peer) {
        QVariant done;
        QMetaObject::invokeMethod(controller, "select", Q_RETURN_ARG(QVariant, done), Q_ARG(QVariant, QStringLiteral("tcp")),
                                  Q_ARG(QVariant, (QVariantMap{{QStringLiteral("host"), QStringLiteral("127.0.0.1")}, {QStringLiteral("port"), int(peer.port())}})));
        QMetaObject::invokeMethod(controller, "connectSelected", Q_RETURN_ARG(QVariant, done));
        return done.toBool() && await([&] { return connection.ready() && connection.modbusMapState() == Map::Known && !connection.busy(); });
    };
    const auto close = [&] {
        QMetaObject::invokeMethod(controller, "closeConnection");
        return await([&] { return !connection.ready() && !connection.connecting(); });
    };
    // What the menu says as it opens.
    const auto offered = [&] {
        QMetaObject::invokeMethod(menus, "deviceMenuOpening");
        QTest::qWait(20);
        return item->property("enabled").toBool() ? item->property("text").toString() : QStringLiteral("(grey) ") + item->property("text").toString();
    };
    const auto models = [&] { return QDir(app.project().rootPath()).filePath(QStringLiteral(".telemetry/models")); };
    const auto copies = [&] { return QDir(models()).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name); };
    // The clock is asked before and after: the minute may turn between the two.
    const auto isToday = [&](const QString& said, const QString& before, const QDateTime& from) {
        for (const auto& when : {from, QDateTime::currentDateTime()})
            if (said == before + QStringLiteral(" at ") + when.toString(QStringLiteral("HH:mm")) + QChar(0x2026))
                return true;
        return false;
    };
    QVariant done;
    QMetaObject::invokeMethod(root, "activateProject", Q_RETURN_ARG(QVariant, done), Q_ARG(QVariant, QDir(folder).filePath(QStringLiteral("Bench/Bench.tproj"))), Q_ARG(QVariant, true));
    if (!check(await([&] { return app.project().active(); }), QStringLiteral("a project")))
        return false;
    check(offered() == QStringLiteral("(grey) Export &Modbus Map (none kept in the project)"), QStringLiteral("none is kept yet: \"%1\"").arg(offered()));

    demo::DemoDevice pump, board;
    demo::DemoDevice::Options named, nameless;
    named.paused = nameless.paused = true;
    named.deviceId = QStringLiteral("1D003F001251333239353333");
    named.deviceName = QStringLiteral("Pump 3");
    nameless.withoutId = true;
    if (!check(pump.start(named) && board.start(nameless), QStringLiteral("two devices listen, one of them without an ID")))
        return false;
    // With an ID: the device, and when.
    auto from = QDateTime::currentDateTime();
    check(connectTo(pump) && close(), QStringLiteral("connected to Pump 3, and not any more"));
    auto said = offered();
    check(isToday(said, QStringLiteral("Export &Modbus Map of Pump 3, as it was"), from), QStringLiteral("whose it is, and from when: \"%1\"").arg(said));
    // Without one: the place, and not a device.
    QTest::qWait(1100); // a file's time has seconds on some disks
    from = QDateTime::currentDateTime();
    check(connectTo(board) && close(), QStringLiteral("connected to one without an ID"));
    const auto place = QStringLiteral("127.0.0.1:%1").arg(board.port());
    said = offered();
    check(isToday(said, QStringLiteral("Export &Modbus Map of what was on %1").arg(place), from), QStringLiteral("what was there, and when: \"%1\"").arg(said));
    const auto there = copies();
    check(there.size() == 2, QStringLiteral("two are kept: %1").arg(there.join(QStringLiteral(", "))));
    const auto own = there.value(there.first().startsWith(QStringLiteral("Pump")) ? 0 : 1), where = there.value(own == there.first() ? 1 : 0);
    const auto map = [&](const QString& name) { return models() + QLatin1Char('/') + name + QStringLiteral("/telemetry/modbus.bin"); };
    const auto note = [&](const QString& name) { return models() + QLatin1Char('/') + name + QStringLiteral("/kept.json"); };
    const auto noted = [&](const QString& name, const QDateTime& when, const QString& at = {}) {
        auto text = QJsonDocument::fromJson(read(note(name))).object();
        text.insert(QStringLiteral("when"), when.toUTC().toString(Qt::ISODate));
        if (!at.isEmpty())
            text.insert(QStringLiteral("place"), at);
        return put(note(name), QJsonDocument(text).toJson());
    };
    // Days ago: the day, and its year when that is another one. The note's day counts, and not the file's, which is new in a copied project.
    // The day is enough within its year.
    const telemetry_client::KeptMapNote note3{{}, {}, QStringLiteral("COM6"), QDateTime(QDate(2026, 12, 27), QTime(14, 20))};
    const auto words = note3.words({}, QDateTime(QDate(2026, 12, 31), QTime(9, 0)));
    check(words == QStringLiteral("what was on COM6 on 27 December"), QStringLiteral("within the year: \"%1\"").arg(words));
    const QDateTime winter(QDate(QDate::currentDate().year() - 1, 12, 27), QTime(14, 20)), earlier = winter.addDays(-3);
    const auto year = QString::number(winter.date().year());
    check(noted(where, winter, QStringLiteral("COM6")) && noted(own, earlier) && aged(map(own), QDateTime::currentDateTime()), QStringLiteral("both read long ago, and copied since"));
    said = offered();
    check(said == QStringLiteral("Export &Modbus Map of what was on COM6 on 27 December %1\u2026").arg(year), QStringLiteral("the newest by its day: \"%1\"").arg(said));
    // The name that a device keeps itself is the one that counts, and the note has that it is its own.
    check(QJsonDocument::fromJson(read(note(own))).object().value(QStringLiteral("keepsName")) == QJsonValue(true), QStringLiteral("noted that Pump 3 keeps its name"));
    // What is saved says it too, and its name has the day.
    QMetaObject::invokeMethod(dialog, "exportTo", Q_ARG(QVariant, QString()));
    QTest::qWait(100);
    if (!screenshot.isEmpty())
        (void)window.grabWindow().save(screenshot);
    auto* source = dialog->property("modbusMap").value<QObject*>();
    QString called;
    QMetaObject::invokeMethod(source, "exportName", Q_RETURN_ARG(QString, called), Q_ARG(QString, QStringLiteral("csv")));
    check(called == QStringLiteral("com6-modbus-%1-12-27.csv").arg(year), QStringLiteral("the file offered: %1").arg(called));
    const auto saved = QDir(folder).filePath(called);
    dialog->setProperty("format", QStringLiteral("csv"));
    QVariant result;
    QMetaObject::invokeMethod(dialog, "save", Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, QUrl::fromLocalFile(saved)));
    dialog->setProperty("format", QStringLiteral("xlsx"));
    const auto book = QDir(folder).filePath(QStringLiteral("book.xlsx"));
    QMetaObject::invokeMethod(dialog, "save", Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, QUrl::fromLocalFile(book)));
    QMetaObject::invokeMethod(dialog, "close");
    check(!read(saved).isEmpty() && read(book).contains(QStringLiteral("what was on COM6 on 27 December %1").arg(year).toUtf8()), QStringLiteral("the workbook says of what it is"));
    // Two boards whose name is their firmware's, the same in both: each has its sign. One that was given a name on this
    // computer is called by it here too, also while nothing is connected; of one that keeps its own no other counts.
    {
        auto& names = telemetry::ux::DeviceNames::instance();
        names.setFile(QDir(folder).filePath(QStringLiteral("names/device-names.json")));
        const auto was = read(note(own));
        const auto first = QStringLiteral("1D003F001251333239353333"), second = QStringLiteral("2A004B001251333239353333");
        const auto of = [&](const QString& id, const QString& name, bool keeps) {
            return put(note(own), QJsonDocument(QJsonObject{{QStringLiteral("format"), 1}, {QStringLiteral("id"), id}, {QStringLiteral("name"), name}, {QStringLiteral("keepsName"), keeps},
                                                            {QStringLiteral("place"), QStringLiteral("COM6")}, {QStringLiteral("when"), winter.addDays(1).toUTC().toString(Qt::ISODate)}}).toJson());
        };
        const auto offers = [&] {
            QString name;
            QMetaObject::invokeMethod(dialog->property("modbusMap").value<QObject*>(), "exportName", Q_RETURN_ARG(QString, name), Q_ARG(QString, QStringLiteral("csv")));
            return name;
        };
        const auto line = [&](const QString& whose) { return QStringLiteral("Export &Modbus Map of %1, as it was on 28 December %2\u2026").arg(whose, year); };
        const auto board = QStringLiteral("NUCLEO-H7S3L8");
        for (const auto& [id, sign] : {std::pair{first, QStringLiteral("1D003F0012\u20263333")}, {second, QStringLiteral("2A004B0012\u20263333")}})
        {
            const bool noteThere = of(id, board, false);
            check(noteThere && offered() == line(board + QLatin1Char(' ') + sign), QStringLiteral("one of two alike: \"%1\"").arg(offered()));
        }
        check(offers() == QStringLiteral("nucleo-h7s3l8-2a004b0012-3333-modbus-%1-12-28.csv").arg(year), QStringLiteral("and the file offered: %1").arg(offers()));
        const bool given = names.setName(second, QStringLiteral("Mixer 3")).isEmpty();
        check(given && item->property("text").toString() == line(QStringLiteral("Mixer 3")), QStringLiteral("called so on this computer: \"%1\"").arg(item->property("text").toString()));
        check(offers() == QStringLiteral("mixer-3-modbus-%1-12-28.csv").arg(year), QStringLiteral("and its file: %1").arg(offers()));
        const bool inUkrainian = names.setName(second, QStringLiteral("\u041D\u0430\u0441\u043E\u0441 3")).isEmpty();
        check(inUkrainian && offers() == QStringLiteral("\u043D\u0430\u0441\u043E\u0441-3-modbus-%1-12-28.csv").arg(year), QStringLiteral("whatever letters it has: %1").arg(offers()));
        (void)names.setName(second, QStringLiteral("Mixer 3"));
        QMetaObject::invokeMethod(dialog, "exportTo", Q_ARG(QVariant, QString()));
        QTest::qWait(50);
        const auto its = QDir(folder).filePath(QStringLiteral("its.xlsx"));
        QMetaObject::invokeMethod(dialog, "save", Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, QUrl::fromLocalFile(its)));
        QMetaObject::invokeMethod(dialog, "close");
        check(read(its).contains(QStringLiteral("Mixer 3, as it was on 28 December %1").arg(year).toUtf8()), QStringLiteral("the workbook says it too"));
        const bool both = names.setName(first, QStringLiteral("Mixer 3")).isEmpty();
        check(both && offered() == line(QStringLiteral("Mixer 3 2A004B0012\u20263333")), QStringLiteral("two that were called the same: \"%1\"").arg(offered()));
        const bool itsOwn = of(second, QStringLiteral("Inverter 2"), true);
        check(itsOwn && offered() == line(QStringLiteral("Inverter 2")), QStringLiteral("its own name: \"%1\"").arg(offered()));
        check(names.setName(first, {}).isEmpty() && names.setName(second, {}).isEmpty() && put(note(own), was), QStringLiteral("as it was"));
        names.setFile({});
        (void)offered();
    }
    // Written by an earlier version: no note beside it. The folder says whose it was, the file's time when.
    check(QFile::remove(note(own)) && QFile::remove(note(where)) && aged(map(own), winter) && aged(map(where), earlier), QStringLiteral("as 1.11.0 wrote them"));
    said = offered();
    // Whether that name was its own it did not write down.
    check(said == QStringLiteral("Export &Modbus Map of Pump 3 1D003F0012\u20263333, as it was on 27 December %1\u2026").arg(year), QStringLiteral("one with an ID: \"%1\"").arg(said));
    check(aged(map(own), earlier) && aged(map(where), winter), QStringLiteral("and the other one newer"));
    said = offered();
    check(said == QStringLiteral("Export &Modbus Map of what was on %1 on 27 December %2\u2026").arg(place, year), QStringLiteral("one without: \"%1\"").arg(said));
    // A note that is none is as good as no note.
    for (const auto* bytes : {"", "{", "[1]", "{\"when\":\"soon\"}"}) {
        put(note(where), bytes);
        check(offered() == said, QStringLiteral("a note that says nothing: %1").arg(QString::fromLatin1(bytes)));
    }
    // Two such boards on one port: the last one's is there, and the sentence is true of it.
    const auto port = board.port();
    board.stop();
    nameless.port = port;
    demo::DemoDevice another;
    from = QDateTime::currentDateTime();
    check(another.start(nameless) && connectTo(another) && close() && copies().size() == 2, QStringLiteral("another board without an ID at the same place"));
    said = offered();
    check(isToday(said, QStringLiteral("Export &Modbus Map of what was on %1").arg(place), from), QStringLiteral("the last one that was there: \"%1\"").arg(said));
    // A project that is opened while the device is there has its map too, and not only from the next connection on.
    const bool connected = connectTo(pump);
    from = QDateTime::currentDateTime();
    QMetaObject::invokeMethod(root, "activateProject", Q_RETURN_ARG(QVariant, done), Q_ARG(QVariant, QDir(folder).filePath(QStringLiteral("Other/Other.tproj"))), Q_ARG(QVariant, true));
    const bool other = await([&] { return app.project().active() && app.project().rootPath().endsWith(QStringLiteral("Other")); });
    check(connected && other && connection.ready(), QStringLiteral("another project is opened over the connection"));
    const bool keptThere = await([&] { return copies().size() == 1; }, 2000);
    check(keptThere, QStringLiteral("and keeps the map of the device that is there: \"%1\"").arg(copies().join(QStringLiteral(", "))));
    const bool closed = close();
    said = offered();
    check(closed && isToday(said, QStringLiteral("Export &Modbus Map of Pump 3, as it was"), from), QStringLiteral("offered once it is away: \"%1\"").arg(said));
    std::printf("kept map: %u checks, %u failed\n", checks, failed);
    return failed == 0;
}
