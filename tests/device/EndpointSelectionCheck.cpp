// Public provider/session integration; no QML hooks, network replay or sleeps. MIT.
#include "EndpointSelectionCheck.hpp"
#include "device/EndpointSelection.hpp"
#include "DemoDevice.hpp"
#include "DeviceServer.hpp"

#include <Telemetry/UX/QtConnectionBinding.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QThread>
#include <cstdio>
#include <functional>

namespace {
namespace ux = telemetry::ux;
using Session = telemetry::integration::qt::ConnectionSession;
using Selection = telemetry_client::EndpointSelection;

bool await(const std::function<bool()>& ready)
{
    QElapsedTimer clock;
    clock.start();
    while (!ready() && clock.elapsed() < 10000) {
        QCoreApplication::processEvents();
        QThread::msleep(1);
    }
    return ready();
}

QModelIndex endpoint(ux::DynamicConfiguratorProvider& provider, const QString& name,
                    const QModelIndex& parent = {})
{
    auto* model = provider.endpoints();
    for (int row = 0; row < model->rowCount(parent); ++row) {
        const auto index = model->index(row, 0, parent);
        if (index.data(ux::EndpointModel::IsEndpointRole).toBool() &&
            index.data(ux::EndpointModel::NameRole).toString() == name) return index;
        const auto child = endpoint(provider, name, index);
        if (child.isValid()) return child;
    }
    return {};
}

QModelIndex member(ux::DynamicConfiguratorProvider& provider, const QString& name)
{
    auto* model = provider.values();
    const auto root = model->index(0, 0);
    if (model->canFetchMore(root)) model->fetchMore(root);
    for (int row = 0; row < model->rowCount(root); ++row) {
        const auto index = model->index(row, 0, root);
        if (index.data(ux::ValueModel::NameRole).toString() == name) return index;
    }
    return {};
}
} // namespace

