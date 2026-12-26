// No production device profile is changed: these peers belong to this test. MIT.
#include "FilesOnly.hpp"
#include "App.hpp"
#include "Device.hpp"
#include <integration/tcp/Server.hpp>
#include <resource/BytesFile.hpp>
#include <resource/FileSystem.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QPointer>
#include <QtCore/QThread>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>
#include <QtQml/QJSValue>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <array>
#include <cstdio>
#include <functional>
#include <memory>

namespace {
namespace tcp = telemetry::integration::tcp;
constexpr std::array<std::byte, 5> noteBytes{std::byte{'h'}, std::byte{'e'}, std::byte{'l'}, std::byte{'l'}, std::byte{'o'}};
constexpr std::array<std::byte, 3> badBytes{std::byte{0}, std::byte{1}, std::byte{2}};
constexpr resource::BytesFile noteFile{noteBytes}, badDescriptor{badBytes};
const auto missingFiles = resource::filesystem(resource::file("/README.txt", noteFile));
const auto malformedFiles = resource::filesystem(resource::file("/telemetry/descriptor.bin", badDescriptor),
                                                resource::file("/README.txt", noteFile));

bool await(const std::function<bool()>& done)
{
    QElapsedTimer deadline;
    deadline.start();
    while (!done() && deadline.elapsed() < 15000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
    return done();
}

void settle()
{
    QElapsedTimer time;
    time.start();
    while (time.elapsed() < 150) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
}

class Peer {
public:
    QTcpServer listener;
    QPointer<QTcpSocket> socket;
    std::unique_ptr<tcp::Server> server;
    std::array<std::byte, 8192> rx{}, tx{};
    QByteArray pending;
    unsigned requests = 0, encoded = 0;
    bool good = true;

    explicit Peer(bool malformed)
    {
        good = listener.listen(QHostAddress::LocalHost, 0);
        QObject::connect(&listener, &QTcpServer::newConnection, &listener, [this, malformed] {
            auto* candidate = listener.nextPendingConnection();
            if (!candidate || socket) { good = false; return; }
            socket = candidate;
            server = std::make_unique<tcp::Server>(emulator::model(), emulator::workspace(),
                malformed ? malformedFiles.view() : missingFiles.view(), rx, tx);
            QObject::connect(candidate, &QTcpSocket::readyRead, &listener, [this] { read(); });
            QObject::connect(candidate, &QTcpSocket::disconnected, &listener, [this, candidate] {
                if (socket != candidate) return;
                server->close(); server.reset(); pending.clear(); socket.clear(); candidate->deleteLater();
            });
            if (candidate->bytesAvailable()) read();
        });
    }

    ~Peer()
    {
        if (socket) {
            QObject::disconnect(socket, nullptr, &listener, nullptr);
            socket->abort();
        }
    }

    void read()
    {
        if (!socket || !server || pending.size() + socket->bytesAvailable() > 16384) {
            good = false;
            return;
        }
        pending += socket->readAll();
        while (!pending.isEmpty()) {
            const auto result = server->receive({reinterpret_cast<const std::byte*>(pending.constData()),
                                                static_cast<std::size_t>(pending.size())});
            if (result.consumed > static_cast<std::size_t>(pending.size())) { good = false; return; }
            pending.remove(0, static_cast<qsizetype>(result.consumed));
            if (result.status == tcp::Status::NeedMore) break;
            if (result.status != tcp::Status::Ready) { good = false; return; }
            ++requests;
            const auto bytes = server->reply();
            if (!bytes.empty() && bytes.front() == std::byte{'T'}) ++encoded;
            const auto accepted = socket->write(reinterpret_cast<const char*>(bytes.data()), qint64(bytes.size()));
            if (accepted != qint64(bytes.size())) { good = false; return; }
            server->releaseReply(); // QTcpSocket has copied this bounded reply.
        }
    }
};

QVariant call(QObject* object, const char* method, const QVariant& first = {}, const QVariant& second = {})
{
    QVariant result;
    if (second.isValid())
        QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, first), Q_ARG(QVariant, second));
    else if (first.isValid())
        QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, first));
    else
        QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result));
    return result;
}
} // namespace

