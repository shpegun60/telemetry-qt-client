// The Log says what happened, to what (LG-1, the designer's §7), in the real
// window over the emulated device: a project's watched values waiting for a
// device are one warning line with the paths in its list, and their
// resolution a line saying what changed; a Command run is one line naming
// it; a refused write one error line with the path, the value and the
// reason; a Service its request and its answer; and a line's severity never
// comes from its words. MIT.
#include "LogLines.hpp"
#include "App.hpp"
#include "project/ProjectPresentation.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <Telemetry/UX/EventLog.hpp>
#include <Telemetry/UX/Status.hpp>
#include <Telemetry/UX/WatchlistModel.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>
#include <QtCore/QThread>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <cstdio>
#include <functional>

namespace {
namespace ux = telemetry::ux;
using ux::LogModel;
using ux::Outcome;
using ux::ProblemsModel;
using ux::Severity;

bool await(const std::function<bool()>& done, int ms = 15000)
{
    QElapsedTimer deadline;
    deadline.start();
    while (!done() && deadline.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
    return done();
}

void settle(int ms = 150)
{
    QElapsedTimer time;
    time.start();
    while (time.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
}

QQuickItem* named(QQuickItem* root, const QString& name)
{
    if (!root)
        return nullptr;
    if (root->objectName() == name && root->isVisible())
        return root;
    for (auto* child : root->childItems())
        if (auto* found = named(child, name))
            return found;
    return nullptr;
}

QVariant call(QObject* object, const char* method, const QVariant& argument = {})
{
    QVariant result;
    if (object)
        QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, argument));
    return result;
}

QModelIndex byPath(QAbstractItemModel* model, const QString& path, const QModelIndex& parent = {})
{
    for (int row = 0; model && row < model->rowCount(parent); ++row) {
        const auto index = model->index(row, 0, parent);
        if (model->data(index, ux::EndpointModel::IsEndpointRole).toBool() &&
            model->data(index, ux::EndpointModel::PathRole).toString() == path)
            return index;
        if (const auto child = byPath(model, path, index); child.isValid())
            return child;
    }
    return {};
}

QModelIndex member(QAbstractItemModel* model, const QString& name)
{
    const auto root = model->index(0, 0);
    if (model->canFetchMore(root))
        model->fetchMore(root);
    for (int row = 0; row < model->rowCount(root); ++row) {
        const auto index = model->index(row, 0, root);
        if (model->data(index, ux::ValueModel::NameRole).toString() == name)
            return index;
    }
    return {};
}

QVariantMap binding(const QString& group, const QString& name)
{
    return {{QStringLiteral("group"), group}, {QStringLiteral("name"), name}};
}

QString role(const LogModel& log, int row, int which)
{
    return log.data(log.index(row), which).toString();
}

// A file of the window's QML as built into the program, for what it must not do.
// `holds`: what tells it from another file of that name.
QString builtInQml(const QString& name, const QString& holds)
{
    for (QDirIterator file(QStringLiteral(":/"), {name}, QDir::Files,
                           QDirIterator::Subdirectories);
         file.hasNext();) {
        QFile source(file.next());
        if (source.open(QIODevice::ReadOnly)) {
            const auto text = QString::fromUtf8(source.readAll());
            if (text.contains(holds))
                return text;
        }
    }
    return {};
}
} // namespace

