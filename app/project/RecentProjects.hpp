// The projects opened lately, for File > Recent projects, the Start card, the
// Files section and "Open a project first". MIT.
#ifndef TELEMETRY_CLIENT_RECENT_PROJECTS_HPP
#define TELEMETRY_CLIENT_RECENT_PROJECTS_HPP
#pragma once

#include "../AskApart.hpp"

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QVariantList>
#include <functional>

namespace telemetry_client {
// Up to `limit` .tproj paths with the time each was last opened, newest first,
// in an INI file of their own (QStandardPaths' AppConfigLocation in the
// program; checks give a temporary one; empty keeps them in memory). Only paths
// and times: never a project's contents. Whether each file is still there is
// asked off the GUI thread - a drive that is gone may take long to say so -
// and arrives as `found`.
//
// Every window of the program shares the file. A change is made to the list as
// the file holds it at that moment, never to a copy read earlier: what another
// window opened stays, and what it removed stays removed.
class RecentProjects final : public QObject {
    Q_OBJECT
    // [{path, name, folder, time, found}]: path, the .tproj (forward slashes);
    // folder, where it is, in the system's form; time, ISO 8601; found, true,
    // false, or undefined until known.
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
public:
    static constexpr int limit = 10;
    // Whether a file is there. A check stands in for a drive that does not answer.
    using Look = std::function<bool(const QString& path)>;
    explicit RecentProjects(const QString& file = {}, QObject* parent = nullptr, Look look = {});
    ~RecentProjects() override;
    QVariantList entries() const;
    // A project was created or opened: it goes first.
    Q_INVOKABLE void add(const QString& path);
    Q_INVOKABLE void remove(const QString& path);
    // A project renamed or saved elsewhere: the entry follows it, in place.
    Q_INVOKABLE void replace(const QString& from, const QString& to);
    Q_INVOKABLE void clear();
    // Asks again whether each file is there; the answer comes as `found`. Asked
    // while an earlier question is unanswered, it is asked once more after it.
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
    struct Change {
        enum class Kind { Add, Remove, Replace, Clear } kind;
        QString path, to, time;
    };
    static void apply(QList<Entry>& list, const Change& change);
    void make(Change change);
    void store();
    QString file_;
    Look look_;
    QList<Entry> entries_;
    // Made here and not in the file yet: it could not be read or written then.
    QList<Change> unsaved_;
    Turns turns_{5000};
    bool askAgain_ = false;
    // The files changed here while a question was unanswered.
    QStringList sinceAsked_;
};
} // namespace telemetry_client
#endif
