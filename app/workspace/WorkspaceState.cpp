// Saved views change placement, never session, providers, files or requests. MIT.
#include "WorkspaceState.hpp"
#include <kddockwidgets/LayoutSaver.h>
#include <kddockwidgets/core/DockRegistry.h>
#include <kddockwidgets/core/DockWidget.h>
#include <kddockwidgets/core/Group.h>
#include <QtCore/QScopedValueRollback>
#include <QtCore/QPointer>

#include <QtCore/QCryptographicHash>
#include <QtCore/QFile>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSaveFile>
#include <QtCore/QSettings>
#include <memory>

namespace telemetry_client {
namespace {
constexpr qint64 maximumLayoutBytes = 4 * 1024 * 1024;
std::unique_ptr<QSettings> settings(const QString& file)
{
    return std::make_unique<QSettings>(file, QSettings::IniFormat);
}
// Panels this program had and removed. A layout saved while one existed still
// opens: the docking library leaves out a panel it does not know, quietly, and
// the next save no longer names it. CD-1 removed the Compare dock; "Your own
// panel" went in 1.2.0.
bool retiredDock(const QString& name)
{
    return name == QStringLiteral("telemetry.compare") || name == QStringLiteral("example.own");
}
// The library finds a saved group's tab in front by its number. Without a
// retired tab the numbers after it shift, and past the last one the group
// opens blank, so it is taken out here. A group it had for itself stays: the
// library removes that one and gives its room to its neighbours.
QByteArray withoutRetiredTabs(const QByteArray& bytes)
{
    auto layout = QJsonDocument::fromJson(bytes).object();
    bool changed = false;
    for (const auto& kind : {QStringLiteral("mainWindows"), QStringLiteral("floatingWindows")}) {
        auto windows = layout.value(kind).toArray();
        for (qsizetype i = 0; i < windows.size(); ++i) {
            auto window = windows.at(i).toObject();
            auto area = window.value(QStringLiteral("multiSplitterLayout")).toObject();
            auto groups = area.value(QStringLiteral("frames")).toObject();
            for (auto group = groups.begin(); group != groups.end(); ++group) {
                auto saved = group.value().toObject();
                const auto tabs = saved.value(QStringLiteral("dockWidgets")).toArray();
                const int front = saved.value(QStringLiteral("currentTabIndex")).toInt();
                QJsonArray kept;
                int before = 0;
                for (qsizetype tab = 0; tab < tabs.size(); ++tab) {
                    if (!retiredDock(tabs.at(tab).toString())) kept.append(tabs.at(tab));
                    else if (tab < front) ++before;
                }
                if (kept.isEmpty() || kept.size() == tabs.size()) continue;
                saved.insert(QStringLiteral("dockWidgets"), kept);
                saved.insert(QStringLiteral("currentTabIndex"), qBound(0, front - before, int(kept.size()) - 1));
                group.value() = saved;
                changed = true;
            }
            area.insert(QStringLiteral("frames"), groups);
            window.insert(QStringLiteral("multiSplitterLayout"), area);
            windows.replace(i, window);
        }
        if (changed) layout.insert(kind, windows);
    }
    return changed ? QJsonDocument(layout).toJson() : bytes;
}
} // namespace

WorkspaceState::WorkspaceState(QString savedFile, QString defaultFile, QString settingsFile, bool projectStorage,
                               QObject* parent)
    : QObject(parent), saved_(std::move(savedFile)), defaults_(std::move(defaultFile)), settings_(std::move(settingsFile))
{
    setObjectName(QStringLiteral("workspaceState"));
    nameKeys(projectStorage);
}

void WorkspaceState::nameKeys(bool projectStorage)
{
    // Without a project a settings file may serve several layout files: the
    // key names the layout it belongs to.
    const auto identity = QDir::cleanPath(QFileInfo(saved_).absoluteFilePath()).toUtf8();
    const auto hashed = QStringLiteral("workspace/perspective/") +
        QString::fromLatin1(QCryptographicHash::hash(identity, QCryptographicHash::Sha256).toHex());
    if (projectStorage) {
        // A project's ui.ini is its own: one plain key. One saved before Client
        // 1.0 may have the other alone, which is read until the plain one is written.
        settingsKey_ = QStringLiteral("workspace/perspective");
        legacyKey_ = hashed;
        return;
    }
    settingsKey_ = hashed;
    legacyKey_.clear();
}

bool WorkspaceState::knownKey(const QString& key)
{
    return key == QStringLiteral("measure") || key == QStringLiteral("files") || key == QStringLiteral("diagnose");
}

QString WorkspaceState::savedPath(const QString& key) const
{
    if (!knownKey(key) || saved_.isEmpty()) return {};
    return key == QStringLiteral("measure") ? saved_ : saved_ + QLatin1Char('.') + key;
}

QString WorkspaceState::defaultPath(const QString& key) const
{
    return knownKey(key) && !defaults_.isEmpty() ? defaults_ + QLatin1Char('.') + key : QString();
}

bool WorkspaceState::hasSaved(const QString& key) const
{
    return knownKey(key) && (saved_.isEmpty() ? savedLayouts_.contains(key) : QFileInfo::exists(savedPath(key)));
}

QString WorkspaceState::preferredKey() const
{
    auto key = preferred_;
    if (!settings_.isEmpty()) {
        const auto store = settings(settings_);
        const auto legacy = legacyKey_.isEmpty() ? QVariant(QStringLiteral("measure"))
                                                 : store->value(legacyKey_, QStringLiteral("measure"));
        key = store->value(settingsKey_, legacy).toString();
    }
    return knownKey(key) ? key : QStringLiteral("measure");
}

QByteArray WorkspaceState::capture(QString& why)
{
    KDDockWidgets::LayoutSaver saver;
    const auto bytes = saver.serializeLayout();
    if (bytes.isEmpty() || bytes.size() > maximumLayoutBytes) {
        why = tr("The dock arrangement could not be saved.");
        return {};
    }
    if (version_ == 0) {
        // Learn the library's format and this host's static IDs from its own
        // first serialization, rather than duplicating the dock registry.
        const auto object = QJsonDocument::fromJson(bytes).object();
        const auto windows = object.value(QStringLiteral("mainWindows")).toArray();
        if (windows.size() != 1) {
            why = tr("The dock arrangement does not contain the application window.");
            return {};
        }
        version_ = object.value(QStringLiteral("serializationVersion")).toInt();
        hostName_ = windows.first().toObject().value(QStringLiteral("uniqueName")).toString();
        for (const auto docks = object.value(QStringLiteral("allDockWidgets")).toArray(); const auto& dock : docks)
            dockNames_.insert(dock.toObject().value(QStringLiteral("uniqueName")).toString());
    }
    return preflight(bytes, why, true) ? bytes : QByteArray();
}

bool WorkspaceState::preflight(const QByteArray& bytes, QString& why, bool complete) const
{
    const auto document = QJsonDocument::fromJson(bytes);
    if (bytes.isEmpty() || bytes.size() > maximumLayoutBytes || !document.isObject()) {
        why = tr("The saved layout is empty, too large or is not a JSON object.");
        return false;
    }
    const auto object = document.object();
    const auto windows = object.value(QStringLiteral("mainWindows")).toArray();
    const auto docks = object.value(QStringLiteral("allDockWidgets")).toArray();
    QSet<QString> names, retired;
    for (const auto& dock : docks) {
        const auto name = dock.toObject().value(QStringLiteral("uniqueName")).toString();
        auto& seen = retiredDock(name) ? retired : names;
        if (name.isEmpty() || (!dockNames_.contains(name) && !retiredDock(name)) || seen.contains(name)) {
            why = tr("The saved layout names an unknown or repeated panel.");
            return false;
        }
        seen.insert(name);
    }
    if (version_ == 0 || object.value(QStringLiteral("serializationVersion")).toInt() != version_ ||
        hostName_.isEmpty() || windows.size() != 1 ||
        windows.first().toObject().value(QStringLiteral("uniqueName")).toString() != hostName_ ||
        names.isEmpty() || (complete && names != dockNames_)) {
        why = tr("The saved layout does not match this application's window and panels.");
        return false;
    }
    // A layout saved before a panel was added lacks it: that is the user's
    // arrangement still, and restore() leaves the new panel closed.
    // KDDW validates the splitter/group schema. It can still fail after
    // changing groups; callers retain a serialized rollback for that case.
    return true;
}

bool WorkspaceState::read(const QString& path, QByteArray& bytes, QString& why) const
{
    why.clear();
    QFile file(path);
    if (path.isEmpty()) { why = tr("The layout path is unavailable."); return false; }
    if (!QFileInfo(path).isFile()) { why = tr("The layout is not a regular file."); return false; }
    if (!file.open(QIODevice::ReadOnly)) { why = file.errorString(); return false; }
    if (file.size() > maximumLayoutBytes) {
        why = tr("The saved layout is too large.");
        return false;
    }
    bytes = file.read(maximumLayoutBytes + 1);
    if (file.error() != QFileDevice::NoError) { why = file.errorString(); return false; }
    return preflight(bytes, why);
}

bool WorkspaceState::store(const QString& path, const QByteArray& bytes, QString& why)
{
    if (path.isEmpty()) { why = tr("The layout path is unavailable."); return false; }
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        why = file.errorString();
        return false;
    }
    return true;
}

