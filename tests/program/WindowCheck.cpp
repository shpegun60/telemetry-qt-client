// The window "Your own Qt program" over stand-ins of its models: every state the models name has its
// words on show and its buttons ask for the right thing (B1), the rows of the list (B4), the keys and
// what is heard (B8), and no word cut at 520, 880 and 1200 px (B9). No script, no disk, no device. MIT.
//
//   telemetry-own-program-window-checks [--pictures DIR] [--page YourDeviceIn15Minutes.md]
#include "StandInRows.hpp"
#include "App.hpp"
#include "program/OwnPrograms.hpp"
#include "program/ProgramMaker.hpp"
#include "program/ProgramNeeds.hpp"
#include "program/ProgramSource.hpp"

#include <Telemetry/DescriptionRows.hpp>
#include <QtCore/QCommandLineParser>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QRegularExpression>
#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>
#include <QtQml/QJSValue>
#include <QtQml/QQmlApplicationEngine>
#include <QtQml/QQmlComponent>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <cstdio>
#include <functional>
#include <memory>

namespace {
using telemetry_client::OwnPrograms;
using telemetry_client::ProgramMaker;
using telemetry_client::ProgramNeeds;
using telemetry_client::ProgramSource;

unsigned passed = 0, failed = 0, warnings = 0;
QString pictures;

bool check(bool ok, const QString& what)
{
    ok ? ++passed : ++failed;
    if (!ok)
        std::printf("own program window FAIL: %s\n", qUtf8Printable(what));
    std::fflush(stdout);
    return ok;
}

void messages(QtMsgType type, const QMessageLogContext&, const QString& text)
{
    // What the offscreen platform cannot do is no fault of the window's.
    if (text.startsWith(QStringLiteral("This plugin does not support")))
        return;
    if (type != QtDebugMsg && type != QtInfoMsg)
        ++warnings;
    std::printf("Qt: %s\n", qUtf8Printable(text));
}

bool await(const std::function<bool()>& done, int milliseconds = 3000)
{
    QElapsedTimer time;
    time.start();
    while (!done() && time.elapsed() < milliseconds)
        QTest::qWait(5);
    return done();
}

void walk(QQuickItem* from, const std::function<void(QQuickItem*)>& visit)
{
    if (!from->isVisible())
        return;
    visit(from);
    for (auto* child : from->childItems())
        walk(child, visit);
}


const auto S = [](const char* text) { return QString::fromUtf8(text); };
// A folder of Windows in a sentence, as the system that this runs on writes it.
const auto here = [](const char* text) { return QString::fromUtf8(text).replace(QLatin1Char('\\'), QDir::separator()); };

// The window with all its stand-ins as a drive with five Fields is connected.
struct Bench {
    StandInRows fields{{{QStringLiteral("path"), QString()}, {QStringLiteral("becomes"), QString()}, {QStringLiteral("unit"), QString()},
                        {QStringLiteral("low"), {}}, {QStringLiteral("high"), {}}, {QStringLiteral("step"), {}}, {QStringLiteral("names"), QStringList()},
                        {QStringLiteral("why"), QString()}, {QStringLiteral("count"), 0}, {QStringLiteral("placed"), true}, {QStringLiteral("canPlace"), true},
                        {QStringLiteral("plot"), false}, {QStringLiteral("plotable"), false}, {QStringLiteral("curve"), -1}}};
    StandInRows programs{{{QStringLiteral("name"), QString()}, {QStringLiteral("folder"), QString()}, {QStringLiteral("state"), QStringLiteral("agrees")},
                          {QStringLiteral("slow"), false}, {QStringLiteral("firmware"), QString()}, {QStringLiteral("device"), QString()},
                          {QStringLiteral("changes"), QVariantList()}, {QStringLiteral("changeCount"), 0}, {QStringLiteral("common"), 0}, {QStringLiteral("total"), 0},
                          {QStringLiteral("description"), QStringLiteral("device\\descriptor.bin")}, {QStringLiteral("only"), false}, {QStringLiteral("canChange"), true},
                          {QStringLiteral("needsLine"), false}, {QStringLiteral("cmakeTarget"), QString()}, {QStringLiteral("needsPresets"), false},
                          {QStringLiteral("busy"), false}, {QStringLiteral("said"), QString()}, {QStringLiteral("failed"), QVariantMap()},
                          {QStringLiteral("undoes"), QString()}, {QStringLiteral("undoBlocked"), false}}};
    QQmlApplicationEngine engine;
    std::unique_ptr<QObject> root;
    QObject *source = nullptr, *maker = nullptr, *needs = nullptr;
    QQuickWindow* window = nullptr;

    Bench()
    {
        fields.setRows(drive());
        QQmlComponent component(&engine, QUrl(QStringLiteral("qrc:/WindowFixture.qml")));
        root.reset(component.createWithInitialProperties({{QStringLiteral("fieldRows"), QVariant::fromValue<QObject*>(&fields)},
                                                          {QStringLiteral("programRows"), QVariant::fromValue<QObject*>(&programs)}}));
        if (!root) {
            std::printf("%s\n", qUtf8Printable(component.errorString()));
            std::exit(1);
        }
        source = root->property("source").value<QObject*>();
        maker = root->property("maker").value<QObject*>();
        needs = root->property("needs").value<QObject*>();
        window = qobject_cast<QQuickWindow*>(root->property("window").value<QObject*>());
    }
    ~Bench() { root.reset(); }

    static QList<QVariantMap> drive()
    {
        const auto row = [](const char* path, const char* becomes, QVariantMap more = {}) {
            more.insert({{QStringLiteral("path"), QString::fromLatin1(path)}, {QStringLiteral("becomes"), QString::fromLatin1(becomes)}});
            return more;
        };
        const auto rpm = QStringLiteral("rpm");
        return {row("motor/Speed", "number", {{QStringLiteral("unit"), rpm}, {QStringLiteral("plotable"), true}, {QStringLiteral("plot"), true}, {QStringLiteral("curve"), 0}}),
                row("motor/Target", "slider", {{QStringLiteral("unit"), rpm}, {QStringLiteral("low"), 0}, {QStringLiteral("high"), 3000}, {QStringLiteral("step"), 10},
                                               {QStringLiteral("plotable"), true}, {QStringLiteral("plot"), true}, {QStringLiteral("curve"), 1}}),
                row("motor/Mode", "list", {{QStringLiteral("names"), QStringList{QStringLiteral("Off"), QStringLiteral("Speed"), QStringLiteral("Torque")}}}),
                row("motor/Enabled", "check"),
                row("motor/Temperature", "number", {{QStringLiteral("unit"), QStringLiteral("°C")}, {QStringLiteral("plotable"), true}})};
    }
    void open(const char* tab = "")
    {
        QMetaObject::invokeMethod(window, "show", Q_ARG(QVariant, QString::fromLatin1(tab)), Q_ARG(QVariant, QString()));
        (void)QTest::qWaitForWindowExposed(window);
        calm();
    }
    void calm(int milliseconds = 30) { QTest::qWait(milliseconds); }

