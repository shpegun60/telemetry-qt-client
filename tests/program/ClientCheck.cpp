// "Your own Qt program" from the client's own window: where it starts, that nothing is asked before it
// was opened, that it follows the Watchlist, the Plot and the connection (B6), that nothing is done by
// itself (B7); and once from end to end with the real script (B11). MIT.
#include "ClientCheck.hpp"
#include "App.hpp"
#include "FakeComputer.hpp"

#include <Telemetry/UX/DeviceFilesModel.hpp>
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/WatchTraces.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QDateTime>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QMutex>
#include <QtCore/QProcess>
#include <QtCore/QRegularExpression>
#include <QtCore/QScopeGuard>
#include <QtCore/QSettings>
#include <QtCore/QUrl>
#include <QtNetwork/QTcpServer>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <atomic>
#include <cstdio>
#include <functional>

using telemetry_client::App;
using telemetry_client::Options;
using telemetry_client::ProgramAnswer;
using telemetry_client::ProgramPlaces;

namespace {
const auto S = [](const char* text) { return QString::fromUtf8(text); };

void walk(QQuickItem* from, const std::function<void(QQuickItem*)>& visit)
{
    if (!from->isVisible())
        return;
    visit(from);
    for (auto* child : from->childItems())
        walk(child, visit);
}

QVariant evaluate(QObject* object, const char* method, const QVariantList& given = {})
{
    QVariant result;
    if (given.isEmpty())
        QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result));
    else if (given.size() == 1)
        QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, given[0]));
    else
        QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, given[0]), Q_ARG(QVariant, given[1]));
    return result;
}

// One of the client's windows, driven with Qt's own events.
struct Hands {
    App& app;
    QQuickWindow& main;
    QString screenshot;
    unsigned failed = 0;

    bool check(bool ok, const QString& what)
    {
        std::printf("own program %s: %s\n", ok ? "PASS" : "FAIL", qUtf8Printable(what));
        std::fflush(stdout);
        failed += !ok;
        return ok;
    }
    bool await(const std::function<bool()>& done, int milliseconds = 15000)
    {
        QElapsedTimer time;
        time.start();
        while (!done() && time.elapsed() < milliseconds)
            QTest::qWait(10);
        return done();
    }
    // The window, once it was made.
    QQuickWindow* own() const
    {
        for (auto* window : QGuiApplication::topLevelWindows())
            if (window->objectName() == S("ownProgramWindow"))
                return qobject_cast<QQuickWindow*>(window);
        return nullptr;
    }
    QQuickItem* item(const QString& name, QQuickWindow* in = nullptr) const
    {
        auto* window = in ? in : own();
        QQuickItem* found = nullptr;
        if (window)
            walk(window->contentItem(), [&](QQuickItem* at) { if (!found && at->objectName() == name) found = at; });
        return found;
    }
    QString text(const QString& name) const { const auto* at = item(name); return at ? at->property("text").toString() : QString(); }
    bool press(const QString& name, QQuickWindow* in = nullptr)
    {
        auto* at = item(name, in);
        if (!at || !at->isEnabled())
            return check(false, S("%1 can be pressed").arg(name));
        auto* window = in ? in : own();
        if (auto* page = item(S("programPage")); page && window == own())
            QMetaObject::invokeMethod(page, "reveal", Q_ARG(QVariant, QVariant::fromValue(at)));
        QTest::qWait(30);
        QTest::mouseClick(window, Qt::LeftButton, {}, at->mapToScene(QPointF(at->width() / 2, at->height() / 2)).toPoint());
        QTest::qWait(30);
        return true;
    }
    void shot(const char* name)
    {
        if (screenshot.isEmpty() || !own())
            return;
        QTest::qWait(200);
        const QFileInfo file(screenshot);
        (void)own()->grabWindow().save(file.dir().filePath(file.completeBaseName() + QLatin1Char('-') + QLatin1String(name) + S(".png")));
    }
    QObject* controller() const { return app.root()->findChild<QObject*>(S("connectionController")); }
    bool connect(const QString& method, const QVariantMap& settings)
    {
        QMetaObject::invokeMethod(controller(), "select", Q_ARG(QVariant, method), Q_ARG(QVariant, settings));
        QMetaObject::invokeMethod(controller(), "connectSelected");
        return await([&] { return app.connection().ready() && !app.connection().busy() && !app.deviceFiles().loading(); }, 20000);
    }
    void disconnect()
    {
        QMetaObject::invokeMethod(controller(), "closeConnection");
        (void)await([&] { return !app.connection().ready() && !app.connection().connecting(); });
    }
    void trigger(const char* action)
    {
        auto* found = app.root()->findChild<QObject*>(S("workspaceActions"));
        QMetaObject::invokeMethod(found->findChild<QObject*>(S(action)) ? found->findChild<QObject*>(S(action)) : found->property("ownProgramAction").value<QObject*>(), "trigger");
        QTest::qWait(60);
    }
};

