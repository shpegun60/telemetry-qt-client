// A layout saved while the program had a panel it no longer has opens without
// that panel and with everything else where it was, at the start and on a
// change of perspective, and is saved again without it. MIT.
#include "RetiredPanels.hpp"
#include "App.hpp"
#include "workspace/WorkspaceState.hpp"

#include <kddockwidgets/core/DockRegistry.h>
#include <kddockwidgets/core/DockWidget.h>
#include <kddockwidgets/core/DropArea.h>
#include <kddockwidgets/core/FloatingWindow.h>
#include <kddockwidgets/core/Group.h>
#include <kddockwidgets/core/Layout.h>
#include <kddockwidgets/core/MainWindow.h>
#include <kddockwidgets/core/View.h>

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRectF>
#include <QtCore/QStringList>
#include <QtCore/QThread>
#include <QtGui/QGuiApplication>
#include <QtGui/QWindow>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>

namespace {
namespace core = KDDockWidgets::Core;

void settle(int milliseconds)
{
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < milliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
}
bool await(const std::function<bool()>& done)
{
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < 15000)
        settle(5);
    return done();
}
QByteArray read(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// Tabs that share a place: as they were saved, or as they are now.
struct Place {
    QStringList docks;
    QString current;
    bool floating = false;
    QRectF part; // of its window's area, 0 to 1 each way
};
QRectF partOf(const QRectF& rect, const QSizeF& whole)
{
    return {rect.x() / whole.width(), rect.y() / whole.height(), rect.width() / whole.width(), rect.height() / whole.height()};
}

// The saved places that hold more than the retired panel; and whether that
// panel had a place of its own, whose room the others then share.
QList<Place> savedPlaces(const QJsonObject& layout, const QString& retired, bool& alone)
{
    const auto rect = [](const QJsonValue& value) {
        const auto g = value.toObject();
        return QRectF(g.value(QStringLiteral("x")).toDouble(), g.value(QStringLiteral("y")).toDouble(),
                      g.value(QStringLiteral("width")).toDouble(), g.value(QStringLiteral("height")).toDouble());
    };
    QList<Place> places;
    alone = false;
    for (const auto& kind : {QStringLiteral("mainWindows"), QStringLiteral("floatingWindows")})
        for (const auto windows = layout.value(kind).toArray(); const auto& window : windows) {
            const auto area = window.toObject().value(QStringLiteral("multiSplitterLayout")).toObject();
            const auto whole = rect(area.value(QStringLiteral("layout")).toObject().value(QStringLiteral("sizingInfo"))
                                        .toObject().value(QStringLiteral("geometry"))).size();
            for (const auto frames = area.value(QStringLiteral("frames")).toObject(); const auto& value : frames) {
                const auto frame = value.toObject();
                Place place;
                for (const auto docks = frame.value(QStringLiteral("dockWidgets")).toArray(); const auto& dock : docks)
                    place.docks.append(dock.toString());
                place.current = place.docks.value(frame.value(QStringLiteral("currentTabIndex")).toInt());
                place.floating = kind == QStringLiteral("floatingWindows");
                place.part = partOf(rect(frame.value(QStringLiteral("geometry"))), whole);
                place.docks.removeAll(retired);
                if (place.current == retired)
                    place.current.clear();
                if (place.docks.isEmpty())
                    alone = true;
                else
                    places.append(place);
            }
        }
    return places;
}
QList<Place> placesNow(bool& sane)
{
    QList<Place> places;
    sane = true;
    for (const auto* group : KDDockWidgets::DockRegistry::self()->groups()) {
        if (group->beingDeletedLater())
            continue;
        Place place;
        for (const auto* dock : group->dockWidgets())
            place.docks.append(dock->uniqueName());
        if (const auto* current = group->currentDockWidget())
            place.current = current->uniqueName();
        place.floating = group->isInFloatingWindow();
        const auto* area = place.floating ? group->floatingWindow()->layout() : group->mainWindow() ? group->mainWindow()->layout() : nullptr;
        // An empty place, or one outside any window, is a hole in the layout.
        if (place.docks.isEmpty() || !area) {
            sane = false;
            continue;
        }
        sane = sane && area->checkSanity();
        const auto geometry = group->geometry();
        const auto whole = area->view()->size();
        place.part = partOf(QRectF(geometry.x(), geometry.y(), geometry.width(), geometry.height()),
                            QSizeF(whole.width(), whole.height()));
        places.append(place);
    }
    return places;
}
QString described(const QList<Place>& places)
{
    QStringList parts;
    for (const auto& place : places)
        parts += QStringLiteral("%1[%2 *%3 %4,%5 %6x%7]")
                     .arg(place.floating ? QStringLiteral("floating ") : QString(), place.docks.join(QLatin1Char(' ')), place.current)
                     .arg(place.part.x(), 0, 'f', 2).arg(place.part.y(), 0, 'f', 2)
                     .arg(place.part.width(), 0, 'f', 2).arg(place.part.height(), 0, 'f', 2);
    parts.sort();
    return parts.join(QLatin1Char(' '));
}
} // namespace