    QQuickItem* item(const QString& name) const
    {
        QQuickItem* found = nullptr;
        walk(window->contentItem(), [&](QQuickItem* at) {
            if (!found && at->objectName() == name)
                found = at;
        });
        return found;
    }
    bool shows(const QString& name) const { return item(name) != nullptr; }
    QString text(const QString& name) const
    {
        const auto* at = item(name);
        return at ? at->property("text").toString() : QString();
    }
    bool enabled(const QString& name) const { return item(name) && item(name)->isEnabled(); }
    // A press of the mouse, once the page has brought it on show.
    bool press(const QString& name)
    {
        auto* at = item(name);
        if (!at || !at->isEnabled())
            return check(false, QStringLiteral("%1 can be pressed").arg(name));
        QMetaObject::invokeMethod(item(QStringLiteral("programPage")), "reveal", Q_ARG(QVariant, QVariant::fromValue(at)));
        calm(10);
        QTest::mouseClick(window, Qt::LeftButton, {}, at->mapToScene(QPointF(at->width() / 2, at->height() / 2)).toPoint());
        calm();
        return true;
    }
    void key(Qt::Key key, Qt::KeyboardModifiers with = {})
    {
        QTest::keyClick(window, key, with);
        calm(10);
    }
    void openButtonFocus() { item(S("openButton"))->forceActiveFocus(Qt::TabFocusReason); }
    QString focus() const { return window->activeFocusItem() ? window->activeFocusItem()->objectName() : QString(); }
    // What was asked of the stand-ins since the last time.
    QStringList calls()
    {
        auto all = root->property("calls").value<QJSValue>().toVariant().toStringList();
        if (all.isEmpty())
            all = root->property("calls").toStringList();
        root->setProperty("calls", QVariantList());
        all << programs.calls;
        programs.calls.clear();
        all.removeAll(QStringLiteral("check"));
        all.removeAll(QStringLiteral("planAgain"));
        return all;
    }
    void set(QObject* what, const char* name, const QVariant& value)
    {
        what->setProperty(name, value);
        calm(5);
    }
    void problem(const QVariantMap& what)
    {
        set(maker, "problems", what.isEmpty() ? QVariantList() : QVariantList{what});
        set(maker, "canCreate", what.isEmpty());
        calm();
    }
    void picture(const QString& name)
    {
        if (pictures.isEmpty())
            return;
        calm(120);
        window->grabWindow().save(QDir(pictures).filePath(name + QStringLiteral(".png")));
    }
    void size(int width, int height)
    {
        window->resize(width, height);
        (void)await([&] { return window->width() == width && window->height() == height; });
        calm(60);
    }
};

// Which states a function of Words.js has words for: the labels of its cases.
QStringList casesOf(const QString& words, const QString& function)
{
    const auto from = words.indexOf(QStringLiteral("\nfunction %1(").arg(function));
    const auto to = words.indexOf(QStringLiteral("\nfunction "), from + 1);
    QStringList found;
    static const QRegularExpression label(QStringLiteral("^    case \"([a-z-]+)\":"), QRegularExpression::MultilineOption);
    for (auto each = label.globalMatch(words.mid(from, to - from)); each.hasNext();)
        found << each.next().captured(1);
    return from < 0 ? QStringList{QStringLiteral("no function ") + function} : found;
}

void bothWays(const QString& what, QStringList states, QStringList words)
{
    states.removeAll(QString());
    states.sort();
    words.sort();
    QStringList without, needless;
    for (const auto& state : states)
        if (!words.contains(state))
            without << state;
    for (const auto& word : words)
        if (!states.contains(word))
            needless << word;
    check(without.isEmpty(), QStringLiteral("every state of %1 has words; without: %2").arg(what, without.join(QStringLiteral(", "))));
    check(needless.isEmpty(), QStringLiteral("no words of %1 for a state that is none: %2").arg(what, needless.join(QStringLiteral(", "))));
}

void everyStateHasWords(const QString& page)
{
    QFile file(QStringLiteral(":/qt/qml/TelemetryClient/program/Words.js"));
    check(file.open(QIODevice::ReadOnly), S("Words.js is in the program"));
    const auto words = QString::fromUtf8(file.readAll()).remove(QLatin1Char('\r'));
    bothWays(S("the device above"), ProgramSource::states(), casesOf(words, S("header")));
    bothWays(S("a file that is no description"), {S("not-one"), S("damaged"), S("newer"), S("older"), S("unread")}, casesOf(words, S("notDescribed")));
    bothWays(S("a new program"), ProgramMaker::problemStates(), casesOf(words, S("problem")));
    bothWays(S("what is needed"), ProgramNeeds::states(), casesOf(words, S("need")));
    bothWays(S("a program of the list"), OwnPrograms::states(), casesOf(words, S("program")));
    bothWays(S("adding one"), OwnPrograms::answers(), casesOf(words, S("answer")));
    // Those of the script are said by problem(): createPresets() asks it.
    auto why = casesOf(words, S("failed"));
    for (const auto& state : OwnPrograms::failures())
        if (!why.contains(state) && ProgramMaker::problemStates().contains(state))
            why << state;
    bothWays(S("a change that was not done"), OwnPrograms::failures(), why);

    // Each link leads to a place that the page has.
    QFile guide(page);
    if (!check(guide.open(QIODevice::ReadOnly), QStringLiteral("the page is there: %1").arg(page)))
        return;
    QStringList places;
    for (const auto& line : QString::fromUtf8(guide.readAll()).split(QLatin1Char('\n')))
        if (line.startsWith(QLatin1Char('#')))
            places << QLatin1Char('#') + line.mid(line.indexOf(QLatin1Char(' ')) + 1).trimmed().toLower().remove(QRegularExpression(QStringLiteral("[^a-z0-9 _-]"))).replace(QLatin1Char(' '), QLatin1Char('-'));
    static const QRegularExpression link(QStringLiteral("\"(#[a-z0-9-]+)\""));
    int links = 0;
    for (auto each = link.globalMatch(words.mid(words.indexOf(S("var places")), 700)); each.hasNext(); ++links) {
        const auto place = each.next().captured(1);
        check(places.contains(place), QStringLiteral("the page has the place %1").arg(place));
    }
    check(links >= 6, S("the links' places were found"));
}

void theDeviceAbove(Bench& bench)
{
    const auto says = [&](const char* title, const char* text, const char* button) {
        check(bench.text(S("sourceTitle")) == S(title), QStringLiteral("title: %1 / %2").arg(bench.text(S("sourceTitle")), S(title)));
        check(bench.text(S("sourceText")) == S(text), QStringLiteral("text: %1 / %2").arg(bench.text(S("sourceText")), S(text)));
        check(bench.text(S("sourceButton")) == S(button), QStringLiteral("button: %1 / %2").arg(bench.text(S("sourceButton")), S(button)));
    };
    auto* source = bench.source;
    says("Motor drive", "Firmware 1.4.0, connected on COM6. 14 Fields and 2 Commands.", "Use a saved descriptor.bin…");
    bench.set(source, "firmware", QString());
    bench.set(source, "place", S("192.168.1.5:5577"));
    bench.set(source, "overSerial", false);
    bench.set(source, "serviceCount", 1);
    says("Motor drive", "Connected at 192.168.1.5:5577. 14 Fields, 2 Commands and 1 Service.", "Use a saved descriptor.bin…");
    bench.set(source, "serviceCount", 0);
    bench.set(source, "overSerial", true);
    bench.set(source, "place", S("COM6"));
    bench.set(source, "name", QString());
    says("A device without a name", "Connected on COM6. 14 Fields and 2 Commands.", "Use a saved descriptor.bin…");
    check(bench.text(S("programNameNote")) == S("The device gives no name. Choose one for the program."), S("a device without a name says so under Name"));
    bench.picture(S("state-no-name"));
    bench.set(source, "name", S("Motor drive"));
    bench.set(source, "firmware", S("1.4.0"));

    // A file is being read, from a drive that may never answer: the device is the way back, and nothing is created meanwhile.
    bench.set(source, "reading", true);
    bench.set(source, "canUseDevice", true);
    says("Motor drive", "Reading the file…", "Use the connected device");
    bench.calls();
    bench.press(S("sourceButton"));
    check(bench.calls() == QStringList{S("useDevice")}, S("Use the connected device asks for it while a file is read"));
    bench.set(bench.maker, "canCreate", false);
    bench.set(bench.maker, "planning", true);
    check(!bench.item(S("createButton"))->isEnabled() && !bench.item(S("createAndOpenButton"))->isEnabled(), S("while a file is read nothing can be created"));
    bench.set(bench.maker, "planning", false);
    bench.set(bench.maker, "canCreate", true);
    bench.set(source, "reading", false);

    bench.set(source, "state", S("file"));
    bench.set(source, "file", S("C:\\Users\\me\\descriptor.bin"));
    bench.set(source, "canUseDevice", true);
    check(bench.text(S("sourceText")).startsWith(S("From the file descriptor.bin of ")) && bench.text(S("sourceText")).endsWith(S("14 Fields and 2 Commands.")),
          bench.text(S("sourceText")));
    check(bench.text(S("sourceButton")) == S("Use the connected device"), S("from a file the way back is the connected device"));
    bench.calls();
    bench.press(S("sourceButton"));
    check(bench.calls() == QStringList{S("useDevice")}, S("Use the connected device asks for it"));
    bench.set(source, "canUseDevice", false);
    check(bench.text(S("sourceButton")) == S("Use another descriptor.bin…"), S("without a device another file is offered"));

    const struct { const char *why, *title; } files[] = {
        {"not-one", "This file is not a device's descriptor.bin"}, {"damaged", "This descriptor.bin is not whole"}, {"newer", "This descriptor.bin is newer than this client"},
        {"older", "This descriptor.bin is of an older form"}, {"unread", "This file could not be read"}};
    bench.set(source, "state", S("not-a-description"));
    for (const auto& file : files) {
        bench.set(source, "why", S(file.why));
        check(bench.text(S("sourceTitle")) == S(file.title) && !bench.text(S("sourceText")).isEmpty() && bench.text(S("sourceButton")) == S("Open a descriptor.bin…"), S(file.why));
    }
    bench.set(source, "state", S("undescribed"));
    says("This device does not describe itself", "It answers, but has no file /telemetry/descriptor.bin, so no program can be made for it.", "Open a descriptor.bin…");

    bench.set(source, "state", S("none"));
    bench.set(source, "linked", false);
    says("No device is connected", "Connect one in the main window, or open the file descriptor.bin you saved from it. Without either, the program is made for a training thermostat that runs on this computer.",
         "Open a descriptor.bin…");
    check(bench.text(S("fieldsEmpty")).startsWith(S("The training thermostat has a window of its own")) && !bench.enabled(S("takeWatchlist")), S("the thermostat takes no Watchlist"));
    bench.picture(S("state-none"));
    bench.key(Qt::Key_PageDown, Qt::ControlModifier);
    check(bench.text(S("sourceText")) == S("Connect one in the main window to compare your programs with it, or open the file descriptor.bin you saved from it."), S("over the list it says what the device is for there"));
    bench.key(Qt::Key_PageUp, Qt::ControlModifier);
    bench.set(source, "state", S("device"));
    bench.set(source, "linked", true);
    bench.fields.setRows(Bench::drive());
    bench.calm();
}

void whatEachFieldBecomes(Bench& bench)
{
    const auto said = [&](const char* path) {
        QString text;
        if (auto* row = bench.item(S("field_") + S(path)))
            walk(row, [&](QQuickItem* at) { if (at->objectName() == S("fieldSaid")) text = at->property("text").toString(); });
        return text;
    };
    check(bench.text(S("takeWatchlist")) == S("Take the 5 Fields of the Watchlist, with a plot"), bench.text(S("takeWatchlist")));
    check(said("motor/Speed") == S("number, in rpm"), said("motor/Speed"));
    check(said("motor/Target") == S("slider 0 to 3000 rpm, on release"), said("motor/Target"));
    check(said("motor/Mode") == S("list: Off, Speed, Torque"), said("motor/Mode"));
    check(said("motor/Enabled") == S("check box"), said("motor/Enabled"));
    check(said("motor/Temperature") == S("number, in °C"), said("motor/Temperature"));
    check(bench.text(S("callsText")) == S("2 Commands") && bench.shows(S("addButton")), S("the Commands stand in the last row"));
    check(bench.text(S("fieldsNote")) == S("Units and ranges are the device's own, read each time."), bench.text(S("fieldsNote")));
    // The colour of a curve is the program's.
    const auto colour = [&](const char* path) {
        QColor found;
        if (auto* row = bench.item(S("field_") + S(path)))
            walk(row, [&](QQuickItem* at) { if (at->objectName() == S("fieldCurve")) found = at->property("color").value<QColor>(); });
        return found.name();
    };
    check(colour("motor/Speed") == S("#58a6ff") && colour("motor/Target") == S("#f3b562") && colour("motor/Mode") == S("#000000"), S("each curve's colour stands beside its box"));
    bench.calls();
    walk(bench.item(S("field_motor/Temperature")), [&](QQuickItem* at) {
        if (at->objectName() == S("fieldPlot"))
            QTest::mouseClick(bench.window, Qt::LeftButton, {}, at->mapToScene(QPointF(5, 5)).toPoint());
    });
    check(bench.calls() == QStringList{S("setPlotted motor/Temperature true")}, S("its box in the column Plot asks for the curve"));
    bench.press(S("addButton"));
    check(bench.calls().value(0).endsWith(S("YourDeviceIn15Minutes.md#a-value-a-write-a-command")), S("Add a button opens the page at its place"));

    // Writing off: no slider and no list.
    bench.set(bench.maker, "allowWriting", false);
    check(bench.text(S("writingNote")) == S("It only shows values and calls no Command."), bench.text(S("writingNote")));
    bench.set(bench.maker, "allowWriting", true);
    check(bench.text(S("writingNote")) == S("A slider sends its value when you let it go, not while it moves."), bench.text(S("writingNote")));
    bench.set(bench.maker, "writable", 0);
    check(bench.text(S("writingNote")) == S("None of these 5 can be written. It is for what you add later."), bench.text(S("writingNote")));
    bench.set(bench.maker, "writable", 3);

    // The other kinds, one after the other.
    const struct { QVariantMap row; const char* text; } kinds[] = {
        {{{S("becomes"), S("number")}}, "number"}, {{{S("becomes"), S("entry")}}, "number to type in"}, {{{S("becomes"), S("entry")}, {S("unit"), S("A")}}, "number to type in, in A"},
        {{{S("becomes"), S("word")}}, "word: true or false"}, {{{S("becomes"), S("word")}, {S("names"), QStringList{S("Off"), S("On")}}}, "word: Off, On"},
        {{{S("becomes"), S("line")}}, "in the list"}, {{{S("becomes"), S("curve")}}, "only on the plot"},
        {{{S("becomes"), S("nothing")}, {S("why"), S("array")}, {S("count"), 128}}, "not taken: 128 numbers"},
        {{{S("becomes"), S("nothing")}, {S("why"), S("absent")}}, "not taken: this device does not have it"},
        {{{S("becomes"), S("nothing")}, {S("why"), S("command")}}, "not taken: it is called, not read"}};
    for (const auto& kind : kinds) {
        auto row = kind.row;
        row.insert(S("path"), S("drive/One"));
        bench.fields.setRows({row});
        bench.calm(10);
        check(said("drive/One") == S(kind.text), said("drive/One"));
    }
    // An empty Watchlist, and one that nobody can say anything about yet.
    bench.fields.setRows({});
    bench.set(bench.maker, "watched", 0);
    check(bench.text(S("fieldsEmpty")).startsWith(S("The Watchlist is empty. Tick Fields in the Device tree and they appear here.")), bench.text(S("fieldsEmpty")));
    bench.picture(S("state-empty-watchlist"));
    bench.set(bench.maker, "watched", 5);
    auto rows = bench.needs->property("rows");
    bench.set(bench.needs, "rows", QVariantList{QVariantMap{{S("key"), S("python")}, {S("state"), S("missing")}, {S("needed"), S("3.10")}}});
    check(bench.text(S("fieldsEmpty")) == S("What each Field becomes is shown here once Python is there."), bench.text(S("fieldsEmpty")));
    bench.set(bench.needs, "rows", rows);
    bench.fields.setRows(Bench::drive());
    bench.calm();
}

// 65 values: which 12 have a place, a filter, and one stop of Tab.
void manyFields(Bench& bench)
{
    QList<QVariantMap> many;
    for (int at = 0; at < 65; ++at)
        many << QVariantMap{{S("path"), at == 40 ? S("signals/Samples") : QStringLiteral("drive/Value%1").arg(at)},
                            {S("becomes"), at == 40 ? S("nothing") : at < 12 ? S("number") : S("line")}, {S("unit"), S("V")}, {S("why"), at == 40 ? S("array") : QString()},
                            {S("count"), at == 40 ? 128 : 0}, {S("placed"), at < 12}, {S("canPlace"), at < 12}, {S("plotable"), at < 12}, {S("plot"), at < 2}, {S("curve"), at < 2 ? at : -1}};
    bench.fields.setRows(many);
    bench.set(bench.maker, "watched", 65);
    bench.set(bench.maker, "placedCount", 12);
    bench.calm();
    check(bench.text(S("fieldsTicked")) == S("12 of 12 ticked"), bench.text(S("fieldsTicked")));
    check(bench.text(S("fieldsNote")) == S("A ticked Field gets its own place, the other 53 a line in a list beside the plot. 12 is the most: untick one to tick another."), bench.text(S("fieldsNote")));
    auto* list = bench.item(S("fieldsList"));
    check(list && list->height() == 16 * bench.item(S("field_drive/Value0"))->height(), S("16 rows are on show, then it scrolls"));
    int boxes = 0, usable = 0;
    walk(list, [&](QQuickItem* at) {
        if (at->objectName() == S("fieldPlace")) {
            ++boxes;
            usable += at->isEnabled();
        }
    });
    check(boxes >= 16 && usable == 12, QStringLiteral("a thirteenth cannot be ticked: %1 boxes, %2 usable").arg(boxes).arg(usable));
    bench.picture(S("state-many"));

    // The filter, and the arrows from it into the table.
    bench.item(S("fieldsFilter"))->forceActiveFocus(Qt::TabFocusReason);
    for (const char letter : {'l', 'u', 'e', '4'})
        QTest::keyClick(bench.window, letter);
    bench.calm();
    check(list->property("count").toInt() == 10, QStringLiteral("the filter leaves 10 of them: %1").arg(list->property("count").toInt()));
    bench.calls();
    bench.key(Qt::Key_Down);
    check(list->hasActiveFocus() && list->property("currentIndex").toInt() == 0, S("Down leads from the filter into the table"));
    bench.key(Qt::Key_Space);
    check(bench.calls() == QStringList{S("setPlaced drive/Value4 false")}, S("Space unticks the row"));
    bench.key(Qt::Key_Right);
    bench.key(Qt::Key_Space);
    check(bench.calls() == QStringList{S("setPlotted drive/Value4 true")}, S("Right, then Space is its curve"));
    bench.key(Qt::Key_Left);
    bench.key(Qt::Key_Down);
    bench.key(Qt::Key_Space);
    check(bench.calls().isEmpty(), S("Space on one that has no room asks for nothing"));
    bench.key(Qt::Key_Tab);
    check(!list->hasActiveFocus() && bench.focus() == S("addButton"), S("the table is one stop of Tab: ") + bench.focus());
    bench.item(S("fieldsFilter"))->setProperty("text", QString());
    bench.set(bench.maker, "leftOut", 7);
    check(bench.text(S("fieldsLeftOut")) == S("The last 7 Fields of the Watchlist are left out: one command does not take more."), bench.text(S("fieldsLeftOut")));
    bench.set(bench.maker, "leftOut", 0);
    bench.fields.setRows(Bench::drive());
    bench.set(bench.maker, "watched", 5);
    bench.set(bench.maker, "placedCount", 5);
    bench.calm();
}

void whatStandsInTheWay(Bench& bench)
{
    const auto shown = [&](const char* where) { return QStringList{bench.text(S(where) + S("_title")), bench.text(S(where) + S("_text"))}.join(QLatin1Char('|')); };
    const auto one = [&](QVariantMap problem, const char* where, const char* words, const char* button = "", const char* asked = "") {
        bench.problem(problem);
        const auto state = problem.value(S("state")).toString();
        check(shown(where) == S(words) || shown(where) == here(words), QStringLiteral("%1: %2").arg(state, shown(where)));
        check(!bench.enabled(S("createButton")), state + S(" keeps Create grey"));
        if (*button) {
            bench.calls();
            bench.press(S(where) + QLatin1Char('_') + S(button));
            check(bench.calls().join(QLatin1Char('|')).contains(S(asked)), QStringLiteral("%1: its button asks for %2").arg(state, S(asked)));
            check(!bench.focus().isEmpty(), state + S(": the keys are not lost"));
        }
    };
    using V = QVariantMap;
    const auto state = S("state"), about = S("about"), name = S("name"), folder = S("folder"), propose = S("propose");
    one(V{{state, S("no-connection")}, {about, S("connection")}}, "connectionProblem", "Choose at least one|Without a network or a serial port the program reaches no device.");
    bench.picture(S("state-no-way"));
    one(V{{state, S("bad-name")}, {about, name}, {name, QString()}, {S("why"), S("empty")}}, "nameProblem", "|Enter a name.");
    one(V{{state, S("bad-name")}, {about, name}, {name, S("2motor")}, {S("why"), S("digit")}, {propose, S("Motor2")}}, "nameProblem", "|2motor begins with a digit.", "propose", "takeProposal 0");
    check(bench.text(S("nameProblem_propose")) == S("Use Motor2"), bench.text(S("nameProblem_propose")));
    one(V{{state, S("bad-name")}, {about, name}, {name, S("Мотор")}, {S("why"), S("letters")}}, "nameProblem", "|Only Latin letters, digits, - and _ are possible, and a letter comes first.");
    one(V{{state, S("bad-name")}, {about, name}, {name, S("CON")}, {S("why"), S("windows")}}, "nameProblem", "|CON is a name Windows keeps for a device.");
    one(V{{state, S("bad-name")}, {about, name}, {name, S("x")}, {S("why"), S("long")}}, "nameProblem", "|64 characters are the most.");
    one(V{{state, S("name-taken")}, {about, name}, {name, S("Test")}, {S("by"), S("cmake")}, {propose, S("TestPanel")}}, "nameProblem",
        "Test is a name CMake keeps for itself|A program called so does not build.", "propose", "takeProposal 0");
    bench.picture(S("state-name-taken"));
    one(V{{state, S("name-taken")}, {about, name}, {name, S("Qt")}, {S("by"), S("qt")}}, "nameProblem", "Qt is a name Qt keeps for itself|A program called so does not build.");
    one(V{{state, S("folder-letters")}, {about, folder}, {S("part"), S("Проєкти")}, {propose, S("C:/Projects")}}, "folderProblem",
        "Qt does not find a folder called Проєкти|Its own tool takes only plain Latin letters. A space is fine.", "propose", "takeProposal 0");
    check(!bench.shows(S("programTarget")), S("a folder that cannot be is not said to be created"));
    bench.picture(S("state-letters"));
    one(V{{state, S("folder-there")}, {about, folder}, {folder, S("C:/Projects/MotorDrive")}, {S("count"), 14}, {S("program"), true}, {propose, S("MotorDrive2")}}, "folderProblem",
        "C:\\Projects\\MotorDrive is there already, with 14 files in it|They stay as they are. Choose another name, or add the folder if it is a program of yours.", "propose", "takeProposal 0");
    bench.picture(S("state-there"));
    bench.calls();
    bench.press(S("folderProblem_add"));
    check(bench.calls().contains(S("add ") + QUrl(S("file:///C:/Projects/MotorDrive")).toLocalFile()) && bench.item(S("programTabs"))->property("currentIndex").toInt() == 1, S("Add it to your programs adds it, and shows the list"));
    bench.key(Qt::Key_PageUp, Qt::ControlModifier);
    one(V{{state, S("folder-there")}, {about, folder}, {folder, S("C:/Notes")}, {S("count"), 1}, {S("program"), false}, {propose, S("Notes2")}}, "folderProblem",
        "C:\\Notes is there already, with 1 file in it|They stay as they are. Choose another name or another folder.");
    check(!bench.shows(S("folderProblem_add")), S("a folder that is no program is not offered to be added"));
    one(V{{state, S("not-permitted")}, {about, folder}, {folder, S("C:/Program Files")}}, "folderProblem", "You may not create files in C:\\Program Files|Choose another folder.");
    one(V{{state, S("disk-full")}, {about, folder}, {S("disk"), S("C:")}}, "folderProblem", "The disk C: is full|Make some room on it, or choose a folder on another disk.");
    const struct { const char *why, *part, *text; } folders[] = {
        {"relative", "Projects", "Its path begins with a drive: C:\\Projects."}, {"network", "\\\\server", "Qt's tools do not build on a network path. Choose one on a drive of this computer."},
        {"characters", ";", "Its path has ;, which CMake or Windows takes for something else."}, {"reserved", "aux", "aux is a name Windows keeps for itself."}, {"drive", "Q:", "There is no drive Q: now."}};
    for (const auto& each : folders)
        one(V{{state, S("folder-not-possible")}, {about, folder}, {S("why"), S(each.why)}, {S("part"), S(each.part)}}, "folderProblem", ("No program can be made in this folder|" + QByteArray(each.text)).constData());
    one(V{{state, S("folder-not-possible")}, {about, folder}, {S("why"), S("empty")}}, "folderProblem", "|Choose a folder for the program.");
    one(V{{state, S("refused")}, {about, S("script")}, {S("detail"), S("No.")}}, "scriptProblem", "The program cannot be made so|No.");
    // With all of it there, a library that is not whole is said over the form.
    one(V{{state, S("library-without-serial")}, {about, S("libraries")}}, "scriptProblem", "The libraries were installed without the serial port|Untick Serial port, or install them once more with it.", "look", "lookAgain");
    one(V{{state, S("too-many-fields")}, {about, S("fields")}, {S("option"), S("--plot")}, {S("count"), 18}, {S("most"), 16}}, "fieldsProblem", "16 curves are the most|Untick 2 in the column Plot.");
    one(V{{state, S("no-answer")}, {about, S("script")}, {S("reason"), S("python.exe is gone")}}, "scriptProblem", "Python gave no answer|It said: python.exe is gone. Nothing was created.", "look", "lookAgain");
    bench.problem({});
    check(bench.text(S("programTarget")) == S("Creates C:\\Projects\\MotorDrive"), bench.text(S("programTarget")));
    bench.set(bench.maker, "slow", true);
    check(bench.text(S("programTarget")) == S("Checking the location…"), S("a location that does not answer: ") + bench.text(S("programTarget")));
    bench.set(bench.maker, "slow", false);

    // Which firmware, and what C++ calls otherwise.
    check(bench.text(S("onlyFirmware_button")) == S("Only firmware 1.4.0") && !bench.shows(S("inCpp")), S("both answers have their words"));
    bench.press(S("onlyFirmware_button"));
    check(bench.maker->property("onlyThisFirmware").toBool(), S("Only firmware 1.4.0 chooses it"));
    bench.set(bench.maker, "inCpp", QVariantMap{{S("signals"), S("signals_")}});
    check(bench.text(S("inCpp")) == S("In C++ the group signals is written signals_, for signals is a word of Qt."), bench.text(S("inCpp")));
    bench.picture(S("state-only"));
    bench.set(bench.maker, "inCpp", QVariantMap());
    bench.press(S("anyFirmware_button"));
    check(!bench.maker->property("onlyThisFirmware").toBool(), S("Any firmware takes it back"));
    bench.set(bench.needs, "serial", false);
    check(!bench.enabled(S("programSerial")) && bench.text(S("noSerial")) == S("Serial port: the libraries were installed without it."), S("without the serial port its box is grey, and says why"));
    bench.set(bench.needs, "serial", true);
}

void whatTheComputerNeeds(Bench& bench)
{
    const auto was = bench.needs->property("rows");
    const auto row = [](const char* key, const char* state, QVariantMap more = {}) {
        more.insert({{S("key"), S(key)}, {S("state"), S(state)}, {S("needed"), S(key) == S("python") ? S("3.10") : S(key) == S("qt") ? S("6.12") : S("1.8")}});
        return QVariant(more);
    };
    const auto needs = [&](const QVariantList& rows, int missing) {
        bench.set(bench.needs, "rows", rows);
        bench.set(bench.needs, "missingCount", missing);
        bench.set(bench.maker, "canCreate", missing == 0);
        bench.calm();
    };
    check(!bench.shows(S("missingThings")), S("with all of it there, there is no list"));
    bench.fields.setRows({});
    needs({row("python", "missing"), row("qt", "missing"), row("ux", "missing")}, 3);
    check(bench.text(S("needsTitle")) == S("This computer needs 3 more things"), bench.text(S("needsTitle")));
    check(bench.text(S("needText_python")) == S("Not found. 3.10 or newer is enough. You are asked before anything is installed."), bench.text(S("needText_python")));
    check(bench.text(S("needText_qt")) == S("Not found. In the Qt installer choose Qt 6.12 for MinGW, with Qt Serial Port and Qt Canvas Painter. MSVC has not been tried."), bench.text(S("needText_qt")));
    check(bench.text(S("needText_ux")) == S("Not found. After Qt: unpack its archive and start Install.bat in it, once. It takes about 3 minutes."), bench.text(S("needText_ux")));
    check(bench.text(S("needsNote")) == S("Nothing is created yet. What you choose below stays."), bench.text(S("needsNote")));
    check(bench.text(S("programLibraries")) == S("not found yet, see above"), bench.text(S("programLibraries")));
    check(!bench.enabled(S("createButton")) && !bench.enabled(S("createAndOpenButton")), S("Create is grey while something is missing"));
    int accented = 0;
    walk(bench.window->contentItem(), [&](QQuickItem* at) { accented += at->property("highlighted").toBool() && at->isEnabled(); });
#ifdef Q_OS_WIN
    check(accented == 1 && bench.item(S("need_python_python"))->property("highlighted").toBool(), S("the first missing thing has the one accent"));
#else
    check(accented == 1, S("the first missing thing has the one accent"));
#endif
    bench.picture(S("missing-all-880"));
    bench.calls();
#ifdef Q_OS_WIN
    bench.press(S("need_python_python"));
    check(bench.calls() == QStringList{S("setUpPython")}, S("Set it up asks for it"));
#endif
    bench.press(S("need_qt_page"));
    bench.press(S("need_ux_page"));
    const auto pages = bench.calls();
    check(pages.size() == 2 && pages[0].contains(S("qt.io")) && pages[1].contains(S("telemetry-ux/releases")), pages.join(QLatin1Char(' ')));
    // The same rows once more: the button keeps the keys.
    bench.item(S("need_qt_page"))->forceActiveFocus(Qt::TabFocusReason);
    needs({row("python", "missing"), row("qt", "missing"), row("ux", "missing")}, 3);
    check(bench.focus() == S("need_qt_page"), S("looking again takes the keys from no button: ") + bench.focus());
    bench.press(S("lookAgain"));
    check(bench.calls() == QStringList{S("lookAgain")}, S("Look again looks for all of it"));

    needs({row("python", "old", {{S("version"), S("3.8.10")}}), row("qt", "parts", {{S("version"), S("6.12.0")}, {S("lacks"), QStringList{S("Qt6CanvasPainter")}}}),
           row("ux", "old", {{S("version"), S("1.4.0")}})}, 3);
    check(bench.text(S("needText_python")) == S("Only 3.8 is here; it takes 3.10 or newer. You are asked before anything is installed, and 3.8 stays."), bench.text(S("needText_python")));
    check(bench.text(S("needText_qt")) == S("6.12.0 is here without Qt Canvas Painter. Add it in the Qt installer."), bench.text(S("needText_qt")));
    check(bench.text(S("needText_ux")) == S("Only 1.4.0 is here. Unpack the new archive beside it and start Install.bat in it, once. The programs you have build with the new one too."), bench.text(S("needText_ux")));
    bench.fields.setRows(Bench::drive());
    needs({row("python", "there", {{S("version"), S("3.13.1")}}), row("qt", "there", {{S("version"), S("6.12.0")}, {S("kit"), S("MinGW")}, {S("folder"), S("C:\\Qt")}}),
           row("ux", "old", {{S("version"), S("1.4.0")}, {S("chosen"), S("D:\\Old")}})}, 1);
    check(bench.text(S("needsTitle")) == S("This computer needs 1 more thing"), bench.text(S("needsTitle")));
    check(bench.text(S("needText_python")) == S("3.13") && bench.text(S("needText_qt")) == S("6.12.0 for MinGW, in C:\\Qt"), bench.text(S("needText_qt")));
    check(bench.text(S("needText_ux")).endsWith(S("Nothing fit is in D:\\Old.")), bench.text(S("needText_ux")));
    check(bench.text(S("programLibraries")) == S("too old, see above"), bench.text(S("programLibraries")));
    bench.picture(S("missing-libraries-880"));
    needs(was.toList().isEmpty() ? was.value<QJSValue>().toVariant().toList() : was.toList(), 0);
    check(bench.text(S("programLibraries")) == S("Telemetry UX 1.8.0 and Qt 6.12.0, on this computer"), bench.text(S("programLibraries")));
    bench.set(bench.needs, "creator", QString());
    check(bench.enabled(S("createButton")) && !bench.enabled(S("createAndOpenButton")), S("without Qt Creator only opening it is grey"));
    bench.set(bench.needs, "creator", S("C:\\Qt\\Tools\\QtCreator\\bin\\qtcreator.exe"));
}

void creating(Bench& bench)
{
    auto* maker = bench.maker;
    const auto finish = [&](const char* state, const QVariantMap& facts) {
        maker->setProperty("busy", false);
        maker->setProperty("facts", facts);
        maker->setProperty("state", S(state));
        QMetaObject::invokeMethod(maker, "changed");
        bench.calm(60);
    };
    const auto start = [&](const char* button) {
        bench.calls();
        bench.press(S(button));
        check(bench.calls() == QStringList{S("create")}, S(button) + S(" makes it once"));
        bench.set(maker, "busy", true);
    };
    // On the way: the line in the place of the buttons, and Esc does nothing.
    start("createButton");
    check(!bench.shows(S("createButton")) && bench.text(S("creatingText")) == S("Creating MotorDrive…"), S("while it is made its words stand in the place of the buttons"));
    check(!bench.item(S("creatingLine"))->property("shown").toBool(), S("the line waits 0.4 s"));
    check(await([&] { return bench.item(S("creatingLine"))->property("shown").toBool(); }, 1000), S("then it is there"));
    bench.picture(S("state-creating"));
    bench.key(Qt::Key_Escape);
    check(bench.window->isVisible(), S("Esc does nothing while files are made"));
    bench.window->close();
    bench.calm();
    check(bench.window->isVisible(), S("nor does the window's own Close"));
    // Not done: why, and what became of the folder.
    finish("disk-full", {{S("disk"), S("C:")}, {S("left"), QStringList()}, {S("name"), S("MotorDrive")}});
    check(bench.text(S("notCreated_title")) == S("MotorDrive was not created") && bench.text(S("notCreated_text")) == S("The disk C: is full. The unfinished folder MotorDrive was removed; nothing else was touched."),
          bench.text(S("notCreated_text")));
    check(bench.focus() == S("createButton"), S("the keys are at Create again: ") + bench.focus());
    bench.picture(S("state-failed"));
    maker->setProperty("facts", QVariantMap{{S("disk"), S("C:")}, {S("name"), S("MotorDrive")}});
    bench.calm();
    check(!bench.text(S("notCreated_text")).contains(S("removed")), S("what was not looked at is not said"));
    maker->setProperty("state", S("failed"));
    maker->setProperty("facts", QVariantMap{{S("reason"), S("Input/output error")}, {S("left"), QStringList{S("C:/Projects/MotorDrive")}}, {S("name"), S("MotorDrive")}});
    bench.calm();
    check(bench.text(S("notCreated_text")) == here("The system said: Input/output error. C:\\Projects\\MotorDrive could not be removed; nothing else was touched."), bench.text(S("notCreated_text")));
    maker->setProperty("state", QString());

    // Done.
    const QVariantMap facts{{S("name"), S("MotorDrive")}, {S("folder"), S("C:/Projects/MotorDrive")}, {S("files"), QStringList{S("1"), S("2"), S("3"), S("4"), S("5"), S("6"), S("7")}},
                            {S("command"), QStringList{S("C:\\Client\\create_project.py"), S("--name"), S("MotorDrive"), S("--description"), S("descriptor.bin")}}};
    start("createButton");
    finish("created", facts);
    check(bench.text(S("createdTitle")) == S("MotorDrive is created") && bench.text(S("createdText")) == here("In C:\\Projects\\MotorDrive: 7 files, all yours. This window changes none of them unless you press Update."),
          bench.text(S("createdText")));
    check(bench.text(S("createdStep1")) == S("Open it in Qt Creator, choose \"MotorDrive on this computer\", and press Run.") &&
          bench.text(S("createdStep2")) == S("Disconnect here: a device talks to one program at a time.") && bench.text(S("createdStep3")) == S("Press Connect in your program. COM6 is filled in."),
          S("the three steps after it"));
    check(bench.focus() == S("openButton"), S("the keys are at Open in Qt Creator: ") + bench.focus());
    bench.picture(S("created-880"));
    // The same by hand is about the program that was made, also when the device is let go: the line that made it, whole.
    const auto typed = [&](int step) {
        QString text;
        if (auto* at = bench.item(QStringLiteral("sheetStep%1").arg(step)))
            walk(at, [&](QQuickItem* each) { if (each->objectName() == S("codeText")) text = each->property("text").toString(); });
        return text.replace(QRegularExpression(S("\\n    +(?=\\S)")), S(" "));
    };
    const auto lineOf = [&](const char* tab) {
        bench.key(tab == QByteArray("mine") ? Qt::Key_PageDown : Qt::Key_PageUp, Qt::ControlModifier);
        bench.press(S("byHand"));
        bench.calm(150);
        const auto lines = QStringList{typed(0), typed(1), typed(2), typed(3)};
        bench.key(Qt::Key_Escape);
        bench.calm(200);
        return lines;
    };
    const auto planned = maker->property("command");
    maker->setProperty("command", QStringList());
    bench.set(bench.source, "linked", false);
    bench.set(bench.source, "state", S("none"));
    bench.set(bench.source, "link", QVariantMap());
    for (const auto* tab : {"new", "mine"}) {
        const auto lines = lineOf(tab);
        check(lines[1].contains(S("fetch --link serial --device COM6 --baud 115200")) && lines[2] == S("python C:\\Client\\create_project.py --name MotorDrive --description descriptor.bin") && lines[3].startsWith(S("cd MotorDrive")),
              S(tab) + S(", after Create, by hand: ") + lines.join(S(" | ")));
    }
    bench.key(Qt::Key_PageUp, Qt::ControlModifier);
    maker->setProperty("command", planned);
    bench.set(bench.source, "linked", true);
    bench.set(bench.source, "state", S("device"));
    bench.set(bench.source, "link", QVariantMap{{S("method"), S("serial")}, {S("port"), S("COM6")}, {S("baud"), 115200}});
    bench.openButtonFocus();
    // Qt Creator would cover the window: asked first, and nothing disconnects by itself.
    bench.calls();
    bench.press(S("openButton"));
    check(bench.calls().isEmpty() && bench.text(S("openingText")) == S("Disconnect here before Qt Creator opens? The device talks to one program at a time."), bench.text(S("openingText")));
    check(bench.focus() == S("disconnectAndOpen"), S("Disconnect and open has the keys: ") + bench.focus());
    bench.key(Qt::Key_Escape);
    check(bench.window->isVisible() && !bench.shows(S("openingText")) && bench.calls().isEmpty(), S("Esc puts the question away, nothing more"));
    bench.press(S("openButton"));
    bench.press(S("onlyOpen"));
    check(bench.calls() == QStringList{S("openInCreator C:/Projects/MotorDrive")}, S("Only open does not disconnect"));
    bench.press(S("createdDisconnect"));
    check(bench.calls() == QStringList{S("disconnect")} && !bench.shows(S("createdDisconnect")) && bench.shows(S("createdDisconnected")), S("Disconnect does, and says so"));
    check(bench.focus() == S("openButton"), S("the keys are not lost with that button: ") + bench.focus());
    check(bench.text(S("createdStep3")).contains(S("COM6")), S("where the device was stays there after it"));
    bench.press(S("openButton"));
    check(bench.calls() == QStringList{S("openInCreator C:/Projects/MotorDrive")}, S("not connected, nothing is asked"));
    bench.press(S("showButton"));
    check(bench.calls() == QStringList{S("showFolder C:/Projects/MotorDrive")}, S("Show in folder"));
    QMetaObject::invokeMethod(bench.needs, "opened", Q_ARG(QString, S("creator")), Q_ARG(QString, S("C:/Projects/MotorDrive")), Q_ARG(bool, false));
    bench.calm();
    check(bench.text(S("notOpened_text")) == here("Qt Creator did not open. Open C:\\Projects\\MotorDrive\\CMakeLists.txt in it yourself."), bench.text(S("notOpened_text")));
    bench.press(S("anotherButton"));
    check(bench.calls().contains(S("again")) && bench.focus() == S("programName"), S("Make another begins at the name: ") + bench.focus());

    // Create and open: the same, and the question comes by itself.
    bench.set(bench.source, "linked", true);
    start("createAndOpenButton");
    finish("created", facts);
    check(bench.text(S("openingText")).startsWith(S("MotorDrive is created. Disconnect here before Qt Creator opens?")), bench.text(S("openingText")));
    check(bench.focus() == S("disconnectAndOpen") && bench.window->activeFocusItem()->property("visualFocus").toBool(), S("its first answer has the keys, and shows it: ") + bench.focus());
    bench.picture(S("state-before-creator"));
    bench.calls();
    bench.press(S("disconnectAndOpen"));
    check(bench.calls() == QStringList{S("disconnect"), S("openInCreator C:/Projects/MotorDrive")}, S("Disconnect and open does both, in this order"));
    bench.press(S("anotherButton"));
    bench.set(bench.source, "linked", true);

    // Made for the emulated device: nothing to let go, and it says that no other program reaches it.
    const auto link = bench.source->property("link");
    bench.set(bench.source, "link", QVariantMap{{S("method"), S("emulated")}});
    bench.set(bench.source, "place", QString());
    start("createButton");
    finish("created", facts);
    check(bench.text(S("createdStep2")).startsWith(S("The emulated device is a part of this client: your program does not reach it.")) && !bench.shows(S("createdDisconnect")) &&
              bench.text(S("createdStep3")) == S("Press Connect in your program."), bench.text(S("createdStep2")));
    bench.calls();
    bench.press(S("openButton"));
    check(bench.calls() == QStringList{S("openInCreator C:/Projects/MotorDrive")}, S("and Qt Creator opens without a question"));
    bench.press(S("anotherButton"));
    bench.set(bench.source, "link", link);
    bench.set(bench.source, "place", S("COM6"));

    // Enter before the script has answered: done once it has, and once.
    bench.set(maker, "planning", true);
    bench.set(maker, "canCreate", false);
    bench.item(S("programName"))->forceActiveFocus(Qt::TabFocusReason);
    bench.calls();
    bench.key(Qt::Key_Return);
    check(bench.calls().isEmpty(), S("Enter waits for the script's answer"));
    maker->setProperty("canCreate", true);
    maker->setProperty("planning", false);
    QMetaObject::invokeMethod(maker, "changed");
    QMetaObject::invokeMethod(maker, "changed");
    bench.calm();
    check(bench.calls() == QStringList{S("create")}, S("and creates once it is there"));
    // Closed before the answer came, it is not asked for any more.
    bench.set(maker, "planning", true);
    bench.set(maker, "canCreate", false);
    bench.key(Qt::Key_Return);
    bench.key(Qt::Key_Escape);
    check(!bench.window->isVisible(), S("Esc closes it while the script is asked"));
    bench.open("new");
    bench.calls();
    maker->setProperty("canCreate", true);
    maker->setProperty("planning", false);
    QMetaObject::invokeMethod(maker, "changed");
    bench.calm();
    check(bench.calls().isEmpty(), S("closed before the answer came, nothing is created when it is opened again"));
    // The device has gone, a file is chosen, another one: what was asked for is not made for that.
    const struct { const char* name; QVariant now; const char* words; } others[] = {
        {"state", S("none"), "the device has gone"}, {"reading", true, "a file is chosen"}, {"file", S("D:\\Pump\\descriptor.bin"), "it is another file"}};
    for (const auto& other : others) {
        const auto before = bench.source->property(other.name);
        bench.set(maker, "planning", true);
        bench.set(maker, "canCreate", false);
        bench.item(S("programName"))->forceActiveFocus(Qt::TabFocusReason);
        bench.key(Qt::Key_Return);
        bench.calls();
        bench.set(bench.source, other.name, other.now);
        maker->setProperty("canCreate", true);
        maker->setProperty("planning", false);
        QMetaObject::invokeMethod(maker, "changed");
        bench.calm();
        check(bench.calls().isEmpty(), S("Create was pressed before that, and nothing is created: ") + S(other.words));
        bench.set(bench.source, other.name, before);
    }
    // One that is still held down from the menu.
    QKeyEvent held(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, S("\r"), true);
    QCoreApplication::sendEvent(bench.window, &held);
    bench.calm();
    check(bench.calls().isEmpty(), S("an Enter that is held down creates nothing"));
}

QVariantList changesOf()
{
    namespace qt = telemetry::integration::qt;
    using What = qt::DescriptionChange::What;
    qt::DescriptionChanges found;
    const auto add = [&](What what, const char* path, const char* was, const char* is) { found.rows.append(qt::DescriptionChange{what, S(path), S(was), S(is)}); };
    add(What::Added, "motor/Enabled", "", "bool");
    add(What::Unit, "motor/Temperature", "K", "°C");
    add(What::Range, "motor/Target", "0 to 2500", "0 to 3000");
    add(What::Gone, "motor/Current", "f32, A", "");
    return telemetry::ux::descriptionRows(found);
}
QVariantList allChanges()
{
    namespace qt = telemetry::integration::qt;
    using What = qt::DescriptionChange::What;
    qt::DescriptionChanges found;
    const auto add = [&](What what, const char* path, const char* was, const char* is) { found.rows.append(qt::DescriptionChange{what, S(path), S(was), S(is)}); };
    add(What::Added, "motor/Enabled", "", "bool");
    add(What::Order, "motor/Gains", "Kp, Ki, Kd", "Kp, Kd, Ki");
    add(What::Step, "motor/Ramp", "10", "5");
    add(What::Default, "motor/Ramp", "200", "250");
    add(What::Range, "motor/Target", "0 to 2500", "0 to 3000");
    add(What::Unit, "motor/Temperature", "K", "°C");
    add(What::Access, "motor/Limits", "read, write", "only read");
    add(What::Type, "motor/Level", "u8", "i32");
    add(What::Gone, "motor/Current", "f32, A", "");
    return telemetry::ux::descriptionRows(found);
}

QList<QVariantMap> fivePrograms()
{
    const auto program = [](const char* name, const char* folder, const char* state, QVariantMap more = {}) {
        more.insert({{S("name"), S(name)}, {S("folder"), S(folder)}, {S("state"), S(state)}, {S("cmakeTarget"), S(name).toLower()}});
        return more;
    };
    return {program("MotorService", "C:\\Projects\\MotorService", "changed", {{S("firmware"), S("1.3.0")}, {S("device"), S("Motor drive")}, {S("only"), true}, {S("changes"), changesOf()}, {S("changeCount"), 4}}),
            program("MotorBench", "C:\\Projects\\MotorBench", "agrees", {{S("firmware"), S("1.4.0")}, {S("device"), S("Motor drive")}, {S("only"), true}}),
            program("MotorRemote", "C:\\Projects\\MotorRemote", "any"),
            program("PumpStand", "C:\\Projects\\PumpStand", "other", {{S("firmware"), S("2.1")}, {S("device"), S("Pump 3")}, {S("only"), true}, {S("common"), 2}, {S("total"), 40}, {S("canChange"), false}}),
            program("MotorOld", "E:\\Bench\\MotorOld", "gone")};
}

void yourPrograms(Bench& bench)
{
    auto& programs = bench.programs;
    // The words of each row's line, and of the first line of one that is open.
    const auto line = [&](int row) {
        QString text;
        if (auto* head = bench.item(S("program_") + programs.get(row).value(S("name")).toString()))
            walk(head, [&](QQuickItem* at) { if (at->objectName() == S("programLine")) text = at->property("text").toString(); });
        return text;
    };
    const auto only = [&](QVariantMap row) {
        row.insert(S("name"), S("MotorBench"));
        row.insert(S("folder"), S("C:\\Projects\\MotorBench"));
        programs.setRows({row});
        bench.calm();
        bench.item(S("program_MotorBench"))->forceActiveFocus(Qt::TabFocusReason);
        bench.key(Qt::Key_Right);
        bench.calm();
    };
    bench.key(Qt::Key_PageDown, Qt::ControlModifier);
    check(bench.text(S("listEmpty_title")) == S("No programs yet") && bench.text(S("listEmpty_text")) == S("Make one under New program. One made by hand, or taken from git, is as good: add its folder."), S("an empty list says what to do"));
    bench.picture(S("mine-empty"));
    programs.setRows(fivePrograms());
    bench.key(Qt::Key_PageUp, Qt::ControlModifier);
    bench.key(Qt::Key_PageDown, Qt::ControlModifier);
    check(bench.text(S("mineTab")) == S("Your programs 5"), bench.text(S("mineTab")));
    check(bench.focus() == S("program_MotorService"), S("the keys are on the first with changes: ") + bench.focus());
    check(line(0) == S("4 changes since firmware 1.3.0"), line(0));
    check(line(1) == S("Agrees with firmware 1.4.0"), line(1));
    check(line(2) == S("For any firmware: nothing to update"), line(2));
    check(line(3) == S("For another device: Pump 3"), line(3));
    check(line(4) == S("The folder is not there"), line(4));
    // The changes stand open by themselves, Update under them with what it does.
    check(bench.shows(S("programChanges")) && bench.text(S("programUpdating")) == S("Replaces device\\descriptor.bin and no other file; you can undo it. The program refuses firmware 1.4.0 now; updated and built again, it refuses 1.3.0."), bench.text(S("programUpdating")));
    check(bench.text(S("programWorksWith")) == S("only firmware 1.3.0"), bench.text(S("programWorksWith")));
    bench.picture(S("mine-880"));
    bench.size(520, 760);
    bench.picture(S("mine-520"));
    bench.size(1200, 660);
    bench.picture(S("mine-1200"));
    bench.size(880, 660);

    // One stop of Tab, and the keys within.
    bench.key(Qt::Key_Down);
    check(bench.focus() == S("program_MotorBench"), S("Down is the next: ") + bench.focus());
    bench.key(Qt::Key_Right);
    check(bench.text(S("programLead")).isEmpty() && bench.item(S("program_MotorBench")) && bench.focus() == S("program_MotorBench"), S("Right opens it and keeps the keys"));
    bench.key(Qt::Key_Left);
    bench.key(Qt::Key_End);
    check(bench.focus() == S("program_MotorOld"), bench.focus());
    bench.key(Qt::Key_Return);
    check(bench.text(S("programLead")) == S("Close MotorService if it runs.") || bench.shows(S("programFind")), S("Enter opens it: a folder that is gone offers to find it"));
    bench.calls();
    bench.key(Qt::Key_Delete);
    check(bench.calls() == QStringList{S("remove 4")} && bench.focus() == S("program_PumpStand"), S("Delete takes it off the list, and the keys go to the one before: ") + bench.focus());
    bench.key(Qt::Key_Home);
    bench.key(Qt::Key_Tab);
    check(bench.focus() == S("programUpdate"), S("Tab goes into the open one: ") + bench.focus());
    bench.key(Qt::Key_Return);
    check(bench.calls() == QStringList{S("update 0")} && bench.focus() == S("program_MotorService"), S("Enter on Update is Update: ") + bench.focus());

    // Each state with its words, opened.
    using V = QVariantMap;
    const auto state = S("state"), said = S("said");
    const auto lead = [&] { return bench.text(S("programLead")); };
    only(V{{state, S("changed")}, {S("changes"), changesOf()}, {S("changeCount"), 4}, {S("only"), true}});
    check(line(0) == S("4 changes in firmware 1.4.0") && bench.text(S("programUpdating")).endsWith(S("it refuses the one it was made for.")), S("one made by hand: ") + line(0));
    bench.set(bench.source, "firmware", QString());
    check(line(0) == S("4 changes in this device"), line(0));
    bench.set(bench.source, "firmware", S("1.4.0"));
    programs.change(0, {{S("changeCount"), 1}});
    bench.calm();
    check(line(0) == S("1 change in firmware 1.4.0"), line(0));
    only(V{{state, S("agrees")}, {said, S("updated")}, {S("firmware"), S("1.4.0")}, {S("only"), true}, {S("undoes"), S("update")}});
    check(line(0) == S("Updated to firmware 1.4.0") && lead() == S("Close MotorBench if it runs. Build it in the same folder as before: only there the build shows each place to look at, with file and line.") &&
              bench.text(S("programUndo")) == S("Undo the update"), line(0) + lead());
    bench.picture(S("mine-updated"));
    bench.calls();
    bench.press(S("programUndo"));
    check(bench.calls() == QStringList{S("undo 0")}, S("Undo the update asks for it"));
    programs.change(0, {{S("undoBlocked"), true}, {said, QString()}});
    bench.calm();
    check(!bench.enabled(S("programUndo")) && bench.text(S("programUndoBlocked")) == S("Undo is not possible: somebody else has changed device\\descriptor.bin since."), bench.text(S("programUndoBlocked")));
    only(V{{state, S("any")}});
    check(lead() == S("Its own window says which values a device does not have. Show the unit beside each number: a changed unit is seen only there."), lead());
    check(bench.text(S("programWorksWith")) == S("any firmware") && !bench.shows(S("programUpdate")), S("for any firmware there is nothing to update"));
    only(V{{state, S("other")}, {S("device"), S("Pump 3")}, {S("firmware"), S("2.1")}, {S("only"), true}, {S("common"), 2}, {S("total"), 40}});
    check(lead() == S("Only 2 of its 40 names are in Motor drive. Connect Pump 3 to compare.") && !bench.shows(S("programUpdate")), lead());
    only(V{{state, S("not-connected")}, {S("device"), S("Motor drive")}, {S("firmware"), S("1.3.0")}, {S("only"), true}});
    check(line(0) == S("For firmware 1.3.0 of Motor drive") && lead() == S("Connect the device to compare, or open the file descriptor.bin you saved from it."), line(0));
    only(V{{state, S("gone")}});
    check(lead() == S("It was moved or renamed, or it is on a drive that is not connected.") && bench.text(S("programFind")) == S("Find it…") && !bench.shows(S("programOpen")), lead());
    only(V{{state, S("no-telemetry")}});
    check(line(0) == S("Nothing of a device in it yet") && bench.shows(S("programInto")), line(0));
    only(V{{state, S("unreadable")}, {S("only"), true}});
    check(line(0) == S("device\\descriptor.bin is not a description") && bench.shows(S("programUpdate")), line(0));
    bench.set(bench.source, "state", S("none"));
    check(!bench.shows(S("programUpdate")) && lead() == S("Connect the device it is for: Update then puts the right one there."), lead());
    bench.set(bench.source, "state", S("device"));
    only(V{{state, S("not-a-program")}});
    check(line(0) == S("No Qt program any more") && !bench.shows(S("programOpen")), line(0));
    only(V{{state, S("checking")}, {S("slow"), true}});
    check(line(0) == S("Its drive does not answer yet…"), line(0));

    // Which firmware: a line, a question that writes nothing, and Undo beside what was done.
    only(V{{state, S("agrees")}, {S("firmware"), S("1.4.0")}, {S("only"), true}});
    bench.calls();
    bench.press(S("programChange"));
    check(bench.calls().isEmpty() && bench.focus() == S("programLeaveIt"), S("Change… asks, and the keys are on the safe answer: ") + bench.focus());
    check(bench.text(S("programChanging")) == S("Nothing has changed yet. This deletes device\\descriptor.bin and no other file, and it can be undone. C++ written for only this firmware stops building."), bench.text(S("programChanging")));
    bench.picture(S("mine-change-any"));
    bench.key(Qt::Key_Return);
    check(bench.calls().isEmpty() && !bench.shows(S("programAsking")) && bench.focus() == S("programChange"), S("Leave it leaves it: ") + bench.focus());
    bench.press(S("programChange"));
    bench.press(S("programChangeIt"));
    check(bench.calls() == QStringList{S("changeFirmware 0 any")}, S("Change it does it once"));
    only(V{{state, S("any")}, {said, S("works-with-any")}, {S("undoes"), S("any")}});
    check(bench.text(S("programDoneText")) == S("Works with any firmware now. Build it again.") && bench.text(S("programUndoHere")) == S("Undo") && !bench.shows(S("programUndo")), bench.text(S("programDoneText")));
    bench.picture(S("mine-changed"));
    only(V{{state, S("any")}});
    bench.press(S("programChange"));
    check(bench.text(S("programChanging")) == S("Nothing has changed yet. This puts device\\descriptor.bin into the program and changes no other file, and it can be undone. Then build it again."), bench.text(S("programChanging")));
    bench.picture(S("mine-change-only"));
    bench.calls();
    bench.press(S("programChangeIt"));
    check(bench.calls() == QStringList{S("changeFirmware 0 only")}, S("to only one firmware"));

    // From git, by hand, and a change that could not be done.
    only(V{{state, S("agrees")}, {S("only"), true}, {S("needsPresets"), true}});
    check(bench.text(S("programPresets_title")) == S("It does not know where Qt and the libraries are here") &&
              bench.text(S("programPresets_text")) == S("Create it writes CMakeUserPresets.json with the folders of this computer. Git leaves that file out, and no other file is touched."), S("one from git"));
    bench.picture(S("mine-from-git"));
    bench.calls();
    bench.press(S("programPresets_presets"));
    check(bench.calls() == QStringList{S("createPresets 0")}, S("Create it asks for the file"));
    only(V{{state, S("agrees")}, {S("only"), true}, {said, S("presets-created")}});
    check(bench.text(S("programDoneText")) == S("CMakeUserPresets.json is created. Open the program in Qt Creator."), bench.text(S("programDoneText")));
    only(V{{state, S("agrees")}, {S("only"), true}, {S("needsLine"), true}, {S("cmakeTarget"), S("motorbench")}});
    check(bench.text(S("programNeedsLine_text")) == S("Add telemetry_device_types(motorbench). Until then the file alone does nothing."), bench.text(S("programNeedsLine_text")));
    only(V{{state, S("changed")}, {S("changes"), changesOf()}, {S("changeCount"), 4}, {S("only"), true}, {S("failed"), V{{S("what"), S("update")}, {state, S("read-only")}}}});
    check(bench.text(S("programFailed_title")) == S("device\\descriptor.bin could not be replaced") && bench.text(S("programFailed_text")) == S("It is read-only. Clear that in its Properties, then try again. Nothing was changed."), bench.text(S("programFailed_text")));
    bench.picture(S("mine-update-failed"));
    bench.calls();
    bench.press(S("programFailed_again"));
    check(bench.calls() == QStringList{S("update 0")}, S("Try again updates again"));
    check(!bench.shows(S("programUpdate")), S("and Update stands not beside it"));
    only(V{{state, S("changed")}, {S("changes"), changesOf()}, {S("changeCount"), 4}, {S("only"), true}, {S("failed"), V{{S("what"), S("update")}, {state, S("other-device")}, {S("device"), S("Pump 3")}}}});
    check(bench.text(S("programFailed_text")) == S("This program is for another device than Pump 3. Nothing was changed."), bench.text(S("programFailed_text")));
    only(V{{state, S("changed")}, {S("changes"), changesOf()}, {S("changeCount"), 4}, {S("only"), true}, {S("failed"), V{{S("what"), S("update")}, {state, S("other-device")}}}});
    check(bench.text(S("programFailed_text")) == S("This program is for another device. Nothing was changed."), bench.text(S("programFailed_text")));

    // What was said last hides nothing that can be done next.
    for (const auto* what : {"presets", "undo", "change"}) {
        only(V{{state, S("changed")}, {S("changes"), changesOf()}, {S("changeCount"), 4}, {S("only"), true}, {S("canChange"), true}, {S("needsPresets"), true}, {S("undoes"), S("update")},
               {S("failed"), V{{S("what"), S(what)}, {state, S("changed-since")}}}});
        check(bench.shows(S("programFailed_title")) && bench.shows(S("programUpdate")) && bench.shows(S("programChange")), S("it can be updated though this could not be done: ") + S(what));
    }
    bench.picture(S("mine-change-failed"));
    // Which way it was, also where the row is of what somebody else has made of it since.
    only(V{{state, S("other")}, {S("only"), true}, {S("failed"), V{{S("what"), S("change")}, {S("only"), true}, {state, S("changed-since")}}}});
    check(bench.text(S("programFailed_title")) == S("device\\descriptor.bin could not be put there"), bench.text(S("programFailed_title")));
    for (const auto* what : {"undone", "presets-created"}) {
        only(V{{state, S("agrees")}, {S("only"), true}, {S("canChange"), true}, {said, S(what)}});
        check(bench.shows(S("programDoneText")) && bench.shows(S("programChange")), S("its firmware can be changed after ") + S(what));
    }
    bench.picture(S("mine-presets-created"));
    for (const auto* what : {"works-with-any", "works-with-only"}) {
        only(V{{state, S("agrees")}, {S("only"), true}, {S("canChange"), true}, {said, S(what)}});
        check(bench.shows(S("programDoneText")) && !bench.shows(S("programWorks")), S("the line says what was just changed: ") + S(what));
    }

    // Every kind of change: the order, the three weights; many scroll and Update stays in sight.
    only(V{{state, S("changed")}, {S("firmware"), S("1.3.0")}, {S("changes"), allChanges()}, {S("changeCount"), 9}, {S("only"), true}});
    QStringList paths, advice;
    QList<QColor> colours;
    walk(bench.item(S("programChanges")), [&](QQuickItem* at) {
        if (at->objectName() == S("changesPath"))
            paths << at->property("path").toString();
        if (at->objectName() == S("changesAdvice"))
            colours << at->property("color").value<QColor>();
    });
    check(paths == QStringList{S("motor/Current"), S("motor/Level"), S("motor/Limits"), S("motor/Gains"), S("motor/Target"), S("motor/Temperature"), S("motor/Enabled"), S("motor/Ramp"), S("motor/Ramp")}, paths.join(QLatin1Char(' ')));
    check(colours.size() == 9 && colours[0] == colours[5] && colours[5] != colours[6] && colours[6] == colours[8], S("the first six in the warning colour, the rest not"));
    bench.picture(S("mine-kinds-880"));
    QVariantList many;
    for (int at = 0; at < 40; ++at)
        many << allChanges().at(at % 9);
    programs.change(0, {{S("changes"), many}, {S("changeCount"), 40}});
    bench.calm(60);
    const auto* update = bench.item(S("programUpdate"));
    check(update && update->mapToScene(QPointF(0, update->height())).y() < bench.item(S("addProgram"))->mapToScene(QPointF()).y(), S("under 40 changes Update stays in sight"));

    // Added: a folder that is none, one that is there already.
    programs.setAnswer({{state, S("not-a-program")}, {S("folder"), S("C:\\Projects\\Notes")}});
    bench.calm();
    check(bench.text(S("listProblem_title")) == S("C:\\Projects\\Notes is no Qt program") && bench.text(S("listProblem_text")) == S("It has no CMakeLists.txt. Nothing was added.") && bench.shows(S("listProblem_add-other")), bench.text(S("listProblem_title")));
    bench.picture(S("mine-no-program"));
    programs.setAnswer({{state, S("gone")}, {S("folder"), S("C:\\Away")}});
    bench.calm();
    check(bench.text(S("listProblem_title")) == S("C:\\Away is not there"), bench.text(S("listProblem_title")));
    programs.setRows(fivePrograms());
    programs.setAnswer({{state, S("there-already")}, {S("folder"), S("C:\\Projects\\MotorRemote")}, {S("row"), 2}});
    bench.calm(60);
    check(!bench.shows(S("listProblem_title")) && bench.focus() == S("program_MotorRemote"), S("one that is there already is shown: ") + bench.focus());
    programs.setAnswer({});
    bench.key(Qt::Key_PageUp, Qt::ControlModifier);
}

void sheets(Bench& bench)
{
    const auto lines = [&](int step) {
        QString text;
        if (auto* at = bench.item(QStringLiteral("sheetStep%1").arg(step)))
            walk(at, [&](QQuickItem* each) { if (each->objectName() == S("codeText")) text = each->property("text").toString(); });
        // As they are typed: without the breaks of the screen.
        return text.replace(QRegularExpression(S("\\n    +(?=\\S)")), S(" "));
    };
    bench.press(S("byHand"));
    check(await([&] { return bench.shows(S("sheetStep0")); }), S("The same by hand opens its sheet"));
    bench.calm(100);
#ifdef Q_OS_WIN
    check(lines(0) == S("cd /d C:\\Projects\nset PATH=C:\\Qt\\6.12.0\\mingw_64\\bin;C:\\Qt\\Tools\\mingw1510_64\\bin;%PATH%\nset PATH=C:\\Qt\\Tools\\CMake_64\\bin;C:\\Qt\\Tools\\Ninja;%PATH%"), lines(0));
    check(lines(1) == S("python C:\\Client\\own-program\\tools\\telemetry_codegen fetch --link serial --device COM6 --baud 115200 --identity --output descriptor.bin"), lines(1));
    check(lines(3) == S("cd MotorDrive\ncmake --preset here\ncmake --build --preset here\nbuild\\motordrive"), lines(3));
#endif
    check(lines(2).startsWith(S("python C:\\Client\\own-program\\tools\\create_project.py --target qt-device --name MotorDrive")) && lines(2).endsWith(S("--allow-writing")), lines(2));
    bench.picture(S("sheet-by-hand"));
    auto* copy = [&] {
        QQuickItem* found = nullptr;
        walk(bench.item(S("sheetStep3")), [&](QQuickItem* at) { if (at->objectName() == S("codeCopy")) found = at; });
        return found;
    }();
    check(copy != nullptr, S("each step has Copy"));
    if (copy) {
        QMetaObject::invokeMethod(copy, "clicked");
        check(QGuiApplication::clipboard()->text().startsWith(S("cd MotorDrive\ncmake --preset here")), QGuiApplication::clipboard()->text());
    }
    bench.calls();
    bench.key(Qt::Key_Escape);
    bench.calm(200);
    check(!bench.shows(S("sheetStep0")) && bench.window->isVisible(), S("Esc closes the sheet and not the window"));
    // Without an answer of the script there is no line to type, and that is said.
    const auto command = bench.maker->property("command");
    const auto python = bench.needs->property("python");
    bench.set(bench.maker, "command", QStringList());
    bench.set(bench.needs, "python", QString());
    bench.press(S("byHand"));
    bench.calm(150);
    QString words;
    walk(bench.item(S("sheetStep2")), [&](QQuickItem* at) { words += at->property("text").toString(); });
    check(lines(2).isEmpty() && words.contains(S("Its command stands here once Python is there")), S("without Python no line is shown: ") + words);
    bench.picture(S("sheet-without-python"));
    bench.key(Qt::Key_Escape);
    bench.calm(200);
    bench.set(bench.maker, "command", command);
    bench.set(bench.needs, "python", python);
    bench.press(S("intoExisting"));
    bench.calm(150);
    check(lines(0).contains(S("find_package(TelemetryUX 1.8 CONFIG REQUIRED COMPONENTS qml_serial)")) && lines(2).contains(S("portName: \"COM6\"; baudRate: 115200")) && lines(2).contains(S("path: \"motor/Speed\"")), lines(2));
    bench.picture(S("sheet-into-quick"));
    bench.press(S("sheetWay1"));
    bench.calm(60);
    check(lines(0).contains(S("Telemetry::qt_serial_transport")) && lines(3).contains(S("serial->setTarget(\"COM6\", 115200);")) && !lines(3).contains(S("setCentralWidget")), lines(3));
    bench.picture(S("sheet-into-widgets"));
    bench.key(Qt::Key_Escape);
    bench.calm(200);
    QMetaObject::invokeMethod(bench.window, "showSheet", Q_ARG(QVariant, S("give")), Q_ARG(QVariant, S("C:\\Projects\\MotorDrive")), Q_ARG(QVariant, S("MotorDrive")), Q_ARG(QVariant, QVariant()));
    bench.calm(200);
#ifdef Q_OS_WIN
    check(lines(2).contains(S("windeployqt --skip-plugin-types qmltooling --qmldir . --qmlimport C:\\Telemetry\\ux\\lib\\qml build-release\\give\\motordrive.exe")), lines(2));
#endif
    bench.picture(S("sheet-give"));
    bench.key(Qt::Key_Escape);
    bench.calm(200);
}

void keys(Bench& bench)
{
    // The walk of Tab is the order of the page, from the name to the name again.
    bench.item(S("programName"))->forceActiveFocus(Qt::TabFocusReason);
    QStringList walkOf;
    for (int step = 0; step < 40; ++step) {
        auto* at = bench.window->activeFocusItem();
        if (!check(at && at->isVisible() && at->isEnabled(), S("Tab comes to something on show after ") + walkOf.value(walkOf.size() - 1)))
            break;
        const QQmlExpression name(qmlContext(at), at, S("Accessible.name || text || placeholderText || ''"));
        check(!const_cast<QQmlExpression&>(name).evaluate().toString().isEmpty(), at->objectName() + S(" is heard by its words"));
        walkOf << at->objectName();
        bench.key(Qt::Key_Tab);
        if (bench.focus() == S("programName"))
            break;
    }
    const QStringList expected{S("programName"), S("programFolder"), S("programBrowse"), S("programNetwork"), S("programSerial"), S("anyFirmware_button"), S("onlyFirmware_button"), S("intoExisting"),
                               S("takeWatchlist"), S("fieldPlot"), S("fieldPlot"), S("fieldPlot"), S("addButton"), S("allowWriting"), S("programExamples"), S("byHand"), S("createButton"), S("createAndOpenButton"),
                               S("sourceButton"), S("newTab"), S("mineTab")};
    auto sorted = walkOf;
    check(walkOf == expected, S("the walk of Tab: ") + walkOf.join(QLatin1Char(' ')));
    // Heard: a row of the table with what it becomes.
    auto* row = bench.item(S("field_motor/Target"));
    QQmlExpression heard(qmlContext(row), row, S("Accessible.name"));
    check(heard.evaluate().toString() == S("motor/Target, slider from 0 to 3000 rpm"), heard.evaluate().toString());
    bench.key(Qt::Key_Tab, Qt::ControlModifier);
    check(bench.item(S("programTabs"))->property("currentIndex").toInt() == 1, S("Ctrl+Tab is the other tab"));
    bench.key(Qt::Key_Tab, Qt::ControlModifier);
    check(bench.item(S("programTabs"))->property("currentIndex").toInt() == 0, S("and back"));
    // Esc closes; what was typed is there again.
    bench.item(S("programName"))->forceActiveFocus(Qt::TabFocusReason);
    QMetaObject::invokeMethod(bench.item(S("programName")), "selectAll");
    for (const char letter : {'P', 'u', 'm', 'p'})
        QTest::keyClick(bench.window, letter);
    check(bench.maker->property("name").toString() == S("Pump"), S("typing gives it the name: ") + bench.maker->property("name").toString());
    bench.key(Qt::Key_Escape);
    check(!bench.window->isVisible() && !bench.maker->property("active").toBool() && !bench.programs.active(), S("Esc closes the window, and nothing is asked any more"));
    bench.open("new");
    check(bench.text(S("programName")) == S("Pump") && bench.focus() == S("programName"), S("what was typed stays: ") + bench.text(S("programName")));
    // One that comes from the device while the keys are there is selected as the first was.
    bench.maker->setProperty("name", S("MotorDrive"));
    bench.maker->setProperty("proposed", S("PumpStand"));
    bench.maker->setProperty("name", S("PumpStand"));
    bench.calm();
    check(bench.window->activeFocusItem()->property("selectedText").toString() == S("PumpStand"), S("a name that comes later is selected too"));
    bench.maker->setProperty("proposed", S("MotorDrive"));
    bench.maker->setProperty("name", S("MotorDrive"));
}

// No word is cut and nothing stands outside: at each width, with the longest path and a larger font.
void everyWidth(Bench& bench)
{
    QObject* type = bench.engine.singletonInstance<QObject*>(S("Telemetry.UX"), S("Type"));
    const auto body = type->property("body").toReal();
    // Those that say the whole when they are pointed at, or on a line of their own.
    const QStringList mayCut{S("fieldSaid"), S("programLine")};
    const auto look = [&](const QString& where) {
        // The layouts settle as a frame is made.
        (void)bench.window->grabWindow();
        const auto right = bench.window->width();
        walk(bench.window->contentItem(), [&](QQuickItem* at) {
            const auto text = at->property("text").toString();
            if (text.isEmpty() || !at->property("truncated").isValid())
                return;
            const auto box = at->mapRectToScene(QRectF(0, 0, at->width(), at->height()));
            // A path is cut at its front, and stands whole where the program is opened.
            const bool path = at->property("elide").toInt() == Qt::ElideLeft;
            check(!at->property("truncated").toBool() || mayCut.contains(at->objectName()) || path, QStringLiteral("%1: \"%2\" is cut").arg(where, text));
            check(box.left() >= -0.5 && box.right() <= right + 0.5, QStringLiteral("%1: \"%2\" stands outside").arg(where, text));
            const auto written = at->property("contentWidth").toReal();
            check(written <= at->width() + 1.5, QStringLiteral("%1: \"%2\" is wider than its place").arg(where, text));
        });
    };
    const auto whole = bench.needs->property("rows");
    const auto longest = S("C:\\Projects\\A folder of a department with a long name\\Tests of the summer\\Drives and pumps");
    for (const auto step : {1.0, 1.125}) {
        type->setProperty("body", body * step);
        bench.calm();
        for (const int width : {520, 880, 1200}) {
            const auto name = QStringLiteral("%1 px, %2 pt").arg(width).arg(body * step, 0, 'f', 1);
            bench.size(width, 660);
            bench.key(Qt::Key_PageUp, Qt::ControlModifier);
            look(name + S(", new"));
            if (step == 1.0) {
                bench.size(width, width == 520 ? 900 : 660);
                bench.picture(QStringLiteral("new-%1").arg(width));
                bench.size(width, 660);
            }
            bench.maker->setProperty("folder", longest);
            bench.problem({{S("state"), S("folder-there")}, {S("about"), S("folder")}, {S("folder"), longest + S("\\MotorDrive")}, {S("count"), 14}, {S("program"), true}, {S("propose"), S("MotorDrive2")}});
            look(name + S(", the longest path"));
            bench.problem({});
            bench.maker->setProperty("folder", S("C:\\Projects"));
            bench.set(bench.needs, "missingCount", 1);
            bench.set(bench.maker, "canCreate", false);
            bench.set(bench.needs, "rows", QVariantList{QVariantMap{{S("key"), S("python")}, {S("state"), S("there")}, {S("version"), S("3.13.1")}},
                                                        QVariantMap{{S("key"), S("qt")}, {S("state"), S("missing")}}, QVariantMap{{S("key"), S("ux")}, {S("state"), S("old")}, {S("version"), S("1.4.0")}}});
            look(name + S(", missing"));
            if (step == 1.0 && width != 880)
                bench.picture(QStringLiteral("missing-%1").arg(width));
            bench.set(bench.needs, "missingCount", 0);
            bench.set(bench.needs, "rows", whole);
            bench.set(bench.maker, "canCreate", true);
            // A bar stands there only while there is something to scroll.
            const auto* page = bench.item(S("programPage"));
            check(bench.shows(S("pageBar")) == (page->property("contentHeight").toReal() > page->height()), name + S(": the bar at the side"));
            bench.key(Qt::Key_PageDown, Qt::ControlModifier);
            look(name + S(", the programs"));
        }
    }
    type->setProperty("body", body);
    bench.size(880, 660);
}
} // namespace

