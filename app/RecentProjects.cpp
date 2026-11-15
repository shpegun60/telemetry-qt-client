// Recent projects: paths and times only, existence asked off the GUI thread. MIT.
#include "RecentProjects.hpp"

#include <QtConcurrent/QtConcurrentRun>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QFutureWatcher>
#include <QtCore/QSettings>
#include <QtCore/QVariantMap>

namespace telemetry_client {
namespace {
const QString listKey = QStringLiteral("projects/recent");
#ifdef Q_OS_WIN
constexpr auto pathCase = Qt::CaseInsensitive;
#else
constexpr auto pathCase = Qt::CaseSensitive;
#endif

QString clean(const QString& path)
{
    return path.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(QDir::fromNativeSeparators(path)).absoluteFilePath());
}
} // namespace

RecentProjects::RecentProjects(const QString& file, QObject* parent) : QObject(parent)
{
    if (file.isEmpty())
        return;
    settings_ = std::make_unique<QSettings>(file, QSettings::IniFormat);
    // A list of {path, time}; anything else in the file is not ours to keep.
    const auto stored = settings_->value(listKey).toList();
    for (const auto& item : stored) {
        const auto map = item.toMap();
        const auto path = clean(map.value(QStringLiteral("path")).toString());
        if (path.isEmpty() || entries_.size() >= limit)
            continue;
        bool known = false;
        for (const auto& entry : std::as_const(entries_))
            known = known || entry.path.compare(path, pathCase) == 0;
        if (!known)
            entries_.append({path, map.value(QStringLiteral("time")).toString()});
    }
    check();
}

RecentProjects::~RecentProjects() = default;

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

void RecentProjects::store()
{
    if (!settings_)
        return;
    QVariantList stored;
    for (const auto& entry : std::as_const(entries_))
        stored.append(QVariantMap{{QStringLiteral("path"), entry.path}, {QStringLiteral("time"), entry.time}});
    settings_->setValue(listKey, stored);
    settings_->sync();
}

void RecentProjects::add(const QString& path)
{
    const auto file = clean(path);
    if (file.isEmpty())
        return;
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (it->path.compare(file, pathCase) == 0)
            it = entries_.erase(it);
        else
            ++it;
    }
    entries_.prepend({file, QDateTime::currentDateTime().toString(Qt::ISODate), 1});
    while (entries_.size() > limit)
        entries_.removeLast();
    store();
    Q_EMIT changed();
}

void RecentProjects::remove(const QString& path)
{
    const auto file = clean(path);
    const auto before = entries_.size();
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (it->path.compare(file, pathCase) == 0)
            it = entries_.erase(it);
        else
            ++it;
    }
    if (entries_.size() == before)
        return;
    store();
    Q_EMIT changed();
}

void RecentProjects::replace(const QString& from, const QString& to)
{
    const auto old = clean(from), now = clean(to);
    if (old.isEmpty() || now.isEmpty())
        return;
    for (auto& entry : entries_) {
        if (entry.path.compare(old, pathCase) == 0) {
            entry.path = now;
            entry.found = 1;
            // The renamed file no longer stands twice in the list.
            for (auto it = entries_.begin(); it != entries_.end();) {
                if (&*it != &entry && it->path.compare(now, pathCase) == 0)
                    it = entries_.erase(it);
                else
                    ++it;
            }
            store();
            Q_EMIT changed();
            return;
        }
    }
    add(now);
}

void RecentProjects::clear()
{
    if (entries_.isEmpty())
        return;
    entries_.clear();
    store();
    Q_EMIT changed();
}

bool RecentProjects::exists(const QString& path) const
{
    return !path.isEmpty() && QFileInfo(clean(path)).isFile();
}

void RecentProjects::check()
{
    QStringList paths;
    for (const auto& entry : std::as_const(entries_))
        paths.append(entry.path);
    if (paths.isEmpty())
        return;
    const auto asked = ++asked_;
    auto* watcher = new QFutureWatcher<QList<bool>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, asked, paths] {
        watcher->deleteLater();
        if (asked != asked_)
            return;
        const auto found = watcher->result();
        bool moved = false;
        for (int i = 0; i < paths.size() && i < found.size(); ++i) {
            for (auto& entry : entries_) {
                if (entry.path == paths.at(i) && entry.found != int(found.at(i))) {
                    entry.found = found.at(i) ? 1 : 0;
                    moved = true;
                }
            }
        }
        if (moved)
            Q_EMIT changed();
    });
    // Only the paths travel; the answer comes back on this object's thread.
    watcher->setFuture(QtConcurrent::run([paths] {
        QList<bool> found;
        for (const auto& path : paths)
            found.append(QFileInfo(path).isFile());
        return found;
    }));
}
} // namespace telemetry_client