bool WorkspaceState::restore(const QByteArray& bytes, bool preserveWindow) const
{
    const auto options = preserveWindow
        ? KDDockWidgets::RestoreOptions(KDDockWidgets::RestoreOption_RelativeToMainWindow |
                                       KDDockWidgets::RestoreOption_AbsoluteFloatingDockWindows)
        : KDDockWidgets::RestoreOptions(KDDockWidgets::RestoreOption_None);
    KDDockWidgets::LayoutSaver saver(options);
    if (!saver.restoreLayout(withoutRetiredTabs(bytes))) return false;
    // A panel the saved layout does not know (added since it was saved) is
    // left closed, reachable from the menu, wherever the library left it.
    QSet<QString> known;
    for (const auto docks = QJsonDocument::fromJson(bytes).object().value(QStringLiteral("allDockWidgets")).toArray();
         const auto& dock : docks)
        known.insert(dock.toObject().value(QStringLiteral("uniqueName")).toString());
    for (const auto& name : std::as_const(dockNames_))
        if (!known.contains(name))
            if (auto* dock = KDDockWidgets::Core::DockWidget::byName(name)) dock->close();
    orderTabs();
    return true;
}

void WorkspaceState::setTabOrder(const QStringList& names)
{
    tabOrder_ = names;
}

