// Two boards of one kind, one after the other, recorded in one project: every place that names a device that is not there
// says which one it was, by the name that it has now, and by its sign where the name is its firmware's alone. Recent, the
// ports ("was here", never "is"), what is looked for, the section of its files, and the Trend's list of runs, which has the
// other board's newest run under its own heading and opens it. MIT.
// Before Qt, whose `emit` is a word.
#include <telemetry/Telemetry.hpp>
#include <integration/tcp/DeviceServer.hpp>
#include <integration/telemetry/v3/IdentityFile.hpp>
#include "DevicePlacesCheck.hpp"
#include "App.hpp"
#include <Telemetry/UX/DeviceNames.hpp>
#include <integration/qt/DeviceListener.hpp>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>
#include <QtQml/QJSValue>
#include <QtQml/QQmlComponent>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlEngine>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <cstdio>
#include <functional>
#include <memory>

namespace ux = telemetry::ux;
namespace {
using Identity = telemetry::integration::qt::ConnectionSession::IdentityState;

float gain = 1;
constexpr telemetry::Model model{telemetry::group("room", telemetry::field("Gain", gain))};
struct Board {
    resource::telemetry::v3::IdentityFile identity;
    telemetry::integration::tcp::DeviceServer<model, {.files = 1, .pushFields = 4}> server{resource::file(telemetry::protocol::identity::path, identity)};
    telemetry::integration::qt::DeviceListener listener{server};
    explicit Board(const char* id, const char* name = "NUCLEO-H7S3L8")
    {
        (void)identity.set(id, name, "Example", "1.0");
        (void)listener.listen(0);
    }
};

// What the serial form asks of its method, without a port of this computer.
class Ports : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList ports MEMBER ports CONSTANT)
    Q_PROPERTY(bool portsKnown MEMBER known CONSTANT)
    Q_PROPERTY(QString likelyPort MEMBER likely CONSTANT)
public:
    QVariantList ports;
    bool known = true;
    QString likely;
    Q_INVOKABLE void findPorts() {}
    Q_INVOKABLE QString portName(const QString& typed) const { return typed.trimmed().toUpper(); }
};

bool await(const std::function<bool()>& done, int milliseconds = 15000)
{
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < milliseconds)
        QTest::qWait(5);
    return done();
}
QList<QQuickItem*> all(QQuickItem* under, const QString& name)
{
    QList<QQuickItem*> out;
    if (!under || !under->isVisible())
        return out;
    if (under->objectName() == name)
        out << under;
    for (auto* child : under->childItems())
        out << all(child, name);
    return out;
}
// "14:20" in what is said, as the computer writes it.
QString plain(QString text)
{
    return text.replace(QRegularExpression(QStringLiteral("\\b\\d{1,2}:\\d\\d(?::\\d\\d)?(?:[\\x{202F} ][AP]M)?\\b")), QStringLiteral("HH:MM"));
}
} // namespace

