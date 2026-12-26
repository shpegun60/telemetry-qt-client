// VL-1 in the client: the emulated device declares units, ranges and defaults
// (demo-device/BasicTree.hpp), and Details shows them - the unit beside each
// value in a slot of its own, the units of one table starting at one x, the
// range and default in the value's words, Details' header naming a Field's
// unit or range, and nothing where the device declares nothing. MIT.
#include "ValueLimitsCheck.hpp"
#include "App.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <Telemetry/UX/WatchLimits.hpp>
#include <Telemetry/UX/WatchValues.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QTemporaryDir>
#include <QtCore/QUrl>
#include <QtCore/QThread>
#include <QtGui/QGuiApplication>
#include <QtQml/QJSValue>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <cmath>
#include <cstdio>
#include <functional>
#include <utility>

namespace {
void settle(int milliseconds = 40)
{
    QElapsedTimer time;
    time.start();
    while (time.elapsed() < milliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
}

bool await(const std::function<bool()>& done, int milliseconds = 15000)
{
    QElapsedTimer time;
    time.start();
    while (!done() && time.elapsed() < milliseconds)
        settle(1);
    return done();
}

bool seen(QQuickItem* item)
{
    if (!item || !item->isVisible() || item->width() <= 0)
        return false;
    for (auto* at = item; at; at = at->parentItem())
        if (!at->isVisible() || at->opacity() <= 0)
            return false;
    return true;
}
} // namespace

bool runValueLimitsCheck(telemetry_client::App& app, QQuickWindow& window, const QString& screenshot)
{
    unsigned failed = 0;
    const auto check = [&](bool ok, const QString& description) {
        std::printf("value limits %s: %s\n", ok ? "PASS" : "FAIL", qPrintable(description));
        if (!ok)
            ++failed;
        return ok;
    };
    auto* root = app.root();
    auto* controller = root ? root->findChild<QObject*>(QStringLiteral("connectionController")) : nullptr;
    QMetaObject::invokeMethod(controller, "select", Q_ARG(QVariant, QStringLiteral("emulated")), Q_ARG(QVariant, QVariantMap{}));
    QMetaObject::invokeMethod(controller, "connectSelected");
    if (!check(controller && await([&] {
                   return app.connection().ready() && !app.connection().busy() && !app.deviceFiles().loading();
               }),
               QStringLiteral("the emulated device is connected and discovered")))
        return false;
    auto* views = root->findChild<QObject*>(QStringLiteral("workspaceViews"));
    QVariant shown;
    QMetaObject::invokeMethod(views, "show", Q_RETURN_ARG(QVariant, shown), Q_ARG(QVariant, QStringLiteral("details")));
    settle(200);

    auto& device = app.device();
    auto* endpoints = device.endpoints();
    const std::function<QModelIndex(const QModelIndex&, const QString&)> find =
        [&](const QModelIndex& parent, const QString& path) -> QModelIndex {
        for (int row = 0; endpoints && row < endpoints->rowCount(parent); ++row) {
            const auto index = endpoints->index(row, 0, parent);
            if (endpoints->data(index, telemetry::ux::EndpointModel::IsEndpointRole).toBool() &&
                endpoints->data(index, telemetry::ux::EndpointModel::PathRole).toString() == path)
                return index;
            if (const auto child = find(index, path); child.isValid())
                return child;
        }
        return {};
    };
    const auto choose = [&](const QString& path) {
        return device.selectEndpoint(find({}, path)) && device.refresh() && await([&] { return !device.busy(); });
    };
    auto* values = device.values();
    const auto roleOf = [&](const char* name) { return values ? values->roleNames().key(name, -1) : -1; };
    // A row of the values on show, by its path under the Field ("" the root).
    const auto row = [&](const QString& path) {
        QModelIndex index;
        QMetaObject::invokeMethod(values, "indexOfPath", Q_RETURN_ARG(QModelIndex, index), Q_ARG(QString, path));
        return index;
    };
    const auto text = [&](const QModelIndex& index, const char* role) { return index.data(roleOf(role)).toString(); };
    const auto header = [&] { return device.selectionInfo().value(QStringLiteral("limits")).toStringList(); };

    // A scalar Field with a unit: the value bare, the unit apart, the header.
    check(choose(QStringLiteral("measure/Voltage")), QStringLiteral("measure/Voltage is read in Details"));
    const auto voltage = row(QString());
    check(text(voltage, "unit") == QStringLiteral("V") && !text(voltage, "value").endsWith(QStringLiteral(" V")),
          QStringLiteral("Voltage's unit is V, in its own slot, not in the value (\"%1\", unit \"%2\")")
              .arg(text(voltage, "value"), text(voltage, "unit")));
    check(header() == QStringList{QStringLiteral("unit V")},
          QStringLiteral("Details' header says \"unit V\" (%1)").arg(header().join(QStringLiteral(" · "))));
    check(text(voltage, "limitsHint").isEmpty(), QStringLiteral("a unit alone gives no range line"));

    // Nothing declared: nothing said.
    check(choose(QStringLiteral("measure/Counter")), QStringLiteral("measure/Counter is read"));
    const auto counter = row(QString());
    check(text(counter, "unit").isEmpty() && text(counter, "limitsHint").isEmpty() && header().isEmpty(),
          QStringLiteral("Counter declares nothing and shows nothing"));

    // A struct's members, each with its own unit, range and default.
    check(choose(QStringLiteral("device/Config")), QStringLiteral("device/Config is read in Details"));
    const auto gain = row(QStringLiteral("Gain")), period = row(QStringLiteral("SamplePeriodMs")),
               enabled = row(QStringLiteral("Enabled"));
    check(text(gain, "unit") == QStringLiteral("V/V") &&
              text(gain, "limitsHint") == QStringLiteral("Range 0 to 10 V/V · step 0.5 · default 1"),
          QStringLiteral("Gain: unit V/V, \"%1\"").arg(text(gain, "limitsHint")));
    check(text(period, "unit") == QStringLiteral("ms") &&
              text(period, "limitsHint") == QStringLiteral("Range 1 to 60000 ms · step 10 · default 100"),
          QStringLiteral("SamplePeriodMs: unit ms, \"%1\"").arg(text(period, "limitsHint")));
    check(text(enabled, "unit").isEmpty() && text(enabled, "limitsHint") == QStringLiteral("Default true"),
          QStringLiteral("Enabled: no unit, \"%1\"").arg(text(enabled, "limitsHint")));
    check(gain.data(roleOf("beyond")).toInt() == 0 && text(gain, "beyondWords").isEmpty(),
          QStringLiteral("a value inside its range is not marked"));
    // VL-2: the editors step by the device's step, held to the range.
    const auto stepped = [&](const QModelIndex& index, const QString& from, int direction) {
        QString result;
        QMetaObject::invokeMethod(values, "limitsStepped", Q_RETURN_ARG(QString, result), Q_ARG(QModelIndex, index),
                                  Q_ARG(QString, from), Q_ARG(int, direction));
        return result;
    };
    check(stepped(gain, QStringLiteral("1"), 1) == QStringLiteral("1.5") &&
              stepped(gain, QStringLiteral("9.8"), 1) == QStringLiteral("10") &&
              stepped(period, QStringLiteral("100"), -1) == QStringLiteral("90") &&
              stepped(period, QStringLiteral("5"), -1) == QStringLiteral("1") &&
              stepped(enabled, QStringLiteral("true"), 1).isEmpty(),
          QStringLiteral("Up and Down step Gain by 0.5 and SamplePeriodMs by 10, never past the range (\"%1\", \"%2\")")
              .arg(stepped(gain, QStringLiteral("1"), 1), stepped(period, QStringLiteral("100"), -1)));

    // On screen: the units in their slots, starting at one x.
    settle(300);
    // Delegates are found through the visual tree: a table's rows have no
    // QObject parent to find them by.
    QList<QQuickItem*> units;
    const std::function<void(QQuickItem*)> visit = [&](QQuickItem* item) {
        if (!item->isVisible())
            return;
        if (item->objectName() == QStringLiteral("valueUnit") && seen(item) &&
            !item->property("text").toString().isEmpty())
            units << item;
        for (auto* child : item->childItems())
            visit(child);
    };
    visit(window.contentItem());
    QStringList words;
    for (auto* item : units)
        words << item->property("text").toString();
    check(words.contains(QStringLiteral("V/V")) && words.contains(QStringLiteral("ms")),
          QStringLiteral("Details shows the units beside the values (%1)").arg(words.join(QStringLiteral(", "))));
    bool aligned = units.size() >= 2;
    for (auto* item : units)
        aligned = aligned && std::abs(item->mapToScene(QPointF(0, 0)).x() - units.front()->mapToScene(QPointF(0, 0)).x()) < 0.5;
    check(aligned, QStringLiteral("the units of one table start at one x"));

    // A request starts at the device's defaults, zero elsewhere (UX-8).
    // A Service is selected, not read: its request is what Details shows.
    check(device.selectEndpoint(find({}, QStringLiteral("control/Scale"))), QStringLiteral("control/Scale is selected in Details"));
    settle(200);
    check(text(row(QStringLiteral("factor")), "editorText") == QStringLiteral("1") &&
              text(row(QStringLiteral("value")), "editorText") == QStringLiteral("0"),
          QStringLiteral("Scale's request starts at factor 1, its default, and value 0 (\"%1\", \"%2\")")
              .arg(text(row(QStringLiteral("factor")), "editorText"), text(row(QStringLiteral("value")), "editorText")));
    // The defaults are where the request starts, not a draft: leaving it asks
    // nothing until a value changes, and nothing again once it is back.
    check(!device.selectionRequiresDiscard(), QStringLiteral("Scale at its defaults is no draft to discard"));
    device.setAllowMutations(true);
    check(device.setScalarText(row(QStringLiteral("factor")), QStringLiteral("3")) && device.selectionRequiresDiscard(),
          QStringLiteral("factor changed to 3 is a draft that leaving would discard"));
    check(device.setScalarText(row(QStringLiteral("factor")), QStringLiteral("1")) && !device.selectionRequiresDiscard(),
          QStringLiteral("factor back at its default 1 asks nothing again"));
    // The Batch takes items while changes are allowed.
    const auto scaled = device.addBatchPaths({QStringLiteral("control/Scale")});
    if (scaled.value(QStringLiteral("items")).toList().isEmpty())
        std::printf("  addBatchPaths: %s\n", qPrintable(scaled.value(QStringLiteral("message")).toString()));
    const auto items = scaled.value(QStringLiteral("items")).toList();
    const auto what = items.isEmpty() ? QString() : items.front().toMap().value(QStringLiteral("what")).toString();
    check(what == QStringLiteral("control/Scale, with value 0 and factor 1"),
          QStringLiteral("the Batch's Scale item starts at the defaults too (\"%1\")").arg(what));
    device.clearBatch();

    // VL-3 (7): the answer has its own unit and range, before a call and after
    // one; past the range it is marked as any reading is.
    {
        auto* answers = device.responses();
        const auto answer = [&] {
            QModelIndex index;
            QMetaObject::invokeMethod(answers, "indexOfPath", Q_RETURN_ARG(QModelIndex, index), Q_ARG(QString, QStringLiteral("result")));
            return index;
        };
        check(text(answer(), "unit") == QStringLiteral("V") && text(answer(), "limitsHint") == QStringLiteral("Range 0 to 300 V") &&
                  text(answer(), "value") == QStringLiteral("\u2013"),
              QStringLiteral("Scale's answer is in V, \"%1\", before any call").arg(text(answer(), "limitsHint")));
        const auto call = [&](const QString& value, const QString& factor) {
            return device.setScalarText(row(QStringLiteral("value")), value) &&
                   device.setScalarText(row(QStringLiteral("factor")), factor) && device.callService() &&
                   await([&] { return !device.busy(); });
        };
        const bool scaled = call(QStringLiteral("230"), QStringLiteral("1.5"));
        check(scaled && text(answer(), "value") == QStringLiteral("345") &&
                  text(answer(), "unit") == QStringLiteral("V") && answer().data(roleOf("beyond")).toInt() == 1 &&
                  text(answer(), "beyondWords") == QStringLiteral("Above the device's range, 0 to 300 V"),
              QStringLiteral("230 V by 1.5 answers %1 %2: \"%3\"")
                  .arg(text(answer(), "value"), text(answer(), "unit"), text(answer(), "beyondWords")));
        settle(300);
        if (!screenshot.isEmpty()) {
            QString shot = screenshot;
            shot.insert(shot.lastIndexOf(QLatin1Char('.')) < 0 ? shot.size() : shot.lastIndexOf(QLatin1Char('.')),
                        QStringLiteral("-answer"));
            window.grabWindow().save(shot);
        }
        check(call(QStringLiteral("230"), QStringLiteral("1")) && answer().data(roleOf("beyond")).toInt() == 0,
              QStringLiteral("230 V by 1 is inside the range: no mark"));
    }
    device.setAllowMutations(false);
    check(choose(QStringLiteral("device/Config")), QStringLiteral("device/Config is read in Details again"));

    // A value past the range is refused before anything is sent, in the
    // device's words; Reset to default puts the default into the draft.
    device.setAllowMutations(true);
    settle(200);
    QQuickItem *gainCell = nullptr, *details = nullptr;
    const std::function<void(QQuickItem*)> look = [&](QQuickItem* item) {
        if (!item->isVisible())
            return;
        if (item->objectName() == QStringLiteral("detailsPanel"))
            details = item;
        if (item->objectName() == QStringLiteral("valueCell") && item->property("name").toString() == QStringLiteral("Gain"))
            gainCell = item;
        for (auto* child : item->childItems())
            look(child);
    };
    look(window.contentItem());
    QVariant refused;
    if (gainCell) {
        QMetaObject::invokeMethod(gainCell, "check", Q_ARG(QVariant, QStringLiteral("20")));
        QMetaObject::invokeMethod(gainCell, "whyInvalid", Q_RETURN_ARG(QVariant, refused));
    }
    check(gainCell && gainCell->property("invalid").toBool() &&
              refused.toString() == QStringLiteral("Enter a number from 0 to 10 V/V.") && !device.editing(),
          QStringLiteral("20 for Gain is refused before sending: \"%1\", no draft opened").arg(refused.toString()));
    if (gainCell)
        QMetaObject::invokeMethod(gainCell, "check", Q_ARG(QVariant, QStringLiteral("2.5")));
    settle(100);
    check(gainCell && !gainCell->property("invalid").toBool() && device.editing() &&
              text(row(QStringLiteral("Gain")), "editorText") == QStringLiteral("2.5"),
          QStringLiteral("2.5 for Gain is taken into the draft"));
    QVariant reset;
    if (details) {
        // The menu's action, as Shift+F10 or a right click would run it.
        auto* tree = [&]() -> QQuickItem* {
            QQuickItem* found = nullptr;
            const std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
                if (!found && item->objectName() == QStringLiteral("valueTree"))
                    found = item;
                for (auto* child : item->childItems())
                    walk(child);
            };
            walk(details);
            return found;
        }();
        int gainAt = -1;
        for (int at = 0; tree && at < 16 && gainAt < 0; ++at) {
            QQuickItem* cell = nullptr;
            QMetaObject::invokeMethod(tree, "itemAtCell", Q_RETURN_ARG(QQuickItem*, cell), Q_ARG(QPoint, QPoint(0, at)));
            if (cell && cell->property("name").toString() == QStringLiteral("Gain"))
                gainAt = at;
        }
        if (tree && gainAt >= 0)
            QMetaObject::invokeMethod(details, "resetToDefault", Q_RETURN_ARG(QVariant, reset), Q_ARG(QVariant, QVariant::fromValue(tree)),
                                      Q_ARG(QVariant, gainAt), Q_ARG(QVariant, QStringLiteral("1")));
    }
    settle(100);
    // 1 is also the value read, so the draft holds nothing unsent after it.
    check(reset.toBool() && text(row(QStringLiteral("Gain")), "editorText") == QStringLiteral("1"),
          QStringLiteral("Reset to default puts 1 back into Gain (\"%1\", reset %2)")
              .arg(text(row(QStringLiteral("Gain")), "editorText"))
              .arg(reset.toString()));
    device.cancelEdit();