bool runEndpointSelectionCheck()
{
    unsigned checks = 0;
    const auto check = [&](bool ok, const char* message) {
        ++checks;
        std::printf("Endpoint selection %s %u: %s\n", ok ? "PASS" : "FAIL", checks, message);
        std::fflush(stdout);
        return ok;
    };
#define REQUIRE(condition, message) do { if (!check(bool(condition), message)) return false; } while (false)
    demo::DemoDevice device;
    demo::DemoDevice::Options options;
    options.paused = true;
    REQUIRE(device.start(options), "real localhost device listens");
    Session session;
    ux::QtConnectionBinding binding(&session);
    QObject callbacks;
    auto* provider = binding.createProvider(&callbacks);
    auto* other = binding.createProvider(&callbacks);
    Selection selection(provider, &session);
    Selection otherSelection(other, &session);
    unsigned activated = 0, otherActivated = 0;
    QObject::connect(&selection, &Selection::activated, &callbacks, [&] { ++activated; });
    QObject::connect(&otherSelection, &Selection::activated, &callbacks, [&] { ++otherActivated; });
    REQUIRE(!selection.request({}) && !selection.confirm() && !selection.pending(),
            "offline activation and empty confirmation are harmless");
    REQUIRE(session.connectTcpReference(QStringLiteral("127.0.0.1"), device.port()) &&
            await([&] { return session.ready() && provider->connected() && other->connected() &&
                !session.busy() && session.identityState() != Session::IdentityState::Reading; }),
            "one session and two presentation panels admitted");
    binding.setMutationsAllowed(true);
    provider->setAllowMutations(true);
    other->setAllowMutations(true);
    const auto config = endpoint(*provider, QStringLiteral("Config"));
    const auto command = endpoint(*provider, QStringLiteral("SetEnabled"));
    const auto service = endpoint(*provider, QStringLiteral("Scale"));
    const auto power = endpoint(*provider, QStringLiteral("Power"));
    REQUIRE(config.isValid() && command.isValid() && service.isValid() && power.isValid(), "fixture endpoints exist");
    const auto initialRequests = device.requests();
    REQUIRE(!selection.request(endpoint(*other, QStringLiteral("Config"))) &&
            !selection.request(provider->endpoints()->index(0, 0)) && activated == 0 &&
            device.requests() == initialRequests, "foreign-model and group indexes refuse without focus or I/O");
    REQUIRE(selection.request(config) && activated == 1 && selection.request(config) && activated == 2 &&
            device.requests() == initialRequests, "fresh explicit and same-current activation reveal Details without reads");
    bool readOnSelection = false, readSubmitted = false;
    const auto observer = QObject::connect(provider, &ux::DynamicConfiguratorProvider::stateChanged, &callbacks, [&] {
        if (!readOnSelection && provider->selectedEndpointIndex() == power) {
            readOnSelection = true;
            readSubmitted = provider->refresh();
        }
    });
    const auto beforeObservedActivation = activated;
    REQUIRE(selection.request(power) && readOnSelection && readSubmitted && provider->busy() &&
            activated == beforeObservedActivation + 1, "a direct selection observer may start its explicit read without suppressing accepted activation");
    QObject::disconnect(observer);
    REQUIRE(await([&] { return !provider->busy(); }) && device.requests() == initialRequests + 1 &&
            selection.request(config), "observer read executes once through the same FIFO");
    REQUIRE(provider->refresh(), "explicit Config read submitted");
    const auto beforeBusy = activated;
    REQUIRE(provider->busy() && selection.request(config) && !selection.request(command) &&
            activated == beforeBusy + 1 && !selection.pending(),
            "busy same-current activation only reveals Details; a different endpoint refuses");
    REQUIRE(await([&] { return !provider->busy(); }) && provider->beginEdit() &&
            provider->setScalarText(member(*provider, QStringLiteral("Gain")), QStringLiteral("4.25")) &&
            provider->selectionRequiresDiscard(), "valid unsaved Field input prepared");
    const auto readRequests = device.requests();
    REQUIRE(selection.request(config) && provider->editing() && provider->canApply() &&
            member(*provider, QStringLiteral("Gain")).data(ux::ValueModel::EditorTextRole) == QStringLiteral("4.25") &&
            device.requests() == readRequests, "same-current activation preserves valid draft and canonical provider state");
    const auto beforePrompt = activated;
    REQUIRE(!selection.request(command) && selection.pending() && !selection.targetLabel().isEmpty() &&
            provider->selectedEndpointIndex() == config && activated == beforePrompt &&
            device.requests() == readRequests, "different endpoint asks without changing selection or sending");
    const auto firstLabel = selection.targetLabel();
    REQUIRE(!selection.request(service) && selection.targetLabel() == firstLabel,
            "one pending request cannot be replaced behind its dialog");
    selection.cancel();
    REQUIRE(!selection.pending() && selection.targetLabel().isEmpty() && provider->editing() &&
            provider->selectionRequiresDiscard() && provider->selectedEndpointIndex() == config &&
            device.requests() == readRequests, "Cancel preserves draft, selection and network state");
    REQUIRE(!provider->setScalarText(member(*provider, QStringLiteral("Gain")), QStringLiteral("invalid-number")) &&
            !provider->canApply() && provider->selectionRequiresDiscard() && selection.request(config),
            "invalid user text remains guarded and same-current activation does not erase it");
    REQUIRE(!selection.request(command) && selection.pending() && selection.confirm() && !selection.pending() &&
            provider->selectedEndpointIndex() == command && provider->canExecute() &&
            !provider->selectionRequiresDiscard() && activated == beforePrompt + 2 &&
            device.requests() == readRequests, "explicit confirmation discards invalid Field input, prepares Command once and does not execute");
    REQUIRE(!provider->setScalarText(member(*provider, QStringLiteral("enabled")), QStringLiteral("not-a-bool")) &&
            provider->selectionRequiresDiscard() && !provider->canExecute(), "invalid Command arguments participate in discard guard");
    REQUIRE(!selection.request(service) && selection.pending(), "invalid request arguments ask before changing category");
    selection.cancel();
    REQUIRE(provider->selectedEndpointIndex() == command && provider->selectionRequiresDiscard() &&
            !provider->canExecute() && device.requests() == readRequests, "Cancel preserves invalid Command arguments without execution");
    REQUIRE(!selection.request(service) && selection.confirm() && provider->selectedEndpointIndex() == service &&
            provider->canCallService() && !provider->selectionRequiresDiscard(), "confirmed Command to Service prepares canonical arguments");
    provider->cancelEdit();
    REQUIRE(!provider->canCallService() && selection.request(service) && provider->canCallService() &&
            device.requests() == readRequests, "same-current cancelled Service is explicitly prepared again, never blindly skipped");
    REQUIRE(otherSelection.request(endpoint(*other, QStringLiteral("Config"))) && other->refresh() &&
            await([&] { return !other->busy(); }) && other->beginEdit() &&
            other->setScalarText(member(*other, QStringLiteral("Gain")), QStringLiteral("3.5")),
            "a second provider's draft prepared through the same connection");
    const auto otherSelected = other->selectedEndpointIndex();
    const auto otherRequests = device.requests();
    REQUIRE(selection.request(power) && otherSelection.pending() == false && other->editing() &&
            other->selectedEndpointIndex() == otherSelected && other->selectionRequiresDiscard() &&
            otherActivated == 1 && device.requests() == otherRequests,
            "one coordinator's activation cannot discard or select in another provider");
    REQUIRE(selection.request(config) && provider->refresh() &&
            await([&] { return !provider->busy(); }) && provider->beginEdit(),
            "clean Field editor opened");
    REQUIRE(!provider->selectionRequiresDiscard() && selection.request(command) && provider->canExecute(),
            "untouched Field editor ends explicitly before Command selection without an unnecessary prompt");
    REQUIRE(provider->setScalarText(member(*provider, QStringLiteral("enabled")), QStringLiteral("true")),
            "dirty request prepared for publication checks");
    bool recursiveConfirm = true;
    const auto recurse = QObject::connect(&selection, &Selection::stateChanged, &callbacks, [&] {
        if (selection.pending()) recursiveConfirm = selection.confirm();
    });
    REQUIRE(!selection.request(service) && selection.pending() && !recursiveConfirm &&
            provider->selectedEndpointIndex() == command, "direct pending notification cannot recursively confirm itself");
    QObject::disconnect(recurse);
    selection.cancel();
    bool recursiveRequest = true;
    const auto activation = QObject::connect(&selection, &Selection::activated, &callbacks,
        [&] { recursiveRequest = selection.request(service); });
    REQUIRE(selection.request(command) && !recursiveRequest && !selection.pending() &&
            provider->selectedEndpointIndex() == command, "accepted publication cannot recursively activate another endpoint");
    QObject::disconnect(activation);
    REQUIRE(!selection.request(service) && selection.pending(), "pending target prepared before disconnect");
    const QPersistentModelIndex oldTarget(service);
    session.disconnect();
    REQUIRE(!selection.pending() && !selection.confirm() && !selection.request(oldTarget),
            "admission loss cancels confirmation and refuses its retained target");
    REQUIRE(session.connectTcpReference(QStringLiteral("127.0.0.1"), device.port()) &&
            await([&] { return session.ready() && provider->connected() && !session.busy() &&
                session.identityState() != Session::IdentityState::Reading; }) && !selection.confirm() &&
            device.writes() == 0 && device.commands() == 0 && device.services() == 0,
            "new admission never accepts the old confirmation or replays mutations");

    const auto prepareDirty = [&](ux::DynamicConfiguratorProvider& panel) {
        panel.setAllowMutations(true);
        return panel.selectEndpoint(endpoint(panel, QStringLiteral("Config"))) && panel.refresh() &&
            await([&] { return !panel.busy(); }) && panel.beginEdit() &&
            panel.setScalarText(member(panel, QStringLiteral("Gain")), QStringLiteral("4.25"));
    };
    REQUIRE(prepareDirty(*provider), "fresh dirty input prepared after reconnect");
    QPointer<Selection> deletedAtPrompt = new Selection(provider, &session);
    QObject::connect(deletedAtPrompt, &Selection::stateChanged, &callbacks,
        [&] { if (deletedAtPrompt) delete deletedAtPrompt.data(); });
    REQUIRE(!deletedAtPrompt->request(endpoint(*provider, QStringLiteral("SetEnabled"))) && !deletedAtPrompt &&
            provider->selectionRequiresDiscard(), "coordinator deletion from pending publication keeps the draft safe");
    QPointer<Selection> deletedAtActivation = new Selection(provider, &session);
    QObject::connect(deletedAtActivation, &Selection::activated, &callbacks,
        [&] { delete deletedAtActivation.data(); });
    REQUIRE(deletedAtActivation->request(provider->selectedEndpointIndex()) && !deletedAtActivation &&
            provider->selectionRequiresDiscard(), "coordinator deletion from final activation is safe");
    auto* transient = binding.createProvider();
    Selection borrowed(transient, &session);
    REQUIRE(prepareDirty(*transient) && !borrowed.request(endpoint(*transient, QStringLiteral("SetEnabled"))) &&
            borrowed.pending(), "borrowed provider has a pending confirmation");
    delete transient;
    REQUIRE(!borrowed.pending() && !borrowed.confirm() && !borrowed.request({}),
            "provider destruction invalidates borrowed coordinator without retaining it");
    REQUIRE(!selection.request(endpoint(*provider, QStringLiteral("SetEnabled"))) && selection.pending(),
            "pending confirmation prepared before real endpoint model reset");
    qobject_cast<ux::EndpointModel*>(provider->endpoints())->clear();
    REQUIRE(!selection.pending() && !selection.confirm(), "real endpoint model reset cancels pending target before reuse");
    REQUIRE(device.writes() == 0 && device.commands() == 0 && device.services() == 0,
            "all selections and confirmations execute no mutation");
    session.disconnect();
    device.stop();

    // A device that does not say which one it is: what was typed before the break is offered
    // beside its own value, and "Discard" leads on to the other endpoint.
    options.withoutId = true;
    REQUIRE(device.start(options), "a device without an ID listens");
    const auto connected = [&] {
        return session.connectTcpReference(QStringLiteral("127.0.0.1"), device.port()) &&
            await([&] { return session.ready() && provider->connected() && !session.busy() && !provider->busy() &&
                session.identityState() != Session::IdentityState::Reading; });
    };
    REQUIRE(connected() && session.deviceId().isEmpty() && prepareDirty(*provider), "a value typed, not applied");
    session.disconnect();
    REQUIRE(connected() && await([&] { return !provider->busy() && !provider->selection().isEmpty(); }) && !provider->editing() &&
            provider->detailsStatus().value(QStringLiteral("typedBefore")).toBool(), "after the break it is offered");
    const auto elsewhere = endpoint(*provider, QStringLiteral("Power"));
    REQUIRE(!selection.request(elsewhere) && selection.pending(), "another endpoint asks first");
    REQUIRE(selection.confirm() && provider->selectedEndpointIndex() == elsewhere && device.writes() == 0,
            "Discard leads there, and nothing is written");
    session.disconnect();
    device.stop();
    std::printf("Endpoint selection passed: %u checks; real TCP, two independent views, no hidden mutations\n", checks);
    return true;
#undef REQUIRE
}