bool runFilesOnlyCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder,
                       const QString& screenshot)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool ok, const char* message) {
        ++checks;
        std::printf("files-only %s: %s\n", ok ? "PASS" : "FAIL", message);
        if (!ok) ++failed;
    };
    auto* root = app.root();
    window.resize(1280, 720);
    auto* controller = root->findChild<QObject*>(QStringLiteral("connectionController"));
    auto* button = root->findChild<QObject*>(QStringLiteral("connectButton"));
    auto* selector = root->findChild<QObject*>(QStringLiteral("connectionSelector"));
    check(controller && button && selector, "the real connection controls are available");
    if (!controller || !button || !selector) return false;
    for (const bool malformed : {false, true}) {
        Peer peer(malformed);
        check(peer.good, "a Resource-only peer listens on its own localhost port");
        if (!peer.good) return false;
        const QVariantMap settings{{QStringLiteral("host"), QStringLiteral("127.0.0.1")},
                                   {QStringLiteral("port"), peer.listener.serverPort()}};
        check(call(root, "select", QStringLiteral("tcp"), settings).toBool(), "select the test peer without sending anything");
        QMetaObject::invokeMethod(button, "click");
        check(await([&] { return app.connection().filesOnly() || (!app.connection().connecting() && !app.connection().lastError().isEmpty()); }) &&
              app.connection().filesOnly() && !app.connection().ready() && app.connection().filesSupported(),
              malformed ? "a malformed Descriptor keeps a files-only link" : "a missing Descriptor keeps a files-only link");
        check(controller->property("linkEstablished").toBool() && controller->property("linkBusy").toBool() &&
              controller->property("lastLinkState").toString() == QStringLiteral("files-only") &&
              button->property("text").toString() == QStringLiteral("Disconnect"),
              "files-only is an established connection with a Disconnect action");
        check(!call(selector, "open", QStringLiteral("form")).toBool(), "another connection cannot replace the live files-only link");
        auto* chip = root->findChild<QObject*>(QStringLiteral("connectionState"));
        auto* status = root->findChild<QObject*>(QStringLiteral("statusLink"));
        check(chip && chip->property("text").toString().startsWith(QStringLiteral("Files only:")) &&
              status && status->property("text").toString().contains(QStringLiteral("files only")),
              "header and status explain that Telemetry is unavailable while files work");
        check(chip && chip->property("text").toString() ==
              (malformed ? QStringLiteral("Files only: invalid descriptor size") : QStringLiteral("Files only: no descriptor")) &&
              window.title().contains(QStringLiteral("(files only)")),
              "the concise mode and cause are visible without truncating a diagnostic sentence");
        auto* watchPane = root->findChild<QQuickItem*>(QStringLiteral("watchlistPane"));
        auto* card = root->findChild<QQuickItem*>(QStringLiteral("filesOnlyCard"));
        // Plot 2 to Plot 5 say it as the Plot does; one of them is opened, beside the Plot.
        call(root, "showPanelByName", QStringLiteral("plot2"));
        settle();
        const auto* another = root->findChild<QQuickItem*>(QStringLiteral("filesOnlyPlotHint2"));
        check(another && another->isVisible() && another->property("text").toString() == QStringLiteral("No telemetry on this device."),
              "Plot 2 says so too");
        // So does the Arrays tab, and it offers nothing beside it.
        call(root, "showPanelByName", QStringLiteral("arrays"));
        settle();
        const auto* arraysHint = root->findChild<QQuickItem*>(QStringLiteral("filesOnlyArraysHint"));
        const auto* arraysPanel = root->findChild<QQuickItem*>(QStringLiteral("arraysPanel"));
        check(arraysHint && arraysHint->isVisible() && arraysHint->property("text").toString() == QStringLiteral("No telemetry on this device.") &&
              arraysPanel && !arraysPanel->isVisible(), "the Arrays tab says so too");
        call(root, "showPanelByName", QStringLiteral("plot"));
        settle();
        bool hints = true;
        for (const auto& name : {QStringLiteral("filesOnlyTreeHint"), QStringLiteral("filesOnlyPlotHint"), QStringLiteral("filesOnlyDetailsHint")}) {
            auto* hint = root->findChild<QQuickItem*>(name);
            hints = hints && hint && hint->isVisible() &&
                hint->property("text").toString() == QStringLiteral("No telemetry on this device.");
        }
        check(watchPane && !watchPane->isVisible() && card && card->isVisible() && hints,
              "one explanation replaces Telemetry empty states without overlapping the old Watchlist");
        check(app.problems().has(QStringLiteral("session.limitation")) && app.eventLog().errorCount() == 0,
              "a usable files-only connection is a warning rather than a connection error");
        bool said = false;
        for (int line = 0; line < app.eventLog().count(); ++line) {
            const auto at = app.eventLog().index(line);
            const auto words = at.data(telemetry::ux::LogModel::TextRole).toString();
            said = said || (words.startsWith(QStringLiteral("Connected to ")) && words.contains(QStringLiteral(". Telemetry is unavailable: ")) &&
                            at.data(telemetry::ux::LogModel::SeverityRole).toInt() == telemetry::ux::Severity::Info &&
                            at.data(telemetry::ux::LogModel::SourceRole).toString() == QStringLiteral("Connection"));
        }
        check(said, "and the Log's line of the connection says that telemetry is unavailable, and why");
        auto* details = root->findChild<QObject*>(QStringLiteral("filesOnlyDetails"));
        const auto keysIn = [&](const QString& name) {
            for (auto* at = window.activeFocusItem(); at; at = at->parentItem())
                if (at->objectName() == name)
                    return true;
            return false;
        };
        call(root, "showPanelByName", QStringLiteral("watch"));
        settle();
        if (details)
            QMetaObject::invokeMethod(details, "clicked");
        check(details && await([&] { return keysIn(QStringLiteral("problemsList")); }),
              "Show details in Problems on the Watchlist's card brings Problems, with the keys in it");
        call(root, "showPanelByName", QStringLiteral("watch"));
        settle();
        check(await([&] { return app.deviceFiles().available() && !app.deviceFiles().loading() &&
                                app.deviceFiles().indexOfPath(QStringLiteral("/README.txt")).isValid(); }),
              "the device file list remains usable");
        const auto file = app.deviceFiles().fileAt(app.deviceFiles().indexOfPath(QStringLiteral("/README.txt")));
        const auto destination = folder + (malformed ? QStringLiteral("/malformed-readme.txt") : QStringLiteral("/missing-readme.txt"));
        const auto row = app.fileTransfers().download(QStringLiteral("/README.txt"),
            file.value(QStringLiteral("fileIndex")).toInt(), file.value(QStringLiteral("size")).toULongLong(), destination);
        const bool read = row >= 0 && await([&] { return app.fileTransfers().activeCount() == 0; });
        QFile copy(destination);
        check(read && app.fileTransfers().stateAt(row) == 2 && copy.open(QIODevice::ReadOnly) &&
              copy.readAll() == QByteArray("hello"), "Resource Read downloads the actual peer bytes");
        check(peer.good && peer.socket && app.connection().filesOnly() && peer.encoded == 0,
              "List and Read do not end the link or send Encoded operations");
        if (!screenshot.isEmpty()) {
            const QFileInfo path(screenshot);
            const auto image = path.dir().filePath(path.completeBaseName() +
                (malformed ? QStringLiteral("-malformed.png") : QStringLiteral("-missing.png")));
            settle();
            check(window.grabWindow().save(image), "capture the real files-only window");
            window.resize(1024, 640);
            settle();
            bool boundedHints = window.width() >= window.minimumWidth();
            for (const auto& name : {QStringLiteral("filesOnlyTreeHint"), QStringLiteral("filesOnlyPlotHint"), QStringLiteral("filesOnlyDetailsHint")}) {
                auto* hint = root->findChild<QQuickItem*>(name);
                const auto rect = hint ? hint->mapRectToScene(QRectF(0, 0, hint->width(), hint->height())) : QRectF{};
                boundedHints = boundedHints && hint && rect.left() >= 0 && rect.right() <= window.width() + 1;
            }
            check(boundedHints, "a below-minimum resize keeps the complete docked explanations inside the viewport");
            const auto compact = path.dir().filePath(path.completeBaseName() +
                (malformed ? QStringLiteral("-malformed-compact.png") : QStringLiteral("-missing-compact.png")));
            check(window.grabWindow().save(compact), "capture the compact files-only window");
            auto* chipItem = root->findChild<QQuickItem*>(QStringLiteral("connectionChip"));
            auto* lock = root->findChild<QQuickItem*>(QStringLiteral("allowChanges"));
            auto* connectItem = qobject_cast<QQuickItem*>(button);
            const auto inside = [&](QQuickItem* item) {
                if (!item) return false;
                const auto left = item->mapToScene(QPointF{}).x();
                return left >= 0 && left + item->width() <= window.width() + 1;
            };
            check(inside(chipItem) && inside(lock) && inside(connectItem) &&
                  connectItem->mapToScene(QPointF(connectItem->width(), 0)).x() <= chipItem->mapToScene(QPointF{}).x() &&
                  chipItem->mapToScene(QPointF(chipItem->width(), 0)).x() <= lock->mapToScene(QPointF{}).x(),
                  "mode and connection actions stay inside the compact header without overlap");
            window.resize(1280, 720);
        }
        QMetaObject::invokeMethod(button, "click");
        check(await([&] { return !app.connection().filesOnly() && !app.connection().connecting() && !peer.socket; }) &&
              !controller->property("linkBusy").toBool() && button->property("text").toString() == QStringLiteral("Connect") &&
              !app.problems().has(QStringLiteral("session.limitation")),
              "Disconnect closes the link and clears its current limitation");
        app.fileTransfers().clearFinished();
    }
    std::printf("files-only: %u checks, %u failed\n", checks, failed);
    return failed == 0;
}