    // The Watchlist: the unit in its slot beside the reading, the range line
    // in the row's facts, and 20 refused before any write.
    QMetaObject::invokeMethod(views, "show", Q_RETURN_ARG(QVariant, shown), Q_ARG(QVariant, QStringLiteral("watch")));
    const auto added = device.addWatchPaths({QStringLiteral("device/Config.Gain"), QStringLiteral("measure/Voltage"),
                                             QStringLiteral("measure/Counter")});
    device.refreshWatch();
    auto* watch = device.watchlist();
    const auto watchRoleOf = [&](const char* name) { return watch ? watch->roleNames().key(name, -1) : -1; };
    int gainWatch = -1, voltageWatch = -1;
    check(added.value(QStringLiteral("added")).toInt() == 3 && await([&] {
              if (!watch)
                  return false;
              for (int at = 0; at < watch->rowCount(); ++at) {
                  const auto name = watch->index(at, 0).data(watchRoleOf("name")).toString();
                  if (name == QStringLiteral("device/Config.Gain"))
                      gainWatch = at;
                  if (name == QStringLiteral("measure/Voltage"))
                      voltageWatch = at;
              }
              return gainWatch >= 0 && voltageWatch >= 0 &&
                     watch->index(gainWatch, 0).data(watchRoleOf("status")).toString() == QStringLiteral("Ok");
          }),
          QStringLiteral("Gain, Voltage and Counter are watched and read"));
    const auto watchText = [&](int at, const char* role) { return watch && at >= 0 ? watch->index(at, 0).data(watchRoleOf(role)).toString() : QString(); };
    check(watchText(gainWatch, "unit") == QStringLiteral("V/V") &&
              watchText(gainWatch, "limitsHint") == QStringLiteral("Range 0 to 10 V/V · step 0.5 · default 1") &&
              watchText(voltageWatch, "unit") == QStringLiteral("V") && watchText(gainWatch, "rangeStatus").isEmpty(),
          QStringLiteral("the Watchlist's rows carry the device's unit and range (\"%1\")").arg(watchText(gainWatch, "limitsHint")));
    check(device.watchEditStep(gainWatch, QStringLiteral("2"), 1) == QStringLiteral("2.5") &&
              device.watchEditStep(gainWatch, QStringLiteral("0.2"), -1) == QStringLiteral("0") &&
              device.watchEditStep(voltageWatch, QStringLiteral("230"), 1).isEmpty(),
          QStringLiteral("the Watchlist's editor steps Gain by 0.5 and leaves Voltage, which has no step (\"%1\")")
              .arg(device.watchEditStep(gainWatch, QStringLiteral("2"), 1)));
    const auto preview = device.watchEditPreview(gainWatch, QStringLiteral("20"));
    check(preview.value(QStringLiteral("error")).toString() == QStringLiteral("Enter a number from 0 to 10 V/V."),
          QStringLiteral("20 typed into Gain's row is refused before any write: \"%1\"")
              .arg(preview.value(QStringLiteral("error")).toString()));
    check(device.watchEditPreview(gainWatch, QStringLiteral("2.5")).value(QStringLiteral("error")).toString().isEmpty(),
          QStringLiteral("2.5 typed into Gain's row is taken"));
    settle(400);
    QStringList watchUnits;
    const std::function<void(QQuickItem*)> watchLook = [&](QQuickItem* item) {
        if (!item->isVisible())
            return;
        if (item->objectName() == QStringLiteral("watchValueUnit") && seen(item))
            watchUnits << item->property("text").toString();
        for (auto* child : item->childItems())
            watchLook(child);
    };
    watchLook(window.contentItem());
    check(watchUnits.contains(QStringLiteral("V/V")) && watchUnits.contains(QStringLiteral("V")),
          QStringLiteral("the Watchlist shows the units beside the readings (%1)").arg(watchUnits.join(QStringLiteral(", "))));
    if (!screenshot.isEmpty()) {
        QString list = screenshot;
        list.insert(list.lastIndexOf(QLatin1Char('.')) < 0 ? list.size() : list.lastIndexOf(QLatin1Char('.')),
                    QStringLiteral("-watchlist"));
        window.grabWindow().save(list);
    }

