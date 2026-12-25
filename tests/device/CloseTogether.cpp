// The window closed while several things are under way at once: a file written to the device, an
// answer the device owes, a document not saved, the project's file gone, a recording not saved. Each
// is asked about once, "Close now" at every question closes the window, and Cancel at any of them
// takes the earlier answers back. MIT.
#include "CloseTogether.hpp"
#include "App.hpp"
#include "DemoDevice.hpp"
#include "Device.hpp"
#include "HeldLink.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <Telemetry/UX/FileContent.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QHash>
#include <QtCore/QThread>
#include <QtCore/QUuid>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>
#include <cstdio>
#include <functional>

namespace {
namespace ux = telemetry::ux;
bool await(const std::function<bool()>& ready, int timeout = 20000)
{
    QElapsedTimer clock; clock.start();
    while (!ready() && clock.elapsed() < timeout) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
    return ready();
}
QModelIndex endpoint(QAbstractItemModel* model, const QString& path)
{
    auto* tree = qobject_cast<ux::EndpointModel*>(model);
    return tree ? tree->indexOfPath(path) : QModelIndex{};
}
} // namespace

// what: file, call, write, document (not saved), missing (the project's file), recording and held (the
// recording's file, by another program), joined by +;
// or write-wait: a value is written, and the window waits for its answer.
bool runCloseTogetherCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder, const QString& what)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool good, const char* text) {
        if (!good) ++failed;
        std::printf("Close together (%s) %s %u: %s\n", qPrintable(what), good ? "PASS" : "FAIL", ++checks, text);
        std::fflush(stdout);
        return good;
    };
