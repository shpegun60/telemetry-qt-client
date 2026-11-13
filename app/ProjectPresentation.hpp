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
    Q_PROPERTY(int unavailableCount READ unavailableCount NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    ProjectPresentation(ProjectState* project, telemetry::ux::DynamicConfiguratorProvider* provider,
                        telemetry::ux::OpenFiles* files,
                        telemetry::integration::qt::ConnectionSession* session,
                        QObject* parent = nullptr);
    QStringList unresolved() const { return unresolved_; }
    QString error() const { return error_; }
    int unavailableCount() const { return int(missingFields_.size() + missingDocuments_.size()); }
    // viewModes is {project-relative-path: "decoded"/"table"/"text"/"hex"}.
    // Unknown bindings and missing local documents remain in the returned state.
    Q_INVOKABLE QVariantMap capture(const QVariantMap& viewModes = {});
    // Explicit NEW-project decision: adopt the already chosen live Watchlist
    // without restoring defaults or sending a request. Not a reconnect path.
    Q_INVOKABLE bool adoptCurrentWatch();
    // Accepted while disconnected; watch bindings resolve at the next admission.
    // Invalid input or an active watch/foreground operation changes nothing.
    Q_INVOKABLE bool restore(const QVariantMap& saved);
    // Forgets only last-confirmed missing bindings/documents. Names waiting for
    // the first device admission are retained; live rows/editors are untouched.
    Q_INVOKABLE bool forgetUnresolved();
Q_SIGNALS:
    void changed();
private:
    void projectChanged();
    void rememberWatch();
    void admitted();
    void scheduleAdmission();
    bool applyWatch();
    bool restoreFiles();
    bool fail(const QString& error);
    bool usable() const;

    QPointer<ProjectState> project_;
    QPointer<telemetry::ux::DynamicConfiguratorProvider> provider_;
    QPointer<telemetry::ux::OpenFiles> files_;
    QPointer<telemetry::integration::qt::ConnectionSession> session_;
    QString root_, error_;
    QVariantMap watch_;
    QVariantList documents_, missingFields_, missingDocuments_;
    QStringList unresolved_;
    quint64 generation_ = 0, membership_ = 0;
    int interval_ = -1;
    bool individual_ = false, waitingAdmission_ = true, changing_ = false, restoreQueued_ = false;
};
} // namespace telemetry_client
#endif