    // VL-3 V1: a reading past the device's own range is one grouped warning
    // in Problems - raised at once, resolved only when none has been out for
    // 2 s - and the row says "Above range". The emulator's Current is held
    // to 0 to 10 A; 12 A is past it.
    {
        auto* problems = root->property("problemsModel").value<QObject*>();
        auto* emulated = app.method(QStringLiteral("emulated"));
        auto* peer = emulated ? emulated->property("device").value<QObject*>() : nullptr;
        const auto has = [&] {
            bool raised = false;
            if (problems)
                QMetaObject::invokeMethod(problems, "has", Q_RETURN_ARG(bool, raised), Q_ARG(QString, QStringLiteral("watch.range")));
            return raised;
        };
        const auto problemText = [&] {
            const auto model = qobject_cast<QAbstractItemModel*>(problems);
            for (int at = 0; model && at < model->rowCount(); ++at) {
                const auto index = model->index(at, 0);
                if (index.data(model->roleNames().key("key", -1)).toString() == QStringLiteral("watch.range"))
                    return index.data(model->roleNames().key("text", -1)).toString();
            }
            return QString();
        };
        check(problems && peer && !has(), QStringLiteral("nothing is out of range before Current is raised"));
        device.addWatchPaths({QStringLiteral("measure/Current")});
        device.startWatch();
        int currentWatch = -1;
        check(await([&] {
                  for (int at = 0; watch && at < watch->rowCount(); ++at)
                      if (watch->index(at, 0).data(watchRoleOf("name")).toString() == QStringLiteral("measure/Current"))
                          currentWatch = at;
                  return currentWatch >= 0 && watchText(currentWatch, "status") == QStringLiteral("Ok");
              }),
              QStringLiteral("measure/Current is watched and read"));
        if (peer)
            peer->setProperty("current", 12.0);
        check(await([&] { return has() && watchText(currentWatch, "rangeStatus") == QStringLiteral("Above range"); }, 5000),
              QStringLiteral("12 A raises \"watch.range\" and the row says Above range (\"%1\")").arg(problemText()));
        check(problemText() == QStringLiteral("1 watched value is outside its device's range"),
              QStringLiteral("the warning says how many in words: \"%1\"").arg(problemText()));
        // What the row draws, not only what the model says: the Status word.
        const auto rangeBeyond = [&] {
            const auto* watch = device.watch();
            const auto* limits = watch ? watch->limits() : nullptr;
            return limits ? limits->rangeBeyond() : QStringList{};
        };
        const auto drawn = [&] {
            QStringList words;
            const std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
                if (!item->isVisible())
                    return;
                if (item->objectName() == QStringLiteral("watchRowStatus") && seen(item))
                    words << item->property("text").toString();
                for (auto* child : item->childItems())
                    walk(child);
            };
            walk(window.contentItem());
            return words;
        };
        check(await([&] { return drawn().contains(QStringLiteral("Above range")); }, 3000),
              QStringLiteral("the Watchlist row draws \"Above range\" (%1)").arg(drawn().join(QStringLiteral(", "))));
        const auto paths = rangeBeyond();
        check(paths == QStringList{QStringLiteral("measure/Current")},
              QStringLiteral("the provider names the value past its range (%1)").arg(paths.join(QStringLiteral(", "))));
        if (!screenshot.isEmpty()) {
            settle(500);
            QString shot = screenshot;
            shot.insert(shot.lastIndexOf(QLatin1Char('.')) < 0 ? shot.size() : shot.lastIndexOf(QLatin1Char('.')),
                        QStringLiteral("-range-problem"));
            window.grabWindow().save(shot);
        }
        if (peer)
            peer->setProperty("current", 2.0);
        check(await([&] { return rangeBeyond().isEmpty(); }, 5000),
              QStringLiteral("back at 2 A, nothing is past its range"));
        settle(1000);
        check(has(), QStringLiteral("the warning holds for 2 s after the reading is back"));
        check(await([&] { return !has(); }, 5000), QStringLiteral("then it resolves"));

