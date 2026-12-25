// Rebind project names to current metadata, without requests or another queue. MIT.
#include "ProjectPresentation.hpp"
#include "ProjectState.hpp"
#include <Telemetry/UX/DeviceBytes.hpp>
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <Telemetry/UX/FileContent.hpp>
#include <Telemetry/UX/WatchlistModel.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QScopeGuard>
#include <QtCore/QSet>
#include <QtCore/QTimer>

namespace telemetry_client {
namespace {
namespace ux = telemetry::ux;
constexpr QLatin1StringView fieldsKey{"fields"};
constexpr QLatin1StringView intervalKey{"intervalMs"};
constexpr QLatin1StringView modeKey{"mode"};

bool string(const QVariant& value) { return value.metaType().id() == QMetaType::QString; }
bool map(const QVariant& value) { return value.metaType().id() == QMetaType::QVariantMap; }
bool list(const QVariant& value) { return value.metaType().id() == QMetaType::QVariantList; }
bool validMode(const QString& mode)
{
    return mode.isEmpty() || mode == QLatin1String("decoded") || mode == QLatin1String("table") ||
           mode == QLatin1String("text") || mode == QLatin1String("hex");
}
QVariantMap defaults(int interval = 1000, bool individual = false)
{
    return {{QStringLiteral("version"), 1}, {fieldsKey, QVariantList{}}, {intervalKey, interval},
            {modeKey, individual ? QStringLiteral("individual") : QStringLiteral("readMany")}};
}
constexpr QLatin1StringView memberKey{"member"};
// How the Watchlist is shown, the view's only: {tree, folded, sorted,
// format, rowFormats}. An extra key, so an older Client still opens the
// project and shows a list; a key newer than this Client is ignored.
constexpr QLatin1StringView viewKey{"view"};
constexpr QLatin1StringView treeKey{"tree"};
constexpr QLatin1StringView foldedKey{"folded"};
// The list by name A-Z (WL-2c); absent is the order added.
constexpr QLatin1StringView sortedKey{"sorted"};
// The optional columns after Value (S4-H): "minimum", "maximum", "mean",
// "age"; absent is none. A name this Client does not know is left out.
constexpr QLatin1StringView columnsKey{"columns"};
constexpr int columnsLimit = 16;
// A value's limits (S4-H), by path: {"device/Config.Gain": {"low": 0,
// "high": 50}}; absent is none.
constexpr QLatin1StringView limitsKey{"limits"};
constexpr int limitsLimit = 4096; // as many as the provider keeps
// How its numbers are shown (WL-3): the Watchlist's form, and the rows' own
// by path, {"device/Config.Gain": "hex"}.
constexpr QLatin1StringView formatKey{"format"};
constexpr QLatin1StringView rowFormatsKey{"rowFormats"};
bool validFormat(const QVariant& value)
{
    return value.metaType().id() == QMetaType::QString &&
           (value == QStringLiteral("original") || value == QStringLiteral("dec") || value == QStringLiteral("hex"));
}
// Whether a saved view can be put into the window whole. Its bounds are those
// of what keeps it there, so a view this Client saved is always one; the folds
// have none but the file's own size, there and here.
bool validView(const QVariant& saved)
{
    if (!map(saved)) return false;
    const auto view = saved.toMap();
    const auto folded = view.value(foldedKey);
    if (!QJsonValue::fromVariant(view.value(treeKey)).isBool() ||
        !(list(folded) || folded.metaType().id() == QMetaType::QStringList)) return false;
    for (const auto paths = folded.toList(); const auto& path : paths)
        if (!string(path)) return false;
    // The number formats are newer than the view: absent is Original.
    const auto format = view.value(formatKey);
    const auto rowFormats = view.value(rowFormatsKey);
    if ((format.isValid() && !validFormat(format)) || (rowFormats.isValid() && !map(rowFormats))) return false;
    const auto formats = rowFormats.toMap();
    if (formats.size() > ux::WatchlistModel::formatLimit) return false;
    for (auto at = formats.cbegin(); at != formats.cend(); ++at)
        if (at.key().isEmpty() || !validFormat(at.value())) return false;
    // The sort is newer still: absent is the order added.
    const auto sorted = view.value(sortedKey);
    if (sorted.isValid() && !QJsonValue::fromVariant(sorted).isBool()) return false;
    // The optional columns are newer again: absent is none.
    const auto columns = view.value(columnsKey);
    if (columns.isValid() && (!list(columns) || columns.toList().size() > columnsLimit)) return false;
    for (const auto keys = columns.toList(); const auto& column : keys)
        if (!string(column)) return false;
    // Limits: by path, each a low, a high or both, low below high.
    const auto limits = view.value(limitsKey);
    if (limits.isValid() && (!map(limits) || limits.toMap().size() > limitsLimit)) return false;
    const auto limitMap = limits.toMap();
    for (auto at = limitMap.cbegin(); at != limitMap.cend(); ++at) {
        const auto limit = at.value().toMap();
        const bool below = limit.contains(QStringLiteral("low")), above = limit.contains(QStringLiteral("high"));
        const auto low = QJsonValue::fromVariant(limit.value(QStringLiteral("low")));
        const auto high = QJsonValue::fromVariant(limit.value(QStringLiteral("high")));
        if (at.key().isEmpty() || !map(at.value()) || limit.isEmpty() || limit.size() != int(below) + int(above) ||
            (below && !low.isDouble()) || (above && !high.isDouble()) ||
            (below && above && low.toDouble() >= high.toDouble())) return false;
    }
    return true;
}
// A saved row: {group, name} for a whole Field, {group, name, member} for a
// value inside one ("Gain", "[3]", "Phase[2].Offset"); the member is saved
// apart so names with dots stay unambiguous.
QString label(const QVariantMap& binding)
{
    auto text = binding.value(QStringLiteral("group")).toString() + QLatin1Char('/') +
                binding.value(QStringLiteral("name")).toString();
    const auto member = binding.value(memberKey).toString();
    if (!member.isEmpty())
        text += (member.startsWith(QLatin1Char('[')) ? QString{} : QStringLiteral(".")) + member;
    return text;
}
} // namespace

ProjectPresentation::ProjectPresentation(ProjectState* project, ux::DynamicConfiguratorProvider* provider,
                                         ux::OpenFiles* files,
                                         telemetry::integration::qt::ConnectionSession* session,
                                         QObject* parent)
    : QObject(parent), project_(project), provider_(provider), files_(files), session_(session)
{
    if (project) connect(project, &ProjectState::stateChanged, this, &ProjectPresentation::projectChanged);
    if (provider) {
        connect(provider, &ux::DynamicConfiguratorProvider::stateChanged, this, &ProjectPresentation::rememberWatch);
        auto* watch = provider->watchlist();
        connect(watch, &QAbstractItemModel::rowsInserted, this, &ProjectPresentation::rememberWatch);
        connect(watch, &QAbstractItemModel::rowsRemoved, this, &ProjectPresentation::rememberWatch);
        // A value the device lacked leaves notFound when its row is found
        // on a device or removed.
        connect(provider, &ux::DynamicConfiguratorProvider::stateChanged, this, [this] { checkNotFound(); });
        connect(watch, &QAbstractItemModel::rowsRemoved, this, [this] { checkNotFound(true); });
    }
    if (session) {
        connect(session, &telemetry::integration::qt::ConnectionSession::aboutToRetire, this, [this] {
            ++generation_;
            waitingAdmission_ = true;
            restoreQueued_ = false;
        });
        connect(session, &telemetry::integration::qt::ConnectionSession::admissionChanged,
                this, &ProjectPresentation::admitted);
    }
    projectChanged();
    waitingAdmission_ = !session_ || !session_->ready();
    rememberWatch();
}

bool ProjectPresentation::usable() const
{
    return project_ && project_->active() && project_->generation() == projectGeneration_ && provider_ && files_ && session_;
}

void ProjectPresentation::projectChanged()
{
    // By its generation, not its folder: another file of the same folder is another
    // project, and so is this one opened again, until it is restored.
    const auto project = project_ ? project_->generation() : 0;
    if (projectGeneration_ == project) {
        // Saved: the file no longer holds the view that can't be used, and the line that warned of that save goes.
        if (viewProblem_.isEmpty() || !project_) return;
        const auto watch = project_->state().value(QStringLiteral("watchlist")).toMap();
        if (watch.contains(viewKey) && !validView(watch.value(viewKey))) return;
        viewProblem_.clear();
        Q_EMIT changed();
        return;
    }
    ++generation_;
    restoreQueued_ = false;
    projectGeneration_ = project;
    watch_ = defaults();
    documents_.clear();
    missingDocuments_.clear();
    unresolved_.clear();
    waiting_.clear();
    error_.clear();
    viewProblem_.clear();
    interval_ = -1;
    membership_ = 0;
    applyPending_ = true;
    // Nothing of this project is restored yet: what the file holds is not
    // written over until a restore has put it into the window.
    restored_ = false;
    const bool wasNotFound = !notFound_.isEmpty();
    notFound_.clear();
    const QPointer<ProjectPresentation> alive(this);
    if (wasNotFound) Q_EMIT notFoundChanged(0, 0);
    if (alive) Q_EMIT changed();
}

void ProjectPresentation::rememberWatch()
{
    if (changing_) return;
    // A restored Watchlist not yet on a device, or one that could not be
    // restored, is what the project saves: the rows in the window are not.
    if (applyPending_) { if (waitingAdmission_) scheduleAdmission(); return; }
    if (!usable()) return;
    auto* watched = qobject_cast<ux::WatchlistModel*>(provider_->watchlist());
    // Without a device the Watchlist keeps its rows by their paths (WL-4c)
    // and can be edited: what it holds is what the project saves.
    const bool live = session_->ready() && provider_->connected();
    if (!watched || (live && !provider_->endpoints()->rowCount())) return;
    const auto interval = provider_->watchIntervalMs();
    const auto individual = provider_->watchIndividual();
    if (membership_ == watched->membership() && interval_ == interval && individual_ == individual) return;
    // Every row, a path this device lacks included: it is a row too (WL-4c).
    const auto held = provider_->watchBindings();
    // Not yet answerable (the Watchlist cannot tell): keep the last remembered.
    if (held.size() != watched->count()) return;
    watch_ = defaults(interval, individual);
    watch_[fieldsKey] = held;
    // Version 2 only when a value inside a Field is saved: an older Client
    // still opens a project of whole Fields.
    for (const auto& entry : std::as_const(held))
        if (entry.toMap().contains(memberKey)) { watch_[QStringLiteral("version")] = 2; break; }
    membership_ = watched->membership();
    interval_ = interval;
    individual_ = individual;
}

bool ProjectPresentation::fail(const QString& error)
{
    error_ = error;
    Q_EMIT changed();
    return false;
}

bool ProjectPresentation::adoptCurrentWatch()
{
    // Connected or not: a project made without a device keeps the Watchlist
    // its user chose, and puts nothing on a device at its first admission.
    if (changing_ || !usable() ||
        provider_->busy() || provider_->watchActive() || provider_->watchWriting() || provider_->batchPending())
        return fail(tr("Finish the current operation before adopting the chosen Watchlist."));
    // A previous admission while no project was open may still be waiting to
    // apply its empty defaults. Retire that intent before remembering the live
    // choices; ordinary restore keeps its unresolved/offline semantics.
    ++generation_;
    waitingAdmission_ = restoreQueued_ = applyPending_ = false;
    unresolved_.clear();
    waiting_.clear();
    interval_ = -1;
    membership_ = 0;
    restored_ = true;
    rememberWatch();
    const QPointer<ProjectPresentation> alive(this);
    changing_ = true;
    auto release = qScopeGuard([alive] { if (alive) alive->changing_ = false; });
    Q_EMIT changed();
    return bool(alive);
}

void ProjectPresentation::addView(QVariantMap& watch) const
{
    if (const auto* rows = provider_->watchRows()) {
        QVariantMap view{{treeKey, rows->property("tree").toBool()},
                         {foldedKey, QVariant(rows->property("folded").toStringList()).toList()},
                         {sortedKey, rows->property("sorted").toBool()},
                         {formatKey, provider_->watchFormat()},
                         {rowFormatsKey, provider_->watchRowFormats()}};
        // Only when there are some: a project without them is saved as before.
        const auto columns = rows->property("columns").toStringList();
        if (!columns.isEmpty())
            view.insert(columnsKey, QVariant(columns).toList());
        const auto limits = provider_->watchLimits();
        if (!limits.isEmpty())
            view.insert(limitsKey, limits);
        watch[viewKey] = view;
    }
}

// Puts a saved view into the window; what it does not name is the default.
void ProjectPresentation::showView(const QVariantMap& view)
{
    auto* rows = provider_->watchRows();
    if (!rows) return;
    rows->setProperty("folded", view.value(foldedKey).toStringList());
    // Before the view: the list is laid out once, in its order.
    rows->setProperty("sorted", view.value(sortedKey, false).toBool());
    rows->setProperty("tree", view.value(treeKey).toBool());
    rows->setProperty("columns", view.value(columnsKey).toStringList());
    provider_->restoreWatchLimits(view.value(limitsKey).toMap());
    provider_->setWatchFormat(view.value(formatKey, QStringLiteral("original")).toString());
    provider_->setWatchRowFormats(view.value(rowFormatsKey).toMap());
}

void ProjectPresentation::resetView()
{
    if (!provider_) return;
    const auto fresh = defaults();
    showView({});
    provider_->setWatchIntervalMs(fresh.value(intervalKey).toInt());
    provider_->setWatchIndividual(fresh.value(modeKey) == QStringLiteral("individual"));
}

QVariantMap ProjectPresentation::chosenWatch() const
{
    if (!usable()) return {};
    auto* watched = qobject_cast<ux::WatchlistModel*>(provider_->watchlist());
    const auto held = provider_->watchBindings();
    if (!watched || held.size() != watched->count()) return {};
    auto watch = defaults(provider_->watchIntervalMs(), provider_->watchIndividual());
    watch[fieldsKey] = held;
    for (const auto& entry : std::as_const(held))
        if (entry.toMap().contains(memberKey)) { watch[QStringLiteral("version")] = 2; break; }
    addView(watch);
    return watch;
}

QVariantMap ProjectPresentation::capture(const QVariantMap& viewModes)
{
    if (changing_ || !usable()) return {};
    // Not restored: the project's file is the only record of its Watchlist
    // and open documents, and stays as it is.
    if (!restored_) return {{QStringLiteral("unrestored"), true}};
    rememberWatch();
    addView(watch_);
    QVariantList documents;
    for (int row = 0; row < files_->count(); ++row) {
        const auto index = files_->index(row);
        const auto local = files_->data(index, ux::OpenFiles::LocalFileRole).toString();
        const auto relative = project_->relativePath(local);
        if (relative.isEmpty()) continue;
        QString mode;
        if (viewModes.contains(relative)) mode = viewModes.value(relative).toString();
        else for (const auto& previous : std::as_const(documents_))
            if (previous.toMap().value(QStringLiteral("path")) == relative) {
                mode = previous.toMap().value(QStringLiteral("viewMode")).toString();
                break;
            }
        if (!validMode(mode)) mode.clear();
        documents.push_back(QVariantMap{{QStringLiteral("path"), relative},
            {QStringLiteral("devicePath"), files_->data(index, ux::OpenFiles::DevicePathRole)},
            {QStringLiteral("viewMode"), mode}});
    }
    for (const auto& missing : std::as_const(missingDocuments_)) {
        bool found = false;
        for (const auto& document : documents)
            found |= document.toMap().value(QStringLiteral("path")) == missing.toMap().value(QStringLiteral("path"));
        if (!found) documents.push_back(missing);
    }
    documents_ = documents;
    return {{QStringLiteral("watchlist"), watch_}, {QStringLiteral("openFiles"), documents_}};
}

bool ProjectPresentation::restore(const QVariantMap& saved, bool chosen)
{
    if (changing_) return false;
    const QPointer<ProjectPresentation> alive(this);
    changing_ = true;
    auto release = qScopeGuard([alive] { if (alive) alive->changing_ = false; });
    if (!usable()) return fail(tr("Open a project before restoring its workspace."));
    if (provider_->busy() || provider_->watchActive() || provider_->watchWriting() || provider_->batchPending())
        return fail(tr("Finish or stop the current operation before restoring the workspace."));
    if (QJsonDocument(QJsonObject::fromVariantMap(saved)).toJson(QJsonDocument::Compact).size() > ProjectState::maxFileBytes)
        return fail(tr("The project workspace is too large."));
    auto watch = defaults(provider_->watchIntervalMs(), provider_->watchIndividual());
    QString viewProblem;
    if (saved.contains(QStringLiteral("watchlist"))) {
        const auto value = saved.value(QStringLiteral("watchlist"));
        if (!map(value)) return fail(tr("watchlist must be an object."));
        watch = value.toMap();
        bool ok = false;
        const auto interval = watch.value(intervalKey).toInt(&ok);
        const auto mode = watch.value(modeKey);
        const auto numeric = QJsonValue::fromVariant(watch.value(intervalKey));
        const auto version = QJsonValue::fromVariant(watch.value(QStringLiteral("version")));
        if (!version.isDouble() || (version.toDouble() != 1 && version.toDouble() != 2) || !numeric.isDouble() || !ok ||
            watch.value(intervalKey).toDouble() != interval || interval < 0 || interval > 60000 ||
            !string(mode) || (mode != QStringLiteral("individual") && mode != QStringLiteral("readMany")) ||
            !list(watch.value(fieldsKey)) || watch.value(fieldsKey).toList().size() > provider_->watchLimit())
            return fail(tr("The saved Watchlist has an invalid version, interval, mode or field count."));
        QSet<QStringList> seen;
        for (const auto entries = watch.value(fieldsKey).toList(); const auto& entry : entries) {
            const auto binding = entry.toMap();
            QStringList key{binding.value(QStringLiteral("group")).toString(), binding.value(QStringLiteral("name")).toString()};
            if (binding.contains(memberKey)) key << binding.value(memberKey).toString();
            const bool member = version.toDouble() == 2 && binding.size() == 3 && string(binding.value(memberKey)) &&
                                !binding.value(memberKey).toString().isEmpty();
            if (!map(entry) || (binding.size() != 2 && !member) || !string(binding.value(QStringLiteral("group"))) ||
                !string(binding.value(QStringLiteral("name"))) || binding.value(QStringLiteral("name")).toString().isEmpty() ||
                seen.contains(key)) return fail(tr("A saved Watchlist binding is invalid or repeated."));
            seen.insert(key);
        }
        // How the list was shown is not worth its values, the documents or the Plots.
        if (watch.contains(viewKey) && !validView(watch.value(viewKey))) {
            watch.remove(viewKey);
            viewProblem = tr("The saved view of the Watchlist (folds, sort, columns, value limits, number formats) can't be used: "
                             "its values are all here, shown as in a new project. The next save, at closing too, writes this view over the "
                             "saved one, the value limits with it. To keep that one, copy the project's file first.");
        }
    }
    QVariantList documents;
    QSet<QString> paths;
    if (saved.contains(QStringLiteral("openFiles"))) {
        if (!list(saved.value(QStringLiteral("openFiles")))) return fail(tr("openFiles must be an array."));
        for (const auto files = saved.value(QStringLiteral("openFiles")).toList(); const auto& value : files) {
            const auto entry = value.toMap();
            const auto relative = entry.value(QStringLiteral("path"));
            const auto device = entry.value(QStringLiteral("devicePath"), QString{});
            const auto mode = entry.value(QStringLiteral("viewMode"), QString{});
            const auto local = string(relative) ? project_->filePath(relative.toString()) : QString{};
            const auto normalized = project_->relativePath(local);
            const auto pathKey =
#ifdef Q_OS_WIN
                local.toCaseFolded();
#else
                local;
#endif
            if (!map(value) || local.isEmpty() || normalized.isEmpty() || !string(device) || !string(mode) ||
                !validMode(mode.toString()) || paths.contains(pathKey))
                return fail(tr("An open document has an invalid or repeated project-relative path or view mode."));
            paths.insert(pathKey);
            documents.push_back(QVariantMap{{QStringLiteral("path"), normalized},
                {QStringLiteral("devicePath"), device}, {QStringLiteral("viewMode"), mode}});
        }
    }
    watch_ = watch;
    chosen_ = chosen;
    restored_ = true;
    // The view at once, connected or not: folds are kept by path.
    showView(watch_.value(viewKey).toMap());
    documents_ = documents;
    missingDocuments_.clear();
    unresolved_.clear();
    waiting_.clear();
    error_.clear();
    viewProblem_ = viewProblem;
    applyPending_ = true;
    // A Watchlist restored anew: the values an earlier one lacked are not
    // looked for any more.
    if (!notFound_.isEmpty()) {
        notFound_.clear();
        Q_EMIT notFoundChanged(0, 0);
        if (!alive) return false;
    }
    const auto generation = generation_;
    if (!restoreFiles() || !alive || generation_ != generation) return false;
    // Put on the device now, or as soon as it takes it: without one at the next
    // admission, and while it is busy - a request begun since this one was, by a
    // document opened above - when that ends. Left out of the wait, what is changed
    // later would neither be saved nor stay.
    waitingAdmission_ = true;
    if (session_->ready() && provider_->connected()) {
        const bool applied = applyWatch();
        if (!alive || (!applied && generation_ != generation)) return false;
        waitingAdmission_ = !applied;
    }
    if (waitingAdmission_) setWaiting(true);
    Q_EMIT changed();
    return true;
}

bool ProjectPresentation::restoreFiles()
{
    const QPointer<ProjectPresentation> alive(this);
    const auto generation = generation_;
    const auto documents = documents_;
    for (const auto& entry : documents) {
        const auto document = entry.toMap();
        const auto relative = document.value(QStringLiteral("path")).toString();
        const auto local = project_->filePath(relative);
        if (local.isEmpty() || !QFileInfo(local).isFile()) {
            missingDocuments_.push_back(entry);
            unresolved_.push_back(tr("%1: local document is unavailable").arg(relative));
            continue;
        }
        // Reopening an existing document would reload its local bytes. Leave
        // every already-open editor, including its unsaved changes, untouched.
        // A copy of a device's file saved before it was opened as one is that
        // file still: its record names the device's path (FL-1e).
        auto device = document.value(QStringLiteral("devicePath")).toString();
        if (device.isEmpty()) device = ux::DeviceBytes::devicePathOf(local);
        if (files_->rowOf(local) < 0) files_->open(local, device);
        if (!alive || !usable() || generation_ != generation) return false;
    }
    return true;
}

bool ProjectPresentation::forgetUnresolved()
{
    if (changing_ || !usable() || unavailableCount() == 0) return false;
    const QPointer<ProjectPresentation> alive(this);
    changing_ = true;
    auto release = qScopeGuard([alive] { if (alive) alive->changing_ = false; });
    for (const auto& missing : std::as_const(missingDocuments_)) documents_.removeAll(missing);
    missingDocuments_.clear();
    unresolved_.clear();
    waiting_.clear();
    if (waitingAdmission_)
        setWaiting(true);
    error_.clear();
    Q_EMIT changed();
    return true;
}

bool ProjectPresentation::applyWatch()
{
    if (!usable() || !session_->ready() || !provider_->connected()) return false;
    if (provider_->busy() || provider_->watchActive() || provider_->watchWriting() || provider_->batchPending())
        return fail(tr("The saved Watchlist is waiting for the current operation to finish."));
    const auto saved = watch_.value(fieldsKey).toList();
    const auto generation = generation_;
    const QPointer<ProjectPresentation> alive(this);
    // Rows put into the tree open the branches above them, as any row added
    // does. These are not added but come back: their branches stay as they are
    // folded, unless the values are the user's choice of just now.
    const QPointer<QObject> rows(provider_->watchRows());
    const auto folded = rows ? rows->property("folded") : QVariant();
    // The saved rows in their order, as one change; a path this device lacks
    // stays a row that says so, and is found on a device that has it (WL-4c).
    const auto restored = provider_->restoreWatchBindings(saved);
    if (alive && rows && !chosen_) rows->setProperty("folded", folded);
    if (!alive || !usable() || generation_ != generation || !session_->ready() || !provider_->connected()) return false;
    if (restored.value(QStringLiteral("status")) != QStringLiteral("ok"))
        return fail(tr("The Watchlist changed while restoring its saved bindings."));
    provider_->setWatchIntervalMs(watch_.value(intervalKey).toInt());
    if (!alive || !usable() || generation_ != generation) return false;
    provider_->setWatchIndividual(watch_.value(modeKey) == QStringLiteral("individual"));
    if (!alive || !usable() || generation_ != generation) return false;
    applyPending_ = false;
    // The values that waited for a device are on this one now: how many it
    // has, and the paths it lacks, which the Watchlist keeps as rows (WL-4c).
    if (!waiting_.isEmpty()) {
        QStringList missing;
        for (const auto indices = restored.value(QStringLiteral("missing")).toList(); const auto& at : indices)
            if (const auto index = at.toInt(); index >= 0 && index < saved.size())
                missing.push_back(label(saved.at(index).toMap()));
        const auto total = int(saved.size());
        waiting_.clear();
        notFound_ = missing;
        auto* placed = qobject_cast<ux::WatchlistModel*>(provider_->watchlist());
        notFoundMembership_ = placed ? placed->membership() : 0;
        Q_EMIT watchPlaced(total - int(missing.size()), total, missing);
        if (!alive || !usable() || generation_ != generation) return false;
    }
    unresolved_.clear();
    for (const auto& entry : std::as_const(missingDocuments_))
        unresolved_.push_back(tr("%1: local document is unavailable").arg(entry.toMap().value(QStringLiteral("path")).toString()));
    auto* watched = qobject_cast<ux::WatchlistModel*>(provider_->watchlist());
    membership_ = watched ? watched->membership() : 0;
    interval_ = provider_->watchIntervalMs();
    individual_ = provider_->watchIndividual();
    return true;
}

void ProjectPresentation::admitted()
{
    ++generation_;
    restoreQueued_ = false;
    if (!applyPending_ || !restored_) {
        // Nothing to put on the device: the Watchlist kept its rows and finds
        // them again itself. What it holds now is what the project saves.
        waitingAdmission_ = false;
        membership_ = 0;
        rememberWatch();
        return;
    }
    waitingAdmission_ = true;
    scheduleAdmission();
}

QStringList ProjectPresentation::unavailableDocuments() const
{
    QStringList paths;
    for (const auto& entry : missingDocuments_)
        paths.push_back(entry.toMap().value(QStringLiteral("path")).toString());
    return paths;
}

void ProjectPresentation::setWaiting(bool waiting)
{
    waiting_.clear();
    if (!waiting) return;
    for (const auto entries = watch_.value(fieldsKey).toList(); const auto& entry : entries) {
        waiting_.push_back(label(entry.toMap()));
        unresolved_.push_back(tr("%1: waiting for a device").arg(waiting_.back()));
    }
}

void ProjectPresentation::checkNotFound(bool force)
{
    if (notFound_.isEmpty() || !provider_) return;
    auto* watched = qobject_cast<ux::WatchlistModel*>(provider_->watchlist());
    if (!watched) return;
    // Only when the Fields it holds changed (a row found on a device) or a
    // row left: readings alone never move it.
    const auto membership = watched->membership();
    if (!force && membership == notFoundMembership_) return;
    notFoundMembership_ = membership;
    QHash<QString, bool> unbound;
    for (int row = 0; row < watched->count(); ++row)
        unbound.insert(watched->data(watched->index(row, 0), ux::WatchlistModel::NameRole).toString(),
                       watched->isUnbound(row));
    QStringList still;
    int found = 0, removed = 0;
    for (const auto& path : std::as_const(notFound_)) {
        const auto row = unbound.constFind(path);
        if (row == unbound.cend()) ++removed;
        else if (!*row) ++found;
        else still.push_back(path);
    }
    if (still.size() == notFound_.size()) return;
    notFound_ = still;
    Q_EMIT notFoundChanged(found, removed);
}

void ProjectPresentation::scheduleAdmission()
{
    if (changing_ || restoreQueued_ || !waitingAdmission_ || !applyPending_ || !restored_ || !usable() || !session_->ready() ||
        !provider_->connected() || provider_->busy() || provider_->watchActive() ||
        provider_->watchWriting() || provider_->batchPending()) return;
    const auto generation = generation_;
    restoreQueued_ = true;
    // The Session's existing registry admits/rebuilds providers synchronously.
    // Its publication must finish before adding local watch rows.
    QTimer::singleShot(0, this, [this, generation] {
        if (generation != generation_) return;
        restoreQueued_ = false;
        if (changing_ || !waitingAdmission_ || !usable() || !session_->ready()) return;
        // A foreground request may have started in another admission receiver.
        // Retain the desired names until its normal state notification retries.
        if (provider_->busy() || provider_->watchActive() || provider_->watchWriting() || provider_->batchPending()) return;
        changing_ = true;
        const QPointer<ProjectPresentation> alive(this);
        auto release = qScopeGuard([alive] { if (alive) alive->changing_ = false; });
        error_.clear();
        const bool applied = applyWatch();
        if (alive && applied) waitingAdmission_ = false;
        if (alive) Q_EMIT changed();
    });
}
} // namespace telemetry_client