void WorkspaceState::orderTabs() const
{
    if (ordering_) return;
    const QScopedValueRollback<bool> ordering(ordering_, true);
    for (auto* group : KDDockWidgets::DockRegistry::self()->groups()) {
        // Those of them that are here, as they should stand and as they do.
        QList<KDDockWidgets::Core::DockWidget*> wanted, tabs;
        for (const auto& name : tabOrder_)
            if (auto* dock = KDDockWidgets::Core::DockWidget::byName(name); dock && group->containsDockWidget(dock)) wanted += dock;
        if (wanted.size() < 2) continue;
        auto* front = group->currentDockWidget();
        for (int place = 1; place < wanted.size(); ++place) {
            const int before = group->indexOfDockWidget(wanted[place - 1]);
            if (group->indexOfDockWidget(wanted[place]) == before + 1) continue;
            // Taken out and put in: the library moves no tab in Qt Quick.
            wanted[place]->close();
            group->insertWidget(wanted[place], group->indexOfDockWidget(wanted[place - 1]) + 1);
        }
        if (front) group->setCurrentDockWidget(front);
    }
}

bool WorkspaceState::persist(const QString& key, QString& why)
{
    if (settings_.isEmpty()) { preferred_ = key; return true; }
    auto store = settings(settings_);
    const auto previous = store->value(settingsKey_);
    store->setValue(settingsKey_, key);
    store->sync();
    if (store->status() == QSettings::NoError) return true;
    // Settings and layouts are not a multi-file transaction. Keep the previous
    // preference on failure where possible; the dock rollback is independent.
    auto undo = settings(settings_);
    if (previous.isValid()) undo->setValue(settingsKey_, previous);
    else undo->remove(settingsKey_);
    undo->sync();
    why = tr("The selected view could not be kept in the application settings.\n%1").arg(store->fileName());
    return false;
}