        // The Plot's limit lines: the range the device declares for Current,
        // and the limits set on its Watchlist row, taken in by "Fit values to
        // limits"; the Plot's own switch, which a project keeps.
        auto* curves = device.watchTraces();
        QString refusal = QStringLiteral("?");
        if (curves)
            QMetaObject::invokeMethod(curves, "plot", Q_RETURN_ARG(QString, refusal), Q_ARG(QString, QStringLiteral("measure/Current")));
        const auto limited = device.setWatchLimits({currentWatch}, 1.0, 5.0);
        check(refusal.isEmpty() && limited.value(QStringLiteral("status")).toString() == QStringLiteral("ok"),
              QStringLiteral("Current is plotted, with limits 1 to 5 on its Watchlist row (%1%2)")
                  .arg(refusal, limited.value(QStringLiteral("message")).toString()));
        QMetaObject::invokeMethod(views, "show", Q_RETURN_ARG(QVariant, shown), Q_ARG(QVariant, QStringLiteral("plot")));
        QQuickItem* plot = nullptr;
        const std::function<void(QQuickItem*)> findPlot = [&](QQuickItem* item) {
            if (!item->isVisible())
                return;
            if (!plot && item->objectName() == QStringLiteral("plotView") && seen(item))
                plot = item;
            for (auto* child : item->childItems())
                findPlot(child);
        };
        await([&] { findPlot(window.contentItem()); return plot != nullptr; }, 5000);
        const auto lines = [&] {
            QStringList words;
            for (const auto& line : plot ? plot->property("limitLines").toList() : QVariantList())
                words << line.toMap().value(QStringLiteral("words")).toString();
            return words;
        };
        if (peer)
            for (const double amperes : {3.0, 6.5, 4.0, 2.0}) {
                peer->setProperty("current", amperes);
                settle(1100);
            }
        check(plot && plot->property("limitsKnown").toBool() && plot->property("valueAuto").toBool(),
              QStringLiteral("the Plot shows Current and knows its bounds; Auto still fits the readings"));
        if (plot)
            QMetaObject::invokeMethod(plot, "fitLimits");
        const QStringList wanted{QStringLiteral("max 10 A"), QStringLiteral("high limit 5 A"), QStringLiteral("low limit 1 A"),
                                 QStringLiteral("min 0 A")};
        check(await([&] { return lines() == wanted; }, 3000),
              QStringLiteral("Fit values to limits shows the device's range and the limits (%1)").arg(lines().join(QStringLiteral(", "))));
        if (!screenshot.isEmpty()) {
            settle(300);
            QString shot = screenshot;
            shot.insert(shot.lastIndexOf(QLatin1Char('.')) < 0 ? shot.size() : shot.lastIndexOf(QLatin1Char('.')),
                        QStringLiteral("-plot-limits"));
            window.grabWindow().save(shot);
        }
        // What the workspace keeps of the live Plot is this map, whole.
        const auto kept = [&] {
            QVariantMap state;
            if (curves)
                QMetaObject::invokeMethod(curves, "capture", Q_RETURN_ARG(QVariantMap, state));
            return state;
        };
        check(curves && curves->setProperty("showLimits", false) && await([&] { return lines().isEmpty(); }, 3000) &&
                  kept().value(QStringLiteral("showLimits")) == QVariant(false),
              QStringLiteral("Show limit lines off: none is drawn, and the project keeps the choice"));
        if (curves) {
            curves->setProperty("showLimits", true);
            QMetaObject::invokeMethod(curves, "unplot", Q_ARG(QString, QStringLiteral("measure/Current")));
        }
        device.setWatchLimits({currentWatch}, QVariant(), QVariant());
        device.stopWatch();
        QMetaObject::invokeMethod(views, "show", Q_RETURN_ARG(QVariant, shown), Q_ARG(QVariant, QStringLiteral("details")));
        settle(200);
    }

    // The Plot: a watched value's unit for its chip and Measure row.
    auto* traces = device.watchTraces();
    QString voltageUnit;
    if (traces)
        QMetaObject::invokeMethod(traces, "unit", Q_RETURN_ARG(QString, voltageUnit), Q_ARG(QString, QStringLiteral("measure/Voltage")));
    QString counterUnit = QStringLiteral("?");
    if (traces)
        QMetaObject::invokeMethod(traces, "unit", Q_RETURN_ARG(QString, counterUnit), Q_ARG(QString, QStringLiteral("measure/Counter")));
    check(voltageUnit == QStringLiteral("V") && counterUnit.isEmpty(),
          QStringLiteral("the Plot knows Voltage in V and Counter bare (\"%1\", \"%2\")").arg(voltageUnit, counterUnit));

    // The Device tree: a Field's unit from the device, its range line for
    // the tooltip.
    const auto hintOf = [&](const QString& path) {
        const auto index = find({}, path);
        return index.isValid() ? endpoints->data(index, endpoints->roleNames().key("limitsHint", -1)).toString() : QStringLiteral("?");
    };
    const auto unitOf = [&](const QString& path) {
        const auto index = find({}, path);
        return index.isValid() ? endpoints->data(index, endpoints->roleNames().key("unit", -1)).toString() : QStringLiteral("?");
    };
    check(unitOf(QStringLiteral("measure/Voltage")) == QStringLiteral("V") &&
              hintOf(QStringLiteral("measure/Voltage")) == QStringLiteral("Unit V"),
          QStringLiteral("the Device tree's Voltage: unit V, tooltip line \"%1\"").arg(hintOf(QStringLiteral("measure/Voltage"))));
    check(hintOf(QStringLiteral("demo/adc/channel1/Gain")) == QStringLiteral("Range 0 to 10 · default 1"),
          QStringLiteral("the Device tree's demo Gain: \"%1\"").arg(hintOf(QStringLiteral("demo/adc/channel1/Gain"))));
    check(hintOf(QStringLiteral("measure/Counter")).isEmpty() && unitOf(QStringLiteral("measure/Counter")).isEmpty(),
          QStringLiteral("the Device tree's Counter says nothing it was not told"));

    // VL-3 (the designer's spec, doc/LIMITS_IN_EVERY_VIEW.md): every path that
    // sends a value holds it to the device's range; a value's properties; a
    // branch reset to its defaults.
    device.setAllowMutations(true);
    const auto refusedAdd = device.addBatchPaths({QStringLiteral("device/Config Gain=20")});
    check(refusedAdd.value(QStringLiteral("added")).toInt() == 0 && device.batchCount() == 0 &&
              refusedAdd.value(QStringLiteral("message")).toString().contains(QStringLiteral("Gain takes 0 to 10 V/V, not 20.")),
          QStringLiteral("the Batch's \"+\" row refuses Gain=20 in the range's words, nothing added (\"%1\")")
              .arg(refusedAdd.value(QStringLiteral("message")).toString()));
    check(!device.writeWatch(gainWatch, QStringLiteral("20")) &&
              device.watchWriteOutcome().contains(QStringLiteral("Not written: device/Config.Gain = 20. Enter a number from 0 to 10 V/V.")),
          QStringLiteral("the Watchlist's write of 20 to Gain is refused before anything is sent (\"%1\")").arg(device.watchWriteOutcome()));
    const auto properties = device.valueProperties(QStringLiteral("device/Config.Gain"));
    check(properties.value(QStringLiteral("range")).toString() == QStringLiteral("0 to 10 V/V") &&
              properties.value(QStringLiteral("step")).toString() == QStringLiteral("0.5 V/V") &&
              properties.value(QStringLiteral("defaultWords")).toString() == QStringLiteral("1 V/V"),
          QStringLiteral("Gain's properties: range, step and default as the device declares them"));
    check(choose(QStringLiteral("device/Config")), QStringLiteral("device/Config is read for the branch reset"));
    const auto before = device.defaultsUnder(QString());
    check(before.value(QStringLiteral("declared")).toInt() == 3,
          QStringLiteral("Config's root declares 3 defaults (%1)").arg(before.value(QStringLiteral("declared")).toInt()));
    check(device.setScalarText(row(QStringLiteral("Gain")), QStringLiteral("2")) &&
              device.defaultsUnder(QString()).value(QStringLiteral("differing")).toInt() == before.value(QStringLiteral("differing")).toInt() + 1,
          QStringLiteral("Gain set to 2 in the draft differs from its default"));
    // The line under Details' table says what the press does, and does it: the draft alone changes.
    auto* bar = root->findChild<QQuickItem*>(QStringLiteral("detailsDefaultsButton"));
    auto* note = root->findChild<QQuickItem*>(QStringLiteral("defaultsNote"));
    const auto saysOf = [](const QQuickItem* item) { return item ? item->property("text").toString() : QString(); };
    const bool offered = bar && note && await([&] {
        return bar->isVisible() && bar->isEnabled() && saysOf(bar) == QStringLiteral("Reset Gain to default (1 V/V)");
    });
    if (check(offered, QStringLiteral("under Config's table, the one that differs by its name: \"%1\"").arg(saysOf(bar)))) {
        if (!screenshot.isEmpty())
            (void)window.grabWindow().save(QString(screenshot).replace(QStringLiteral(".png"), QStringLiteral("-defaults.png")));
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, bar->mapToScene(QPointF(bar->width() / 2, bar->height() / 2)).toPoint());
    }
    const bool back = await([&] { return text(row(QStringLiteral("Gain")), "editorText") == QStringLiteral("1"); });
    check(back && device.defaultsUnder(QString()).value(QStringLiteral("differing")).toInt() == 0,
          QStringLiteral("the press puts Gain back to 1 in the draft; then: \"%1\"").arg(saysOf(note)));
    device.cancelEdit();
    device.clearWatch();
    device.setAllowMutations(false);

    // MB-1c: the emulated device publishes the Basic tree's Modbus map;
    // Details says where a master reads a value, and Device > Export Modbus
    // Map saves the whole device's map, as a workbook and as CSV.
    check(await([&] { return device.modbusMapState() == QStringLiteral("known"); }),
          QStringLiteral("Modbus: the emulated device's map is known (%1 %2)")
              .arg(device.modbusMapState(), device.modbusMapProblem()));
    const auto gainLine = device.modbusLine(QStringLiteral("device/Config.Gain"));
    check(gainLine.startsWith(QStringLiteral("Holding 0x")) && gainLine.contains(QStringLiteral(" · FC 03/16 · f32 · range 0 to 10 V/V")),
          QStringLiteral("Modbus: Gain's line names its holding pair and range (\"%1\")").arg(gainLine));
    check(device.modbusLine(QStringLiteral("measure/Voltage")).startsWith(QStringLiteral("Input 0x")),
          QStringLiteral("Modbus: a read-only Field is an input register (\"%1\")").arg(device.modbusLine(QStringLiteral("measure/Voltage"))));
    // MB-1d: a Command and a Service where a master calls them - their
    // holding registers with the call number, then their input registers
    // with the status.
    const auto enableLine = device.modbusLine(QStringLiteral("control/SetEnabled"));
    check(enableLine.startsWith(QStringLiteral("Holding 0x")) && enableLine.contains(QStringLiteral("call number")) &&
              enableLine.contains(QStringLiteral("; Input 0x")) && enableLine.contains(QStringLiteral("status")),
          QStringLiteral("Modbus: a Command's line names its call number and its status (\"%1\")").arg(enableLine));
    const auto scaleLine = device.modbusLine(QStringLiteral("control/Scale"));
    check(scaleLine.contains(QStringLiteral("FC 03/16 · call number 0x")) && scaleLine.contains(QStringLiteral("FC 04 · status 0x")),
          QStringLiteral("Modbus: a Service's line names its call number and its status (\"%1\")").arg(scaleLine));
    auto* exportItem = root->findChild<QObject*>(QStringLiteral("exportModbusItem"));
    check(exportItem && exportItem->property("enabled").toBool() &&
              exportItem->property("text").toString() == QStringLiteral("Export &Modbus Map…"),
          QStringLiteral("Modbus: Device > Export Modbus Map… is offered"));
    auto* exporter = root->findChild<QObject*>(QStringLiteral("deviceModbusExport"));
    QTemporaryDir exportDir;
    const auto served = device.modbusValues(QString());
    if (check(exporter && exportDir.isValid() && served > 0, QStringLiteral("Modbus: the export dialog is there (%1 values)").arg(served))) {
        QMetaObject::invokeMethod(exporter, "exportTo", Q_ARG(QVariant, QString()));
        settle(100);
        const auto save = [&](const QString& format, const QString& name) {
            exporter->setProperty("format", format);
            QVariant result;
            QMetaObject::invokeMethod(exporter, "save", Q_RETURN_ARG(QVariant, result),
                                      Q_ARG(QVariant, QUrl::fromLocalFile(exportDir.filePath(name))));
            QFile file(exportDir.filePath(name));
            return std::make_pair(result.toMap(), file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray());
        };
        const auto [workbook, workbookBytes] = save(QStringLiteral("xlsx"), QStringLiteral("device.xlsx"));
        check(workbook.value(QStringLiteral("saved")).toBool() && workbook.value(QStringLiteral("values")).toInt() == served &&
                  workbookBytes.startsWith("PK\x03\x04") && workbookBytes.contains("xl/worksheets/sheet1.xml"),
              QStringLiteral("Modbus: the whole device saved as an Excel workbook (%1)").arg(workbook.value(QStringLiteral("error")).toString()));
        const auto [table, tableBytes] = save(QStringLiteral("csv"), QStringLiteral("device.csv"));
        const auto lines = QString::fromUtf8(tableBytes).split(QStringLiteral("\r\n"), Qt::SkipEmptyParts);
        check(table.value(QStringLiteral("saved")).toBool() && lines.size() == served + 1 &&
                  lines.join(QLatin1Char('\n')).contains(QStringLiteral(",device/Config.Gain,Gain,f32,f32,1,2,read and write,V/V,0 to 10 V/V,1 V/V,")),
              QStringLiteral("Modbus: the whole device saved as CSV, a row per value with Gain's unit, range and default"));
        const auto csvText = lines.join(QLatin1Char('\n'));
        check(csvText.contains(QStringLiteral(",control/Scale#call,call number,u16,u16,1,1,read and write,")) &&
                  csvText.contains(QStringLiteral(",control/Scale#request.factor,factor,f32,f32,1,2,read and write,V/V,,1 V/V,automatic,")) &&
                  csvText.contains(QStringLiteral(",control/Scale#response.result,result,f32,f32,1,2,read only,V,0 to 300 V,,automatic,")) &&
                  csvText.contains(QStringLiteral(",control/SetEnabled#request.enabled,enabled,bool,")),
              QStringLiteral("Modbus: the CSV has a row per part of each call, a request member with its unit and default, an answer with its unit and range"));
        QMetaObject::invokeMethod(exporter, "close");
        settle(100);
        // Offline: the copy a project keeps - the descriptor and the map in the
        // device's folder - is what Device > Export Modbus Map exports once
        // the device is gone, through the same dialog.
        auto& copy = app.deviceModelCopy();
        const auto projectRoot = exportDir.path();
        const auto bench = QDir(telemetry_client::DeviceModelCopy::modelsFolder(projectRoot)).filePath(QStringLiteral("Emulated device"));
        check(copy.keep(projectRoot, QStringLiteral("Emulated device")).isEmpty() &&
                  QFileInfo::exists(QDir(bench).filePath(QStringLiteral("telemetry/modbus.bin"))) &&
                  QFileInfo::exists(QDir(bench).filePath(QStringLiteral("telemetry/descriptor.bin"))) &&
                  !QFileInfo::exists(QDir(projectRoot).filePath(QStringLiteral("devices"))),
              QStringLiteral("Modbus offline: the descriptor and the map are kept in the project's own folder, none under devices/"));
        app.connection().disconnect();
        check(await([&] { return !app.connection().ready(); }), QStringLiteral("Modbus offline: the device is gone"));
        copy.findLatest(projectRoot);
        check(copy.file().modbusMapState() == QStringLiteral("known") && copy.file().modbusValues(QString()) == served &&
                  copy.file().deviceName() == QStringLiteral("Emulated device"),
              QStringLiteral("Modbus offline: the kept map reads back, %1 values").arg(copy.file().modbusValues(QString())));
        check(exportItem && exportItem->property("enabled").toBool() &&
                  exportItem->property("text").toString() ==
                      QStringLiteral("Export &Modbus Map of Emulated device (kept in the project)…"),
              QStringLiteral("Modbus offline: Device > Export names the kept map (\"%1\")")
                  .arg(exportItem ? exportItem->property("text").toString() : QString()));
        QMetaObject::invokeMethod(exporter, "exportTo", Q_ARG(QVariant, QString()));
        settle(100);
        check(exporter->property("values").toInt() == served,
              QStringLiteral("Modbus offline: the dialog counts the kept map's values"));
        const auto [kept, keptBytes] = save(QStringLiteral("csv"), QStringLiteral("offline.csv"));
        check(kept.value(QStringLiteral("saved")).toBool() &&
                  QString::fromUtf8(keptBytes).split(QStringLiteral("\r\n"), Qt::SkipEmptyParts).size() == served + 1,
              QStringLiteral("Modbus offline: the kept map saved as CSV without the device (%1)")
                  .arg(kept.value(QStringLiteral("error")).toString()));
        QMetaObject::invokeMethod(exporter, "close");
        settle(100);
    }

    // Beside the window's own screenshot, which is taken after this returns.
    if (!screenshot.isEmpty()) {
        QString details = screenshot;
        details.insert(details.lastIndexOf(QLatin1Char('.')) < 0 ? details.size() : details.lastIndexOf(QLatin1Char('.')),
                       QStringLiteral("-details"));
        window.grabWindow().save(details);
    }
    app.connection().disconnect();
    std::printf("value limits: %u failed\n", failed);
    return failed == 0;
}
