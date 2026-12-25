// Project-owned presentation metadata over the host's existing Session. MIT.
#ifndef TELEMETRY_CLIENT_PROJECT_PRESENTATION_HPP
#define TELEMETRY_CLIENT_PROJECT_PRESENTATION_HPP
#pragma once

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QStringList>
#include <QtCore/QVariantMap>

namespace telemetry::integration::qt { class ConnectionSession; }
namespace telemetry::ux { class DynamicConfiguratorProvider; class OpenFiles; }

namespace telemetry_client {
class ProjectState;

// GUI-thread only. Saves names, never schema-local endpoint ids or samples.
// Restoring restores membership/settings and local documents only: it never
// selects an endpoint, reads the device, starts polling or resumes mutations.
class ProjectPresentation final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList unresolved READ unresolved NOTIFY changed)
    // The saved watched values waiting for a device to be put on, by path
    // ("measure/Voltage"), and the project's local documents not there: each
    // one grouped warning in Problems, the list in its detail (LG-1).
    Q_PROPERTY(QStringList waiting READ waiting NOTIFY changed)
    Q_PROPERTY(QStringList unavailableDocuments READ unavailableDocuments NOTIFY changed)
    // The waiting values the device they were put on lacked, while the
    // Watchlist still holds them unbound: what Problems keeps after a partial
    // placement, until they are found on a device or leave the Watchlist.
    Q_PROPERTY(QStringList notFound READ notFound NOTIFY notFoundChanged)
    Q_PROPERTY(int unavailableCount READ unavailableCount NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    ProjectPresentation(ProjectState* project, telemetry::ux::DynamicConfiguratorProvider* provider,
                        telemetry::ux::OpenFiles* files,
                        telemetry::integration::qt::ConnectionSession* session,
                        QObject* parent = nullptr);
    QStringList unresolved() const { return unresolved_; }
    QStringList waiting() const { return waiting_; }
    QStringList unavailableDocuments() const;
    QStringList notFound() const { return notFound_; }
    // Why the last call was refused, or, of a restore that was not, what of
    // the saved state was left out: one line either way.
    QString error() const { return error_.isEmpty() ? viewProblem_ : error_; }
    // A saved Watchlist path this device lacks is a row of the Watchlist
    // itself (WL-4c), so only documents are counted here.
    int unavailableCount() const { return int(missingDocuments_.size()); }
    // A project whose restore failed (or has not run) returns only
    // {"unrestored": true}: its file's watchlist and openFiles must stand.
    // viewModes is {project-relative-path: "decoded"/"table"/"text"/"hex"}.
    // Unknown bindings and missing local documents remain in the returned state.
    Q_INVOKABLE QVariantMap capture(const QVariantMap& viewModes = {});
    // The Watchlist as the window holds it now, whether or not a project was
    // restored: what a user chose before the project was picked. Empty when it
    // cannot be told.
    Q_INVOKABLE QVariantMap chosenWatch() const;
    // Explicit NEW-project decision: adopt the already chosen live Watchlist
    // without restoring defaults or sending a request. Not a reconnect path.
    Q_INVOKABLE bool adoptCurrentWatch();
    // Accepted while disconnected; watch bindings resolve at the next admission.
    // Invalid input or an active watch/foreground operation changes nothing -
    // but how the Watchlist was shown (its view) costs that alone: a view that
    // is invalid or too long is left out, the rest opens, and error() says so.
    // chosen: its Watchlist is the user's choice of just now (chosenWatch), not
    // the project's own: its rows are shown, whatever branches are folded.
    // True while a device that is busy has not taken the Watchlist yet: it
    // does when the request under way ends.
    Q_INVOKABLE bool restore(const QVariantMap& saved, bool chosen = false);
    // What a project that is gone left in the provider: how its Watchlist was
    // shown (folds, sort, tree, columns, limits, number formats) and read
    // (interval, mode). The rows and the Plots are the caller's to clear.
    Q_INVOKABLE void resetView();
    // Forgets only last-confirmed missing documents. Names waiting for the
    // first device admission are retained; live rows/editors are untouched.
    Q_INVOKABLE bool forgetUnresolved();
Q_SIGNALS:
    void changed();
    // The waiting values were put on the device just admitted: how many it
    // has of how many, and the paths it lacks. Before changed().
    void watchPlaced(int found, int total, const QStringList& missing);
    // notFound changed: of those that left it, found on a device and gone
    // from the Watchlist; both 0 when the project changed under them.
    void notFoundChanged(int found, int removed);
private:
    void projectChanged();
    void rememberWatch();
    void admitted();
    void scheduleAdmission();
    bool applyWatch();
    void addView(QVariantMap& watch) const;
    void showView(const QVariantMap& view);
    bool restoreFiles();
    bool fail(const QString& error);
    void checkNotFound(bool force = false);
    void setWaiting(bool waiting);
    bool usable() const;

    QPointer<ProjectState> project_;
    QPointer<telemetry::ux::DynamicConfiguratorProvider> provider_;
    QPointer<telemetry::ux::OpenFiles> files_;
    QPointer<telemetry::integration::qt::ConnectionSession> session_;
    // viewProblem_: the restored project's view was left out.
    QString error_, viewProblem_;
    int projectGeneration_ = 0; // ProjectState's, of the project this holds the state of
    QVariantMap watch_;
    QVariantList documents_, missingDocuments_;
    QStringList unresolved_, waiting_, notFound_;
    quint64 notFoundMembership_ = 0;
    quint64 generation_ = 0, membership_ = 0;
    int interval_ = -1;
    bool individual_ = false, waitingAdmission_ = true, changing_ = false, restoreQueued_ = false;
    // A restored Watchlist not yet put on a device. Without one, a device's
    // admission changes nothing: the Watchlist keeps its rows across a
    // disconnect and finds them again on the next device itself (WL-4c).
    bool applyPending_ = true;
    // Its rows are the user's choice (restore).
    bool chosen_ = false;
    // The saved state has been put into the window (or adopted from it), so
    // what capture() returns is the window's. Until then the project's file
    // is not written over: capture() says "unrestored" and the caller keeps
    // the file's own keys.
    bool restored_ = false;
};
} // namespace telemetry_client
#endif
