// What the device says for a person, in the program's own window over the emulated device's Rich model: actions/Reset and
// actions/SetSpeed want somebody asked first, in Details and in the Batch, and nothing is sent without Run; the meter's
// voltage, current, power and energy have as many digits after the point as it says, and every digit where they are
// copied. MIT.
#include "QuestionAndDecimals.hpp"
#include "AnswerQuestion.hpp"
#include "App.hpp"
#include <Telemetry/UX/DeviceFilesModel.hpp>
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <Telemetry/UX/WatchlistModel.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>
#include <QtCore/QThread>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <cstdio>
#include <functional>

namespace {
namespace ux = telemetry::ux;

bool await(const std::function<bool()>& done, int milliseconds = 10000)
{
    QElapsedTimer time;
    time.start();
    while (!done() && time.elapsed() < milliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
    return done();
}
void settle(int milliseconds = 150) { (void)await([] { return false; }, milliseconds); }

// The first one on show that is meant.
QQuickItem* shown(QQuickItem* from, const std::function<bool(QQuickItem*)>& meant)
{
    if (!from || !from->isVisible())
        return nullptr;
    if (meant(from))
        return from;
    for (auto* child : from->childItems())
        if (auto* found = shown(child, meant))
            return found;
    return nullptr;
}
QQuickItem* named(QQuickItem* from, const char* name)
{
    return shown(from, [name](QQuickItem* each) { return each->objectName() == QLatin1String(name); });
}
} // namespace

bool runQuestionAndDecimalsCheck(telemetry_client::App& app, QQuickWindow& window, const QString& screenshot)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool good, const QString& description) {
        if (!good)
            ++failed;
        std::printf("Question and decimals %s %u: %s\n", good ? "PASS" : "FAIL", ++checks, qPrintable(description));
        std::fflush(stdout);
        return good;
    };