bool runRetiredPanelCheck(telemetry_client::App& app, const QString& savedFile, const QString& retired)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool ok, const QString& message) {
        ++checks;
        if (!ok)
            ++failed;
        std::printf("retired panel %s: %s\n", ok ? "PASS" : "FAIL", qPrintable(message));
        return ok;
    };
    auto& state = app.workspaceState();
    bool alone = false;
    const auto saved = savedPlaces(QJsonDocument::fromJson(read(savedFile)).object(), retired, alone);
    check(read(savedFile).contains(retired.toUtf8()) && saved.size() >= 3,
          QStringLiteral("%1 was saved with %2").arg(QFileInfo(savedFile).fileName(), retired));

    const auto asSaved = [&](const QString& when) {
        settle(400);
        bool sane = false;
        const auto now = placesNow(sane);
        bool same = now.size() == saved.size();
        const auto find = [&](const QList<Place>& places, const Place& wanted) -> const Place* {
            const auto found = std::find_if(places.begin(), places.end(), [&](const Place& place) {
                return place.docks == wanted.docks && place.floating == wanted.floating;
            });
            return found == places.end() ? nullptr : &*found;
        };
        for (const auto& old : saved) {
            const auto* place = find(now, old);
            // Some tab is in front, and the saved one unless that was the panel.
            same = same && place && !place->current.isEmpty() && (old.current.isEmpty() || place->current == old.current);
            if (!place)
                continue;
            // The room is what it was, unless the panel's own was shared out;
            // what stood beside or above another still does.
            for (const auto& [was, is] : {std::pair(old.part.x(), place->part.x()), std::pair(old.part.y(), place->part.y()),
                                          std::pair(old.part.width(), place->part.width()),
                                          std::pair(old.part.height(), place->part.height())})
                same = same && (alone || std::abs(was - is) < 0.03);
            for (const auto& other : saved)
                if (const auto* beside = find(now, other); beside && !old.floating && !other.floating) {
                    if (old.part.right() <= other.part.left())
                        same = same && place->part.right() <= beside->part.left();
                    if (old.part.bottom() <= other.part.top())
                        same = same && place->part.bottom() <= beside->part.top();
                }
        }
        check(same, when + QStringLiteral(": every other panel is where it was, the same tab in front"));
        if (!same)
            std::printf("    saved %s\n    now   %s\n", qPrintable(described(saved)), qPrintable(described(now)));
        // No empty place or window stays where the panel was.
        const auto floating = std::count_if(saved.begin(), saved.end(), [](const Place& place) { return place.floating; });
        const auto windows = QGuiApplication::topLevelWindows();
        const auto shown = std::count_if(windows.begin(), windows.end(), [](const QWindow* each) { return each->isVisible(); });
        check(sane && KDDockWidgets::DockRegistry::self()->floatingWindows().size() == floating && shown == 1 + floating,
              when + QStringLiteral(": nothing empty is left in its place (%1 windows)").arg(shown));
        check(!core::DockWidget::byName(retired) && state.restored() && state.error().isEmpty() &&
                  !app.problems().has(QStringLiteral("workspace.layout")),
              when + QStringLiteral(": opened as saved, with nothing to complain of: %1").arg(state.error()));
    };
    check(await([&] { return state.ready(); }), QStringLiteral("the workspace is ready"));
    asSaved(QStringLiteral("at the start"));
    // The same arrangement kept for another perspective.
    check(state.switchTo(QStringLiteral("files")), QStringLiteral("to the Files perspective: %1").arg(state.error()));
    check(state.switchTo(QStringLiteral("diagnose")), QStringLiteral("to Diagnose, saved like the first: %1").arg(state.error()));
    asSaved(QStringLiteral("in another perspective"));

    QVariant closed;
    QMetaObject::invokeMethod(app.root(), "prepareWindowClose", Q_RETURN_ARG(QVariant, closed), Q_ARG(QVariant, true));
    bool forgotten = closed.toBool();
    for (const auto& key : {QStringLiteral("measure"), QStringLiteral("files"), QStringLiteral("diagnose")}) {
        const auto bytes = read(state.savedPath(key));
        forgotten = forgotten && bytes.contains("telemetry.tree") && !bytes.contains(retired.toUtf8());
    }
    check(forgotten, QStringLiteral("saved again, no perspective names it"));
    std::printf("retired panel checks=%u failed=%u\n", checks, failed);
    return failed == 0;
}