bool runLogLinesCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder,
                      const QString& screenshot)
{
    Q_UNUSED(folder);
    unsigned passed = 0, failed = 0;
    const auto check = [&](bool ok, const char* what) {
        std::printf("log lines %s: %s\n", ok ? "PASS" : "FAIL", what);
        std::fflush(stdout);
        (ok ? passed : failed)++;
        return ok;
    };
    auto* root = app.root();
    auto& log = app.eventLog();
    auto& problems = app.problems();
    auto& provider = app.device();
    auto& connection = app.connection();
    window.resize(1360, 860);
    call(root, "showPanelByName", QStringLiteral("log"));
    settle(300);
    auto* logView = named(window.contentItem(), QStringLiteral("logView"));
    check(logView != nullptr, "the Log is shown");
    const auto shot = [&](const QString& suffix, int current) {
        if (screenshot.isEmpty())
            return true;
        if (logView) {
            QMetaObject::invokeMethod(logView, "choose", Q_ARG(QVariant, current));
            logView->forceActiveFocus();
        }
        settle(250);
        const QFileInfo file(screenshot);
        return window.grabWindow().save(file.dir().filePath(file.completeBaseName() + suffix));
    };
    // The glyph and the words a row of the real Log shows.
    const auto shownRow = [&](int row) -> QQuickItem* {
        // The row stands under the day of its events.
        auto* content = logView ? logView->property("contentItem").value<QQuickItem*>() : nullptr;
        for (auto* child : content ? content->childItems() : QList<QQuickItem*>{})
            if (auto* line = named(child, QStringLiteral("logRow")); line && line->property("index").toInt() == row)
                return line;
        return nullptr;
    };
    const auto glyphOf = [&](int row) {
        auto* line = named(shownRow(row), QStringLiteral("logLineSeverity"));
        return line ? line->property("name").toString() : QStringLiteral("<none>");
    };

    // 1. A project's watched values, restored while no device is connected:
    // one warning, one Log line, its list the paths - not a line per path.
    if (!check(app.project().active(), "a project is open"))
        return false;
    QVariantList fields;
    for (const auto& name : {QStringLiteral("Voltage"), QStringLiteral("Current"), QStringLiteral("Power"),
                             QStringLiteral("Counter")})
        fields << binding(QStringLiteral("measure"), name);
    for (const auto& name : {QStringLiteral("Signal01"), QStringLiteral("Signal02"), QStringLiteral("Signal03")})
        fields << binding(QStringLiteral("signals"), name);
    fields << binding(QStringLiteral("missing"), QStringLiteral("Field"));
    const QVariantMap saved{{QStringLiteral("watchlist"), QVariantMap{
        {QStringLiteral("version"), 1}, {QStringLiteral("intervalMs"), 1000},
        {QStringLiteral("mode"), QStringLiteral("readMany")}, {QStringLiteral("fields"), fields}}}};
    const QStringList waitingPaths{QStringLiteral("measure/Voltage"), QStringLiteral("measure/Current"),
                                   QStringLiteral("measure/Power"),   QStringLiteral("measure/Counter"),
                                   QStringLiteral("signals/Signal01"), QStringLiteral("signals/Signal02"),
                                   QStringLiteral("signals/Signal03"), QStringLiteral("missing/Field")};
    log.clear();
    const int startLines = log.count();
    check(!connection.ready() && app.projectPresentation().restore(saved), "the Watchlist is restored offline");
    settle();
    const auto problem = [&](int which) {
        for (int row = 0; row < problems.count(); ++row)
            if (problems.data(problems.index(row), ProblemsModel::KeyRole).toString() == QStringLiteral("project.watch"))
                return problems.data(problems.index(row), which).toString();
        return QString{};
    };
    check(problem(ProblemsModel::TextRole) == QStringLiteral("8 watched values wait for a device") &&
              problem(ProblemsModel::DetailRole).split(QLatin1Char('\n')) == waitingPaths,
          "Problems holds one warning, \"8 watched values wait for a device\", the 8 paths its list");
    check(log.count() == startLines + 1 && role(log, 0, LogModel::TextRole) == QStringLiteral("8 watched values wait for a device") &&
              role(log, 0, LogModel::SourceRole) == QStringLiteral("Watch") &&
              log.data(log.index(0), LogModel::SeverityRole).toInt() == Severity::Warning &&
              role(log, 0, LogModel::DetailRole).split(QLatin1Char('\n')) == waitingPaths,
          "the start-up warning is one Log line, the paths in its list");
    check(!log.text().contains(QStringLiteral(": waiting for a device")), "no Log line per path");
    check(glyphOf(0) == QStringLiteral("warning"), "the warning's row shows the warning glyph");
    check(shot(QStringLiteral("-startup.png"), 0), "screenshot: the start-up warning, its list open");

    // 2. The emulated device connects: a new line says what changed, a
    // warning since one value is not on it, and Problems keeps that one.
    auto* controller = root->findChild<QObject*>(QStringLiteral("connectionController"));
    QMetaObject::invokeMethod(controller, "select", Q_ARG(QVariant, QStringLiteral("emulated")), Q_ARG(QVariant, QVariantMap{}));
    QMetaObject::invokeMethod(controller, "connectSelected");
    const QString notOn = QStringLiteral("1 watched value is not on Emulated device");
    check(await([&] {
              return connection.ready() && problem(ProblemsModel::TextRole) == notOn;
          }),
          "the emulated device connects and takes the watched values");
    settle(300);
    int partial = -1;
    for (int row = 0; row < log.count(); ++row)
        if (role(log, row, LogModel::TextRole) == QStringLiteral("7 of 8 found on Emulated device · 1 is not on it"))
            partial = row;
    check(partial >= 0 && log.data(log.index(partial), LogModel::SeverityRole).toInt() == Severity::Warning &&
              role(log, partial, LogModel::SourceRole) == QStringLiteral("Watch") &&
              role(log, partial, LogModel::DetailRole) == QStringLiteral("missing/Field"),
          "its resolution says what changed: \"7 of 8 found on Emulated device · 1 is not on it\", the one left in its list");
    check(problems.keys(QStringLiteral("project.watch")).size() == 1 &&
              problem(ProblemsModel::DetailRole) == QStringLiteral("missing/Field"),
          "Problems keeps the one not found, in place");
    check(!log.text().contains(QStringLiteral("Resolved: ")) && !log.text().contains(QStringLiteral("waiting for a device")),
          "no line reads as if the values still waited");
    check(shot(QStringLiteral("-resolution.png"), partial), "screenshot: the resolution, its list open");
    // The one left leaves the Watchlist: Problems is empty of it, and a
    // line says so.
    auto* watched = qobject_cast<ux::WatchlistModel*>(provider.watchlist());
    int missingRow = -1;
    for (int row = 0; watched && row < watched->count(); ++row)
        if (watched->data(watched->index(row, 0), ux::WatchlistModel::NameRole) == QStringLiteral("missing/Field"))
            missingRow = row;
    if (missingRow >= 0)
        provider.removeWatch(missingRow);
    check(missingRow >= 0 && await([&] { return !problems.has(QStringLiteral("project.watch")); }, 5000) &&
              role(log, 0, LogModel::TextRole) ==
                  QStringLiteral("The watched values not on Emulated device left the Watchlist") &&
              log.data(log.index(0), LogModel::SeverityRole).toInt() == Severity::Info,
          "the value not found leaves the Watchlist: resolved, and a line says so");

    // 3. A Command run: one line naming it, its outcome; no pending line.
    provider.setAllowMutations(true);
    await([&] { return !provider.busy() && !provider.watchActive(); }, 5000);
    int before = log.count();
    check(provider.selectEndpoint(byPath(provider.endpoints(), QStringLiteral("control/Reset"))) &&
              provider.executeCommand(),
          "control/Reset runs");
    check(await([&] { return log.count() > before; }, 5000), "the Command is in the Log");
    settle(LogModel::progressThresholdMs + 300);
    check(log.count() == before + 1 && role(log, 0, LogModel::SourceRole) == QStringLiteral("Command") &&
              role(log, 0, LogModel::KindRole) == QStringLiteral("command") &&
              role(log, 0, LogModel::PathRole) == QStringLiteral("control/Reset") &&
              role(log, 0, LogModel::TextRole) == QStringLiteral("executed") &&
              log.data(log.index(0), LogModel::SeverityRole).toInt() == Severity::Info,
          "a Command run is one line: \"Command  control/Reset  executed\"");
    check(!log.text().contains(QStringLiteral("Command pending")) && !log.text().contains(QStringLiteral("executing…")),
          "no pending line for an operation under the threshold");
    check(glyphOf(0).isEmpty(), "an info line shows no severity glyph");
    check(shot(QStringLiteral("-command.png"), 0), "screenshot: after a Command run");

    // 4. A refused write: one error line naming the path, the value and why;
    // after the read that follows, what the device holds, in the same line.
    check(provider.selectEndpoint(byPath(provider.endpoints(), QStringLiteral("device/Config"))) && provider.refresh() &&
              await([&] { return !provider.busy(); }, 5000),
          "device/Config is read");
    before = log.count();
    const int errorsBefore = log.errorCount();
    const auto gain = member(provider.values(), QStringLiteral("Gain"));
    check(gain.isValid() && provider.setScalarText(gain, QStringLiteral("345")) && provider.apply(),
          "Gain = 345 is sent");
    check(await([&] { return log.count() > before && role(log, 0, LogModel::TextRole).contains(QStringLiteral("it holds")); },
                5000),
          "the refusal and what the device holds reach the Log");
    settle(300);
    check(log.count() == before + 1 && log.errorCount() == errorsBefore + 1 &&
              role(log, 0, LogModel::SourceRole) == QStringLiteral("Field") &&
              role(log, 0, LogModel::PathRole) == QStringLiteral("device/Config.Gain") &&
              role(log, 0, LogModel::ValuesRole) == QStringLiteral("= 345") &&
              role(log, 0, LogModel::TextRole).startsWith(QStringLiteral("refused · the device does not take this value · it holds ")) &&
              log.data(log.index(0), LogModel::SeverityRole).toInt() == Severity::Error,
          "a refused write is one error line: \"device/Config.Gain = 345  refused · the device does not take this value · it holds …\"");
    check(glyphOf(0) == QStringLiteral("error"), "the refused write's row shows the error glyph");
    check(shot(QStringLiteral("-refused.png"), 0), "screenshot: after a refused write");
    provider.cancelEdit();

    // 5. A Service: its request and its answer after the path.
    before = log.count();
    const bool scaleSelected = provider.selectEndpoint(byPath(provider.endpoints(), QStringLiteral("control/Scale")));
    check(scaleSelected && provider.setScalarText(member(provider.values(), QStringLiteral("value")), QStringLiteral("3")) &&
              provider.setScalarText(member(provider.values(), QStringLiteral("factor")), QStringLiteral("2.5")) &&
              provider.callService() && await([&] { return log.count() > before; }, 5000),
          "control/Scale is called");
    settle(200);
    check(log.count() == before + 1 && role(log, 0, LogModel::PathRole) == QStringLiteral("control/Scale") &&
              role(log, 0, LogModel::ValuesRole) == QStringLiteral("(3, 2.5) → 7.5") &&
              role(log, 0, LogModel::TextRole).startsWith(QStringLiteral("called · ")) &&
              role(log, 0, LogModel::SourceRole) == QStringLiteral("Service"),
          "a Service is one line: \"control/Scale (3, 2.5) → 7.5  called · … ms\"");

    // 6. No line from a regular expression: the severity follows the
    // outcome's kind through the window, whatever its words say; and the
    // window's own source decides nothing from the words.
    const auto told = [&](int result, const QString& words) {
        const QVariantMap outcome{{QStringLiteral("key"), QStringLiteral("check:%1").arg(result)},
                                  {QStringLiteral("source"), QStringLiteral("Command")},
                                  {QStringLiteral("kind"), QStringLiteral("command")},
                                  {QStringLiteral("path"), QStringLiteral("control/Reset")},
                                  {QStringLiteral("result"), result},
                                  {QStringLiteral("text"), words}};
        QMetaObject::invokeMethod(&provider, "operationOutcome", Q_ARG(QVariantMap, outcome));
        settle(50);
        return log.data(log.index(0), LogModel::SeverityRole).toInt();
    };
    check(told(int(Outcome::Done), QStringLiteral("failed refused error unknown rejected invalid timeout")) == Severity::Info &&
              told(int(Outcome::Refused), QStringLiteral("executed")) == Severity::Error &&
              told(int(Outcome::Unknown), QStringLiteral("written")) == Severity::Warning,
          "a line's severity is its outcome's kind, never its words");
    const auto windowQml = builtInQml(QStringLiteral("Main.qml"), QStringLiteral("ProjectProblems"));
    const auto viewerQml = builtInQml(QStringLiteral("ViewerDock.qml"), QStringLiteral("telemetry.viewer"));
    const auto source = windowQml + viewerQml;
    check(!windowQml.isEmpty() && !viewerQml.isEmpty() && !source.contains(QStringLiteral("writeOutcome")) &&
              !source.contains(QStringLiteral("commandOutcome")) && !source.contains(QStringLiteral("serviceOutcome")) &&
              !QRegularExpression(QStringLiteral(R"(/[^/\n]*\|[^/\n]*/i?\.test\()")).match(source).hasMatch(),
          "Main.qml and ViewerDock.qml read no outcome words and test none against a regular expression");

    // 7. Every waiting value on the device: the warning resolves with
    // "All 7 watched values found on Emulated device", an info.
    if (auto* disconnect = root->findChild<QObject*>(QStringLiteral("commandDisconnect")))
        QMetaObject::invokeMethod(disconnect, "trigger");
    else
        connection.disconnect();
    check(await([&] { return !connection.ready() && !connection.connecting(); }, 10000), "the device disconnects");
    fields.removeLast();
    const QVariantMap present{{QStringLiteral("watchlist"), QVariantMap{
        {QStringLiteral("version"), 1}, {QStringLiteral("intervalMs"), 1000},
        {QStringLiteral("mode"), QStringLiteral("readMany")}, {QStringLiteral("fields"), fields}}}};
    check(app.projectPresentation().restore(present) &&
              problem(ProblemsModel::TextRole) == QStringLiteral("7 watched values wait for a device") &&
              role(log, 0, LogModel::TextRole) == QStringLiteral("7 watched values wait for a device"),
          "seven values wait for a device: one warning, one line");
    QMetaObject::invokeMethod(controller, "select", Q_ARG(QVariant, QStringLiteral("emulated")), Q_ARG(QVariant, QVariantMap{}));
    QMetaObject::invokeMethod(controller, "connectSelected");
    check(await([&] { return connection.ready() && !problems.has(QStringLiteral("project.watch")); }),
          "the device connects again and has every one");
    int all = -1;
    for (int row = 0; row < log.count() && all < 0; ++row)
        if (role(log, row, LogModel::TextRole) == QStringLiteral("All 7 watched values found on Emulated device"))
            all = row;
    check(all >= 0 && log.data(log.index(all), LogModel::SeverityRole).toInt() == Severity::Info &&
              role(log, all, LogModel::SourceRole) == QStringLiteral("Watch"),
          "its resolution: \"All 7 watched values found on Emulated device\", an info");
    check(shot(QStringLiteral("-found.png"), all), "screenshot: every waiting value found");
    std::printf("log lines: %u passed, %u failed\n", passed, failed);
    return failed == 0;
}
