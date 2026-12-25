// One Session, real emulator TCP and local project files; no GUI gestures. MIT.
#include "project/ProjectPresentation.hpp"
#include "project/ProjectState.hpp"
#include "ProjectPresentationCheck.hpp"
#include "ChangedDescriptor.hpp"
#include "DemoDevice.hpp"
#include "Device.hpp"
#include "DeviceServer.hpp"
#include <Telemetry/UX/QtConnectionBinding.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <Telemetry/UX/FileContent.hpp>
#include <Telemetry/UX/WatchlistModel.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QPersistentModelIndex>
#include <QtCore/QScopeGuard>
#include <QtCore/QThread>
#include <cstdio>
#include <functional>

namespace {
namespace ux = telemetry::ux;
bool await(const std::function<bool()>& ready)
{
    QElapsedTimer clock; clock.start();
    while (!ready() && clock.elapsed() < 10000) {
        QCoreApplication::processEvents();
        QThread::msleep(1);
    }
    return ready();
}
void settle()
{
    QElapsedTimer clock; clock.start();
    while (clock.elapsed() < 35) { QCoreApplication::processEvents(); QThread::msleep(1); }
}
QModelIndex endpoint(ux::DynamicConfiguratorProvider& provider, const QString& group, const QString& name)
{
    auto* model = qobject_cast<ux::EndpointModel*>(provider.endpoints());
    QVector<QModelIndex> parents{QModelIndex{}};
    while (!parents.isEmpty()) {
        const auto parent = parents.takeLast();
        for (int row = 0; row < model->rowCount(parent); ++row) {
            const auto index = model->index(row, 0, parent);
            const auto facts = model->endpoint(index);
            if (facts.isEmpty()) parents.push_back(index);
            else if (facts.value(QStringLiteral("name")) == name &&
                     model->data(parent, ux::EndpointModel::NameRole) == group) return index;
        }
    }
    return {};
}
QModelIndex gain(ux::DynamicConfiguratorProvider& provider)
{
    auto* model = provider.values();
    const auto root = model->index(0, 0);
    if (model->canFetchMore(root)) model->fetchMore(root);
    for (int row = 0; row < model->rowCount(root); ++row) {
        const auto index = model->index(row, 0, root);
        if (model->data(index, ux::ValueModel::NameRole) == QStringLiteral("Gain")) return index;
    }
    return {};
}
QVariantMap binding(const QString& group, const QString& name)
{
    return {{QStringLiteral("group"), group}, {QStringLiteral("name"), name}};
}
QVariantList held(const QVariantMap& state)
{
    return state.value(QStringLiteral("watchlist")).toMap().value(QStringLiteral("fields")).toList();
}
QVariantMap withFields(QVariantMap state, const QVariantList& fields)
{
    auto watch = state.value(QStringLiteral("watchlist")).toMap();
    watch[QStringLiteral("fields")] = fields;
    state[QStringLiteral("watchlist")] = watch;
    return state;
}
} // namespace

