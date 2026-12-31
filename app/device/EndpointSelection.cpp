// Explicit endpoint activation for one client panel. SPDX-License-Identifier: MIT
#include "EndpointSelection.hpp"

#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <integration/qt/ConnectionSession.hpp>

namespace telemetry_client {
namespace ux = telemetry::ux;
using Session = telemetry::integration::qt::ConnectionSession;

EndpointSelection::EndpointSelection(ux::DynamicConfiguratorProvider* provider,
                                   Session* session, QObject* parent)
    : QObject(parent), provider_(provider), session_(session),
      model_(provider ? qobject_cast<ux::EndpointModel*>(provider->endpoints()) : nullptr)
{
    if (model_) {
        connect(model_, &QAbstractItemModel::modelAboutToBeReset, this, &EndpointSelection::invalidate);
        connect(model_, &QAbstractItemModel::rowsAboutToBeInserted, this, &EndpointSelection::invalidate);
        connect(model_, &QAbstractItemModel::rowsAboutToBeRemoved, this, &EndpointSelection::invalidate);
        connect(model_, &QAbstractItemModel::rowsAboutToBeMoved, this, &EndpointSelection::invalidate);
        connect(model_, &QAbstractItemModel::columnsAboutToBeInserted, this, &EndpointSelection::invalidate);
        connect(model_, &QAbstractItemModel::columnsAboutToBeRemoved, this, &EndpointSelection::invalidate);
        connect(model_, &QAbstractItemModel::columnsAboutToBeMoved, this, &EndpointSelection::invalidate);
        connect(model_, &QAbstractItemModel::layoutAboutToBeChanged, this, &EndpointSelection::invalidate);
        connect(model_, &QObject::destroyed, this, &EndpointSelection::invalidate);
    }
    if (provider_) {
        connect(provider_, &ux::DynamicConfiguratorProvider::stateChanged,
                this, &EndpointSelection::providerChanged);
        connect(provider_, &QObject::destroyed, this, &EndpointSelection::invalidate);
    }
    if (session_) {
        connect(session_, &Session::admissionChanged, this, &EndpointSelection::invalidate);
        connect(session_, &Session::stateChanged, this, &EndpointSelection::providerChanged);
        connect(session_, &QObject::destroyed, this, &EndpointSelection::invalidate);
    }
}

EndpointSelection::~EndpointSelection() = default;

bool EndpointSelection::admitted() const
{
    // Watch polling belongs to the shared FIFO, not this panel's foreground
    // busy state; selecting metadata remains available while polling.
    return provider_ && session_ && model_ && session_->ready() &&
        !session_->recoveryRequired() && provider_->connected() &&
        !model_->changing();
}

bool EndpointSelection::available() const
{
    return admitted() && !provider_->busy();
}

bool EndpointSelection::validTarget(const QModelIndex& target) const
{
    return model_ && target.isValid() && target.model() == model_ &&
        !model_->endpoint(target).isEmpty();
}

bool EndpointSelection::sourceUnchanged() const
{
    if (!provider_ || !model_) return false;
    const auto current = provider_->selectedEndpointIndex();
    return sourceCategory_ == 0 ? !current.isValid()
        : model_->matchesEndpoint(current, sourceCategory_, sourceId_);
}

void EndpointSelection::clearPending()
{
    target_ = QModelIndex{};
    targetLabel_.clear();
    targetId_ = sourceId_ = 0;
    targetCategory_ = sourceCategory_ = 0;
    pending_ = false;
}

void EndpointSelection::invalidate()
{
    ++epoch_;
    if (!pending_) return;
    const bool wasOperating = operating_;
    operating_ = true;
    clearPending();
    QPointer<EndpointSelection> alive(this);
    Q_EMIT stateChanged();
    if (alive) operating_ = wasOperating;
}

void EndpointSelection::cancel()
{
    // Also invalidates an in-progress synchronous publication: a direct
    // receiver cannot cancel and still let that activation reveal a dock.
    invalidate();
}

void EndpointSelection::providerChanged()
{
    if (pending_ && (!provider_ || !session_ || !session_->ready() || session_->recoveryRequired() ||
        !provider_->connected() || !sourceUnchanged())) invalidate();
}

bool EndpointSelection::request(const QModelIndex& target)
{
    if (operating_ || pending_ || !admitted() || !validTarget(target)) return false;
    // Revealing the current presentation does not change native selection.
    // It remains useful while its foreground request is still completing.
    if (target == provider_->selectedEndpointIndex() && provider_->busy()) {
        operating_ = true;
        QPointer<EndpointSelection> alive(this);
        Q_EMIT activated();
        if (alive) operating_ = false;
        return true;
    }
    if (!available()) return false;
    // The provider decides whether this is a safe fresh no-op or an explicit
    // re-preparation of cancelled/stale request arguments. Do not skip it here.
    if (target == provider_->selectedEndpointIndex() || !provider_->selectionRequiresDiscard())
        return selectNow(target, Discard::Refuse);

    const auto facts = model_->endpoint(target);
    const auto source = model_->endpoint(provider_->selectedEndpointIndex());
    target_ = target;
    targetId_ = facts.value(QStringLiteral("id")).toUInt();
    targetCategory_ = facts.value(QStringLiteral("category")).toInt();
    sourceId_ = source.value(QStringLiteral("id")).toUInt();
    sourceCategory_ = source.value(QStringLiteral("category")).toInt();
    targetLabel_ = facts.value(QStringLiteral("path")).toString();
    if (targetLabel_.isEmpty()) targetLabel_ = facts.value(QStringLiteral("name")).toString();
    pendingEpoch_ = epoch_;
    pending_ = true;
    operating_ = true;
    QPointer<EndpointSelection> alive(this);
    Q_EMIT stateChanged();
    if (alive) operating_ = false;
    return false;
}

bool EndpointSelection::confirm()
{
    if (operating_ || !pending_) return false;
    if (pendingEpoch_ != epoch_ || !model_ ||
        !model_->matchesEndpoint(target_, targetCategory_, targetId_) || !sourceUnchanged()) {
        invalidate();
        return false;
    }
    if (!available()) return false;
    return selectNow(target_, Discard::Allow);
}

bool EndpointSelection::selectNow(const QModelIndex& target, Discard discard)
{
    if (!available() || !validTarget(target)) return false;
    const QModelIndex selected = provider_->selectedEndpointIndex();
    const bool different = selected != target;
    if (different && provider_->selectionRequiresDiscard() && discard == Discard::Refuse) return false;
    const auto provider = provider_;
    const auto session = session_;
    const auto model = model_;
    const auto token = epoch_;
    const QPersistentModelIndex wanted(target);
    const auto facts = model->endpoint(target);
    const auto id = facts.value(QStringLiteral("id")).toUInt();
    const auto category = facts.value(QStringLiteral("category")).toInt();
    const bool publish = pending_;
    operating_ = true;
    clearPending();
    QPointer<EndpointSelection> alive(this);
    const auto current = [&] {
        return alive && epoch_ == token && provider && session && model &&
            provider_ == provider && session_ == session && model_ == model &&
            admitted() && model->matchesEndpoint(wanted, category, id);
    };
    // Native Field editing also needs to end before selecting a Command or
    // Service, even when the user has not changed the initial field value; and
    // what was typed before a break is let go, which is no edit yet.
    if (different && (provider->editing() || provider->selectionRequiresDiscard())) provider->cancelEdit();
    if (!alive) return false;
    bool accepted = false;
    if (current() && !provider->busy() && provider->selectedEndpointIndex() == selected &&
        (!different || (!provider->editing() && !provider->selectionRequiresDiscard()))) {
        accepted = provider->selectEndpoint(wanted);
    }
    if (!alive) return false;
    if (publish) Q_EMIT stateChanged();
    if (!alive) return false;
    accepted = accepted && current() && provider->selectedEndpointIndex() == wanted;
    if (accepted) Q_EMIT activated();
    if (alive) operating_ = false;
    return accepted;
}
} // namespace telemetry_client