QStringList after(const QStringList& options, const QString& name)
{
    QStringList values;
    for (auto at = options.indexOf(name) + 1; at > 0 && at < options.size() && !options.at(at).startsWith(S("--")); ++at)
        values << options.at(at);
    return values;
}
QString valueOf(const QStringList& options, const QString& name)
{
    for (const auto& option : options)
        if (option.startsWith(name + QLatin1Char('=')))
            return option.mid(name.size() + 1);
    return {};
}
} // namespace

// The computer has all a program needs; the script says that every value is a number, and makes a program.
struct OwnProgramClientCheck::Stage {
    program_checks::Fake computer;
    std::shared_ptr<QMutex> lock = std::make_shared<QMutex>();
    std::shared_ptr<QList<QStringList>> asked = std::make_shared<QList<QStringList>>();
    std::shared_ptr<int> looks = std::make_shared<int>(0);
    // Closed, it holds up the script while it makes a program.
    std::shared_ptr<program_checks::Gate> gate = std::make_shared<program_checks::Gate>();
    std::shared_ptr<std::atomic<bool>> gated = std::make_shared<std::atomic<bool>>(false);

    int count() const { const QMutexLocker locked(lock.get()); return int(asked->size()); }
    int looked() const { const QMutexLocker locked(lock.get()); return *looks; }
    QStringList last() const { const QMutexLocker locked(lock.get()); return asked->value(asked->size() - 1); }
};

OwnProgramClientCheck::OwnProgramClientCheck() : stage_(std::make_unique<Stage>()) {}
OwnProgramClientCheck::~OwnProgramClientCheck() = default;

void OwnProgramClientCheck::prepare(Options& options)
{
    auto& stage = *stage_;
    stage.computer.whole();
    options.ownProgramsFile = stage.computer.at(S("kept/own-programs.json"));
    options.programComputer = stage.computer.computer();
    options.programComputer.places = [places = options.programComputer.places, lock = stage.lock, looks = stage.looks] {
        const QMutexLocker locked(lock.get());
        ++*looks;
        return places();
    };
    options.programScript = [lock = stage.lock, asked = stage.asked, gate = stage.gate, gated = stage.gated](const QString&, const QStringList& given) -> ProgramAnswer {
        {
            const QMutexLocker locked(lock.get());
            asked->append(given);
        }
        QVariantList fields;
        const auto plotted = after(given, S("--plot"));
        for (const auto& path : after(given, S("--fields")))
            fields.append(QVariantMap{{S("path"), path}, {S("becomes"), S("number")}, {S("unit"), S("V")}, {S("plot"), given.contains(S("--plot")) ? plotted.contains(path) : true}});
        const bool plan = given.contains(S("--plan"));
        if (!plan && gated->load())
            gate->pass();
        const auto name = valueOf(given, S("--name")), folder = valueOf(given, S("--output"));
        QVariantMap facts{{S("name"), name.isEmpty() ? S("Bench") : name}, {S("folder"), folder}, {S("fields"), fields}, {S("commands"), 1}, {S("services"), 0},
                          {S("inCpp"), QVariantMap()}, {S("files"), QStringList{S("CMakeLists.txt"), S("Main.qml")}}, {S("command"), QStringList{S("create_project.py")}}};
        if (plan)
            facts.insert(S("problems"), QVariantList());
        else
            program_checks::makeProgram(folder);
        return {plan ? S("ready") : S("created"), facts, {}};
    };
}

