// Recent projects: paths and times only, existence asked off the GUI thread,
// one list for every window of the program. MIT.
#include "RecentProjects.hpp"

#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QLockFile>
#include <QtCore/QSettings>
#include <QtCore/QVariantMap>
#include <algorithm>
#include <utility>

namespace telemetry_client {
namespace {
constexpr QLatin1StringView listKey{"projects/recent"};
constexpr int turnWaitMs = 500;
#ifdef Q_OS_WIN
constexpr auto pathCase = Qt::CaseInsensitive;
#else
constexpr auto pathCase = Qt::CaseSensitive;
#endif

QString clean(const QString& path)
{
    return path.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(QDir::fromNativeSeparators(path)).absoluteFilePath());
}

bool same(const QString& a, const QString& b)
{
    return a.compare(b, pathCase) == 0;
}

QString now()
{
    return QDateTime::currentDateTime().toString(Qt::ISODate);
}

// A list of {path, time}; anything else in the file is not ours to keep.
template <class Entry>
QList<Entry> listIn(const QSettings& settings, int limit)
{
    QList<Entry> list;
    const auto stored = settings.value(listKey).toList();
    for (const auto& item : stored) {
        const auto map = item.toMap();
        const auto path = clean(map.value(QStringLiteral("path")).toString());
        if (path.isEmpty() || list.size() >= limit ||
            std::ranges::any_of(list, [&](const Entry& entry) { return same(entry.path, path); }))
            continue;
        list.append({path, map.value(QStringLiteral("time")).toString()});
    }
    return list;
}
} // namespace

RecentProjects::RecentProjects(const QString& file, QObject* parent, Look look)
    : QObject(parent), file_(file), look_(look ? std::move(look) : Look([](const QString& path) { return QFileInfo(path).isFile(); }))
{
    if (file_.isEmpty())
        return;
    // Held open while it is read: see store().
    if (QFile held(file_); held.open(QIODevice::ReadOnly))
        entries_ = listIn<Entry>(QSettings(file_, QSettings::IniFormat), limit);
    check();
}

RecentProjects::~RecentProjects()
{
    // The file may have been held only when the project was opened.
    if (!unsaved_.isEmpty())
        store();
}

QVariantList RecentProjects::entries() const
{
    QVariantList list;
    for (const auto& entry : entries_) {
        const QFileInfo info(entry.path);
        QVariantMap row{{QStringLiteral("path"), entry.path},
                        {QStringLiteral("name"), info.completeBaseName()},
                        {QStringLiteral("folder"), QDir::toNativeSeparators(info.absolutePath())},
                        {QStringLiteral("time"), entry.time}};
        if (entry.found >= 0)
            row.insert(QStringLiteral("found"), entry.found == 1);
        list.append(row);
    }
    return list;
}

void RecentProjects::apply(QList<Entry>& list, const Change& change)
{
    const auto at = [&](const QString& path) {
        return std::ranges::find_if(list, [&](const Entry& entry) { return same(entry.path, path); });
    };
    switch (change.kind) {
    case Change::Kind::Clear:
        list.clear();
        return;
    case Change::Kind::Remove:
        list.removeIf([&](const Entry& entry) { return same(entry.path, change.path); });
        return;
    case Change::Kind::Replace:
        if (at(change.path) != list.end()) {
            // The file it is now no longer stands twice in the list.
            if (!same(change.path, change.to))
                list.removeIf([&](const Entry& entry) { return same(entry.path, change.to); });
            auto entry = at(change.path);
            entry->path = change.to;
            entry->found = 1;
            return;
        }
        apply(list, {Change::Kind::Add, change.to, {}, change.time});
        return;
    case Change::Kind::Add:
        list.removeIf([&](const Entry& entry) { return same(entry.path, change.path); });
        list.prepend({change.path, change.time, 1});
        while (list.size() > limit)
            list.removeLast();
        return;
    }
}