bool runDevicePlacesCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder, const QString& screenshot)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool right, const QString& what) {
        ++checks;
        failed += right ? 0 : 1;
        std::printf("device places %s: %s\n", right ? "PASS" : "FAIL", qPrintable(what));
        std::fflush(stdout);
        return right;
    };
    auto& names = ux::DeviceNames::instance();
    names.setFile(QDir(folder).filePath(QStringLiteral("names/device-names.json")));
    auto& connection = app.connection();
    auto& provider = app.device();
    auto& recording = app.watchRecording();
    auto* root = app.root();
    auto* controller = root->findChild<QObject*>(QStringLiteral("connectionController"));
    if (!check(controller != nullptr, QStringLiteral("the connection's controller is there")))
        return false;
    window.resize(1280, 760);
    const auto shot = [&](const char* suffix) {
        if (screenshot.isEmpty())
            return;
        const QFileInfo file(screenshot);
        QTest::qWait(200);
        window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QString::fromLatin1(suffix)));
    };
    auto* top = window.contentItem()->parentItem() ? window.contentItem()->parentItem() : window.contentItem();
    const auto seen = [&](const QString& name) { return all(top, name).value(0); };
    const auto connectTo = [&](const Board& board) {
        QVariant done;
        QMetaObject::invokeMethod(controller, "select", Q_RETURN_ARG(QVariant, done), Q_ARG(QVariant, QStringLiteral("tcp")),
                                  Q_ARG(QVariant, (QVariantMap{{QStringLiteral("host"), QStringLiteral("127.0.0.1")}, {QStringLiteral("port"), int(board.listener.port())}})));
        QMetaObject::invokeMethod(controller, "connectSelected", Q_RETURN_ARG(QVariant, done));
        return done.toBool() && await([&] { return connection.ready() && provider.connected() && connection.identityState() != Identity::Reading && !connection.busy(); });
    };
    const auto close = [&] {
        QMetaObject::invokeMethod(controller, "closeConnection");
        return await([&] { return !connection.ready() && !connection.connecting() && !recording.busy(); });
    };
    QVariant done;
    const int percent = app.zoom().percent();
    QMetaObject::invokeMethod(root, "activateProject", Q_RETURN_ARG(QVariant, done), Q_ARG(QVariant, QDir(folder).filePath(QStringLiteral("Bench/Bench.tproj"))), Q_ARG(QVariant, true));
    if (!check(await([&] { return app.project().active(); }), QStringLiteral("a project")))
        return false;
    QTest::qWait(300);
    // A project has a zoom of its own; the one that was asked for is meant here.
    while (app.zoom().percent() < percent && app.zoom().canZoomIn())
        app.zoom().zoomIn();
    QTest::qWait(300);

    const auto first = QStringLiteral("1D003F001251333239353333"), second = QStringLiteral("2A004B001251333239353333");
    const auto board = QStringLiteral("NUCLEO-H7S3L8"), signOne = QStringLiteral("1D003F0012\u20263333"), signTwo = QStringLiteral("2A004B0012\u20263333");
    Board one("1D003F001251333239353333"), two("2A004B001251333239353333");
    // Each is recorded for a moment.
    const auto records = [&](const Board& which) {
        if (!connectTo(which))
            return false;
        if (provider.watchCount() == 0)
            (void)provider.addWatchPaths({QStringLiteral("room/Gain")});
        QTest::qWait(50);
        const auto before = recording.runId();
        (void)recording.begin(true);
        const bool good = await([&] { return recording.busy() && recording.runId() != before && recording.committed().toLongLong() >= 3; });
        recording.stop();
        return good && await([&] { return !recording.busy(); });
    };
    bool good = records(one);
    check(good, QStringLiteral("the first board, recorded"));
    const auto held = [&] { return controller->property("held").toMap().value(QStringLiteral("text")).toString(); };
    check(held() == QStringLiteral("%1 %2 on 127.0.0.1:%3").arg(board, signOne).arg(one.listener.port()), QStringLiteral("what would be looked for has its sign: \"%1\"").arg(held()));
    auto* section = root->findChild<QObject*>(QStringLiteral("deviceFilesSection"));
    const auto of = [&] { return section ? section->property("subtitle").toString() : QString(); };
    (void)await([&] { return of().startsWith(board); }, 3000);
    check(of() == board + QLatin1Char(' ') + signOne, QStringLiteral("and so has the section of its files: \"%1\"").arg(of()));
    // It is there for a while, and goes: that is when it was there last.
    const auto timeOf = [&](int row) { return QDateTime::fromString(app.history().recent().value(row).toMap().value(QStringLiteral("time")).toString(), Qt::ISODate); };
    const auto came = timeOf(0);
    QTest::qWait(1200);
    good = close();
    check(good && timeOf(0) > came, QStringLiteral("the time in Recent is that of its going: %1 after %2").arg(timeOf(0).toString(QStringLiteral("HH:mm:ss")), came.toString(QStringLiteral("HH:mm:ss"))));
    good = records(two) && close();
    check(good, QStringLiteral("the second one, of the same firmware"));

    // ---- Recent, on the start card and in the panel
    const auto recent = [&] {
        QStringList out;
        for (const auto shown = controller->property("recentShown").value<QJSValue>().toVariant().toList(); const auto& each : shown)
            out << each.toMap().value(QStringLiteral("called")).toString();
        return out;
    };
    check(recent() == QStringList({board + QLatin1Char(' ') + signTwo, board + QLatin1Char(' ') + signOne}), QStringLiteral("Recent tells the two apart: %1").arg(recent().join(QStringLiteral(" | "))));
    good = names.setName(first, QStringLiteral("Pump 3")).isEmpty();
    check(good && recent() == QStringList({board + QLatin1Char(' ') + signTwo, QStringLiteral("Pump 3")}), QStringLiteral("and has the name that one is given: %1").arg(recent().join(QStringLiteral(" | "))));
    QMetaObject::invokeMethod(controller, "panelRequested", Q_ARG(QString, QStringLiteral("form")));
    good = await([&] { return seen(QStringLiteral("panelRecent_1")) != nullptr; }, 3000);
    const auto* row = seen(QStringLiteral("panelRecent_1"));
    check(good && row && row->property("words").toString() == QStringLiteral("Pump 3 \u00b7 127.0.0.1:%1").arg(one.listener.port()), QStringLiteral("in the panel: \"%1\"").arg(row ? row->property("words").toString() : QString()));
    bool whole = true;
    for (auto* each : all(top, QStringLiteral("panelRecent_0")) + all(top, QStringLiteral("panelRecent_1"))) {
        const std::function<void(const QQuickItem*)> walk = [&](const QQuickItem* item) {
            whole = whole && !item->property("truncated").toBool();
            for (const auto* child : item->childItems())
                walk(child);
        };
        walk(each);
    }
    check(whole, QStringLiteral("and each row is whole"));
    shot("-recent.png");
    if (auto* panel = root->findChild<QObject*>(QStringLiteral("connectionPanel")))
        QMetaObject::invokeMethod(panel, "close");
    QTest::qWait(100);

    // ---- The ports
    {
        Ports method;
        const auto there = [](const char* name, const char* what) {
            return QVariantMap{{QStringLiteral("name"), QLatin1String(name)}, {QStringLiteral("description"), QLatin1String(what)}, {QStringLiteral("usb"), true}};
        };
        method.ports = {there("COM6", "STLink Virtual COM Port"), there("COM9", "STLink Virtual COM Port"), there("COM11", "USB Serial Device")};
        const auto now = QDateTime::currentDateTime();
        const auto entry = [](const char* port, int baud, const QString& device, const QString& called, const QDateTime& when) {
            return QVariantMap{{QStringLiteral("method"), QStringLiteral("serial")}, {QStringLiteral("settings"), QVariantMap{{QStringLiteral("port"), QLatin1String(port)}, {QStringLiteral("baud"), baud}}},
                               {QStringLiteral("device"), device}, {QStringLiteral("called"), called}, {QStringLiteral("time"), when.toString(Qt::ISODate)}};
        };
        QQmlComponent form(qmlEngine(root), QUrl(QStringLiteral("qrc:/qt/qml/TelemetryClient/connection/serial/SerialSettings.qml")));
        std::unique_ptr<QObject> made(form.createWithInitialProperties({{QStringLiteral("settings"), QVariantMap{{QStringLiteral("port"), QStringLiteral("com6")}, {QStringLiteral("baud"), 115200}}},
                                                                        {QStringLiteral("method"), QVariant::fromValue<QObject*>(&method)},
                                                                        {QStringLiteral("width"), 420}}, qmlContext(root)));
        auto* item = qobject_cast<QQuickItem*>(made.get());
        if (!check(item != nullptr, QStringLiteral("the serial form %1").arg(form.errorString())))
            return false;
        item->setParentItem(window.contentItem());
        item->setPosition({40, 60});
        item->setZ(1000);
        // On COM6 another one at another rate before it; on COM11 one last that did not say who it is.
        item->setProperty("recent", QVariantList{entry("com6", 115200, first, QStringLiteral("Pump 3"), now), entry("COM9", 115200, second, board + QLatin1Char(' ') + signTwo, now.addDays(-1)),
                                                 entry("COM11", 9600, {}, {}, now), entry("COM6", 57600, second, QStringLiteral("Pump 9"), now.addDays(-2)), entry("COM11", 115200, second, QStringLiteral("Pump 9"), now.addDays(-2))});
        auto* port = item->findChild<QQuickItem*>(QStringLiteral("serialPort"));
        const auto notes = [&] {
            QStringList out;
            for (const auto rows = port->property("choices").value<QJSValue>().toVariant().toList(); const auto& each : rows)
                out << each.toMap().value(QStringLiteral("value")).toString() + QStringLiteral(": ") + plain(each.toMap().value(QStringLiteral("note")).toString());
            return out;
        };
        const QStringList wanted{QStringLiteral("COM6: Pump 3 was here, HH:MM"), QStringLiteral("COM9: %1 %2 was here, yesterday").arg(board, signTwo), QStringLiteral("COM11: ")};
        check(port && notes() == wanted, QStringLiteral("who was at each port: %1").arg(port ? notes().join(QStringLiteral(" | ")) : QString()));
        const auto under = plain(item->findChild<QQuickItem*>(QStringLiteral("serialPortNote"))->property("text").toString());
        check(under == QStringLiteral("Pump 3 was here, HH:MM \u00b7 STLink Virtual COM Port"), QStringLiteral("and under the one that is chosen: \"%1\"").arg(under));
        QMetaObject::invokeMethod(port, "openList");
        good = await([&] { return seen(QStringLiteral("serialPortRow_1Note")) != nullptr; }, 3000);
        const auto* note = seen(QStringLiteral("serialPortRow_1Note"));
        check(good && note && !note->property("truncated").toBool(), QStringLiteral("whole in the list: \"%1\"").arg(note ? note->property("text").toString() : QString()));
        shot("-ports.png");
    }
    QTest::qWait(50);

    // ---- The Trend: the second board's file is open, and the first one's newest run lies beside it
    auto& traces = app.recordedTraces();
    (void)await([&] { return !traces.busy(); }, 5000);
    check(!traces.ofSeveral() && traces.beside().isEmpty(), QStringLiteral("nobody has looked at the other recordings of the project yet"));
    traces.refresh(); // as the list does when it opens
    (void)await([&] { return !traces.busy() && traces.ofSeveral(); }, 5000);
    const auto current = traces.run();
    check(traces.ofSeveral() && current.value(QStringLiteral("device")) == second && current.value(QStringLiteral("whose")) == board + QLatin1Char(' ') + signTwo,
          QStringLiteral("whose the shown run is: \"%1\"").arg(current.value(QStringLiteral("whose")).toString()));
    const auto beside = traces.beside().value(0).toMap();
    check(traces.beside().size() == 1 && beside.value(QStringLiteral("whose")) == QStringLiteral("Pump 3"),
          QStringLiteral("and whose the one beside it: \"%1\", \"%2\"").arg(beside.value(QStringLiteral("whose")).toString(), beside.value(QStringLiteral("title")).toString()));
    auto* trend = root->findChild<QQuickItem*>(QStringLiteral("historyContent"));
    QVariant shown;
    QMetaObject::invokeMethod(root, "showPanelByName", Q_RETURN_ARG(QVariant, shown), Q_ARG(QVariant, QStringLiteral("trend")));
    QTest::qWait(300);
    auto* picker = trend ? trend->findChild<QQuickItem*>(QStringLiteral("trendRunPicker")) : nullptr;
    if (!check(picker && picker->isVisible(), QStringLiteral("the picker of the runs is there")))
        return false;
    // Where it stands still: a list that has just opened gives its rows their places within the next frames.
    const auto press = [&](QQuickItem* item) {
        const auto middle = [item] { return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)); };
        for (auto at = middle(); ; at = middle()) {
            QTest::qWait(60);
            if (at == middle())
                break;
        }
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, middle().toPoint());
    };
    press(picker);
    const auto headings = [&] {
        QStringList out;
        for (auto* each : all(top, QStringLiteral("trendRunsOf")))
            out << each->property("text").toString();
        return out;
    };
    good = await([&] { return headings() == QStringList({board + QLatin1Char(' ') + signTwo, QStringLiteral("Pump 3")}); }, 3000);
    check(good, QStringLiteral("the list has each board's name over its runs: %1").arg(headings().join(QStringLiteral(" | "))));
    shot("-runs.png");
    const auto before = traces.databasePath();
    if (auto* last = seen(QStringLiteral("trendRun_1")))
        press(last);
    good = await([&] { return !traces.busy() && traces.databasePath() != before && traces.run().value(QStringLiteral("device")) == first; }, 5000);
    check(good && traces.beside().size() == 1 && traces.beside().value(0).toMap().value(QStringLiteral("device")) == second, QStringLiteral("a press on it shows that run, and the other one lies beside it now"));
    check(picker->property("text").toString().endsWith(QStringLiteral(" \u00b7 Pump 3")), QStringLiteral("the button says whose: \"%1\"").arg(picker->property("text").toString()));
    shot("-runs-chosen.png");
    names.setFile({});
    std::printf("device places: %u checks, %u failed\n", checks, failed);
    return failed == 0;
}

#include "DevicePlacesCheck.moc"