bool OwnProgramClientCheck::run(App& app, QQuickWindow& window, const QString& screenshot)
{
    Hands hands{app, window, screenshot};
    auto& stage = *stage_;
    auto& device = app.device();
    auto& maker = app.programMaker();
    auto* method = app.method(S("emulated"));
    auto* peer = method ? method->property("device").value<QObject*>() : nullptr;
    if (!hands.check(peer && peer->setProperty("profile", S("basic")) && hands.connect(S("emulated"), {}), S("the emulated device is connected")))
        return false;
    const auto voltage = S("measure/Voltage"), current = S("measure/Current"), counter = S("measure/Counter");
    device.addWatchPaths({voltage, current});
    QTest::qWait(500);

    // --- Nothing before the first opening.
    hands.check(!hands.own() && stage.looked() == 0 && stage.count() == 0, S("before it was opened there is no window, no look at the computer and no script"));

    // --- Where it starts.
    const auto texts = evaluate(window.property("menuBar").value<QObject*>(), "texts").toStringList();
    const auto at = texts.indexOf(S("Your &own Qt program\u2026"));
    hands.check(at > texts.indexOf(S("&Device")) && at < texts.indexOf(S("&Help")) && at > 0, S("the menu Device has it"));
    auto* palette = app.root()->findChild<QObject*>(S("commandPalette"));
    QStringList found;
    for (const auto& entry : app.root()->findChild<QObject*>(S("workspaceActions"))->property("entries").toList())
        if (const auto map = entry.toMap(); map.value(S("key")) == S("ownProgram"))
            found << map.value(S("category")).toString();
    hands.check(palette && found == QStringList{S("Device")}, S("the command palette has it, under Device"));
    // From New project, whoever meant this.
    hands.app.root()->findChild<QObject*>(S("newProjectDialog"))->setProperty("mode", S("new"));
    QMetaObject::invokeMethod(app.root(), "chooseProject", Q_ARG(QVariant, true));
    hands.check(hands.await([&] { return hands.item(S("newProjectOwnProgram"), &window) != nullptr; }, 3000), S("New project says what it is for, and leads on"));
    QTest::qWait(300);
    hands.press(S("newProjectOwnProgram"), &window);
    hands.check(hands.await([&] { return hands.own() && hands.own()->isVisible(); }, 3000) && !hands.item(S("newProjectOwnProgram"), &window), S("the link opens this window and closes that dialog"));
    if (!hands.own())
        return false;
    hands.check(hands.await([&] { return app.programNeeds().complete() && !maker.planning(); }), S("opened, it looks at the computer and asks the script"));
    maker.setFolder(stage.computer.native(S("Projects")));
    hands.check(hands.await([&] { return maker.canCreate(); }), S("nothing has to be filled in"));
    hands.check(hands.text(S("sourceTitle")) == app.connection().deviceName() && hands.text(S("sourceText")).contains(S("connected")), hands.text(S("sourceTitle")) + S(": ") + hands.text(S("sourceText")));
    auto* named = hands.own()->activeFocusItem();
    hands.check(named && named->objectName() == S("programName") && !maker.name().isEmpty() && named->property("selectedText").toString() == maker.name(), S("the keys are in Name, and the name it was given is selected"));
    hands.check(hands.text(S("takeWatchlist")) == S("Take the 2 Fields of the Watchlist, with a plot"), hands.text(S("takeWatchlist")));
    hands.shot("new");

    // --- It follows the client.
    device.addWatchPaths({counter});
    hands.check(hands.await([&] { return hands.text(S("takeWatchlist")).contains(S("3 Fields")) && hands.item(S("field_") + counter); }), S("a Field that is ticked appears in the table"));
    (void)hands.await([&] { return after(stage.last(), S("--fields")).size() == 3; });
    hands.check(after(stage.last(), S("--fields")) == QStringList{voltage, current, counter}, S("and the script is asked about it, in the Watchlist's order: ") + after(stage.last(), S("--fields")).join(QLatin1Char(' ')));
    auto* traces = qobject_cast<telemetry::ux::WatchTraces*>(device.watchTraces());
    (void)traces->plot(current);
    hands.check(hands.await([&] { return !maker.planning() && after(stage.last(), S("--plot")) == QStringList{current}; }), S("what is on the Plot gets the curve"));
    // A name that was typed stays when the device changes; one that was proposed goes with it.
    auto* name = hands.item(S("programName"));
    name->forceActiveFocus(Qt::TabFocusReason);
    QMetaObject::invokeMethod(name, "selectAll");
    for (const char letter : {'S', 't', 'a', 'n', 'd'})
        QTest::keyClick(hands.own(), letter);
    hands.check(maker.name() == S("Stand") && maker.nameTyped(), S("a name is typed: ") + maker.name());
    const auto before = app.connection().deviceName();
    peer->setProperty("deviceName", S("Bench B"));
    hands.disconnect();
    hands.check(hands.await([&] { return hands.text(S("sourceTitle")) == S("No device is connected"); }), S("the connection gone, it says so"));
    hands.check(hands.connect(S("emulated"), {}) && hands.await([&] { return hands.text(S("sourceTitle")) == S("Bench B"); }), S("another device, another header"));
    hands.check(maker.name() == S("Stand") && hands.text(S("programName")) == S("Stand"), S("the name that was typed stays"));
    peer->setProperty("deviceName", before);

    hands.check(hands.own()->transientParent() == &window, S("it goes with the client's window"));

    // --- Made by Enter; Qt Creator through a stand-in, and the question first: as for a device in the network.
    app.programSource().setLink({{S("method"), S("tcp")}, {S("host"), S("127.0.0.1")}, {S("port"), 5577}});
    hands.check(hands.await([&] { return maker.canCreate(); }), S("it can be made"));
    const auto scripts = stage.count();
    QTest::keyClick(hands.own(), Qt::Key_Return);
    hands.check(hands.await([&] { return maker.state() == S("created"); }) && stage.count() == scripts + 1, S("Enter makes it, once"));
    hands.check(hands.await([&] { return hands.text(S("createdTitle")) == S("Stand is created"); }) && app.ownPrograms().count() == 1, S("and it stands in Your programs"));
    hands.shot("created");
    hands.check(hands.text(S("createdStep3")) == S("Press Connect in your program. 127.0.0.1:5577 is filled in."), hands.text(S("createdStep3")));
    hands.press(S("openButton"));
    hands.check(hands.item(S("disconnectAndOpen")) && stage.computer.started->isEmpty() && app.connection().ready(), S("Qt Creator waits for the question; nothing disconnects by itself"));
    hands.press(S("onlyOpen"));
    hands.check(hands.await([&] { return stage.computer.started->size() == 1; }) && app.connection().ready(), S("Only open leaves the device connected"));
    const auto line = stage.computer.started->value(0);
    hands.check(line.contains(S("qtcreator")) && line.endsWith(QDir::toNativeSeparators(S("/Stand/CMakeLists.txt"))), S("Qt Creator is started with the program's CMakeLists.txt"));
    hands.press(S("openButton"));
    hands.press(S("disconnectAndOpen"));
    hands.check(hands.await([&] { return stage.computer.started->size() == 2 && !app.connection().ready(); }), S("Disconnect and open does both"));

    // --- Closed, it asks nothing whatever the client does.
    hands.press(S("anotherButton"));
    hands.check(hands.await([&] { return !maker.planning(); }), S("Make another begins anew"));
    QTest::keyClick(hands.own(), Qt::Key_Escape);
    hands.check(!hands.own()->isVisible(), S("Esc closes it"));
    QTest::qWait(400);
    const auto closed = stage.count(), looks = stage.looked();
    device.addWatchPaths({S("device/Config")});
    QTest::qWait(700);
    hands.check(stage.count() == closed && stage.looked() == looks, S("closed, it asks no script and no disk"));

    // --- From a file, where no device is connected.
    const auto file = stage.computer.at(S("files/descriptor.bin"));
    program_checks::write(file, program_checks::drive140().descriptor);
    QMetaObject::invokeMethod(app.root(), "showOwnProgram", Q_ARG(QVariant, file), Q_ARG(QVariant, false));
    hands.check(hands.await([&] { return app.programSource().state() == S("file") && hands.text(S("sourceText")).startsWith(S("From the file descriptor.bin of ")); }), S("asked from a descriptor.bin, the header shows that file"));
    hands.shot("file");
    hands.own()->close();

    // --- From the connected device's own descriptor.bin: its menu shows that device, whatever was opened before.
    QVariant opened;
    QMetaObject::invokeMethod(app.root(), "activateProject", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, stage.computer.at(S("bench/bench.tproj"))), Q_ARG(QVariant, true));
    if (!hands.check(opened.toBool() && hands.await([&] { return app.project().active() && !app.root()->property("projectChanging").toBool(); }) && hands.connect(S("emulated"), {}), S("a project and a device")))
        return false;
    const QString path = S("/telemetry/descriptor.bin");
    auto& files = app.deviceFiles();
    QMetaObject::invokeMethod(app.root(), "showPanelByName", Q_ARG(QVariant, S("files")));
    auto* menu = app.root()->findChild<QObject*>(S("deviceFileMenu"));
    auto* panel = menu ? menu->property("panel").value<QQuickItem*>() : nullptr;
    if (!hands.check(panel && hands.await([&] { return files.indexOfPath(path).isValid(); }), S("the device's files are there")))
        return false;
    QMetaObject::invokeMethod(panel, "openMenu", Q_ARG(QVariant, QVariant::fromValue(files.indexOfPath(path))), Q_ARG(QVariant, QVariant::fromValue(panel)), Q_ARG(QVariant, 10), Q_ARG(QVariant, 10));
    QTest::qWait(100);
    auto* item = app.root()->findChild<QQuickItem*>(S("deviceFileMenuProgram"));
    hands.check(item && item->isVisible() && item->isEnabled(), S("the menu of the device's own descriptor.bin has it"));
    if (item)
        QMetaObject::invokeMethod(item, "click");
    hands.check(hands.await([&] { return hands.own()->isVisible() && app.programSource().state() == S("device") && hands.text(S("sourceTitle")) == app.connection().deviceName(); }),
                S("and shows the connected device, not the file from before: ") + app.programSource().state() + S(", ") + hands.text(S("sourceTitle")));
    hands.own()->close();
    // Opened in the Viewer: the button over it, and its tab's menu where the row has no room.
    window.resize(1600, 900);
    QMetaObject::invokeMethod(app.root(), "openDeviceFile", Q_ARG(QVariant, QVariant(files.fileAt(files.indexOfPath(path)))));
    hands.check(hands.await([&] { return hands.item(S("fileViewerProgram"), &window) != nullptr; }), S("over the opened descriptor.bin stands the button"));
    QTest::qWait(300);
    hands.press(S("fileViewerProgram"), &window);
    hands.check(hands.await([&] { return hands.own()->isVisible(); }, 3000) && app.programSource().state() == S("device"), S("and it opens the window, with the device that is connected"));
    hands.own()->close();
    hands.disconnect();
    QTest::qWait(300);
    hands.press(S("fileViewerProgram"), &window);
    hands.check(hands.await([&] { return hands.own()->isVisible() && app.programSource().state() == S("file") && hands.text(S("sourceText")).startsWith(S("From the file descriptor.bin of ")); }),
                S("with none connected, with that file: ") + hands.text(S("sourceText")));
    hands.own()->close();
    return hands.failed == 0;
}