bool WorkspaceState::finish(bool result, const QString& why)
{
    error_ = why;
    busy_ = false;
    Q_EMIT stateChanged();
    return result;
}

QString WorkspaceState::failure(bool saving, const QString& key, const QString& path, const QString& why) const
{
    const auto name = key == QStringLiteral("files") ? tr("Files")
                    : key == QStringLiteral("diagnose") ? tr("Diagnose") : tr("Measure");
    return (saving ? tr("Could not save the %1 layout.\n%2\n%3")
                   : tr("Could not restore the %1 layout.\n%2\n%3")).arg(name, path, why);
}

QString WorkspaceState::rollback(const QByteArray& bytes, const QString& why) const
{
    return restore(bytes, true) ? why : why + QLatin1Char('\n') + tr("The previous dock arrangement could not be restored. Reset this view to recover it.");
}

QSize WorkspaceState::sizeDefaultDock(const QString& name, QSize requested, Qt::Edges resizeEdges)
{
    if (busy_ || ready_ || requested.width() < 0 || requested.height() < 0) return {};
    const auto horizontal = resizeEdges & (Qt::LeftEdge | Qt::RightEdge);
    const auto vertical = resizeEdges & (Qt::TopEdge | Qt::BottomEdge);
    if ((requested.width() > 0 && horizontal != Qt::LeftEdge && horizontal != Qt::RightEdge) ||
        (requested.height() > 0 && vertical != Qt::TopEdge && vertical != Qt::BottomEdge)) return {};
    QPointer<KDDockWidgets::Core::DockWidget> dock = KDDockWidgets::Core::DockWidget::byName(name);
    if (!dock || !dock->mainWindow() || dock->isFloating()) return {};
    const auto previous = dock->sizeInLayout();
    const int width = requested.width() > 0 ? requested.width() - previous.width() : 0;
    const int height = requested.height() > 0 ? requested.height() - previous.height() : 0;
    busy_ = true;
    QPointer<WorkspaceState> alive(this);
    dock->resizeInLayout(horizontal == Qt::LeftEdge ? width : 0,
                         vertical == Qt::TopEdge ? height : 0,
                         horizontal == Qt::RightEdge ? width : 0,
                         vertical == Qt::BottomEdge ? height : 0);
    if (!alive) return {};
    busy_ = false;
    return dock ? dock->sizeInLayout() : QSize();
}

bool WorkspaceState::hasPlace(const QString& name) const
{
    const auto* dock = KDDockWidgets::Core::DockWidget::byName(name);
    return dock && (dock->isOpen() || dock->hasPreviousDockedLocation());
}

bool WorkspaceState::saveDefault(const QString& key)
{
    if (busy_ || ready_ || !knownKey(key)) return false;
    busy_ = true;
    QString why;
    const auto bytes = capture(why);
    if (bytes.isEmpty() || (!defaults_.isEmpty() && !store(defaultPath(key), bytes, why)))
        return finish(false, failure(true, key, defaultPath(key), why));
    defaultLayouts_.insert(key, bytes);
    return finish(true);
}

bool WorkspaceState::loadDefault(const QString& key, QByteArray& bytes, QString& why) const
{
    if (!defaults_.isEmpty()) return read(defaultPath(key), bytes, why);
    bytes = defaultLayouts_.value(key);
    return preflight(bytes, why);
}

bool WorkspaceState::loadSaved(const QString& key, QByteArray& bytes, QString& why) const
{
    if (!saved_.isEmpty()) return read(savedPath(key), bytes, why);
    bytes = savedLayouts_.value(key);
    return preflight(bytes, why);
}

bool WorkspaceState::keepLayout(const QString& key, const QByteArray& bytes, QString& why)
{
    if (!saved_.isEmpty()) return store(savedPath(key), bytes, why);
    savedLayouts_.insert(key, bytes);
    return true;
}