void RecentProjects::make(Change change)
{
    apply(entries_, change);
    // A question under way was asked before this: of these its answer is an old one.
    sinceAsked_ << change.path << change.to;
    if (!file_.isEmpty()) {
        unsaved_.append(std::move(change));
        store();
    }
    Q_EMIT changed();
}

void RecentProjects::store()
{
    // One window at a time reads the list, makes its changes and writes it. QSettings
    // locks its own write alone, under the name with ".lock". A turn that is not given
    // in time - a folder that takes no lock - costs that protection, not the change.
    QDir().mkpath(QFileInfo(file_).absolutePath());
    QLockFile turn(file_ + QStringLiteral(".turn"));
    (void)turn.tryLock(turnWaitMs);
    // A file that is there and can't be read now would lose what it holds if it were written
    // anyway: the changes wait for the next one, or for this window's end. Held open while it
    // is read, no other program can take it for itself in between.
    QFile held(file_);
    const bool present = held.exists();
    if (present && !held.open(QIODevice::ReadOnly))
        return;
    QSettings settings(file_, QSettings::IniFormat);
    // Without the file, or with one that is no list any more, it is made again from what this
    // window holds.
    auto list = entries_;
    if (present && settings.status() == QSettings::NoError && settings.contains(listKey)) {
        list = listIn<Entry>(settings, limit);
        for (const auto& change : std::as_const(unsaved_))
            apply(list, change);
        for (auto& entry : list)
            for (const auto& known : std::as_const(entries_))
                if (entry.found < 0 && same(entry.path, known.path))
                    entry.found = known.found;
    }
    held.close();
    QVariantList stored;
    for (const auto& entry : std::as_const(list))
        stored.append(QVariantMap{{QStringLiteral("path"), entry.path}, {QStringLiteral("time"), entry.time}});
    settings.setValue(listKey, stored);
    settings.sync();
    if (settings.status() == QSettings::AccessError)
        return;
    unsaved_.clear();
    entries_ = std::move(list);
}

void RecentProjects::add(const QString& path)
{
    if (const auto file = clean(path); !file.isEmpty())
        make({Change::Kind::Add, file, {}, now()});
}

void RecentProjects::remove(const QString& path)
{
    const auto file = clean(path);
    if (std::ranges::any_of(entries_, [&](const Entry& entry) { return same(entry.path, file); }))
        make({Change::Kind::Remove, file, {}, now()});
}

void RecentProjects::replace(const QString& from, const QString& to)
{
    const auto old = clean(from), file = clean(to);
    if (!old.isEmpty() && !file.isEmpty())
        make({Change::Kind::Replace, old, file, now()});
}

void RecentProjects::clear()
{
    if (!entries_.isEmpty())
        make({Change::Kind::Clear, {}, {}, now()});
}

bool RecentProjects::exists(const QString& path) const
{
    return !path.isEmpty() && QFileInfo(clean(path)).isFile();
}

void RecentProjects::check()
{
    if (entries_.isEmpty())
        return;
    // The lists ask each time they are shown, and a drive that is gone takes long to answer.
    if (!turns_.free()) {
        askAgain_ = true;
        return;
    }
    askAgain_ = false;
    sinceAsked_.clear();
    QStringList paths;
    for (const auto& entry : std::as_const(entries_))
        paths.append(entry.path);
    // Only the paths travel; the answer comes back on this object's thread.
    askApart(QStringLiteral("Recent projects"), [paths, look = look_] {
        QList<bool> found;
        for (const auto& path : paths)
            found.append(look(path));
        return found;
    }).then(this, [this, paths, number = turns_.next()](const QList<bool>& found) {
        if (!turns_.take(number))
            return;
        bool moved = false;
        for (int i = 0; i < paths.size() && i < found.size(); ++i) {
            for (auto& entry : entries_) {
                if (entry.path == paths.at(i) && entry.found != int(found.at(i)) && !sinceAsked_.contains(entry.path)) {
                    entry.found = found.at(i) ? 1 : 0;
                    moved = true;
                }
            }
        }
        if (askAgain_)
            check();
        if (moved)
            Q_EMIT changed();
    });
}
} // namespace telemetry_client
