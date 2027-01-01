// Everything a person can do with the Log and with Problems, in the real window. MIT.
#include "LogAndProblems.hpp"
#include "App.hpp"
#include "DemoDevice.hpp"
#include "Device.hpp"
#include "connection/ConnectionMethod.hpp"
#include <Telemetry/TelemetryLog.hpp>
#include <Telemetry/UX/DeviceFileTransfers.hpp>
#include <Telemetry/UX/DeviceFilesModel.hpp>
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <Telemetry/UX/UndoHistory.hpp>
#include <Telemetry/UX/WatchlistModel.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <kddockwidgets/core/DockWidget.h>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QLocale>
#include <QtCore/QRegularExpression>
#include <QtCore/QThread>
#include <QtCore/QUrl>
#include <QtGui/QAccessible>
#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>
#include <QtGui/QStyleHints>
#include <QtGui/QWheelEvent>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <cwchar>
#ifdef Q_OS_WIN
#include <QtCore/qt_windows.h>
#endif
#include <algorithm>
#include <cstdio>
#include <functional>

namespace {
namespace ux = telemetry::ux;
using ux::LogModel;
using ux::Severity;

void settle(int ms = 60)
{
    QElapsedTimer time;
    time.start();
    while (time.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
}
// The desktop's own dialog lives in a thread of its own, which Qt waits for only half a second when the next one is
// opened: closed before it is there, or opened again before it is gone, it is cut off with a warning. No person is so
// quick. Elsewhere, and offscreen, the dialog is Qt's: there at once, and gone at once.
bool desktopDialogs()
{
#ifdef Q_OS_WIN
    return QGuiApplication::platformName() == QStringLiteral("windows");
#else
    return false;
#endif
}
bool desktopDialogUp()
{
#ifdef Q_OS_WIN
    bool up = false;
    EnumWindows([](HWND window, LPARAM found) -> BOOL {
        DWORD process = 0;
        wchar_t kind[16] = {};
        GetWindowThreadProcessId(window, &process);
        if (process != GetCurrentProcessId() || !IsWindowVisible(window) || !GetClassNameW(window, kind, 16) || std::wcscmp(kind, L"#32770") != 0)
            return TRUE;
        *reinterpret_cast<bool*>(found) = true;
        return FALSE;
    }, reinterpret_cast<LPARAM>(&up));
    return up;
#else
    return false;
#endif
}
bool await(const std::function<bool()>& done, int ms = 15000)
{
    QElapsedTimer time;
    time.start();
    while (!done() && time.elapsed() < ms)
        settle(5);
    return done();
}
void walk(QQuickItem* from, const QString& name, QList<QQuickItem*>& out)
{
    if (!from || !from->isVisible())
        return;
    if (from->objectName() == name)
        out << from;
    for (auto* child : from->childItems())
        walk(child, name, out);
}
// Shown, in any of the program's windows; the highest first.
QList<QQuickItem*> all(const char* name)
{
    QList<QQuickItem*> out;
    for (auto* window : QGuiApplication::allWindows())
        if (auto* quick = qobject_cast<QQuickWindow*>(window); quick && quick->isVisible())
            walk(quick->contentItem(), QString::fromLatin1(name), out);
    std::sort(out.begin(), out.end(), [](QQuickItem* one, QQuickItem* other) {
        return one->mapToScene(QPointF{}).y() < other->mapToScene(QPointF{}).y();
    });
    return out;
}
QQuickItem* one(const char* name)
{
    return all(name).value(0);
}
QQuickItem* in(QQuickItem* parent, const char* name)
{
    QList<QQuickItem*> out;
    walk(parent, QString::fromLatin1(name), out);
    return out.value(0);
}
QString text(QQuickItem* item, const char* property = "text")
{
    return item ? item->property(property).toString() : QString{};
}
QString spoken(QObject* item)
{
    auto* face = item ? QAccessible::queryAccessibleInterface(item) : nullptr;
    return face ? face->text(QAccessible::Name) : QString{};
}
QString role(QQuickItem* row, const char* name)
{
    auto* model = row ? row->property("model").value<QObject*>() : nullptr;
    return model ? model->property(name).toString() : QString{};
}
// With the keys, itself or something in it.
bool holds(const char* name)
{
    for (auto* at = qobject_cast<QQuickItem*>(QGuiApplication::focusObject()); at; at = at->parentItem())
        if (at->objectName() == QLatin1StringView(name))
            return true;
    return false;
}
void press(QQuickItem* on, Qt::MouseButton button = Qt::LeftButton)
{
    if (!on)
        return;
    const auto at = on->mapToScene(QPointF(on->width() / 2, std::min(on->height() / 2, 12.0))).toPoint();
    QTest::mouseClick(on->window(), button, {}, at);
    settle();
}
QString clipboard()
{
    return QGuiApplication::clipboard()->text();
}
QModelIndex byPath(QAbstractItemModel* model, const QString& path, const QModelIndex& parent = {})
{
    for (int row = 0; model && row < model->rowCount(parent); ++row) {
        const auto index = model->index(row, 0, parent);
        if (model->data(index, ux::EndpointModel::IsEndpointRole).toBool() && model->data(index, ux::EndpointModel::PathRole).toString() == path)
            return index;
        if (const auto child = byPath(model, path, index); child.isValid())
            return child;
    }
    return {};
}
QObject* dock(QObject* root, const char* name)
{
    for (auto* object : root->findChildren<QObject*>())
        if (object->property("uniqueName").toString() == QLatin1StringView(name) && object->property("isOpen").isValid())
            return object;
    return nullptr;
}
bool front(const char* name)
{
    auto* found = KDDockWidgets::Core::DockWidget::byName(QString::fromLatin1(name));
    return found && found->isOpen() && found->isCurrentTab();
}
} // namespace

// What is checked comes first: the words may tell what came of it.
#define IS(point, condition, words) [&] { const bool right = bool(condition); return check(point, right, words); }()

bool runLogAndProblemsCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder, const QString& screenshot)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](const char* point, bool right, const QString& words) {
        ++checks;
        failed += right ? 0 : 1;
        std::printf("log and problems %s: %s %s\n", right ? "PASS" : "FAIL", point, qPrintable(words));
        std::fflush(stdout);
        return right;
    };
    auto* root = app.root();
    auto& log = app.eventLog();
    auto& problems = app.problems();
    auto& connection = app.connection();
    auto& provider = app.device();
    const auto run = [&](const QString& script) {
        QQmlExpression code(qmlContext(root), root, script);
        const auto out = code.evaluate();
        if (code.hasError())
            std::printf("  %s\n", qPrintable(code.error().toString()));
        settle();
        return out;
    };
    const auto show = [&](const char* panel) { return run(QStringLiteral("showPanelByName('%1')").arg(QLatin1StringView(panel))).toBool(); };
    const auto shot = [&](QQuickWindow* target, const char* suffix) {
        if (screenshot.isEmpty() || !target)
            return;
        const QFileInfo file(screenshot);
        settle(200);
        target->grabWindow().save(file.dir().filePath(file.completeBaseName() + QString::fromLatin1(suffix)));
    };
    // The keys come back to the program's window when a menu's own window goes, as the desktop does it.
    const auto back = [&](QQuickWindow* to = nullptr) {
        (to ? to : &window)->requestActivate();
        settle();
    };
    const auto key = [&](Qt::Key which, Qt::KeyboardModifiers with = {}) {
        QTest::keyClick(QGuiApplication::focusWindow() ? QGuiApplication::focusWindow() : &window, which, with);
        settle(30);
    };
    const auto rows = [&] { return all("logRow"); };
    const auto rowOf = [&](const QString& part) -> QQuickItem* {
        for (auto* each : rows())
            if (role(each, "line").contains(part))
                return each;
        return nullptr;
    };
    const auto open = [&] {
        for (auto* each : rows())
            if (each->property("isCurrent").toBool())
                return role(each, "line");
        return QString{};
    };
    const auto line = [&](int row) {
        const auto at = log.index(row);
        return QStringLiteral("%1|%2|%3").arg(at.data(LogModel::SourceRole).toString()).arg(at.data(LogModel::SeverityRole).toInt())
            .arg(at.data(LogModel::LineRole).toString());
    };
    const auto lines = [&](const QString& part) {
        QStringList out;
        for (int row = 0; row < log.count(); ++row)
            if (const auto each = line(row); each.contains(part))
                out << each;
        return out;
    };
    const auto menuShown = [&](const char* name) {
        auto* menu = root->findChild<QObject*>(QString::fromLatin1(name));
        return menu && menu->property("visible").toBool();
    };
    const auto close = [&](const char* name) {
        if (auto* menu = root->findChild<QObject*>(QString::fromLatin1(name)))
            QMetaObject::invokeMethod(menu, "close");
        settle();
        back();
    };
    const auto choose = [&](const char* item) {
        auto* entry = root->findChild<QQuickItem*>(QString::fromLatin1(item));
        const bool can = entry && entry->isEnabled();
        if (can)
            QMetaObject::invokeMethod(entry, "click");
        settle();
        back();
        return can;
    };

    QAccessible::setActive(true);
    QGuiApplication::styleHints()->setUseHoverEffects(true);
    window.resize(1280, 760);
    back();
    (void)QTest::qWaitForWindowActive(&window);
    auto* logDock = dock(root, "telemetry.log");
    auto* problemsDock = dock(root, "telemetry.problems");
    if (!IS("55", logDock && problemsDock && !logDock->property("isOpen").toBool() && !problemsDock->property("isOpen").toBool(),
            QStringLiteral("both docks are closed at first")))
        return false;

    // ---- one log ----
    IS("--", run(QStringLiteral("telemetrySession.log === eventLog && device !== null")).toBool() &&
                 root->findChildren<ux::TelemetryLog*>().isEmpty() && app.engine().findChildren<ux::TelemetryLog*>().isEmpty(),
       QStringLiteral("one log in the window: the Arrays tab's session writes into the window's"));

    // ---- Problems ----
    log.append(Severity::Info, QStringLiteral("Test"), QStringLiteral("Something"));
    log.clear();
    settle();
    show("log");
    IS("34", text(one("logEmpty")).startsWith(QStringLiteral("No events since ")), QStringLiteral("a cleared Log says so: \"%1\"").arg(text(one("logEmpty"))));
    if (logDock)
        QMetaObject::invokeMethod(logDock, "close");
    settle();
    auto* counts = one("problemsButton");
    const auto counted = [&](const char* which) { auto* number = one(which); return number ? number->property("number").toInt() : -1; };
    IS("51", counts && counts->isVisible() && counted("problemsButtonErrors") == 0 && counted("problemsButtonWarnings") == 0 &&
                 spoken(counts) == QStringLiteral("No problems. Show Problems"),
       QStringLiteral("the status bar has both counts at nothing too: \"%1\"").arg(spoken(counts)));
    problems.raise(QStringLiteral("check.a"), Severity::Warning, QStringLiteral("Test"), QStringLiteral("First warning"));
    problems.raise(QStringLiteral("check.b"), Severity::Error, QStringLiteral("Test"), QStringLiteral("Only error"), {},
                   {QStringLiteral("device/One"), QStringLiteral("device/Two"), QStringLiteral("device/Three")});
    problems.raise(QStringLiteral("check.c"), Severity::Warning, QStringLiteral("Test"), QStringLiteral("Second warning"));
    settle();
    IS("51", counted("problemsButtonErrors") == 1 && counted("problemsButtonWarnings") == 2 && spoken(counts) == QStringLiteral("1 error, 2 warnings. Show Problems"),
       QStringLiteral("then errors and warnings: \"%1\"").arg(spoken(counts)));
    IS("55", !logDock->property("isOpen").toBool() && !problemsDock->property("isOpen").toBool(), QStringLiteral("a problem and its line open neither"));
    IS("9", log.count() == 3 && line(1) == QStringLiteral("Test|2|Only error") && line(2) == QStringLiteral("Test|1|First warning"),
       QStringLiteral("each new problem is one line of the Log"));
    problems.raise(QStringLiteral("check.a"), Severity::Warning, QStringLiteral("Test"), QStringLiteral("First warning, other words"));
    problems.raise(QStringLiteral("check.c"), Severity::Error, QStringLiteral("Test"), QStringLiteral("Second warning"));
    problems.raise(QStringLiteral("check.c"), Severity::Warning, QStringLiteral("Test"), QStringLiteral("Second warning"));
    settle();
    IS("9", log.count() == 3, QStringLiteral("raised again, or made worse, it writes none: %1 lines").arg(log.count()));
    press(counts);
    settle(100);
    IS("51", front("telemetry.problems") && holds("problemsList"), QStringLiteral("a click on them shows Problems, with the keys in its list"));
    QMetaObject::invokeMethod(problemsDock, "close");
    settle();
    counts->forceActiveFocus(Qt::TabFocusReason);
    key(Qt::Key_Space);
    settle(100);
    IS("51", front("telemetry.problems") && holds("problemsList"), QStringLiteral("and so does Space"));
    IS("52", problemsDock->property("title").toString() == QStringLiteral("Problems 3") && logDock->property("title").toString() == QStringLiteral("Log"),
       QStringLiteral("the docks say \"%1\" and \"%2\"").arg(problemsDock->property("title").toString(), logDock->property("title").toString()));
    const auto problemRows = [&] {
        QStringList out;
        for (auto* each : all("problemRow"))
            out << role(each, "text");
        return out;
    };
    IS("47", problemRows() == QStringList({QStringLiteral("Only error"), QStringLiteral("First warning, other words"), QStringLiteral("Second warning")}),
       QStringLiteral("errors first, then warnings, in the order they came: %1").arg(problemRows().join(QStringLiteral(" / "))));
    auto* list = one("problemsList");
    list->setProperty("currentIndex", 2);
    settle();
    auto* firstProblem = all("problemRow").value(0);
    IS("47", text(in(firstProblem, "problemSource")) == QStringLiteral("Test") && QRegularExpression(QStringLiteral("^\\d\\d:\\d\\d:\\d\\d$")).match(text(in(firstProblem, "problemSince"))).hasMatch() &&
                 spoken(firstProblem).startsWith(QStringLiteral("Error, Test, Only error")),
       QStringLiteral("a row says how bad, whose, what and since when: \"%1\"").arg(spoken(firstProblem)));
    IS("50", spoken(list) == QStringLiteral("Problems, 1 error, 2 warnings"), QStringLiteral("the list's spoken name has the counts: \"%1\"").arg(spoken(list)));
    const auto low = firstProblem->height();
    press(in(firstProblem, "problemText"));
    IS("48", list->property("currentIndex").toInt() == 0 && firstProblem->height() > 2 * low &&
                 text(in(firstProblem, "problemText")) == QStringLiteral("Only error\ndevice/One\ndevice/Two\ndevice/Three"),
       QStringLiteral("a click opens a row whole with its list"));
    shot(&window, "-problems.png");
    key(Qt::Key_Down);
    const int down = list->property("currentIndex").toInt();
    key(Qt::Key_End);
    const int end = list->property("currentIndex").toInt();
    key(Qt::Key_Up);
    const int up = list->property("currentIndex").toInt();
    key(Qt::Key_Home);
    IS("49", down == 1 && end == 2 && up == 1 && list->property("currentIndex").toInt() == 0, QStringLiteral("Down, End, Up and Home go through them"));
    key(Qt::Key_C, Qt::ControlModifier);
    const QRegularExpression dated(QStringLiteral("^\\d{4}-\\d\\d-\\d\\d \\d\\d:\\d\\d:\\d\\d  "));
    IS("49", clipboard().contains(QStringLiteral("Only error")) && clipboard().contains(QStringLiteral("device/Three")) && !clipboard().contains(QStringLiteral("warning")),
       QStringLiteral("Ctrl+C copies the open one with its list"));
    for (const auto& way : {std::pair{Qt::Key_Menu, Qt::KeyboardModifiers{}}, std::pair{Qt::Key_F10, Qt::KeyboardModifiers{Qt::ShiftModifier}}}) {
        list->forceActiveFocus();
        list->setProperty("currentIndex", 0);
        key(way.first, way.second);
        IS("49", menuShown("problemsMenu"), QStringLiteral("%1 opens its menu").arg(way.first == Qt::Key_Menu ? QStringLiteral("the Menu key") : QStringLiteral("Shift+F10")));
        close("problemsMenu");
    }
    press(in(all("problemRow").value(1), "problemText"), Qt::RightButton);
    const auto offered = [&](const char* name) { auto* item = root->findChild<QQuickItem*>(QString::fromLatin1(name)); return item && item->isVisible() && item->isEnabled(); };
    IS("49", menuShown("problemsMenu") && offered("problemMenuGoTo") && !offered("problemMenuFix") && offered("problemCopy") && offered("problemCopyAll"),
       QStringLiteral("the right button too: Go to, Copy and Copy all, and a fix only where there is one"));
    choose("problemCopyAll");
    IS("49", clipboard().count(QLatin1Char('\n')) >= 5 && clipboard().contains(QStringLiteral("Only error")) && clipboard().contains(QStringLiteral("Second warning")),
       QStringLiteral("Copy all copies them all"));

    // ---- Go to that ends in the Log ----
    show("log");
    run(QStringLiteral("logDock.panel.filterText = 'nothing like it'"));
    IS("34", text(one("logEmpty")) == QStringLiteral("No events match “nothing like it”.") && text(one("logEmptyLink")) == QStringLiteral("Clear the filter"),
       QStringLiteral("no match in words, and the way out: \"%1\"").arg(text(one("logEmpty"))));
    run(QStringLiteral("showProblems()"));
    settle(150);
    one("problemsList")->setProperty("currentIndex", 0);
    key(Qt::Key_Return);
    settle(200);
    IS("46", front("telemetry.log") && open() == QStringLiteral("Only error"), QStringLiteral("Go to of one without a place opens its line, past the filter: \"%1\"").arg(open()));
    if (auto* link = one("noticeLink"))
        press(link);
    IS("46", run(QStringLiteral("logDock.panel.filterText")).toString() == QStringLiteral("nothing like it"), QStringLiteral("and the filter is offered back"));
    run(QStringLiteral("logDock.panel.filterText = ''"));
    problems.resolve(QStringLiteral("check.b"));
    problems.resolve(QStringLiteral("check.a"));
    problems.resolveWith(QStringLiteral("check.c"), QStringLiteral("All is well again"));
    settle();
    IS("10", log.count() == 6 && line(0) == QStringLiteral("Test|0|All is well again") && line(2) == QStringLiteral("Test|0|Resolved: Only error"),
       QStringLiteral("each end is a line: \"%1\", \"%2\"").arg(line(2), line(0)));
    IS("52", problemsDock->property("title").toString() == QStringLiteral("Problems"), QStringLiteral("none left, no number in the title"));
    run(QStringLiteral("showProblems()"));
    settle(100);
    IS("50", text(one("problemsEmpty")) == QStringLiteral("No problems."), QStringLiteral("and the panel says so"));

    // Each problem leads to its place, with Enter; session.identity too, while its file is not there.
    const struct {
        const char* point;
        const char* key;
        const char* place;
    } leads[]{{"37", "session.connection", nullptr},         {"38", "session.limitation", "telemetry.files"},
              {"39", "session.identity", "telemetry.files"}, {"41", "watch.range", "telemetry.watch"},
              {"42", "transfer:check", "telemetry.transfers"}, {"44", "project.watch", "telemetry.watch"}};
    for (const auto& each : leads) {
        problems.raise(QString::fromLatin1(each.key), Severity::Error, QStringLiteral("Test"), QStringLiteral("It leads somewhere"));
        run(QStringLiteral("showProblems()"));
        settle(150);
        one("problemsList")->setProperty("currentIndex", 0);
        key(Qt::Key_Return);
        settle(150);
        IS(each.point, each.place ? front(each.place) : holds("connectButton"),
           QStringLiteral("Go to of %1 leads to %2").arg(QLatin1StringView(each.key), each.place ? QLatin1StringView(each.place) : QLatin1StringView("the Connect button")));
        problems.withdraw(QString::fromLatin1(each.key));
    }

    // ---- the Log ----
    show("log");
    log.clear();
    settle();
    auto* view = one("logView");
    log.append(Severity::Info, QStringLiteral("Test"), QStringLiteral("Only one"));
    settle();
    IS("21", text(one("logCount")) == QStringLiteral("1 event"), QStringLiteral("the count: \"%1\"").arg(text(one("logCount"))));
    log.clear();
    log.record({{QStringLiteral("severity"), int(Severity::Warning)}, {QStringLiteral("source"), QStringLiteral("Watch")}, {QStringLiteral("text"), QStringLiteral("Twenty-five are away")},
                {QStringLiteral("items"), [] { QStringList out; for (int each = 1; each <= 25; ++each) out << QStringLiteral("group/Value%1").arg(each); return out; }()}});
    log.record({{QStringLiteral("result"), int(ux::Outcome::Done)}, {QStringLiteral("source"), QStringLiteral("Field")}, {QStringLiteral("kind"), QStringLiteral("value")},
                {QStringLiteral("path"), QStringLiteral("device/Config.Gain")}, {QStringLiteral("values"), QStringLiteral("= 2")}, {QStringLiteral("text"), QStringLiteral("written")}});
    log.append(Severity::Error, QStringLiteral("Connection"), QStringLiteral("The wire was cut"));
    settle();
    const auto glyph = [&](const QString& part) { return text(in(rowOf(part), "logLineSeverity"), "name"); };
    IS("17", glyph(QStringLiteral("written")).isEmpty() && glyph(QStringLiteral("Twenty")) == QStringLiteral("warning") && glyph(QStringLiteral("wire")) == QStringLiteral("error"),
       QStringLiteral("no glyph, a warning's and an error's"));
    const auto filtered = [&](const QString& words) {
        run(QStringLiteral("logDock.panel.filterText = '%1'").arg(words));
        return view->property("count").toInt();
    };
    IS("22", filtered(QStringLiteral("CONFIG")) == 1 && filtered(QStringLiteral("= 2")) == 1 && filtered(QStringLiteral("WRITTEN")) == 1 && filtered(QStringLiteral("watch")) == 1 &&
                 filtered(QStringLiteral("value7")) == 1,
       QStringLiteral("the filter finds a path, a value, words, a source and a list's part, in any case"));
    IS("22", filtered(QStringLiteral("value24")) == 1 && filtered(QStringLiteral("written gain")) == 1 && filtered(QStringLiteral("error")) == 0,
       QStringLiteral("the whole list and words in any order now; not how bad it is"));
    run(QStringLiteral("logDock.panel.filterText = ''"));
    // As it is typed, and Esc.
    press(one("logFilter"));
    for (const auto letter : QByteArrayLiteral("wire"))
        QTest::keyClick(&window, letter);
    settle();
    const int typed = view->property("count").toInt();
    key(Qt::Key_Escape);
    const bool emptied = text(one("logFilter")).isEmpty() && view->property("count").toInt() == 3 && holds("logFilter");
    key(Qt::Key_Escape);
    IS("23", typed == 1 && emptied && holds("logView"), QStringLiteral("typed it filters; Esc empties it, a second Esc goes to the list"));

    press(rowOf(QStringLiteral("Twenty")));
    IS("28", open() == QStringLiteral("Twenty-five are away") && holds("logView"), QStringLiteral("a click opens a row and gives the list the keys"));
    const auto detail = text(in(rowOf(QStringLiteral("Twenty")), "logLineDetail"));
    IS("27", detail.count(QLatin1Char('\n')) == 20 && detail.endsWith(QStringLiteral("and 5 more")), QStringLiteral("its list: 20 of 25 \"… %1\"").arg(detail.section(QLatin1Char('\n'), -1)));
    if (auto* row = rowOf(QStringLiteral("written"))) {
        const auto at = row->mapToScene(QPointF(row->width() / 2, 8)).toPoint();
        QTest::mouseDClick(&window, Qt::LeftButton, {}, at);
        settle();
    }
    IS("28", open().contains(QStringLiteral("written")) && front("telemetry.log") && log.count() == 3, QStringLiteral("a double click does nothing more"));

    // 30, 31, 33: the keys, what is copied, Clear.
    view->forceActiveFocus();
    key(Qt::Key_Home);
    QStringList walked{open()};
    key(Qt::Key_Down);
    walked << open();
    key(Qt::Key_End);
    walked << open();
    key(Qt::Key_Up);
    walked << open();
    IS("30", walked == QStringList({QStringLiteral("The wire was cut"), QStringLiteral("device/Config.Gain = 2  written"), QStringLiteral("Twenty-five are away"), QStringLiteral("device/Config.Gain = 2  written")}),
       QStringLiteral("Home, Down, End and Up: %1").arg(walked.join(QStringLiteral(" / "))));
    key(Qt::Key_C, Qt::AltModifier | Qt::ShiftModifier);
    IS("30", clipboard() == QStringLiteral("device/Config.Gain"), QStringLiteral("Alt+Shift+C copies the path alone: \"%1\"").arg(clipboard()));
    key(Qt::Key_C, Qt::ControlModifier);
    IS("31", clipboard().trimmed().remove(dated) == QStringLiteral("Info  Field  device/Config.Gain = 2  written") && dated.match(clipboard()).hasMatch(),
       QStringLiteral("Ctrl+C the open event, with its day: \"%1\"").arg(clipboard().trimmed()));
    key(Qt::Key_F, Qt::ControlModifier);
    IS("30", holds("logFilter"), QStringLiteral("Ctrl+F goes to the filter"));
    int tabs = 0;
    while (!holds("logView") && ++tabs < 9)
        key(Qt::Key_Tab);
    IS("30", holds("logView"), QStringLiteral("Tab comes to the list, after %1").arg(tabs));
    for (const auto& way : {std::pair{Qt::Key_Menu, Qt::KeyboardModifiers{}}, std::pair{Qt::Key_F10, Qt::KeyboardModifiers{Qt::ShiftModifier}}}) {
        view->forceActiveFocus();
        key(way.first, way.second);
        IS("29", menuShown("logMenu"), QStringLiteral("%1 opens the Log's menu").arg(way.first == Qt::Key_Menu ? QStringLiteral("the Menu key") : QStringLiteral("Shift+F10")));
        close("logMenu");
    }
    press(rowOf(QStringLiteral("wire")), Qt::RightButton);
    IS("29", open() == QStringLiteral("The wire was cut") && menuShown("logMenu") && offered("logContextCopy") && !root->findChild<QQuickItem*>(QStringLiteral("logContextCopyPath"))->isEnabled() &&
                 offered("logContextCopyShown") && offered("logContextSave") && offered("logContextClear"),
       QStringLiteral("the right button opens it on its row: Copy, Copy path where there is one, Copy all shown, Save as…, Clear"));
    choose("logContextCopyShown");
    const auto copied = clipboard().split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    IS("31", copied.size() == 28 && copied.front().contains(QStringLiteral("Warning  Watch  Twenty-five are away")) && copied.value(25).contains(QStringLiteral("group/Value25")) &&
                 copied.back().contains(QStringLiteral("Error  Connection  The wire was cut")),
       QStringLiteral("all that is shown, the oldest first, a list whole: %1 lines").arg(copied.size()));
    press(rowOf(QStringLiteral("written")), Qt::RightButton);
    choose("logContextCopyPath");
    IS("29", clipboard() == QStringLiteral("device/Config.Gain"), QStringLiteral("Copy path from the menu"));

    problems.raise(QStringLiteral("check.d"), Severity::Warning, QStringLiteral("Test"), QStringLiteral("It stays"));
    settle();
    (void)filtered(QStringLiteral("wire"));
    const int before = log.count();
    // A step of the workspace's: the window's own Undo has Ctrl+Z.
    ux::UndoHistory::declareKind(QStringLiteral("check.step"));
    int taken = 0;
    ux::UndoFunctions target([&](const QString&, const QVariantMap&, const QStringList&) { ++taken; return ux::UndoOutcome{}; }, [] { return QString(); });
    app.workspaceHistory().clear();
    app.workspaceHistory().record(QStringLiteral("A step"), {ux::UndoPart{&target, QStringLiteral("check.step"), {{QStringLiteral("k"), 0}}, {{QStringLiteral("k"), 1}}}});
    press(one("logClear"));
    IS("33", before == 4 && log.count() == 0 && problems.has(QStringLiteral("check.d")) && text(one("noticeText")) == QStringLiteral("4 events cleared."),
       QStringLiteral("Clear takes all at once, those the filter hides too, and asks nothing; the problem stays"));
    view->forceActiveFocus();
    key(Qt::Key_Z, Qt::ControlModifier);
    const bool own = taken == 1 && log.count() == 0;
    key(Qt::Key_Z, Qt::ControlModifier);
    IS("33", own && taken == 1 && log.count() == 0, QStringLiteral("Ctrl+Z in the list is the window's Undo, with a step and without one"));
    key(Qt::Key_Menu);
    const auto undo = text(root->findChild<QQuickItem*>(QStringLiteral("logContextUndoClear")));
    IS("33", offered("logContextUndoClear") && undo == QStringLiteral("&Undo clear"), QStringLiteral("the menu brings them back, without promising the key: \"%1\"").arg(undo));
    choose("logContextUndoClear");
    IS("33", log.count() == 4, QStringLiteral("and they are there again: %1").arg(log.count()));
    app.workspaceHistory().clear();
    run(QStringLiteral("logDock.panel.filterText = ''"));
    problems.resolve(QStringLiteral("check.d"));

    // 32, 16: Save. What is shown at the press, though more come meanwhile.
    (void)filtered(QStringLiteral("wire"));
    press(one("logSave"));
    auto* dialog = root->findChild<QObject*>(QStringLiteral("logSaveDialog"));
    const auto title = dialog ? dialog->property("title").toString() : QString{};
    const auto name = dialog ? dialog->property("selectedFile").toUrl().fileName() : QString{};
    log.append(Severity::Info, QStringLiteral("Test"), QStringLiteral("Another wire"));
    const auto file = QDir(folder).filePath(QStringLiteral("saved log.txt"));
    const auto save = [&](const QString& to) {
        if (!dialog)
            return;
        if (desktopDialogs())
            (void)await(desktopDialogUp, 5000);
        settle();
        dialog->setProperty("selectedFile", QUrl::fromLocalFile(to));
        QMetaObject::invokeMethod(dialog, "accepted");
        QMetaObject::invokeMethod(dialog, "reject");
        if (desktopDialogs()) {
            (void)await([] { return !desktopDialogUp(); }, 5000);
            settle(1200);
        }
        settle();
        back();
    };
    save(file);
    QFile written(file);
    const auto saved = written.open(QIODevice::ReadOnly) ? QString::fromUtf8(written.readAll()) : QString{};
    IS("32", title == QStringLiteral("Save 1 of 5 events") && dialog && dialog->property("defaultSuffix").toString() == QStringLiteral("txt") && saved.contains(QStringLiteral("The wire was cut")) &&
                 !saved.contains(QStringLiteral("Another wire")) && !saved.contains(QStringLiteral("written")),
       QStringLiteral("\"%1\" writes what was shown at the press").arg(title));
    IS("32", name.endsWith(QStringLiteral(".txt")) && saved.startsWith(QStringLiteral("Log")) && text(one("noticeText")) == QStringLiteral("1 event saved."),
       QStringLiteral("it offers a name and says what it did: \"%1\", \"%2\", \"%3\"").arg(name, saved.section(QLatin1Char('\n'), 0, 0), text(one("noticeText"))));
    press(one("logSave"));
    save(file + QStringLiteral("/no folder.txt"));
    IS("16", line(0).startsWith(QStringLiteral("Log|2|")) && lines(QStringLiteral("Log|2|")).size() == 1, QStringLiteral("a log that cannot be saved is an error of the Log's: \"%1\"").arg(line(0)));
    run(QStringLiteral("logDock.panel.filterText = ''"));

    // 26: what is read stays, at the top the newest shows.
    log.clear();
    for (int each = 1; each <= 60; ++each)
        log.append(Severity::Info, QStringLiteral("Test"), QStringLiteral("Event %1").arg(each));
    settle();
    const auto top = [&] { return role(rows().value(0), "line"); };
    (void)await([&] { return top() == QStringLiteral("Event 60"); });
    IS("26", top() == QStringLiteral("Event 60"), QStringLiteral("at the top the newest is in view: \"%1\"").arg(top()));
    const auto middle = view->mapToScene(QPointF(view->width() / 2, view->height() / 2));
    for (int turn = 0; turn < 4; ++turn) {
        QWheelEvent wheel(middle, window.mapToGlobal(middle), {}, QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QGuiApplication::sendEvent(&window, &wheel);
        settle(40);
    }
    settle(400);
    const auto inSight = [&] {
        for (auto* each : rows())
            if (each->mapToItem(view, QPointF{}).y() >= 0)
                return QStringLiteral("%1 at %2").arg(role(each, "line")).arg(qRound(each->mapToItem(view, QPointF{}).y()));
        return QString{};
    };
    const auto reading = inSight();
    for (int each = 61; each <= 65; ++each)
        log.append(Severity::Info, QStringLiteral("Test"), QStringLiteral("Event %1").arg(each));
    settle(200);
    IS("26", reading != QStringLiteral("Event 60 at 0") && inSight() == reading, QStringLiteral("scrolled down, what is read stays where it is: \"%1\", then \"%2\"").arg(reading, inSight()));
    IS("26", text(one("logNewer")).contains(QLatin1Char('5')) || spoken(one("logNewer")).contains(QLatin1Char('5')), QStringLiteral("and a button counts the new ones: \"%1\"").arg(spoken(one("logNewer"))));
    view->forceActiveFocus();
    key(Qt::Key_Home);
    settle(100);
    log.append(Severity::Info, QStringLiteral("Test"), QStringLiteral("Event 66"));
    settle(100);
    IS("26", role(rows().value(0), "line") == QStringLiteral("Event 66"), QStringLiteral("Home, and the newest shows again: \"%1\"").arg(role(rows().value(0), "line")));

    // 27, 21, 36: long words, and very many events.
    log.append(Severity::Info, QStringLiteral("Test"), QString(QStringLiteral("many words of one event ")).repeated(150));
    settle();
    press(rowOf(QStringLiteral("many words")));
    auto* words = in(rowOf(QStringLiteral("many words")), "logLineWords");
    IS("27", words && words->property("lineCount").toInt() == 8, QStringLiteral("the open row shows its words whole, up to %1 lines").arg(words ? words->property("lineCount").toInt() : 0));
    log.clear();
    for (int each = 1; each <= 1204; ++each)
        log.append(Severity::Info, QStringLiteral("Test"), each <= 12 ? QStringLiteral("Rare %1").arg(each) : QStringLiteral("Common %1").arg(each));
    settle(200);
    const QLocale locale;
    const auto many = text(one("logCount"));
    (void)filtered(QStringLiteral("rare"));
    IS("21", many == QStringLiteral("%1 events").arg(locale.toString(1204)) && text(one("logCount")) == QStringLiteral("12 of %1").arg(locale.toString(1204)),
       QStringLiteral("\"%1\", filtered \"%2\"").arg(many, text(one("logCount"))));
    run(QStringLiteral("logDock.panel.minimumSeverity = 2"));
    IS("34", text(one("logEmpty")) == QStringLiteral("No errors match “rare”."), QStringLiteral("\"%1\"").arg(text(one("logEmpty"))));
    run(QStringLiteral("logDock.panel.filterText = ''"));
    IS("34", text(one("logEmpty")) == QStringLiteral("No errors among %1 events.").arg(locale.toString(1204)) && text(one("logEmptyLink")) == QStringLiteral("Show all events"),
       QStringLiteral("\"%1\"").arg(text(one("logEmpty"))));
    press(one("logEmptyLink"));
    IS("34", view->property("count").toInt() == 1204, QStringLiteral("and one press shows all"));
    run(QStringLiteral("logDock.panel.minimumSeverity = 1"));
    IS("34", text(one("logEmpty")) == QStringLiteral("No warnings or errors among %1 events.").arg(locale.toString(1204)), QStringLiteral("\"%1\"").arg(text(one("logEmpty"))));
    run(QStringLiteral("logDock.panel.minimumSeverity = 0"));
    for (int each = 1; each <= 900; ++each)
        log.append(Severity::Info, QStringLiteral("Test"), QStringLiteral("Later %1").arg(each));
    settle(200);
    IS("36", log.count() == 2000 && log.index(1999).data(LogModel::TextRole).toString() == QStringLiteral("Common 105") && !log.text().contains(QStringLiteral("Rare 12")),
       QStringLiteral("the last 2,000 are kept, the oldest go first: %1").arg(log.index(1999).data(LogModel::TextRole).toString()));

    // 35, 21: a narrow dock of its own.
    log.clear();
    log.append(Severity::Error, QStringLiteral("Connection"), QStringLiteral("The wire was cut"));
    log.record({{QStringLiteral("result"), int(ux::Outcome::Refused)}, {QStringLiteral("source"), QStringLiteral("Field")}, {QStringLiteral("kind"), QStringLiteral("value")},
                {QStringLiteral("path"), QStringLiteral("device/Config.Gain")}, {QStringLiteral("values"), QStringLiteral("= 345")},
                {QStringLiteral("text"), QStringLiteral("refused · the device does not take this value · it holds 2")}});
    settle();
    const bool wide = in(rowOf(QStringLiteral("wire")), "logLineSource") != nullptr;
    logDock->setProperty("isFloating", true);
    settle(150);
    view = one("logView");
    auto* floating = view ? view->window() : nullptr;
    if (floating && floating != &window)
        floating->resize(320, 240);
    settle(150);
    IS("35", wide && floating != &window && one("logPanel")->width() < 360 && !in(rowOf(QStringLiteral("wire")), "logLineSource") && spoken(rowOf(QStringLiteral("wire"))).contains(QStringLiteral("Connection")),
       QStringLiteral("below 360 px the source leaves the row, and stays in what is read out: \"%1\"").arg(spoken(rowOf(QStringLiteral("wire")))));
    IS("21", text(one("logCount")) == QStringLiteral("2"), QStringLiteral("and the count is a bare number: \"%1\"").arg(text(one("logCount"))));
    shot(floating, "-log-narrow.png");
    // Save from there.
    back(floating);
    press(one("logSave"));
    dialog = root->findChild<QObject*>(QStringLiteral("logSaveDialog"));
    save(QDir(folder).filePath(QStringLiteral("from a floating dock.txt")));
    IS("32", QFileInfo::exists(QDir(folder).filePath(QStringLiteral("from a floating dock.txt"))), QStringLiteral("a floating Log saves too"));
    logDock->setProperty("isFloating", false);
    settle(150);
    back();

    // 53: the View menu.
    const auto toggles = [&](const char* panel, QObject* which) {
        QQuickItem* item = nullptr;
        const std::function<void(QObject*)> look = [&](QObject* menu) {
            const int count = menu ? menu->property("count").toInt() : 0;
            for (int at = 0; at < count && !item; ++at) {
                QQuickItem* entry = nullptr;
                QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem*, entry), Q_ARG(int, at));
                if (entry && entry->objectName() == QLatin1StringView(panel))
                    item = entry;
                else if (entry)
                    look(entry->property("subMenu").value<QObject*>());
            }
        };
        for (auto* menu : root->property("menuBar").value<QObject*>()->findChildren<QObject*>())
            if (!item && menu->inherits("QQuickMenu"))
                look(menu);
        const auto click = [&] {
            if (item)
                QMetaObject::invokeMethod(item, "click");
            settle(100);
            return which->property("isOpen").toBool();
        };
        const bool was = which->property("isOpen").toBool();
        const bool first = click();
        return item && first != was && item->property("checked").toBool() == first && click() == was;
    };
    IS("53", toggles("viewPanel_log", logDock) && toggles("viewPanel_problems", problemsDock), QStringLiteral("View > Log and View > Problems open and close them"));
    QMetaObject::invokeMethod(problemsDock, "close");
    settle();
    back();
    key(Qt::Key_M, Qt::ControlModifier | Qt::ShiftModifier);
    settle(100);
    IS("53", front("telemetry.problems") && holds("problemsList"), QStringLiteral("Ctrl+Shift+M shows Problems with the keys in it"));

    // ---- with a device ----
    const auto asks = [&](const QString& service, const QHash<QString, QString>& request) {
        if (!provider.selectEndpoint(byPath(provider.endpoints(), service)) || !await([&] { return !provider.busy(); }))
            return false;
        auto* values = provider.values();
        const auto top = values->index(0, 0);
        if (values->canFetchMore(top))
            values->fetchMore(top);
        for (int row = 0; row < values->rowCount(top); ++row) {
            const auto index = values->index(row, 0, top);
            if (const auto wanted = request.value(values->data(index, ux::ValueModel::NameRole).toString()); !wanted.isEmpty() && !provider.setScalarText(index, wanted))
                return false;
        }
        return provider.callService();
    };
    log.clear();
    show("log");
    auto* controller = root->findChild<QObject*>(QStringLiteral("connectionController"));
    QMetaObject::invokeMethod(controller, "logged", Q_ARG(QString, QStringLiteral("Could not connect to a place: why")), Q_ARG(bool, true));
    settle();
    IS("3", line(0) == QStringLiteral("Connection|2|Could not connect to a place: why"), QStringLiteral("a connection that cannot begin is an error: \"%1\"").arg(line(0)));
    log.clear();
    const auto ready = [&] {
        return await([&] { return connection.ready() && !connection.busy() && !provider.busy() && app.deviceFiles().available() && !app.deviceFiles().loading() &&
                                  connection.identityState() != telemetry::integration::qt::ConnectionSession::IdentityState::Reading; });
    };
    QVariant done;
    QMetaObject::invokeMethod(controller, "select", Q_RETURN_ARG(QVariant, done), Q_ARG(QVariant, QStringLiteral("emulated")), Q_ARG(QVariant, QVariantMap{}));
    QMetaObject::invokeMethod(controller, "connectSelected", Q_RETURN_ARG(QVariant, done));
    if (!IS("1", ready() && lines(QStringLiteral("Connect")) == QStringList({QStringLiteral("Connection|0|Connected to Emulated device"), QStringLiteral("Connection|0|Connecting to Emulated device")}),
            QStringLiteral("each is one line: %1").arg(lines(QStringLiteral("onnect")).join(QStringLiteral(" / ")))))
        return false;
    IS("32", log.device() == QStringLiteral("Emulated device") && log.fileName().startsWith(QStringLiteral("Emulated device log ")), QStringLiteral("a saved log bears its name: \"%1\"").arg(log.fileName()));
    QMetaObject::invokeMethod(app.method(QStringLiteral("emulated")), "reopenRequested");
    settle(100);
    IS("4", ready() && lines(QStringLiteral("Reconnecting to Emulated device: it serves a new model")).size() == 1, QStringLiteral("a new model is a line, and it connects again"));
    provider.setAllowMutations(true);
    log.clear();
    // 6: a Watchlist row's write.
    run(QStringLiteral("device.watch.addPaths(['device/Config.Gain'])"));
    auto* watched = qobject_cast<ux::WatchlistModel*>(provider.watchlist());
    const bool sent = watched && watched->count() == 1 && await([&] { return !provider.busy(); }) && provider.writeWatch(0, QStringLiteral("3"));
    IS("6", sent && await([&] { return log.count() == 1; }) && line(0).startsWith(QStringLiteral("Field|0|device/Config.Gain = 3  written")) &&
                log.index(0).data(LogModel::KindRole).toString() == QStringLiteral("value"),
       QStringLiteral("a write from the Watchlist is a line: \"%1\"").arg(line(0)));
    // 20: the terms of the protocol in words made from then on.
    const auto refuse = [&] {
        // Their product is no number, which the device's own check refuses.
        const int had = log.count();
        return asks(QStringLiteral("control/Scale"), {{QStringLiteral("value"), QStringLiteral("1e30")}, {QStringLiteral("factor"), QStringLiteral("1e30")}}) &&
               await([&] { return log.count() == had + 1; }) && await([&] { return !provider.busy(); });
    };
    const bool plain = refuse();
    const auto plainLine = line(0);
    run(QStringLiteral("workspaceActions.protocolTermsAction.trigger()"));
    const bool termed = refuse();
    run(QStringLiteral("workspaceActions.protocolTermsAction.trigger()"));
    IS("18", plain && plainLine == QStringLiteral("Service|2|control/Scale (1e+30, 1e+30)  refused · the device does not take these request values"),
       QStringLiteral("a refusal is an error with its reason: \"%1\"").arg(plainLine));
    IS("20", termed && line(0) == plainLine + QStringLiteral(" [Service InvalidArgument (1)]") && line(1) == plainLine,
       QStringLiteral("with the protocol's terms the new line has one and the old has not: \"%1\"").arg(line(0)));

    // F1: a Batch is one line, as bad as its worst item.
    const int others = log.count();
    QString why;
    const auto batch = [&](const QStringList& items) {
        (void)provider.clearBatch();
        const auto added = provider.addBatchPaths(items);
        why = added.value(QStringLiteral("message")).toString();
        return added.value(QStringLiteral("status")) == QStringLiteral("ok") && await([&] { return provider.canExecuteBatch(); }) &&
               provider.executeBatch() && await([&] { return !provider.batchPending(); });
    };
    IS("F1", batch({QStringLiteral("measure/Voltage"), QStringLiteral("measure/Current")}) && (settle(), log.count()) == others, QStringLiteral("a Batch that only reads writes no line"));
    IS("F1", batch({QStringLiteral("control/Reset"), QStringLiteral("device/Config Gain=4 Enabled=true SamplePeriodMs=5"), QStringLiteral("control/Scale value=1e30 factor=1e30"), QStringLiteral("measure/Voltage")}) && await([&] { return log.count() == others + 1; }, 2000) &&
                 line(0) == QStringLiteral("Batch|2|3 of 4 done · 1 refused"),
       QStringLiteral("one that writes and executes writes one: \"%1\" (%2)").arg(line(0), why));
    const auto each = log.index(0).data(LogModel::DetailRole).toString().split(QLatin1Char('\n'));
    IS("F1", each.size() == 4 && each.front() == QStringLiteral("control/Reset  executed") && each.value(1) == QStringLiteral("device/Config Gain=4 Enabled=true SamplePeriodMs=5  written") && each.value(2) == QStringLiteral("control/Scale value=1e+30 factor=1e+30  refused · the device does not take these request values") &&
                 each.back().startsWith(QStringLiteral("measure/Voltage  read ")),
       QStringLiteral("with what became of each: %1").arg(each.join(QStringLiteral(" / "))));
    show("log");
    press(rowOf(QStringLiteral("3 of 4")));
    // Both at the foot of the window, wide and narrow.
    problems.raise(QStringLiteral("check.long"), Severity::Error, QStringLiteral("Transfers"),
                   QStringLiteral("capture.bin could not be saved. Check the destination folder, then retry."));
    problems.raise(QStringLiteral("watch.range"), Severity::Warning, QStringLiteral("Watch"), QStringLiteral("2 watched values are outside their device's range"), {},
                   {QStringLiteral("measure/Voltage"), QStringLiteral("measure/Current")});
    for (const auto& [width, name] : {std::pair{1600, "1600"}, std::pair{1280, "1280"}, std::pair{1024, "1024"}}) {
        window.resize(width, 760);
        show("log");
        shot(&window, qPrintable(QStringLiteral("-dock-log-%1.png").arg(QLatin1StringView(name))));
        run(QStringLiteral("showProblems()"));
        shot(&window, qPrintable(QStringLiteral("-dock-problems-%1.png").arg(QLatin1StringView(name))));
    }
    window.resize(1280, 760);
    problems.withdraw(QStringLiteral("check.long"));
    problems.withdraw(QStringLiteral("watch.range"));
    show("log");

    log.clear();
    app.connection().disconnect();
    IS("1", await([&] { return !connection.ready() && !connection.connecting(); }) && (settle(), lines(QStringLiteral("Connection|"))) == QStringList{QStringLiteral("Connection|0|Disconnected")},
       QStringLiteral("and so is its end: %1").arg(lines(QStringLiteral("Connection|")).join(QStringLiteral(" / "))));

    // A device of its own, whose Service actions/Sweep takes 2.5 s.
    demo::DemoDevice peer;
    demo::DemoDevice::Options options;
    options.paused = true;
    options.profile = emulator::Profile::Rich;
    options.deviceId = QStringLiteral("LOG-AND-PROBLEMS");
    const auto connects = [&] { return connection.connectTcpReference(QStringLiteral("127.0.0.1"), peer.port()) && ready(); };
    if (!IS("--", peer.start(options) && connects(), QStringLiteral("a device with a slow Service is connected")))
        return false;
    provider.setAllowMutations(true);
    log.clear();
    // 7: a slow Service stands there under way from the first second on.
    log.clear();
    const auto call = [&] {
        return asks(QStringLiteral("actions/Sweep"), {{QStringLiteral("FromHz"), QStringLiteral("10")}, {QStringLiteral("ToHz"), QStringLiteral("1000")}, {QStringLiteral("Steps"), QStringLiteral("100")}});
    };
    const bool called = call();
    settle(600);
    const int early = log.count();
    const bool under = await([&] { return log.count() == 1; }, 2000) && line(0).endsWith(QStringLiteral("calling…"));
    const auto began = log.index(0).data(LogModel::TimeRole).toDateTime();
    const bool over = await([&] { return !line(0).endsWith(QStringLiteral("…")); }, 6000);
    IS("7", called && early == 0 && under && over && log.count() == 1 && log.index(0).data(LogModel::TimeRole).toDateTime() == began &&
                QRegularExpression(QStringLiteral("called · \\d[.,]\\d s$")).match(line(0)).hasMatch(),
       QStringLiteral("its end takes the place of \"calling…\", its time kept: \"%1\"").arg(line(0)));

    // 37: a request cut off by the end of the connection may have run: the same device has to be reached again.
    log.clear();
    const bool cut = call() && (settle(100), connection.disconnect(), true) && await([&] { return problems.has(QStringLiteral("session.connection")); });
    run(QStringLiteral("showProblems()"));
    settle(100);
    IS("37", cut && text(one("problemFix")) == QStringLiteral("Reconnect") && lines(QStringLiteral("Connection|2|")).size() == 1,
       QStringLiteral("a request cut off offers Reconnect: \"%1\"").arg(problems.text().trimmed()));
    settle(2600); // the device is still at it, and does one thing at a time
    IS("37", connects() && !problems.has(QStringLiteral("session.connection")), QStringLiteral("connected again, it is gone"));
    // What had no answer stands on, whose it is and with what: no reading tells whether it ran. A person puts it away.
    settle(300);
    run(QStringLiteral("showProblems()"));
    settle(100);
    const auto unanswered = problemRows().join(QStringLiteral(" / "));
    const bool stands = problems.count() == 1 && text(one("problemFix")) == QStringLiteral("Put away") &&
                        unanswered.contains(QStringLiteral("(127.0.0.1:%1), ").arg(peer.port())) &&
                        unanswered.endsWith(QStringLiteral(": actions/Sweep (10, 1000, 100), the reply was lost, and it may have run"));
    press(one("problemFix"));
    settle();
    IS("37", stands && problems.count() == 0, QStringLiteral("the Service that had no answer stands there until it is put away: \"%1\"").arg(unanswered));

    // F2, F3: a failed transfer, tried again and cancelled; and one whose connection is another one.
    auto& transfers = app.fileTransfers();
    const auto blocker = QDir(folder).filePath(QStringLiteral("blocked"));
    const auto block = [&](bool on) {
        QFile::remove(blocker);
        QDir(blocker).removeRecursively();
        if (!on)
            return QDir().mkpath(blocker);
        QFile into(blocker);
        return into.open(QIODevice::WriteOnly) && into.write("not a folder") > 0;
    };
    const auto fails = [&](const QString& path, const QString& local) {
        const auto found = app.deviceFiles().fileAt(app.deviceFiles().indexOfPath(path));
        const int row = found.isEmpty() ? -1 : transfers.download(path, found.value(QStringLiteral("fileIndex")).toInt(), found.value(QStringLiteral("size")).toULongLong(), blocker + QLatin1Char('/') + local);
        (void)await([&] { return transfers.activeCount() == 0; });
        settle();
        return row < 0 ? QString{} : QStringLiteral("transfer:") + transfers.idAt(row);
    };
    block(true);
    const auto first = fails(QStringLiteral("/readme.txt"), QStringLiteral("first.txt"));
    IS("42", problems.has(first) && problems.data(problems.index(0), ux::ProblemsModel::TextRole).toString().startsWith(QStringLiteral("first.txt: ")), QStringLiteral("a failed transfer is a problem"));
    run(QStringLiteral("showProblems()"));
    settle(100);
    IS("48", text(one("problemFix")) == QStringLiteral("Try again") && one("problemFix")->isVisible(), QStringLiteral("with its Try again on the row"));
    shot(&window, "-retry.png");
    block(false);
    log.clear();
    // The transfer is given up in the turn it begins again.
    const auto cancelled = QObject::connect(&transfers, &QAbstractItemModel::dataChanged, &transfers, [&] {
        for (int row = 0; row < transfers.rowCount(); ++row)
            if (transfers.stateAt(row) < 2)
                transfers.cancel(row);
    }, Qt::QueuedConnection);
    press(one("problemFix"));
    (void)await([&] { return transfers.activeCount() == 0; });
    QObject::disconnect(cancelled);
    settle();
    const int state = transfers.stateAt(transfers.rowOfId(first.mid(9)));
    IS("F2", state == 3 && !problems.has(first) && line(0) == QStringLiteral("Transfers|0|first.txt: tried again and cancelled"),
       QStringLiteral("tried again and cancelled, it is no problem any more: \"%1\", state %2").arg(line(0)).arg(state));
    block(true);
    const auto second = fails(QStringLiteral("/logs/events.csv"), QStringLiteral("events.csv"));
    connection.disconnect();
    (void)await([&] { return !connection.ready() && !connection.connecting(); });
    IS("F3", problems.has(second) && connects(), QStringLiteral("another connection, the failed transfer still a problem"));
    block(false);
    run(QStringLiteral("showProblems()"));
    settle(100);
    press(one("problemFix"));
    settle();
    IS("F3", problemRows().contains(QStringLiteral("events.csv: not tried again, the connection is another one now. Choose the file again.")) && !one("problemFix"),
       QStringLiteral("Try again says there why it cannot: \"%1\"").arg(problemRows().join(QStringLiteral(" / "))));
    transfers.clearFinished();
    settle();
    IS("42", problems.count() == 0, QStringLiteral("cleared, its problem goes"));
    // An upload stopped in the middle: the device's file is mixed until it is written whole, whoever gives up.
    const auto capture = app.deviceFiles().fileAt(app.deviceFiles().indexOfPath(QStringLiteral("/data/capture.bin")));
    const auto copy = QDir(folder).filePath(QStringLiteral("mixed/capture.bin"));
    QDir().mkpath(QFileInfo(copy).path());
    {
        QFile bytes(copy);
        IS("F2", bytes.open(QIODevice::WriteOnly) && bytes.write(QByteArray(capture.value(QStringLiteral("size")).toInt(), 'x')) > 0, QStringLiteral("a file of the same size"));
    }
    // Every connection begins at Read-only.
    provider.setAllowMutations(true);
    const int row = transfers.upload(QStringLiteral("/data/capture.bin"), capture.value(QStringLiteral("fileIndex")).toInt(), copy, QFileInfo(copy).path());
    (void)await([&] { return transfers.activeCount() == 0; });
    settle();
    const auto mixedKey = QStringLiteral("transfer:") + transfers.idAt(row);
    IS("42", transfers.stateAt(row) == 4 && problems.has(mixedKey), QStringLiteral("an upload over a file nobody has a record of is refused, and a problem"));
    // Read-only holds for a file too: no write to the device is begun again while changes are locked.
    const auto offers = [&] {
        show("transfers");
        settle(100);
        auto* anyway = one("deviceFileTransferWriteAnyway");
        const auto inTransfers = !anyway ? QStringLiteral("no button") : anyway->isEnabled() ? QStringLiteral("offered") : QStringLiteral("grey");
        if (anyway && !anyway->isEnabled())
            press(anyway);
        run(QStringLiteral("showProblems()"));
        settle(100);
        return inTransfers + QStringLiteral(", ") + (one("problemFix") ? text(one("problemFix")) : QStringLiteral("no fix"));
    };
    const auto unlocked = offers();
    int begun = 0;
    const auto counting = QObject::connect(&transfers, &QAbstractItemModel::dataChanged, &transfers, [&] { begun += transfers.stateAt(row) < 2; });
    provider.setAllowMutations(false);
    const auto locked = offers();
    run(QStringLiteral("fixProblem('%1')").arg(mixedKey));
    (void)await([&] { return transfers.activeCount() == 0; });
    QObject::disconnect(counting);
    IS("42", unlocked == QStringLiteral("offered, Try again") && locked == QStringLiteral("grey, no fix"),
       QStringLiteral("locked, neither Transfers nor Problems begins that write again: \"%1\", then \"%2\"").arg(unlocked, locked));
    IS("42", begun == 0 && transfers.stateAt(row) == 4 && problems.has(mixedKey),
       QStringLiteral("pressed and asked all the same, nothing goes to the device: %1 begun, state %2").arg(begun).arg(transfers.stateAt(row)));
    provider.setAllowMutations(true);
    const auto restored = offers();
    IS("42", restored == unlocked, QStringLiteral("allowed again, both are back: \"%1\"").arg(restored));
    // Written from its copy in a project, and stopped: the device's file is part old, part new until it is written whole, whoever gives up. Each way on asks first.
    transfers.clearFinished();
    settle();
    IS("42", !problems.has(mixedKey), QStringLiteral("cleared, that one goes: nothing of it was written"));
    auto& library = app.files();
    const auto inLoop = [&] {
        // In the window's own loop: a check that waits in steps of its own holds up every piece of a megabyte.
        QEventLoop loop;
        const auto over = QObject::connect(&transfers, &ux::DeviceFileTransfers::summaryChanged, &loop, [&] { if (transfers.activeCount() == 0) loop.quit(); });
        QTimer::singleShot(60000, &loop, &QEventLoop::quit);
        if (transfers.activeCount() > 0)
            loop.exec();
        QObject::disconnect(over);
        settle();
    };
    const auto capturePath = QStringLiteral("/data/capture.bin");
    QVariant begunProject;
    QMetaObject::invokeMethod(root, "activateProject", Q_RETURN_ARG(QVariant, begunProject), Q_ARG(QVariant, QDir(folder).filePath(QStringLiteral("Mixed/Mixed.tproj"))), Q_ARG(QVariant, true));
    const bool inProject = await([&] { return app.project().active() && !root->property("projectChanging").toBool(); }) && library.open(capturePath);
    inLoop();
    const auto local = library.deviceFolder() + capturePath;
    auto* content = app.openFiles().contentFor(local);
    IS("F2", inProject && content && await([&] { return content->loaded(); }) && (content->setEditing(true), content->overwrite(0, QByteArray("Z"))) && content->save().isEmpty(), QStringLiteral("a copy of it in a project, changed"));
    // Ordered and answered at once.
    const auto answers = [&] {
        return library.question().value(QStringLiteral("what")) == QStringLiteral("write") && library.answer(library.question().value(QStringLiteral("number")).toInt(), ux::TelemetryFiles::Write);
    };
    const auto last = [&] { return transfers.rowCount() - 1; };
    const auto stopped = [&](bool again, bool written) {
        bool asked = false;
        const auto stop = QObject::connect(&transfers, &QAbstractItemModel::dataChanged, &transfers, [&] {
            const auto at = transfers.index(last(), 0);
            using Role = ux::DeviceFileTransfers::Role;
            const bool writing = transfers.data(at, Role::StepRole).toInt() == int(ux::DeviceFileTransfers::Step::Write) && transfers.data(at, Role::ReceivedRole).toULongLong() > 0;
            if (!asked && transfers.data(at, Role::ActiveRole).toBool() && writing == written) {
                asked = true;
                transfers.cancel(last());
            }
        });
        const auto rows = transfers.rowCount();
        const bool waits = again ? transfers.retry(last(), true) && transfers.rowCount() == rows && transfers.activeCount() == 0 : library.write(capturePath, local);
        const bool went = waits && answers();
        (void)await([&] { return transfers.activeCount() == 0; });
        QObject::disconnect(stop);
        settle();
        return went && transfers.stateAt(last()) == 3;
    };
    const auto cancel = [&] { return library.question().isEmpty() || library.answer(library.question().value(QStringLiteral("number")).toInt(), ux::TelemetryFiles::Cancel); };
    // Transfers came forward with the write.
    const auto says = [&] { run(QStringLiteral("showProblems()")); settle(100); return problemRows().join(QStringLiteral(" / ")); };
    IS("F2", stopped(false, true) && transfers.outcomeAt(last()) == int(ux::DeviceFileTransfers::Outcome::Partial) && cancel() && says().contains(QStringLiteral("part old, part new")),
       QStringLiteral("cancelled in the middle of writing, Problems says what the device has now: \"%1\"").arg(says()));
    IS("F2", text(one("problemFix")) == QStringLiteral("Write again\u2026"), QStringLiteral("with the way on, by its name"));
    IS("F2", stopped(true, false) && cancel() && says().contains(QStringLiteral("part old, part new")),
       QStringLiteral("tried again, which asks, and cancelled before it wrote, it still says so: outcome %1").arg(transfers.outcomeAt(last())));
    QElapsedTimer writing;
    writing.start();
    press(one("problemFix"));
    const bool again = await([&] { return !library.question().isEmpty(); }) && transfers.activeCount() == 0 && answers();
    inLoop();
    IS("F2", again && await([&] { return !says().contains(QStringLiteral("part old, part new")); }), QStringLiteral("its link asks too; written whole, it is gone: state %1, 1 MiB in %2 ms").arg(transfers.stateAt(last())).arg(writing.elapsed()));
    transfers.clearFinished();
    settle();
    // 32: whose log it is, after the connection ended and after another was tried in vain.
    const auto owner = log.device();
    connection.disconnect();
    (void)await([&] { return !connection.ready() && !connection.connecting(); });
    settle();
    IS("32", !owner.isEmpty() && log.device() == owner, QStringLiteral("disconnected, it is still the log of \"%1\": \"%2\"").arg(owner, log.device()));
    run(QStringLiteral("connectionController.select('tcp', { host: '127.0.0.1', port: 1 }); connectionController.connectSelected()"));
    (void)await([&] { return !connection.ready() && !connection.connecting(); });
    settle();
    IS("32", window.title().contains(QStringLiteral("127.0.0.1")) || !run(QStringLiteral("deviceTitle")).toString().contains(owner), QStringLiteral("another device is tried in vain: \"%1\"").arg(run(QStringLiteral("deviceTitle")).toString()));
    IS("32", log.device() == owner, QStringLiteral("and it is the log of \"%1\" all the same: \"%2\"").arg(owner, log.device()));
    IS("32", connects() && log.device() == owner, QStringLiteral("connected again: \"%1\"").arg(log.device()));

    // ---- what is kept ----
    log.clear();
    log.append(Severity::Info, QStringLiteral("Test"), QStringLiteral("A line that no file keeps"));
    connection.disconnect();
    (void)await([&] { return !connection.ready() && !connection.connecting(); });
    const auto other = QDir(folder).filePath(QStringLiteral("other/other.tproj"));
    QMetaObject::invokeMethod(root, "activateProject", Q_RETURN_ARG(QVariant, done), Q_ARG(QVariant, other), Q_ARG(QVariant, true));
    IS("58", await([&] { return app.project().active() && !root->property("projectChanging").toBool() && QFileInfo(app.project().file()).completeBaseName() == QStringLiteral("other"); }) &&
                 (settle(200), lines(QStringLiteral("A line that no file keeps")).size() == 1),
       QStringLiteral("another project opened: the lines stay"));
    run(QStringLiteral("saveProject()"));
    settle(200);
    bool kept = false;
    unsigned looked = 0;
    for (QDirIterator files(QDir(folder).filePath(QStringLiteral("other")), QDir::Files, QDirIterator::Subdirectories); files.hasNext(); ++looked) {
        QFile inside(files.next());
        kept = kept || (inside.open(QIODevice::ReadOnly) && inside.readAll().contains("A line that no file keeps"));
    }
    IS("57", looked > 0 && !kept, QStringLiteral("and no file of the project keeps one, %1 looked at").arg(looked));

    std::printf("log and problems: %u checks, %u failed\n", checks, failed);
    return failed == 0;
}