bool WorkspaceState::restoreDefault(const QString& key)
{
    if (busy_ || ready_ || !knownKey(key)) return false;
    busy_ = true;
    QString why;
    QByteArray bytes;
    if (!loadDefault(key, bytes, why))
        return finish(false, failure(false, key, defaultPath(key), why));
    if (!restore(bytes, true))
        return finish(false, failure(false, key, defaultPath(key), tr("The docking library refused this arrangement.")));
    return finish(true);
}

bool WorkspaceState::initialize()
{
    if (busy_ || ready_ || version_ == 0) return false;
    busy_ = true;
    const auto key = preferredKey();
    QString why, warning;
    QByteArray bytes;
    bool loaded = false;
    if (hasSaved(key)) {
        loaded = loadSaved(key, bytes, why) && restore(bytes, false);
        if (!loaded) warning = failure(false, key, savedPath(key), why.isEmpty()
            ? tr("The docking library refused this arrangement.") : why);
    }
    if (!loaded) {
        if (!loadDefault(key, bytes, why))
            return finish(false, failure(false, key, defaultPath(key), why));
        if (!restore(bytes, false))
            return finish(false, failure(false, key, defaultPath(key), tr("The docking library refused this arrangement.")));
    }
    current_ = key;
    restored_ = loaded;
    ready_ = true;
    return finish(true, warning);
}

bool WorkspaceState::switchTo(const QString& key)
{
    if (busy_ || !ready_ || !knownKey(key)) return false;
    if (key == current_) return true;
    busy_ = true;
    QString why;
    const auto previous = capture(why);
    if (previous.isEmpty() || !keepLayout(current_, previous, why))
        return finish(false, failure(true, current_, savedPath(current_), why));
    // A saved arrangement that cannot be read or is refused does not keep the
    // view away: its default opens instead and the failure stays a warning,
    // as at start.
    QString warning;
    QByteArray next;
    bool restored = false;
    if (hasSaved(key)) {
        restored = loadSaved(key, next, why) && restore(next, true);
        if (!restored) warning = failure(false, key, savedPath(key), why.isEmpty()
            ? tr("The docking library refused this arrangement.") : why);
    }
    if (!restored) {
        why.clear();
        if (!loadDefault(key, next, why))
            return finish(false, rollback(previous, failure(false, key, defaultPath(key), why)));
        if (!restore(next, true))
            return finish(false, rollback(previous, failure(false, key, defaultPath(key),
                tr("The docking library refused this arrangement."))));
    }
    if (!persist(key, why)) return finish(false, rollback(previous, why));
    current_ = key;
    return finish(true, warning);
}

bool WorkspaceState::resetCurrent()
{
    if (busy_ || !ready_) return false;
    busy_ = true;
    QString why;
    const auto previous = capture(why);
    if (previous.isEmpty()) return finish(false, why);
    QByteArray next;
    if (!loadDefault(current_, next, why))
        return finish(false, failure(false, current_, defaultPath(current_), why));
    if (!restore(next, true))
        return finish(false, rollback(previous, failure(false, current_, defaultPath(current_), tr("The docking library refused this arrangement."))));
    return finish(true);
}

bool WorkspaceState::save()
{
    if (busy_) return false;
    if (!ready_) return true;
    busy_ = true;
    QString why;
    const auto bytes = capture(why);
    if (bytes.isEmpty() || !keepLayout(current_, bytes, why))
        return finish(false, failure(true, current_, savedPath(current_), why));
    if (!persist(current_, why)) return finish(false, why);
    return finish(true);
}

bool WorkspaceState::setStorage(const QString& savedFile, const QString& settingsFile, bool projectStorage)
{
    if (busy_) return false;
    saved_ = savedFile;
    settings_ = settingsFile;
    defaults_.clear();
    savedLayouts_.clear();
    preferred_ = QStringLiteral("measure");
    nameKeys(projectStorage);
    ready_ = restored_ = false;
    return initialize();
}
} // namespace telemetry_client
