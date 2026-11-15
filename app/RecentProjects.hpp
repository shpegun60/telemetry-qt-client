// The projects opened lately, for File > Recent projects, the Start card, the
// Files section and "Open a project first". MIT.
#ifndef TELEMETRY_CLIENT_RECENT_PROJECTS_HPP
#define TELEMETRY_CLIENT_RECENT_PROJECTS_HPP
#pragma once

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QVariantList>
#include <memory>

class QSettings;

namespace telemetry_client {
// Up to `limit` .tproj paths with the time each was last opened, newest first,
// in an INI file of their own (QStandardPaths' AppConfigLocation in the
// program; checks give a temporary one; empty keeps them in memory). Only paths
// and times: never a project's contents. Whether each file is still there is
// asked off the GUI thread - a drive that is gone may take long to say so -
// and arrives as `found`.
class RecentProjects final : public QObject {
    Q_OBJECT
    // [{path, name, folder, time, found}]: path, the .tproj (forward slashes);
    // folder, where it is, in the system's form; time, ISO 8601; found, true,
    // false, or undefined until known.
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
public:
    static constexpr int limit = 10;
    explicit RecentProjects(const QString& file = {}, QObject* parent = nullptr);
    ~RecentProjects() override;
    QVariantList entries() const;
    // A project was created or opened: it goes first.
    Q_INVOKABLE void add(const QString& path);
    Q_INVOKABLE void remove(const QString& path);
    // A project renamed or saved elsewhere: the entry follows it, in place.
    Q_INVOKABLE void replace(const QString& from, const QString& to);
    Q_INVOKABLE void clear();
    // Asks again whether each file is there; the answer comes as `found`.
    Q_INVOKABLE void check();
    // Whether this one file is there now, asked when it is chosen.
    Q_INVOKABLE bool exists(const QString& path) const;
Q_SIGNALS:
    void changed();
private:
    struct Entry {
        QString path, time;
        int found = -1; // -1 not known yet, 0 gone, 1 there
    };
    void store();
    std::unique_ptr<QSettings> settings_;
    QList<Entry> entries_;
    // Answers to an older question are dropped.
    int asked_ = 0;
};
} // namespace telemetry_client
#endif