bool OwnProgramClientCheck::runClose(App& app, QQuickWindow& window)
{
    Hands hands{app, window, {}};
    auto& stage = *stage_;
    auto& maker = app.programMaker();
    if (!hands.check(hands.connect(S("emulated"), {}), S("the emulated device is connected")))
        return false;
    hands.trigger("commandOwnProgram");
    if (!hands.check(hands.own() && hands.own()->isVisible(), S("the window is open")))
        return false;
    maker.setFolder(stage.computer.native(S("Projects")));
    hands.check(hands.await([&] { return maker.canCreate(); }), S("a program can be made"));
    *stage.gated = true;
    hands.press(S("createButton"));
    hands.check(hands.await([&] { return stage.gate->count() == 1; }) && maker.busy(), S("its files are being made"));
    // By itself it stays until that has ended.
    hands.own()->close();
    hands.check(hands.own()->isVisible(), S("its window does not close meanwhile"));
    // Qt asks every window before it quits, as it does here without the checks: one that says no keeps the program running,
    // with nothing to be seen of it.
    QGuiApplication::setQuitOnLastWindowClosed(true);
    window.close();
    hands.check(hands.await([&] { return !window.isVisible(); }, 3000) && maker.busy(), S("the client's window closes"));
    hands.check(hands.await([&] { return !hands.own() || !hands.own()->isVisible(); }, 3000) && maker.busy(), S("and this one with it, so that the client ends"));
    QGuiApplication::setQuitOnLastWindowClosed(false);
    stage.gate->open.release(1);
    hands.check(hands.await([&] { return maker.state() == S("created"); }) && app.ownPrograms().count() == 1, S("what was begun is whole"));
    return hands.failed == 0;
}

