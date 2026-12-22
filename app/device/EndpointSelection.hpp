// Explicit endpoint activation for one client panel. SPDX-License-Identifier: MIT
#ifndef TELEMETRY_CLIENT_ENDPOINT_SELECTION_HPP
#define TELEMETRY_CLIENT_ENDPOINT_SELECTION_HPP
#pragma once

#include <QtCore/QObject>
#include <QtCore/QPersistentModelIndex>
#include <QtCore/QPointer>
#include <QtCore/QString>

namespace telemetry::ux {
class DynamicConfiguratorProvider;
class EndpointModel;
}
namespace telemetry::integration::qt { class ConnectionSession; }

namespace telemetry_client {
// GUI-thread only. The provider and session are borrowed and may disappear.
// One instance per presentation panel, sharing the existing connection/FIFO.
// False from request means either confirmation is pending or selection refused.
// Confirmation explicitly discards before selecting; a later refusal does not
// reconstruct the discarded draft. It never applies or executes an operation.
class EndpointSelection final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool pending READ pending NOTIFY stateChanged)
    Q_PROPERTY(QString targetLabel READ targetLabel NOTIFY stateChanged)
public:
    EndpointSelection(telemetry::ux::DynamicConfiguratorProvider* provider,
                      telemetry::integration::qt::ConnectionSession* session,
                      QObject* parent = nullptr);
    ~EndpointSelection() override;
    Q_DISABLE_COPY_MOVE(EndpointSelection)

    bool pending() const { return pending_; }
    QString targetLabel() const { return targetLabel_; }
    Q_INVOKABLE bool request(const QModelIndex& target);
    Q_INVOKABLE bool confirm();
    Q_INVOKABLE void cancel();
Q_SIGNALS:
    void stateChanged();
    // Only a successful, still-current explicit activation may reveal Details.
    void activated();
private:
    enum class Discard { Refuse, Allow };
    bool admitted() const;
    bool available() const;
    bool validTarget(const QModelIndex& target) const;
    bool sourceUnchanged() const;
    bool selectNow(const QModelIndex& target, Discard discard);
    void invalidate();
    void clearPending();
    void providerChanged();

    QPointer<telemetry::ux::DynamicConfiguratorProvider> provider_;
    QPointer<telemetry::integration::qt::ConnectionSession> session_;
    QPointer<telemetry::ux::EndpointModel> model_;
    QPersistentModelIndex target_;
    QString targetLabel_;
    quint64 epoch_ = 0;
    quint64 pendingEpoch_ = 0;
    quint32 targetId_ = 0;
    quint32 sourceId_ = 0;
    int targetCategory_ = 0;
    int sourceCategory_ = 0;
    bool pending_ = false;
    bool operating_ = false;
};
} // namespace telemetry_client
#endif