#define REQUIRE(condition, text) do { if (!check(bool(condition), text)) return false; } while (false)
    const auto shot = [&](const char* name) {
        if (screenshot.isEmpty())
            return;
        settle(300);
        const QFileInfo file(screenshot);
        check(window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QLatin1Char('-') + QLatin1String(name) + QStringLiteral(".png"))),
              QStringLiteral("a picture of it, %1").arg(QLatin1String(name)));
    };
    window.resize(1360, 900);
    auto* root = app.root();
    auto& device = app.device();
    const auto evaluate = [&](const char* text) {
        QQmlExpression code(qmlContext(root), root, QString::fromLatin1(text));
        return code.evaluate();
    };
    auto* controller = root->findChild<QObject*>(QStringLiteral("connectionController"));
    auto* method = app.method(QStringLiteral("emulated"));
    auto* peer = method ? method->property("device").value<QObject*>() : nullptr;
    REQUIRE(controller && peer && peer->setProperty("profile", QStringLiteral("rich")), QStringLiteral("the emulated device serves its Rich model"));
    QMetaObject::invokeMethod(controller, "select", Q_ARG(QVariant, QStringLiteral("emulated")), Q_ARG(QVariant, QVariantMap{}));
    QMetaObject::invokeMethod(controller, "connectSelected");
    REQUIRE(await([&] { return app.connection().ready() && !app.connection().busy() && !app.deviceFiles().loading() && !device.busy(); }, 20000),
            QStringLiteral("it is connected"));

    // ---- Decimals ----
    const auto voltage = QStringLiteral("power/metrology/phaseA/Voltage"), power = QStringLiteral("power/metrology/phaseA/Power"),
               energy = QStringLiteral("power/metrology/Energy"), third = QStringLiteral("power/metrology/harmonics/phaseA/H3");
    evaluate("showPanelByName('watchlist')");
    REQUIRE(device.addWatchPaths({voltage, power, energy, third}).value(QStringLiteral("status")) == QStringLiteral("ok"), QStringLiteral("four values are watched"));
    auto* list = qobject_cast<ux::WatchlistModel*>(device.watchlist());
    const auto at = [&](const QString& path, int role) { return list->index(list->rowOfName(path), 0).data(role).toString(); };
    device.refreshWatch();
    REQUIRE(list && await([&] { return !device.watchPending() && at(third, ux::WatchlistModel::StatusRole) == QStringLiteral("Ok"); }), QStringLiteral("and read once"));
    settle(300);
    auto* watch = root->findChild<QQuickItem*>(QStringLiteral("watchlistPane"));
    REQUIRE(watch, QStringLiteral("the Watchlist is there"));
    const auto row = [&](const QString& path) {
        return shown(watch, [&](QQuickItem* each) { return each->property("drawnText").isValid() && each->property("name").toString() == path; });
    };
    const auto digits = [](const QString& text) { return text.contains(QLatin1Char('.')) ? text.size() - text.indexOf(QLatin1Char('.')) - 1 : 0; };
    const struct {
        const QString& path;
        int decimals;
        const char* looks;
    } all[]{{voltage, 1, "^2\\d\\d\\.\\d$"}, {power, 0, "^\\d{4}$"}, {energy, 2, "^1284\\.\\d\\d$"}, {third, -1, "^\\d+\\.\\d{3,}$"}};
    QVariantList rows;
    for (const auto& [path, decimals, looks] : all) {
        auto* line = row(path);
        REQUIRE(line, QStringLiteral("%1 has its row").arg(path));
        const auto drawn = line->property("drawnText").toString(), whole = line->property("shownText").toString();
        check(QRegularExpression(QLatin1String(looks)).match(drawn).hasMatch() && (decimals < 0 ? drawn == whole : digits(whole) > decimals),
              QStringLiteral("%1 is drawn as %2, and is %3").arg(path, drawn, whole));
        auto* tip = line->findChild<QObject*>(QStringLiteral("watchValueToolTip"));
        check(decimals < 0 || (tip && tip->property("text").toString().contains(whole)), QStringLiteral("its tooltip has the whole number"));
        rows.append(list->rowOfName(path));
    }
    QVariant table;
    QMetaObject::invokeMethod(watch, "tableText", Q_RETURN_ARG(QVariant, table), Q_ARG(QVariant, QVariant(rows)));
    bool copied = true;
    for (const auto& each : all)
        copied = copied && table.toString().contains(QLatin1Char('\t') + at(each.path, ux::WatchlistModel::ShownTextRole) + QLatin1Char('\t'));
    check(copied, QStringLiteral("copied as a table they are whole: %1").arg(table.toString().replace(QLatin1Char('\n'), QStringLiteral(" / ")).replace(QLatin1Char('\t'), QLatin1Char(' '))));
    shot("watchlist");

    // ---- The question ----
    evaluate("workspaceActions.allowChangesAction.trigger()");
    REQUIRE(device.allowMutations(), QStringLiteral("changes are allowed"));
    evaluate("showPanelByName('details')");
    auto* details = root->findChild<QQuickItem*>(QStringLiteral("detailsPanel"));
    const auto picks = [&](const char* path, const QHash<QString, QString>& with = {}) {
        auto* tree = qobject_cast<ux::EndpointModel*>(device.endpoints());
        if (!tree || !device.selectEndpoint(tree->indexOfPath(QLatin1String(path))) || !await([&] { return !device.busy(); }))
            return false;
        auto* values = qobject_cast<ux::ValueModel*>(device.values());
        for (auto each = with.begin(); each != with.end(); ++each)
            if (!values || !device.setScalarText(values->indexOfPath(each.key()), each.value()))
                return false;
        settle();
        return true;
    };
    // Once more, for what is picked already is not read by that.
    const auto reads = [&](const char* path) {
        const bool read = picks(path) && device.refresh() && await([&] { return !device.busy(); });
        return read ? device.values()->index(0, 0).data(ux::ValueModel::ValueRole).toString() : QString();
    };
    // Pressed as a person presses it; null where nobody is asked.
    const auto asks = [&](QQuickItem* panel, const char* button, const char* dialog) -> QObject* {
        auto* pressed = named(panel, button);
        if (!pressed || !pressed->isEnabled())
            return nullptr;
        QTest::mouseClick(&window, Qt::LeftButton, {}, pressed->mapToScene(QPointF(pressed->width() / 2, pressed->height() / 2)).toPoint());
        auto* question = panel->findChild<QObject*>(QLatin1String(dialog));
        return question && await([&] { return question->property("visible").toBool(); }, 2000) ? question : nullptr;
    };
    const auto said = [](QObject* question) {
        return question ? question->property("title").toString() + QStringLiteral(" / ") + question->property("sentence").toString().replace(QLatin1Char('\n'), QStringLiteral(" / "))
                        : QStringLiteral("(nobody is asked)");
    };
    const auto answer = [](QObject* question, const char* with) {
        return shown(question->property("footer").value<QQuickItem*>(), [with](QQuickItem* each) {
            return each->inherits("QQuickButton") && each->property("text").toString() == QLatin1String(with);
        });
    };
    const auto answers = [&](QObject* question, const char* with) {
        return answerQuestion(answer(question, with)) && await([&] { return !question->property("visible").toBool() && !device.busy() && !device.batchPending(); });
    };
    REQUIRE(reads("actions/Runs") == QStringLiteral("0") && reads("actions/Speed").startsWith(QStringLiteral("Normal")), QStringLiteral("the drive has not been used yet"));
    REQUIRE(picks("actions/SetSpeed", {{QStringLiteral("Speed"), QStringLiteral("2")}, {QStringLiteral("RampMs"), QStringLiteral("250")}}),
            QStringLiteral("a new speed is put together"));
    auto* question = asks(details, "executeButton", "detailsRepeatDialog");
    check(question && question->property("sentence") == QStringLiteral("The drive changes its speed at once.") &&
              question->property("title").toString().startsWith(QStringLiteral("Run SetSpeed on ")),
          QStringLiteral("Execute asks first, in the device's own words: %1").arg(said(question)));
    REQUIRE(question, QStringLiteral("somebody is asked"));
    // It opens under the pointer, where there is no telling which button comes to stand there.
    if (auto* run = answer(question, "Run"))
        QTest::mouseClick(&window, Qt::LeftButton, {}, run->mapToScene(QPointF(run->width() / 2, run->height() / 2)).toPoint());
    settle(100);
    check(question->property("visible").toBool() && !device.busy() && device.commandOutcome().isEmpty(), QStringLiteral("the second press of a double click is no answer"));
    shot("details");
    check(answers(question, "Cancel") && device.commandOutcome().isEmpty() && reads("actions/Runs") == QStringLiteral("0"), QStringLiteral("Cancel: nothing was sent"));
    REQUIRE(picks("actions/SetSpeed", {{QStringLiteral("Speed"), QStringLiteral("2")}, {QStringLiteral("RampMs"), QStringLiteral("250")}}),
            QStringLiteral("the same once more"));
    question = asks(details, "executeButton", "detailsRepeatDialog");
    check(question && answers(question, "Run") && reads("actions/Speed").startsWith(QStringLiteral("Fast")) && reads("actions/Runs") == QStringLiteral("1"),
          QStringLiteral("Run: it is sent once, with its values"));

    evaluate("showPanelByName('batch')");
    settle(300);
    auto* batch = root->findChild<QQuickItem*>(QStringLiteral("batchPane"));
    auto* folded = named(batch, "batchToggle");
    REQUIRE(batch && device.batchCount() == 0 && folded && folded->setProperty("checked", true), QStringLiteral("the Batch is there"));
    const auto added = device.addBatchPaths({QStringLiteral("actions/SetSpeed Speed=0 RampMs=100"), voltage, QStringLiteral("actions/Reset")});
    REQUIRE(added.value(QStringLiteral("status")) == QStringLiteral("ok") && device.batchCount() == 3, QStringLiteral("a Batch of two Commands and a voltage"));
    settle(300);
    question = asks(batch, "executeBatchButton", "batchRepeatDialog");
    check(question && question->property("sentence") ==
                          QStringLiteral("The device wants these confirmed first:\nactions/SetSpeed: The drive changes its speed at once.\n"
                                         "actions/Reset: The speed goes back to Normal, and the runs to 0."),
          QStringLiteral("it asks once for both: %1").arg(said(question)));
    REQUIRE(question, QStringLiteral("somebody is asked about the Batch"));
    shot("batch");
    const bool ran = answers(question, "Run") && reads("actions/Runs") == QStringLiteral("0") && reads("actions/Speed").startsWith(QStringLiteral("Normal"));
    check(ran && device.batchStatus().endsWith(QStringLiteral("3 of 3 done")), QStringLiteral("Run: both ran, in their order: %1").arg(device.batchStatus()));
    evaluate("showPanelByName('batch')");
    shot("batch-done");
    std::printf("Question and decimals: %u checks, %u failed\n", checks, failed);
    return failed == 0;
#undef REQUIRE
}