void OwnProgramBuildCheck::prepare(Options& options)
{
    options.ownProgramsFile = QDir(folder_).filePath(S("kept/own-programs.json"));
    options.programComputer.places = [libraries = libraries_, python = python_] {
        auto places = ProgramPlaces::here();
        places.libraries = {libraries};
        if (!python.isEmpty())
            places.pythons.prepend(QFileInfo(python).absolutePath());
        return places;
    };
    // Nothing is opened on this desktop.
    options.programComputer.start = [](const QStringList&) { return true; };
}

bool OwnProgramBuildCheck::run(App& app, QQuickWindow& window, const QString& screenshot)
{
    Hands hands{app, window, screenshot};
    auto& maker = app.programMaker();
    auto& needs = app.programNeeds();
    auto& programs = app.ownPrograms();
    // A port that is free, the same for both firmwares: it is filled in in the program.
    quint16 port = 0;
    {
        QTcpServer free;
        (void)free.listen(QHostAddress::LocalHost);
        port = free.serverPort();
    }
    QProcess device;
    const auto firmware = [&](const QStringList& more) {
        device.kill();
        device.waitForFinished(5000);
        device.start(QDir(libraries_).filePath(S("training-device")), QStringList{QString::number(port)} + more);
        return device.waitForStarted(10000) && device.waitForReadyRead(10000) && device.readAll().contains("answers");
    };
    const QVariantMap place{{S("host"), S("127.0.0.1")}, {S("port"), int(port)}};
    if (!hands.check(firmware({}) && hands.connect(S("tcp"), place), S("the training device with firmware 1.0 is connected")))
        return false;
    app.device().addWatchPaths({S("room/Temperature"), S("room/Limit"), S("system/Uptime")});
    hands.trigger("commandOwnProgram");
    if (!hands.check(hands.await([&] { return needs.known(); }, 60000) && needs.complete(), S("Python, Qt and the libraries are there: ") + hands.text(S("programLibraries"))))
        return false;
    maker.setFolder(QDir::toNativeSeparators(QDir(folder_).filePath(S("Programs"))));
    maker.setOnlyThisFirmware(true);
    // The program remembers under its name where it connected last, in this person's settings: a name of this run's own,
    // whose settings go with it.
    maker.setName(S("OwnProgramCheck%1").arg(QCoreApplication::applicationPid()));
    const auto forget = qScopeGuard([kept = maker.name()] {
#ifdef Q_OS_WIN
        QSettings(S("HKEY_CURRENT_USER\\Software\\Own"), QSettings::NativeFormat).remove(kept);
#else
        QFile::remove(QSettings(S("Own"), kept).fileName());
#endif
    });
    hands.check(hands.await([&] { return !maker.planning() && maker.fields()->count() == 3; }, 30000), S("the real script says what each Field becomes"));
    const auto becomes = [&](int row) { return maker.fields()->get(row).value(S("becomes")).toString(); };
    hands.check(becomes(0) == S("number") && becomes(1) == S("slider") && becomes(2) == S("number"), becomes(0) + S(", ") + becomes(1) + S(", ") + becomes(2));
    if (!hands.check(hands.await([&] { return maker.canCreate(); }), S("nothing is in the way of ") + maker.target()))
        return false;
    hands.shot("build-new");
    hands.press(S("createButton"));
    if (!hands.check(hands.await([&] { return maker.state() == S("created"); }, 60000), S("it is made: ") + maker.state()))
        return false;
    const auto folder = maker.facts().value(S("folder")).toString(), name = maker.facts().value(S("name")).toString();
    hands.check(QFileInfo::exists(folder + S("/device/descriptor.bin")) && maker.facts().value(S("files")).toList().size() == 8, S("8 files, the device's description among them"));

    // What a person does next: into git, a line of their own, and a build. That the program connects by itself and
    // says how it stands is the one change of this check.
    const auto qml = folder + S("/Device.qml");
    auto text = QString::fromUtf8(program_checks::read(qml));
    text.insert(text.lastIndexOf(QLatin1Char('}')), S("    autoConnect: true\n    onStateChanged: console.warn(\"check: \" + (refused ? \"refused\" : connected ? \"connected\" : \"waiting\"))\n"));
    program_checks::write(qml, text.toUtf8());
    hands.check(text.contains(S("host: \"127.0.0.1\"; port: %1").arg(port)), S("where the device is stands in Device.qml"));
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(S("PATH"), QStringList{needs.qtFolder() + S("/bin"), needs.compilerFolder(), needs.cmakeFolder(), needs.ninjaFolder(), environment.value(S("PATH"))}.join(QDir::listSeparator()));
    environment.insert(S("QT_QPA_PLATFORM"), S("offscreen"));
    environment.insert(S("QT_QUICK_BACKEND"), S("software"));
    environment.insert(S("QT_FORCE_STDERR_LOGGING"), S("1"));
    QString said;
    const auto runs = [&](const QStringList& command, int milliseconds) {
        QProcess process;
        process.setWorkingDirectory(folder);
        process.setProcessEnvironment(environment);
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.start(command.first(), command.mid(1));
        const bool ended = hands.await([&] { return process.state() == QProcess::NotRunning; }, milliseconds);
        said = QString::fromUtf8(process.readAll());
        if (!ended)
            process.kill();
        process.waitForFinished(5000);
        return ended && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    };
    const auto build = [&] { return runs({S("cmake"), S("--preset"), S("here")}, 300000) && runs({S("cmake"), S("--build"), S("--preset"), S("here")}, 900000); };
    // Started until it says how it stands with the device.
    const auto stands = [&] {
        QProcess process;
        process.setWorkingDirectory(folder);
        process.setProcessEnvironment(environment);
        process.setProcessChannelMode(QProcess::MergedChannels);
        // The folder of its QML is called as the program is, so the file is named whole.
        process.start(folder + S("/build/") + name.toLower() + program_checks::suffix, {});
        said.clear();
        static const QRegularExpression answer(S("check: (refused|connected)"));
        (void)hands.await([&] { said += QString::fromUtf8(process.readAll()); return answer.match(said).hasMatch() || process.state() == QProcess::NotRunning; }, 40000);
        const auto how = answer.match(said).captured(1);
        if (how.isEmpty())
            said += S("\n%1, exit code %2: %3").arg(process.program()).arg(process.exitCode()).arg(process.errorString());
        process.kill();
        process.waitForFinished(5000);
        return how;
    };
    if (!hands.check(build(), S("it builds with the preset the window names\n") + said.right(1500)))
        return false;
    hands.check(!said.contains(S("warning")), S("without a warning"));
    // The device talks to one program at a time: Disconnect, as step 2 says.
    hands.press(S("createdDisconnect"));
    (void)hands.await([&] { return !app.connection().ready(); });
    auto how = stands();
    hands.check(how == S("connected"), S("started, it is connected: ") + how + QLatin1Char('\n') + (how == S("connected") ? QString() : said));

    // The next firmware: the program refuses it; the list shows what changed.
    hands.check(firmware({S("next")}), S("the device has firmware 2.0"));
    how = stands();
    hands.check(how == S("refused"), S("the program refuses it: ") + how);
    if (!hands.check(hands.connect(S("tcp"), place), S("the client is connected to it")))
        return false;
    QTest::keyClick(hands.own(), Qt::Key_PageDown, Qt::ControlModifier);
    hands.check(hands.await([&] { return programs.get(0).value(S("state")).toString() == S("changed"); }), S("the list says that it has fallen behind: ") + programs.get(0).value(S("state")).toString());
    QString line;
    walk(hands.item(S("program_") + name), [&](QQuickItem* at) { if (at->objectName() == S("programLine")) line = at->property("text").toString(); });
    hands.check(line == S("2 changes since firmware 1.0") && hands.item(S("programChanges")), line);
    hands.shot("build-changed");
    // The program's own files, not what was built of them.
    const auto files = [&] {
        QMap<QString, QPair<QByteArray, qint64>> all;
        for (const auto& in : {QString(), S("device/"), S(".git/")})
            for (const auto& each : QDir(folder + QLatin1Char('/') + in).entryInfoList(QDir::Files | QDir::Hidden))
                all.insert(in + each.fileName(), {program_checks::read(each.filePath()), each.lastModified().toMSecsSinceEpoch()});
        return all;
    };
    const auto tree = files();
    hands.press(S("programUpdate"));
    hands.check(hands.await([&] { return programs.get(0).value(S("said")).toString() == S("updated"); }), S("Update says that it is done"));
    const auto now = files();
    QStringList changed;
    for (auto each = now.cbegin(); each != now.cend(); ++each)
        if (tree.value(each.key()) != each.value())
            changed << each.key();
    hands.check(changed == QStringList{S("device/descriptor.bin")} && now.size() == tree.size(), S("one file is another: ") + changed.join(S(", ")));
    hands.shot("build-updated");
    if (!hands.check(build(), S("it builds again in the same folder\n") + said.right(1500)))
        return false;
    hands.check(said.contains(QRegularExpression(S("Main\\.qml:\\d+: warning: room/Limit is in K now, was in .C"))), S("and the build says where to look, as the table promised"));
    hands.disconnect();
    how = stands();
    hands.check(how == S("connected"), S("updated and built, it is connected: ") + how);
    hands.check(firmware({}) && stands() == S("refused"), S("and the firmware before is refused now, as Update said"));
    device.kill();
    device.waitForFinished(5000);
    hands.own()->close();
    return hands.failed == 0;
}