int main(int argc, char** argv)
{
#ifdef Q_OS_WIN
    // Offscreen Qt has no fonts of its own here: every letter would be a square, and every word too wide.
    if (!qEnvironmentVariableIsSet("QT_QPA_FONTDIR"))
        qputenv("QT_QPA_FONTDIR", qgetenv("SystemRoot") + "/Fonts");
#endif
    qInstallMessageHandler(messages);
    QGuiApplication application(argc, argv);
    QGuiApplication::setQuitOnLastWindowClosed(false);
    QCommandLineParser options;
    options.addOption({QStringLiteral("pictures"), QStringLiteral("Keep pictures of the states in this folder"), QStringLiteral("folder")});
    options.addOption({QStringLiteral("page"), QStringLiteral("The page the links lead to, of this telemetry-ux"), QStringLiteral("file"), QStringLiteral(OWN_PROGRAM_PAGE)});
    options.process(application);
    pictures = options.value(QStringLiteral("pictures"));
    if (!pictures.isEmpty())
        QDir().mkpath(pictures);
    telemetry_client::prepareApplication();
    everyStateHasWords(options.value(QStringLiteral("page")));
    {
        Bench bench;
        check(!bench.maker->property("active").toBool() && !bench.programs.active() && bench.calls().isEmpty(), S("nothing is asked before the window was opened"));
        bench.open("new");
        check(bench.window->isVisible() && bench.maker->property("active").toBool() && bench.programs.active(), S("opened, it asks"));
        check(bench.calls().contains(S("lookAgain")), S("and looks for what a program needs"));
        check(bench.focus() == S("programName") && bench.window->activeFocusItem()->property("selectedText").toString() == S("MotorDrive"), S("the keys are in Name, its text selected"));
        theDeviceAbove(bench);
        whatEachFieldBecomes(bench);
        manyFields(bench);
        whatStandsInTheWay(bench);
        whatTheComputerNeeds(bench);
        creating(bench);
        bench.maker->setProperty("busy", false);
        bench.maker->setProperty("state", QString());
        yourPrograms(bench);
        sheets(bench);
        keys(bench);
        everyWidth(bench);
    }
    check(warnings == 0, QStringLiteral("%1 warnings").arg(warnings));
    std::printf("own program window: %u passed, %u failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