#define REQUIRE(condition, text) do { if (!check(bool(condition), text)) return false; } while (false)
    const auto parts = what.split(u'+');
    const auto has = [&](const char* part) { return parts.contains(QLatin1String(part)); };
    const bool waits = what == QStringLiteral("write-wait");
    auto* root = app.root();
    auto& connection = app.connection();
    auto& provider = app.device();
    auto& transfers = app.fileTransfers();
    auto& recording = app.watchRecording();
    const auto evaluate = [&](const QString& text) {
        QQmlExpression code(qmlContext(root), root, text);
        return code.evaluate();
    };
    demo::DemoDevice peer;
    HeldLink link;
    demo::DemoDevice::Options options;
    options.paused = true;
    options.profile = emulator::Profile::Rich;
    options.deviceId = QStringLiteral("CLOSE-TOGETHER");
    provider.setWatchPushAllowed(false);
    REQUIRE(peer.start(options) && link.listen(peer.port()) && connection.connectTcpReference(QStringLiteral("127.0.0.1"), link.port()) &&
            await([&] { return connection.ready() && provider.connected() && !connection.busy() && !provider.busy() &&
                app.deviceFiles().available() && !app.deviceFiles().loading() &&
                connection.identityState() == telemetry::integration::qt::ConnectionSession::IdentityState::Known; }),
            "a real localhost device is connected");
    evaluate(QStringLiteral("workspaceActions.allowChangesAction.trigger()"));
    evaluate(QStringLiteral("activateProject('%1', true)").arg(QDir(folder).filePath(QStringLiteral("T/T.tproj"))));
    REQUIRE(provider.allowMutations() && await([&] { return app.project().active() && !root->property("projectChanging").toBool(); }),
            "changes are allowed, a project is open");
    // The file's copy in the project, to be written back.
    const auto listed = app.deviceFiles().fileAt(app.deviceFiles().indexOfPath(QStringLiteral("/config/settings.csv")));
    const auto path = listed.value(QStringLiteral("path")).toString();
    const auto deviceFolder = evaluate(QStringLiteral("deviceFolder()")).toString();
    const auto local = transfers.localPathFor(deviceFolder, path);
    if (has("file"))
        REQUIRE(!path.isEmpty() && transfers.download(path, listed.value(QStringLiteral("fileIndex")).toInt(),
                                                      listed.value(QStringLiteral("size")).toULongLong(), local) >= 0 &&
                await([&] { return transfers.activeCount() == 0 && QFileInfo::exists(local); }), "a file of the device is in the project");
    const auto types = [&](const QHash<QString, QString>& texts) {
        auto* values = provider.values();
        const auto top = values->index(0, 0);
        if (values->canFetchMore(top)) values->fetchMore(top);
        int typed = 0;
        for (int row = 0; row < values->rowCount(top); ++row) {
            const auto index = values->index(row, 0, top);
            const auto text = texts.value(values->data(index, ux::ValueModel::NameRole).toString());
            typed += !text.isEmpty() && provider.setScalarText(index, text);
        }
        return typed == texts.size();
    };
    const bool writes = has("write") || waits;
    if (has("call"))
        REQUIRE(provider.selectEndpoint(endpoint(provider.endpoints(), QStringLiteral("actions/Sweep"))) && await([&] { return !provider.busy(); }),
                "a Service is picked");
    if (writes)
        REQUIRE(provider.selectEndpoint(endpoint(provider.endpoints(), QStringLiteral("device/Config"))) && await([&] { return !provider.busy(); }) &&
                provider.refresh() && await([&] { return !provider.busy(); }), "a Field is read");
    if (has("recording")) {
        REQUIRE(provider.addWatchPaths({QStringLiteral("measure/Voltage")}).value(QStringLiteral("added")).toInt() == 1, "a value is watched");
        provider.setWatchIntervalMs(20);
        evaluate(QStringLiteral("startRecordedWatch(true)"));
        REQUIRE(await([&] { return recording.progress().committed > 3; }), "and recorded");
    }
    if (has("document")) {
        const auto note = app.project().filePath(QStringLiteral("files/note.txt"));
        QFile file(note);
        REQUIRE(file.open(QIODevice::WriteOnly) && file.write("original") == 8, "a document");
        file.close();
        evaluate(QStringLiteral("openLocalFile('%1')").arg(note));
        const auto content = [&] { return app.openFiles().contentFor(note); };
        REQUIRE(await([&] { return content() && content()->loaded(); }), "is open");
        content()->setEditing(true);
        REQUIRE(content()->overwrite(0, QByteArray("X")) && content()->modified(), "and not saved");
    }
    if (has("missing"))
        REQUIRE(QFile::rename(app.project().file(), app.project().filePath(QStringLiteral("aside.tproj"))), "the project's file is gone");
    const auto holder = QUuid::createUuid().toString();
    struct Free {
        QString name;
        ~Free() { if (QSqlDatabase::contains(name)) { QSqlDatabase::database(name, false).close(); QSqlDatabase::removeDatabase(name); } }
    } freed{holder};
    if (has("held")) {
        auto other = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), holder);
        other.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=5000"));
        other.setDatabaseName(recording.databasePath());
        REQUIRE(other.open() && QSqlQuery(other).exec(QStringLiteral("BEGIN IMMEDIATE")), "another program holds the recording's file");
    }
    // From here the device's answers do not arrive.
    link.hold();
    if (has("call"))
        REQUIRE(types({{QStringLiteral("FromHz"), QStringLiteral("10")}, {QStringLiteral("ToHz"), QStringLiteral("1000")},
                       {QStringLiteral("Steps"), QStringLiteral("100")}}) && provider.callService() && provider.busy(), "a Service is called");
    if (writes)
        REQUIRE(types({{QStringLiteral("Gain"), QStringLiteral("3")}}) && provider.apply() && provider.busy(), "a value is applied");
    if (has("file"))
        REQUIRE(transfers.upload(path, listed.value(QStringLiteral("fileIndex")).toInt(), local, deviceFolder, true, nullptr) >= 0 &&
                transfers.uploading(local), "a file is written to the device");

    // Its buttons by name, or the dialog's own signal and method when they are its standard ones.
    struct Question { const char* part; const char* dialog; const char* now; const char* cancel; };
    const Question questions[]{{"file", "closeDuringWriteDialog", "closeDuringWriteNow", "closeDuringWriteCancel"},
                               {"call", "closeDuringCallDialog", "closeDuringCallNow", "closeDuringCallCancel"},
                               {"document", "unsavedChangesDialog", "discarded", "reject"},
                               {"missing", "projectMissingDialog", "projectMissingClose", "projectMissingCancel"},
                               {"recording", "closeWhileSavingDialog", "closeWhileSavingNow", "closeWhileSavingCancel"}};
    const auto visible = [&](const Question& question) {
        auto* dialog = root->findChild<QObject*>(QString::fromLatin1(question.dialog));
        return dialog && dialog->property("visible").toBool();
    };
    const auto press = [&](const Question& question, const char* button) {
        auto* found = root->findChild<QObject*>(QString::fromLatin1(button));
        auto* dialog = root->findChild<QObject*>(QString::fromLatin1(question.dialog));
        return (found ? QMetaObject::invokeMethod(found, "clicked") : dialog && QMetaObject::invokeMethod(dialog, button)) &&
               await([&] { return !visible(question) || !window.isVisible(); });
    };
    const auto asked = [&]() -> const Question* {
        const Question* now = nullptr;
        (void)await([&] {
            for (const auto& question : questions) if (visible(question)) now = &question;
            return now || !window.isVisible();
        });
        return window.isVisible() ? now : nullptr;
    };
    QStringList expected;
    if (has("file")) expected << QStringLiteral("file");
    if (has("call") || writes) expected << QStringLiteral("call");
    if (has("document")) expected << QStringLiteral("document");
    if (has("missing")) expected << QStringLiteral("missing");
    if (has("held")) expected << QStringLiteral("recording");
    if (waits) {
        REQUIRE(!window.close() && asked() == &questions[1], "the write is asked about");
        auto* title = root->findChild<QObject*>(QString::fromLatin1(questions[1].dialog));
        check(title->property("title").toString() == QStringLiteral("Waiting for a write"), "as a write");
        REQUIRE(press(questions[1], "closeDuringCallWait") && window.isVisible() && provider.busy(), "the user waits");
        link.letGo();
        REQUIRE(await([&] { return !window.isVisible(); }), "the window closes by itself");
        check(!provider.busy() && provider.writeOutcome().startsWith(QStringLiteral("Applied")), "when the device has answered the write");
        std::printf("%s\nClose together: %u checks, %u failed\n", qPrintable(provider.writeOutcome()), checks, failed);
        return failed == 0;
    }
    // Cancel at the second question: the window stays, and closed again it asks the first anew.
    if (expected.size() > 1) {
        REQUIRE(!window.close(), "the window is closed");
        const auto* first = asked();
        REQUIRE(first && expected.first() == QLatin1String(first->part) && press(*first, first->now), "Close now at the first question");
        const auto* second = asked();
        REQUIRE(second && expected.at(1) == QLatin1String(second->part) && press(*second, second->cancel) && window.isVisible(), "Cancel at the second");
        QElapsedTimer quiet; quiet.start();
        const bool returned = await([&] { return std::any_of(std::begin(questions), std::end(questions), visible) || !window.isVisible(); }, 1500);
        REQUIRE(!returned, "the window stays open, and nothing asks by itself");
        // A document's change was discarded: there is nothing left to ask about it.
        if (expected.first() == QStringLiteral("document")) expected.removeFirst();
    }
    QStringList said;
    REQUIRE(!window.close(), "the window is closed");
    QElapsedTimer clock; clock.start();
    while (said.size() < 8) {
        const auto* question = asked();
        if (!question) break;
        said << QString::fromLatin1(question->part);
        if (!press(*question, question->now)) break;
    }
    std::printf("asked about: %s; the window %s after %lld ms\n", qPrintable(said.join(QStringLiteral(", "))),
                window.isVisible() ? "is open" : "closed", static_cast<long long>(clock.elapsed()));
    // The recording is asked about only when it takes a moment.
    auto once = said;
    if (!expected.contains(QStringLiteral("recording")) && has("recording")) once.removeOne(QStringLiteral("recording"));
    check(once == expected, "each thing under way is asked about once");
    check(!window.isVisible() && root->property("quitting").toBool(), "Close now at every question closes the window");
    if (expected.contains(QStringLiteral("call")) && !has("recording"))
        check(provider.busy(), "with the answer still owed");
    std::printf("Close together: %u checks, %u failed\n", checks, failed);
    return failed == 0;
#undef REQUIRE
}