bool runProjectPresentationCheck(const QString& folder)
{
    using telemetry_client::ProjectState;
    using telemetry_client::ProjectPresentation;
    unsigned checks = 0, failures = 0;
    const auto check = [&](bool ok, const char* message) {
        ++checks;
        failures += ok ? 0 : 1;
        std::printf("Project presentation %s %u: %s\n", ok ? "PASS" : "FAIL", checks, message);
        std::fflush(stdout);
        return ok;
    };
#define REQUIRE(condition, message) do { if (!check(bool(condition), message)) return false; } while (false)
    const auto root = QDir(folder).filePath(QStringLiteral("presentation-project"));
    REQUIRE(!QFileInfo::exists(root), "fresh fixture");
    ProjectState project;
    REQUIRE(project.create(root + QStringLiteral("/presentation-project.tproj")), "project created");
    const auto notes = project.filePath(QStringLiteral("files/notes.txt"));
    QFile file(notes);
    REQUIRE(file.open(QIODevice::WriteOnly) && file.write("original local notes") == 20, "local document created");
    file.close();
    demo::DemoDevice device;
    demo::DemoDevice::Options options;
    options.paused = true;
    REQUIRE(device.start(options), "real localhost device listens");
    telemetry::integration::qt::ConnectionSession session;
    ux::QtConnectionBinding presentation(&session);
    // The device serves in this process, so a request already sent is served
    // only when the loop runs - under load, during the next step. The requests
    // a step sends are counted from nothing in flight: the session's queue
    // empty and its identity and Modbus map read.
    const auto quiet = [&] {
        using State = telemetry::integration::qt::ConnectionSession;
        await([&] {
            return !session.busy() && session.identityState() != State::IdentityState::Reading &&
                   session.modbusMapState() != State::ModbusMapState::Reading;
        });
        settle();
    };
    QObject callbacks;
    auto* provider = presentation.createProvider(&callbacks);
    ux::OpenFiles files;
    unsigned liveCreations = 0;
    files.setLiveFactory([&](const QString&, QObject*) -> QObject* { ++liveCreations; return nullptr; });
    ProjectPresentation state(&project, provider, &files, &session);
    QVariantMap saved{{QStringLiteral("watchlist"), QVariantMap{
        {QStringLiteral("version"), 1}, {QStringLiteral("intervalMs"), 17},
        {QStringLiteral("mode"), QStringLiteral("individual")},
        {QStringLiteral("fields"), QVariantList{binding("measure", "Voltage"), binding("measure", "Current"),
            binding("signals", "Signal01"), binding("missing", "Field")}}}},
        {QStringLiteral("openFiles"), QVariantList{
            QVariantMap{{QStringLiteral("path"), QStringLiteral("files/notes.txt")},
                {QStringLiteral("devicePath"), QStringLiteral("/notes.txt")}, {QStringLiteral("viewMode"), QStringLiteral("text")}},
            QVariantMap{{QStringLiteral("path"), QStringLiteral("files/later.txt")}, {QStringLiteral("viewMode"), QStringLiteral("hex")}}}}};
    REQUIRE(state.restore(saved), "offline metadata restore accepted");
    REQUIRE(files.count() == 1 && files.contentFor(notes)->loaded() && provider->watchCount() == 0 &&
            !provider->watchActive() && liveCreations == 0, "only local file opens; no live factory or watch polling");
    REQUIRE(held(state.capture()) == held(saved) && state.unresolved().size() == 5, "offline desired names and missing documents retained");
    REQUIRE(state.unavailableCount() == 1 && state.forgetUnresolved() && state.unavailableCount() == 0 &&
            state.unresolved().size() == 4 && held(state.capture()) == held(saved) && files.count() == 1,
            "offline forget removes only a confirmed missing local file; waiting field names remain visible");
    const auto offlineRemembered = state.capture();
    REQUIRE(!state.forgetUnresolved() && state.capture() == offlineRemembered,
            "offline fields waiting for admission cannot be mistaken for confirmed missing bindings");
    REQUIRE(state.restore(saved), "restore resets explicit desired missing-document metadata");
    unsigned admissionReads = 0;
    const auto admission = QObject::connect(&session, &telemetry::integration::qt::ConnectionSession::admissionChanged,
        &callbacks, [&] {
            if (!session.ready() || admissionReads) return;
            if (provider->selectEndpoint(endpoint(*provider, "measure", "Counter")) && provider->refresh()) ++admissionReads;
        });
    REQUIRE(session.connectTcpReference(QStringLiteral("127.0.0.1"), device.port()), "connect accepted");
    REQUIRE(await([&] { return session.ready() && !provider->busy() && provider->watchCount() == 4 &&
             session.identityState() != telemetry::integration::qt::ConnectionSession::IdentityState::Reading; }),
            "admission foreground read completes, then saved metadata retries without losing names");
    QObject::disconnect(admission);
    REQUIRE(admissionReads == 1 && state.unresolved().size() == 1 && provider->watchIntervalMs() == 17 &&
            provider->watchIndividual() && !provider->watchActive(), "settings restored; the missing local file stays explicit");
    // A saved path this device lacks is a row of the Watchlist, in its place (WL-4c).
    REQUIRE(provider->watchlist()->data(provider->watchlist()->index(3, 0), ux::WatchlistModel::NameRole) == QStringLiteral("missing/Field") &&
            provider->watchlist()->data(provider->watchlist()->index(3, 0), ux::WatchlistModel::StatusRole) == QStringLiteral("Missing"),
            "the missing field is a row that says so");
    REQUIRE(provider->watchlist()->data(provider->watchlist()->index(0, 0), ux::WatchlistModel::NameRole) == QStringLiteral("measure/Voltage") &&
            provider->watchlist()->data(provider->watchlist()->index(1, 0), ux::WatchlistModel::NameRole) == QStringLiteral("measure/Current"),
            "saved order preserved across metadata resolution");
    quiet();
    const auto requests = device.requests();
    const auto first = state.capture();
    settle();
    REQUIRE(device.requests() == requests && liveCreations == 0 && device.writes() == 0 && device.commands() == 0 &&
            device.services() == 0, "restoration and capture send no hidden reads or mutations");
    REQUIRE(held(first) == held(saved) && !held(first).first().toMap().contains(QStringLiteral("id")), "binding stores names, never schema ids");
    REQUIRE(first.value(QStringLiteral("openFiles")).toList().first().toMap().value(QStringLiteral("viewMode")) == QStringLiteral("text"),
            "restored viewer mode survives capture without a new mode map");
    // A value inside a struct is saved by its member (version 2) and comes back
    // from it; version 1 cannot hold one; whole Fields alone save version 1.
    {
        auto fields = held(first);
        fields.insert(3, QVariantMap{{QStringLiteral("group"), QStringLiteral("device")},
                                     {QStringLiteral("name"), QStringLiteral("Config")},
                                     {QStringLiteral("member"), QStringLiteral("Gain")}});
        auto members = withFields(first, fields);
        auto watch = members.value(QStringLiteral("watchlist")).toMap();
        watch[QStringLiteral("version")] = 2;
        members[QStringLiteral("watchlist")] = watch;
        REQUIRE(state.restore(members) && provider->watchCount() == 5 &&
                provider->watchlist()->data(provider->watchlist()->index(3, 0), ux::WatchlistModel::NameRole) ==
                    QStringLiteral("device/Config.Gain"), "a struct's member restores from its saved path");
        const auto again = state.capture();
        REQUIRE(again.value(QStringLiteral("watchlist")).toMap().value(QStringLiteral("version")).toInt() == 2 &&
                held(again) == fields, "a project with a member saves version 2, rows in order");
        watch[QStringLiteral("version")] = 1;
        members[QStringLiteral("watchlist")] = watch;
        REQUIRE(!state.restore(members), "a version 1 Watchlist cannot hold a member");
        REQUIRE(state.restore(first) && provider->watchCount() == 4 &&
                state.capture().value(QStringLiteral("watchlist")).toMap().value(QStringLiteral("version")).toInt() == 1,
                "whole Fields alone save version 1, as older Clients read");
    }
    // The Watchlist's view - list or tree, and the tree's folds - is saved
    // with it and comes back; one that is invalid or too long costs the view
    // alone: the values and the documents open, and one line says it.
    {
        const auto withView = [](QVariantMap project, const QVariant& view) {
            auto watch = project.value(QStringLiteral("watchlist")).toMap();
            watch[QStringLiteral("view")] = view;
            project[QStringLiteral("watchlist")] = watch;
            return project;
        };
        const auto onlyTheView = [&](const QVariantMap& project, const char* what) {
            unsigned told = 0;
            const auto heard = QObject::connect(&state, &ProjectPresentation::changed, &callbacks,
                                                [&] { told += state.error().isEmpty() ? 0 : 1; });
            const bool restored = state.restore(project);
            QObject::disconnect(heard);
            const auto now = state.capture();
            const bool good = restored && told == 1 && held(now) == held(project) &&
                now.value(QStringLiteral("openFiles")) == first.value(QStringLiteral("openFiles")) &&
                state.error().contains(QStringLiteral("The next save, at closing too, writes this view over the saved one, the value limits with it.")) &&
                !state.error().contains(QLatin1Char('\n')) &&
                !provider->watchRows()->property("tree").toBool() &&
                provider->watchFormat() == QStringLiteral("original") && provider->watchLimits().isEmpty();
            std::printf("  %s: %s\n", what, restored ? "opened" : "refused");
            if (!state.error().isEmpty()) std::printf("  %s\n", qPrintable(state.error()));
            return good;
        };
        auto* rows = provider->watchRows();
        const QStringList folds{QStringLiteral("device/Config")};
        REQUIRE(rows && rows->setProperty("tree", true) && rows->setProperty("folded", folds),
                "the Watchlist's rows take a view");
        const auto viewed = state.capture();
        const auto view = viewed.value(QStringLiteral("watchlist")).toMap().value(QStringLiteral("view")).toMap();
        REQUIRE(view.value(QStringLiteral("tree")).toBool() && view.value(QStringLiteral("folded")).toStringList() == folds,
                "the tree and its folds are saved");
        REQUIRE(state.restore(first) && !rows->property("tree").toBool() && rows->property("folded").toStringList().isEmpty(),
                "a project saved with the list shows the list");
        REQUIRE(state.restore(viewed) && rows->property("tree").toBool() && rows->property("folded").toStringList() == folds,
                "a saved tree comes back with its folds");
        REQUIRE(state.error().isEmpty(), "a view that is used needs no word");
        // As many formats of the rows' own as the Watchlist keeps, four for each value it may hold:
        // what it saves, it opens. The list is past 1 MiB with them.
        const auto formatsOf = [](int count) {
            QVariantMap formats;
            for (int i = 0; i < count; ++i)
                formats.insert(QStringLiteral("measure/group%1/Value").arg(i, 6, 10, QLatin1Char('0')), QStringLiteral("hex"));
            return formats;
        };
        for (const int count : {4096, 4097, 8192, ux::WatchlistModel::formatLimit}) {
            auto many = view;
            many[QStringLiteral("rowFormats")] = formatsOf(count);
            const bool opened = state.restore(withView(viewed, many));
            std::printf("  %d formats of the rows' own: %s, %d kept\n", count, opened ? "opened" : "refused",
                        int(provider->watchRowFormats().size()));
            REQUIRE(opened && state.error().isEmpty() && provider->watchRowFormats().size() == count &&
                        rows->property("tree").toBool() &&
                        state.capture().value(QStringLiteral("watchlist")).toMap().value(QStringLiteral("view")).toMap()
                                .value(QStringLiteral("rowFormats")).toMap().size() == count,
                    "every format the Watchlist keeps comes back with the project");
        }
        {
            auto tooMany = view;
            tooMany[QStringLiteral("rowFormats")] = formatsOf(ux::WatchlistModel::formatLimit + 1);
            REQUIRE(onlyTheView(withView(viewed, tooMany), "one format too many"), "a view that is too long costs the view only");
        }
        REQUIRE(state.restore(viewed) && rows->property("tree").toBool() && state.error().isEmpty(), "the view is back, and the line gone");
        {
            // A full Watchlist whose last row repeats its first is refused, after every row was looked at:
            // the time of that is said, not judged.
            auto full = viewed;
            auto watch = full.value(QStringLiteral("watchlist")).toMap();
            QVariantList fields;
            for (int i = 0; i < 8191; ++i)
                fields << QVariantMap{{QStringLiteral("group"), QStringLiteral("load%1").arg(i / 64, 3, 10, QLatin1Char('0'))},
                                      {QStringLiteral("name"), QStringLiteral("V%1").arg(i % 64, 2, 10, QLatin1Char('0'))}};
            fields << fields.first();
            watch[QStringLiteral("fields")] = fields;
            full[QStringLiteral("watchlist")] = watch;
            const auto before = state.capture();
            QElapsedTimer clock;
            clock.start();
            const bool refused = !state.restore(full);
            std::printf("  8192 rows, the last repeating the first: %s after %lld ms\n", refused ? "refused" : "opened",
                        static_cast<long long>(clock.elapsed()));
            REQUIRE(refused && state.error() == QStringLiteral("A saved Watchlist binding is invalid or repeated.") &&
                        state.capture() == before, "a row said twice is refused, in a full Watchlist too, and changes nothing");
        }
        REQUIRE(onlyTheView(withView(viewed, QVariantMap{{QStringLiteral("tree"), QStringLiteral("yes")}}), "a tree that is no bool"),
                "an invalid view costs the view only");
        REQUIRE(onlyTheView(withView(viewed, QStringLiteral("tree")), "a view that is no object"), "whatever stands in its place");
        {
            // The line warns of the next save. It stays over what writes nothing, and goes with that save.
            REQUIRE(project.saveState(withView(viewed, QStringLiteral("tree"))) && state.restore(project.state()) &&
                        !state.error().isEmpty(), "a project's file with a view that can't be used");
            REQUIRE(project.rename(project.name()) && !state.error().isEmpty(), "what writes nothing leaves the line");
            unsigned told = 0;
            const auto heard = QObject::connect(&state, &ProjectPresentation::changed, &callbacks, [&] { ++told; });
            const bool saved = project.saveState(state.capture());
            QObject::disconnect(heard);
            std::printf("  after the save the line %s, told %u times\n", state.error().isEmpty() ? "is gone" : "STILL STANDS", told);
            REQUIRE(saved && state.error().isEmpty() && told == 1, "the view written over, its line goes");
        }
        REQUIRE(state.restore(viewed), "the view is back");
        // The number formats travel with the view: the Watchlist's, and the
        // rows' own by path.
        provider->setWatchFormat(QStringLiteral("hex"));
        const auto path = provider->watchlist()->data(provider->watchlist()->index(0, 0),
                                                      ux::WatchlistModel::NameRole).toString();
        REQUIRE(provider->setWatchRowFormat({0}, QStringLiteral("dec")), "a row takes a format of its own");
        const auto formatted = state.capture();
        const auto formats = formatted.value(QStringLiteral("watchlist")).toMap().value(QStringLiteral("view")).toMap();
        REQUIRE(formats.value(QStringLiteral("format")) == QStringLiteral("hex") &&
                formats.value(QStringLiteral("rowFormats")).toMap() == QVariantMap({{path, QStringLiteral("dec")}}),
                "the Watchlist's format and the row's own are saved");
        REQUIRE(state.restore(first) && provider->watchFormat() == QStringLiteral("original") &&
                provider->watchRowFormats().isEmpty(), "a project saved in Original shows Original");
        REQUIRE(state.restore(formatted) && provider->watchFormat() == QStringLiteral("hex") &&
                provider->watchRowFormats() == QVariantMap({{path, QStringLiteral("dec")}}), "saved formats come back");
        auto badFormat = formats;
        badFormat[QStringLiteral("format")] = QStringLiteral("binary");
        REQUIRE(onlyTheView(withView(formatted, badFormat), "an unknown format"), "an unknown format costs the view only");
        REQUIRE(state.restore(formatted), "the formats are back");
        // The list's sort by name (WL-2c) travels with the view; absent is the
        // order added, a key this Client does not know is ignored.
        REQUIRE(rows->setProperty("sorted", true), "the list takes a sort");
        const auto sortedProject = state.capture();
        const auto sortedView = sortedProject.value(QStringLiteral("watchlist")).toMap().value(QStringLiteral("view")).toMap();
        REQUIRE(sortedView.value(QStringLiteral("sorted")).toBool(), "the sort is saved");
        REQUIRE(state.restore(first) && !rows->property("sorted").toBool(), "a project saved unsorted shows the order added");
        REQUIRE(state.restore(sortedProject) && rows->property("sorted").toBool(), "a saved sort comes back");
        auto noSort = sortedProject;
        auto noSortWatch = noSort.value(QStringLiteral("watchlist")).toMap();
        auto noSortView = noSortWatch.value(QStringLiteral("view")).toMap();
        noSortView.remove(QStringLiteral("sorted"));
        noSortView[QStringLiteral("newerKey")] = QStringLiteral("from a newer Client");
        noSortWatch[QStringLiteral("view")] = noSortView;
        noSort[QStringLiteral("watchlist")] = noSortWatch;
        REQUIRE(state.restore(noSort) && !rows->property("sorted").toBool() && rows->property("tree").toBool(),
                "an older project's view, with a key from a newer Client, opens unsorted with its tree");
        for (const QVariant wrong : {QVariant(QStringLiteral("yes")), QVariant(1)}) {
            auto badSort = sortedView;
            badSort[QStringLiteral("sorted")] = wrong;
            REQUIRE(onlyTheView(withView(sortedProject, badSort), "a sort that is no bool") && !rows->property("sorted").toBool(),
                    "a sort that is not a bool costs the view only");
        }
        // The optional columns (S4-H) travel with the view too; absent is
        // none, a name this Client does not know is left out.
        REQUIRE(state.restore(first) && rows->property("columns").toStringList().isEmpty(), "a project saved without columns shows none");
        REQUIRE(rows->setProperty("columns", QStringList{QStringLiteral("mean"), QStringLiteral("age")}), "the rows take columns");
        const auto columnsProject = state.capture();
        const auto columnsView = columnsProject.value(QStringLiteral("watchlist")).toMap().value(QStringLiteral("view")).toMap();
        REQUIRE(columnsView.value(QStringLiteral("columns")).toStringList() == QStringList({QStringLiteral("mean"), QStringLiteral("age")}),
                "the columns are saved");
        REQUIRE(!first.value(QStringLiteral("watchlist")).toMap().value(QStringLiteral("view")).toMap().contains(QStringLiteral("columns")),
                "a view without columns saves no key for them");
        REQUIRE(state.restore(first) && rows->property("columns").toStringList().isEmpty() && state.restore(columnsProject) &&
                    rows->property("columns").toStringList() == QStringList({QStringLiteral("mean"), QStringLiteral("age")}),
                "saved columns come back");
        {
            auto newer = columnsProject;
            auto newerWatch = newer.value(QStringLiteral("watchlist")).toMap();
            auto newerView = newerWatch.value(QStringLiteral("view")).toMap();
            newerView[QStringLiteral("columns")] = QVariantList{QStringLiteral("unit"), QStringLiteral("minimum")};
            newerWatch[QStringLiteral("view")] = newerView;
            newer[QStringLiteral("watchlist")] = newerWatch;
            REQUIRE(state.restore(newer) && rows->property("columns").toStringList() == QStringList{QStringLiteral("minimum")},
                    "a column this Client does not know is left out");
            newerView[QStringLiteral("columns")] = QStringLiteral("minimum");
            REQUIRE(onlyTheView(withView(newer, newerView), "columns that are no list") && rows->property("columns").toStringList().isEmpty(),
                    "columns that are not a list cost the view only");
        }
        // A value's limits (S4-H) too: saved only when there are some; a
        // limit that is not one costs the view only.
        REQUIRE(provider->restoreWatchLimits({{path, QVariantMap{{QStringLiteral("low"), 0.0}, {QStringLiteral("high"), 10.0}}}}),
                "the provider takes limits");
        const auto limitsProject = state.capture();
        const auto limitsView = limitsProject.value(QStringLiteral("watchlist")).toMap().value(QStringLiteral("view")).toMap();
        REQUIRE(limitsView.value(QStringLiteral("limits")).toMap() == provider->watchLimits(), "the limits are saved");
        REQUIRE(state.restore(first) && provider->watchLimits().isEmpty(), "a project saved without limits has none");
        REQUIRE(state.restore(limitsProject) && provider->watchLimits().contains(path), "saved limits come back");
        for (const QVariant wrong : {QVariant(QVariantMap{{QStringLiteral("low"), 5.0}, {QStringLiteral("high"), 1.0}}),
                                     QVariant(QVariantMap{{QStringLiteral("low"), QStringLiteral("a")}}), QVariant(QVariantMap{}),
                                     QVariant(QStringLiteral("0..10"))}) {
            auto badView = limitsView;
            badView[QStringLiteral("limits")] = QVariantMap{{path, wrong}};
            REQUIRE(onlyTheView(withView(limitsProject, badView), "a limit that is none"), "a limit that is not one costs the view only");
        }
        REQUIRE(state.restore(first) && !rows->property("tree").toBool() && !rows->property("sorted").toBool(),
                "back to the list, as added");
    }
    const auto voltage = endpoint(*provider, "measure", "Voltage");
    const auto voltageId = provider->endpoints()->data(voltage, ux::EndpointModel::EndpointIdRole).toUInt();
    const auto fingerprint = QStringLiteral("0x%1").arg(session.storage()->schema.fingerprint(), 16, 16, QLatin1Char('0'));
    const auto overlay = QJsonDocument(QJsonObject{{QStringLiteral("format"), QStringLiteral("telemetry-presentation")},
        {QStringLiteral("version"), 1}, {QStringLiteral("fingerprint"), fingerprint},
        {QStringLiteral("entries"), QJsonArray{QJsonObject{{QStringLiteral("category"), 1}, {QStringLiteral("id"), int(voltageId)},
            {QStringLiteral("role"), QStringLiteral("value")}, {QStringLiteral("path"), QJsonArray{}},
            {QStringLiteral("label"), QStringLiteral("Pretty voltage")}}}}}).toJson();
    REQUIRE(presentation.setPresentation(overlay), "friendly endpoint label applied");
    REQUIRE(provider->endpoints()->data(endpoint(*provider, "measure", "Voltage"), ux::EndpointModel::NameRole) == QStringLiteral("Pretty voltage") &&
            held(state.capture()) == held(saved), "friendly presentation labels never replace raw group or endpoint bindings");
    REQUIRE(provider->selectEndpoint(endpoint(*provider, "device", "Config")) && provider->refresh(), "explicit Config read");
    REQUIRE(await([&] { return !provider->busy(); }), "explicit read completes");
    presentation.setMutationsAllowed(true);
    provider->setAllowMutations(true);
    REQUIRE(provider->beginEdit() && provider->setScalarText(gain(*provider), QStringLiteral("4.25")), "unsaved native draft prepared");
    const QPersistentModelIndex selected(provider->selectedEndpointIndex());
    auto* content = files.contentFor(notes);
    content->setEditing(true);
    REQUIRE(content->overwrite(0, QByteArray("X")) && content->modified(), "unsaved local bytes prepared");
    quiet();
    const auto beforeRestore = device.requests();
    REQUIRE(state.restore(first) && provider->editing() && selected == provider->selectedEndpointIndex() &&
            provider->values()->data(gain(*provider), ux::ValueModel::EditorTextRole) == QStringLiteral("4.25") &&
            files.contentFor(notes) == content && content->modified(), "restoring metadata preserves current selection, native draft and document edits");
    settle();
    REQUIRE(device.requests() == beforeRestore && device.writes() == 0, "metadata restore never Applies or reloads device data");
    // Only the missing document is forgotten; the missing field is a row, removed there.
    REQUIRE(state.unavailableCount() == 1 && state.forgetUnresolved() && state.unavailableCount() == 0 &&
            state.unresolved().isEmpty() && held(state.capture()) == held(first) && provider->watchCount() == 4 &&
            provider->editing() && provider->selectedEndpointIndex() == selected && content->modified() &&
            provider->values()->data(gain(*provider), ux::ValueModel::EditorTextRole) == QStringLiteral("4.25"),
            "explicit forget drops only unavailable saved records and preserves resolved rows, selection and both drafts");
    settle();
    REQUIRE(device.requests() == beforeRestore && !state.forgetUnresolved(),
            "forget performs no device I/O and refuses a second empty removal");
    REQUIRE(state.restore(first), "explicit saved metadata can be restored again after forgetting");
    const auto beforeInvalid = state.capture();
    auto invalid = first;
    invalid[QStringLiteral("openFiles")] = QVariantList{QVariantMap{{QStringLiteral("path"), QStringLiteral("../outside.txt")}}};
    REQUIRE(!state.restore(invalid) && state.capture() == beforeInvalid && !state.error().isEmpty(), "unsafe path refuses before changing watch or documents");
    invalid = withFields(first, QVariantList{binding("measure", "Voltage"), binding("measure", "Voltage")});
    REQUIRE(!state.restore(invalid) && state.capture() == beforeInvalid, "repeated binding preflight is failure atomic");
    auto badWatch = first.value(QStringLiteral("watchlist")).toMap();
    badWatch[QStringLiteral("intervalMs")] = QStringLiteral("17");
    invalid = first; invalid[QStringLiteral("watchlist")] = badWatch;
    REQUIRE(!state.restore(invalid) && state.capture() == beforeInvalid, "typed interval rejects numeric strings without side effects");
    invalid = first;
    invalid[QStringLiteral("openFiles")] = QVariantList{QVariantMap{{QStringLiteral("path"), QStringLiteral(".telemetry/project.json")}}};
    REQUIRE(!state.restore(invalid) && state.capture() == beforeInvalid, "internal metadata cannot become a document");
    const auto dots = withFields(first, QVariantList{binding("a.b", "c"), binding("a", "b.c")});
    // The project keeps the two bindings, and the one path grammar (UX
    // tree/one-tree) tells them apart: a.b's c is "a\.b/c", a's b.c is
    // "a/b\.c", each a row for a path the device lacks (WL-4c).
    const auto rowName = [&](int row) {
        return provider->watchlist()->data(provider->watchlist()->index(row, 0), ux::WatchlistModel::NameRole).toString();
    };
    REQUIRE(state.restore(dots) && held(state.capture()) == held(dots) && state.unresolved().size() == 1 &&
                provider->watchCount() == 2 && rowName(0) == QStringLiteral("a\\.b/c") &&
                rowName(1) == QStringLiteral("a/b\\.c"),
            "dot-containing group and endpoint names remain distinct bindings, one row for each path the device lacks");
    REQUIRE(state.restore(first), "original metadata restored");
    bool reentered = true;
    const auto reentry = QObject::connect(&state, &ProjectPresentation::changed, &callbacks,
        [&] { reentered = state.restore(first); });
    REQUIRE(state.restore(first) && !reentered, "synchronous publication refuses reentrant restore");
    QObject::disconnect(reentry);
    provider->cancelEdit();
    provider->startWatch();
    REQUIRE(provider->watchActive() && !state.restore(first) && provider->watchActive(), "active watch refuses workspace replacement");
    provider->stopWatch();
    REQUIRE(await([&] { return !provider->watchActive(); }), "explicit stop drains accepted watch work");
    const auto remembered = state.capture();
    session.disconnect();
    // The Watchlist keeps its rows across a disconnect, by their paths (WL-4c).
    REQUIRE(provider->watchCount() == 4 && held(state.capture()) == held(remembered),
            "disconnect keeps the rows and the project's bindings");
    const auto bound = [provider](int row) {
        return provider->watchlist()->data(provider->watchlist()->index(row, 0), ux::WatchlistModel::WatchKeyRole)
                   .toULongLong() < (quint64{1} << 52);
    };
    const auto requestsBeforeReconnect = device.writes();
    REQUIRE(session.connectTcpReference(QStringLiteral("127.0.0.1"), device.port()) &&
            await([&] { return session.ready() && provider->watchCount() == 4 && bound(0) && bound(2); }) && !bound(3),
            "reconnect finds the rows again in place without starting polling");
    REQUIRE(held(state.capture()) == held(remembered) && device.writes() == requestsBeforeReconnect,
            "the project's bindings are what the Watchlist holds"); 
    REQUIRE(!provider->watchActive() && device.writes() == 0 && device.commands() == 0 && device.services() == 0,
            "reconnect never replays a mutation or resumes saved polling");
    // A different Descriptor has no Signals group, and its control group
    // holds the number signals had (0x20000). Names absent from that
    // admission remain saved instead of being rebound by an old numeric id.
    session.disconnect();
    device.stop();
    emulator::setProfileOverride(&checks::changedDescriptor());
    const auto basicAgain = qScopeGuard([] { emulator::setProfileOverride(nullptr); });
    REQUIRE(device.start(options) && session.connectTcpReference(QStringLiteral("127.0.0.1"), device.port()),
            "a device whose Descriptor changed is connected explicitly");
    REQUIRE(await([&] { return session.ready() && provider->watchCount() == 4 && bound(0) && bound(1) &&
                session.identityState() != telemetry::integration::qt::ConnectionSession::IdentityState::Reading &&
                session.modbusMapState() != telemetry::integration::qt::ConnectionSession::ModbusMapState::Reading; }) &&
            !bound(2) && !bound(3) && held(state.capture()) == held(remembered) && state.unresolved().size() == 1,
            "changed schema rebinds available names and keeps the missing Signals row without numeric fallback");
    REQUIRE(provider->watchIndividual() && !provider->watchActive(),
            "saved explicit Individual mode remains, stopped, on the changed device");
    // A local missing file can be recovered explicitly, without a device read.
    QFile later(project.filePath(QStringLiteral("files/later.txt")));
    REQUIRE(later.open(QIODevice::WriteOnly) && later.write("later") == 5, "missing local file becomes available");
    later.close();
    quiet();
    const auto beforeRecovery = device.requests();
    REQUIRE(state.restore(remembered) && files.count() == 2 && state.unresolved().isEmpty() && provider->watchCount() == 4,
            "explicit restore opens recovered local document and resolves its missing-file warning"); 
    settle();
    REQUIRE(device.requests() == beforeRecovery && liveCreations == 0, "recovering local files sends no device request");
    QPointer<ProjectPresentation> doomed = new ProjectPresentation(&project, provider, &files, &session);
    const auto remove = QObject::connect(provider->watchlist(), &QAbstractItemModel::modelReset, &callbacks,
        [&] { if (doomed) delete doomed.data(); });
    const bool deletedResult = doomed->restore(first);
    REQUIRE(!deletedResult && !doomed, "owner deletion during watch publication is safe and stops the restore");
    QObject::disconnect(remove);
    REQUIRE(state.restore(first), "remaining owner can explicitly restore metadata");
    QPointer<ProjectPresentation> atChanged = new ProjectPresentation(&project, provider, &files, &session);
    QObject::connect(atChanged, &ProjectPresentation::changed, &callbacks, [&] { delete atChanged.data(); });
    REQUIRE(atChanged->restore(first) && !atChanged, "owner deletion from final changed signal is safe");
    // A project whose restore did not happen is never written over: its file's own Watchlist and
    // documents stand. Said by capture(), which offers neither.
    REQUIRE(project.create(QDir(folder).filePath(QStringLiteral("presentation-unrestored/p.tproj"))),
            "a second project is made");
    REQUIRE(state.capture().value(QStringLiteral("unrestored")).toBool() && !state.capture().contains(QStringLiteral("watchlist")) &&
            !state.capture().contains(QStringLiteral("openFiles")), "a project not restored yet offers nothing to save");
    auto newer = first;
    auto newerWatch = newer.value(QStringLiteral("watchlist")).toMap();
    newerWatch[QStringLiteral("version")] = 3;
    newer[QStringLiteral("watchlist")] = newerWatch;
    REQUIRE(!state.restore(newer) && !state.error().isEmpty() && state.capture().value(QStringLiteral("unrestored")).toBool(),
            "a Watchlist this program cannot read is refused, and the project still offers nothing to save");
    provider->clearWatch();
    settle();
    REQUIRE(state.capture().value(QStringLiteral("unrestored")).toBool(),
            "a later change of the Watchlist does not become the project's saved one");
    REQUIRE(state.restore(first) && !state.capture().contains(QStringLiteral("unrestored")) && held(state.capture()) == held(first),
            "a restore that succeeds puts the project's state back in the window, and it is saved from then on");
    // The same project opened again is as any other until it is restored: what the window held of
    // it before is not written over a file that could not be used.
    REQUIRE(project.saveState(state.capture()) && project.open(project.file()) && !state.restore(newer), "opened again, and refused");
    check(state.capture().value(QStringLiteral("unrestored")).toBool(), "a project opened again offers nothing to save until it is restored");
    REQUIRE(state.restore(first), "it is restored");
    // A branch folded when the project was saved is folded when it opens, with its rows under it.
    {
        auto* rows = provider->watchRows();
        const auto folded = [&] { return rows->property("folded").toStringList(); };
        const QStringList folds{QStringLiteral("measure")};
        REQUIRE(rows->setProperty("tree", true) && rows->setProperty("folded", folds) && provider->watchCount() == 4,
                "the branch of two watched values is folded");
        const auto saved = state.capture();
        REQUIRE(state.restore(first) && folded().isEmpty() && state.restore(saved), "saved so, and opened again");
        std::printf("folded after opening: [%s]\n", qPrintable(folded().join(QStringLiteral(", "))));
        check(folded() == folds && provider->watchCount() == 4 && rows->property("tree").toBool(), "the branch is still folded");
        check(state.capture() == saved, "and is saved so again");
        // Without a device: the rows come at its admission, and find the branch as it is.
        session.disconnect();
        REQUIRE(await([&] { return !session.ready(); }) && state.restore(first) && state.restore(saved) && folded() == folds,
                "opened without a device");
        REQUIRE(session.connectTcpReference(QStringLiteral("127.0.0.1"), device.port()) &&
                await([&] { return session.ready() && !provider->busy() && provider->watchCount() == 4 && state.waiting().isEmpty(); }),
                "the device returns and takes its rows");
        settle();
        check(folded() == folds, "the branch is folded then too");
        // Values the user has just chosen are shown, however the project folds its own.
        REQUIRE(state.restore(saved, true) && folded().isEmpty() && provider->watchCount() == 4, "values just chosen open their branch");
        REQUIRE(state.restore(first), "the first state again");
    }
    // The device is busy by the time the rows are to be put on it: a document that was opened
    // just before began a read. They are put there when it ends, and what is changed then is
    // saved, and is not replaced later.
    {
        while (files.count() > 0) files.close(files.count() - 1);
        QFile document(project.filePath(QStringLiteral("files/notes.txt")));
        REQUIRE(document.open(QIODevice::WriteOnly) && document.write("notes") == 5, "the project has its document");
        document.close();
        quiet();
        QObject meddler;
        bool begun = false;
        QObject::connect(&files, &QAbstractItemModel::rowsInserted, &meddler, [&] {
            begun = begun || (provider->selectEndpoint(endpoint(*provider, "measure", "Counter")) && provider->refresh());
        });
        provider->clearWatch();
        const bool restored = state.restore(first);
        std::printf("read begun %d, busy %d, %d documents\n", int(begun), int(provider->busy()), files.count());
        REQUIRE(begun && provider->busy(), "a read is under way as the saved rows are to be put back");
        REQUIRE(await([&] { return !provider->busy(); }), "it ends");
        settle();
        std::printf("restored %d, %d rows\n", int(restored), provider->watchCount());
        check(restored && provider->watchCount() == 4, "the saved rows are there");
        if (provider->watchCount() == 0) provider->addWatchBindings(held(first));
        while (provider->watchCount() > 1) provider->removeWatchRows({0});
        settle();
        const auto kept = held(state.capture());
        std::printf("one row left, %lld saved\n", static_cast<long long>(kept.size()));
        REQUIRE(provider->watchCount() == 1, "all rows but one are removed");
        check(kept.size() == 1, "and from what the project saves");
        session.disconnect();
        REQUIRE(await([&] { return !session.ready(); }) && session.connectTcpReference(QStringLiteral("127.0.0.1"), device.port()) &&
                await([&] { return session.ready() && !provider->busy(); }), "the device goes away and returns");
        quiet();
        check(provider->watchCount() == 1 && held(state.capture()) == kept, "the next admission does not bring them back");
        REQUIRE(state.restore(first), "the first state again");
    }
    // A New project made while disconnected keeps the Watchlist chosen before it.
    session.disconnect();
    REQUIRE(await([&] { return !session.ready(); }) && provider->watchCount() == 4, "the device goes away; the rows stay");
    REQUIRE(project.create(QDir(folder).filePath(QStringLiteral("presentation-offline-new/p.tproj"))) && state.adoptCurrentWatch() &&
            held(state.capture()).size() == 4, "a project made without a device adopts the Watchlist as it is");
    REQUIRE(session.connectTcpReference(QStringLiteral("127.0.0.1"), device.port()) &&
            await([&] { return session.ready() && provider->watchCount() == 4; }), "the device returns");
    settle();
    quiet();
    REQUIRE(provider->watchCount() == 4 && held(state.capture()).size() == 4,
            "its first admission does not empty the Watchlist");
    // The Watchlist edited without a device is what the project saves.
    session.disconnect();
    REQUIRE(await([&] { return !session.ready(); }) && held(state.capture()).size() == 4, "disconnected again");
    provider->clearWatch();
    REQUIRE(provider->watchCount() == 0 && held(state.capture()).isEmpty(),
            "rows removed while disconnected are removed from what the project saves");
    session.disconnect();
    device.stop();
    std::printf("Project presentation: %u checks, %u failed; real TCP, names/settings/local files, no implicit polling or mutations\n",
                checks, failures);
    return failures == 0;
#undef REQUIRE
}
