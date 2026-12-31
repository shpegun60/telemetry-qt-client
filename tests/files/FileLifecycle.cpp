// The lifecycle of a device's files, as the owner asked on 15 November 2026:
// the Files explorer's buttons always shown, each saying why when it cannot
// act (FL-1a); a descriptor that cannot be read (FL-1b); the connection's own
// files read-only (FL-1c); reading over a saved copy (FL-1d); the state line,
// the trees' marks, the same document from either tree and the two places'
// words (FL-1e); the device's firmware changed while it was away (FL-1f).
// Drives the real window and the emulated device in this process. MIT.
#include "FileLifecycle.hpp"
#include "App.hpp"
#include "files/ProjectFilesModel.hpp"
#include <Telemetry/UX/DeviceBytes.hpp>
#include <Telemetry/UX/DeviceFileTransfers.hpp>
#include <Telemetry/UX/DeviceFilesModel.hpp>
#include <Telemetry/UX/FileContent.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QDirIterator>
#include <QtCore/QFileInfo>
#include <QtCore/QItemSelectionModel>
#include <QtCore/QPersistentModelIndex>
#include <QtCore/QThread>
#include <QtGui/QGuiApplication>
#include <QtGui/QMouseEvent>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlExpression>
#include <QtQml/QQmlEngine>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <cstdio>
#include <functional>

namespace {
bool await(const std::function<bool()>& done, int limit = 20000)
{
    QElapsedTimer time;
    time.start();
    while (!done() && time.elapsed() < limit) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
    return done();
}
void settle(int milliseconds)
{
    QElapsedTimer time;
    time.start();
    while (time.elapsed() < milliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
}
QVariant call(QObject* object, const char* method, const QVariant& first = {}, const QVariant& second = {})
{
    QVariant result;
    if (second.isValid())
        QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, first),
                                  Q_ARG(QVariant, second));
    else if (first.isValid())
        QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, first));
    else
        QMetaObject::invokeMethod(object, method, Q_RETURN_ARG(QVariant, result));
    return result;
}
// A QML expression in the item's own file: its attached properties included.
QVariant expression(QObject* object, const QString& source)
{
    QQmlExpression code(qmlContext(object), object, source);
    return code.evaluate();
}
// The shown item of that name in any of the program's windows.
QQuickItem* visibleItem(const QString& name)
{
    const std::function<QQuickItem*(QQuickItem*)> search = [&](QQuickItem* item) -> QQuickItem* {
        if (!item || !item->isVisible())
            return nullptr;
        if (item->objectName() == name)
            return item;
        for (auto* child : item->childItems())
            if (auto* found = search(child))
                return found;
        return nullptr;
    };
    for (auto* window : QGuiApplication::allWindows())
        if (auto* quick = qobject_cast<QQuickWindow*>(window))
            if (auto* found = search(quick->contentItem()))
                return found;
    return nullptr;
}
// Shown to the eye: visible, and neither it nor anything above it transparent.
bool shown(QQuickItem* item)
{
    if (!item || !item->isVisible() || item->width() <= 0 || item->height() <= 0)
        return false;
    for (auto* up = item; up; up = up->parentItem())
        if (up->opacity() < 1.0)
            return false;
    return true;
}
// A real click delivered to the item's window, as a mouse would.
bool click(QQuickItem* item)
{
    if (!item || !item->window() || !item->isVisible())
        return false;
    auto* window = item->window();
    const QPointF scene = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
    const QPointF global = window->mapToGlobal(scene);
    QMouseEvent press(QEvent::MouseButtonPress, scene, scene, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QGuiApplication::sendEvent(window, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, scene, scene, global, Qt::LeftButton, Qt::NoButton,
                        Qt::NoModifier);
    QGuiApplication::sendEvent(window, &release);
    settle(300);
    return true;
}
// The pointer rests on the item until its tooltip is due (the style's 700 ms).
void hover(QQuickWindow& window, QQuickItem* item)
{
    if (!item)
        return;
    QTest::mouseMove(&window, window.mapFromGlobal(window.mapToGlobal(
        item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint())));
    settle(900);
}
void leave(QQuickWindow& window)
{
    QTest::mouseMove(&window, QPoint(window.width() - 4, window.height() - 4));
    settle(150);
}
// The shown delegate of that name whose `name` is the file's.
QQuickItem* rowNamed(const char* objectName, const QString& name)
{
    const std::function<QQuickItem*(QQuickItem*)> search = [&](QQuickItem* item) -> QQuickItem* {
        if (!item || !item->isVisible())
            return nullptr;
        if (item->objectName() == QLatin1String(objectName) && item->property("name").toString() == name)
            return item;
        for (auto* child : item->childItems())
            if (auto* found = search(child))
                return found;
        return nullptr;
    };
    for (auto* window : QGuiApplication::allWindows())
        if (auto* quick = qobject_cast<QQuickWindow*>(window))
            if (auto* found = search(quick->contentItem()))
                return found;
    return nullptr;
}
// The item of that name below a delegate, shown or not.
QQuickItem* below(QQuickItem* from, const QString& name)
{
    if (!from)
        return nullptr;
    if (from->objectName() == name)
        return from;
    for (auto* child : from->childItems())
        if (auto* found = below(child, name))
            return found;
    return nullptr;
}
// The Project tree's row of a path relative to the project, its folders
// read as the view would read them.
// Persistent indexes: a folder read while this waits inserts and sorts rows.
QModelIndex projectIndex(telemetry_client::ProjectFilesModel& files, const QString& relative)
{
    QPersistentModelIndex at = files.rootIndex();
    for (const auto& part : relative.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        QPersistentModelIndex found;
        await([&] {
            if (!at.isValid())
                return false;
            if (files.canFetchMore(at))
                files.fetchMore(at);
            for (int row = 0; row < files.rowCount(at); ++row) {
                const auto child = files.index(row, 0, at);
                if (files.data(child, telemetry_client::ProjectFilesModel::NameRole).toString() == part) {
                    found = child;
                    return true;
                }
            }
            return false;
        }, 5000);
        if (!found.isValid())
            return {};
        at = found;
    }
    return at;
}
// The names in a Project tree folder, once it is read.
QStringList projectNames(telemetry_client::ProjectFilesModel& files, const QModelIndex& folderIndex)
{
    QStringList names;
    const QPersistentModelIndex folder = folderIndex;
    if (files.canFetchMore(folder))
        files.fetchMore(folder);
    settle(400);
    if (!folder.isValid())
        return names;
    for (int row = 0; row < files.rowCount(folder); ++row)
        names << files.data(files.index(row, 0, folder), telemetry_client::ProjectFilesModel::NameRole).toString();
    return names;
}
// A descriptor of an earlier firmware: the device's, one letter of a name
// changed, its fingerprint made again as the SDK's builder makes it - FNV-1a
// over every byte, the fingerprint's own eight taken as zero.
QByteArray otherFirmware(QByteArray bytes)
{
    const auto letter = [&](qsizetype at) { return bytes[at] >= 'a' && bytes[at] <= 'z'; };
    for (qsizetype at = bytes.size() - 2; at > 64; --at)
        if (letter(at - 1) && letter(at) && letter(at + 1) && bytes[at] != 'z') {
            bytes[at] = static_cast<char>(bytes[at] + 1);
            break;
        }
    quint64 hash = 0xcbf29ce484222325ULL;
    for (qsizetype i = 0; i < bytes.size(); ++i) {
        hash ^= i >= 16 && i < 24 ? 0 : static_cast<quint8>(bytes[i]);
        hash *= 0x100000001b3ULL;
    }
    for (int i = 0; i < 8; ++i)
        bytes[16 + i] = static_cast<char>((hash >> (8 * i)) & 0xFF);
    return bytes;
}
} // namespace

bool runFileLifecycleCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder,
                           const QString& screenshot)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool ok, const char* message) {
        ++checks;
        std::printf("file lifecycle %s: %s\n", ok ? "PASS" : "FAIL", message);
        if (!ok)
            ++failed;
        return ok;
    };
    const auto finish = [&] {
        std::printf("file lifecycle checks=%u failed=%u\n", checks, failed);
        return failed == 0;
    };
    auto* root = app.root();
    auto& files = app.deviceFiles();
    const auto shot = [&](const char* suffix) {
        if (screenshot.isEmpty())
            return;
        const QFileInfo file(screenshot);
        settle(200);
        window.grabWindow().save(file.dir().filePath(file.completeBaseName() + QLatin1String(suffix)));
    };

    // FL-1a: the header's buttons, always shown, each saying why it cannot act.
    call(root, "showPanelByName", QStringLiteral("files"));
    for (const char* section : {"projectFilesSection", "deviceFilesSection"})
        if (auto* item = root->findChild<QObject*>(QLatin1String(section)))
            item->setProperty("expanded", true);
    settle(300);
    const char* tools[] = {"projectFilesSettings", "projectFilesReveal", "projectFilesRefresh",
                           "explorerDeviceDownload", "explorerDeviceRefresh"};
    // Away from the header: the pointer is nowhere near it, nothing has the keyboard there.
    leave(window);
    bool allShown = true;
    for (const char* name : tools)
        allShown = allShown && shown(visibleItem(QLatin1String(name)));
    check(!app.project().active() && !app.connection().ready() && allShown,
          "every header button is shown without the pointer over the header");
    const auto reasonOf = [&](const char* name) {
        auto* item = visibleItem(QLatin1String(name));
        return item ? item->property("disabledReason").toString() : QStringLiteral("<missing>");
    };
    const auto enabled = [&](const char* name) {
        auto* item = visibleItem(QLatin1String(name));
        return item && item->isEnabled();
    };
    check(!enabled("projectFilesSettings") && !enabled("projectFilesReveal") && !enabled("projectFilesRefresh") &&
              reasonOf("projectFilesReveal") == QStringLiteral("no project open") &&
              reasonOf("projectFilesRefresh") == QStringLiteral("no project open") &&
              reasonOf("projectFilesSettings") == QStringLiteral("no project open"),
          "without a project the Project buttons are disabled: no project open");
    check(!enabled("explorerDeviceDownload") && !enabled("explorerDeviceRefresh") &&
              reasonOf("explorerDeviceDownload") == QStringLiteral("not connected") &&
              reasonOf("explorerDeviceRefresh") == QStringLiteral("not connected"),
          "without a connection the Device buttons are disabled: not connected");
    // The reason reaches the pointer and a screen reader.
    auto* reveal = visibleItem(QStringLiteral("projectFilesReveal"));
    hover(window, reveal);
    const auto tip = reveal ? expression(reveal, QStringLiteral("ToolTip.text")).toString() : QString();
    const bool tipShown = reveal && expression(reveal, QStringLiteral("ToolTip.visible")).toBool();
    std::printf("tooltip: %s shown=%d\n", qPrintable(tip), tipShown);
    check(tipShown && tip == QStringLiteral("Show the project file in its folder (no project open)"),
          "a disabled button's tooltip shows on hover with its reason in brackets");
    check(reveal && expression(reveal, QStringLiteral("Accessible.description")).toString() ==
                        QStringLiteral("no project open"),
          "the reason is the disabled button's accessible description");
    auto* download = visibleItem(QStringLiteral("explorerDeviceDownload"));
    hover(window, download);
    check(download && expression(download, QStringLiteral("ToolTip.text")).toString() ==
                          QStringLiteral("Download the selected device files… (not connected)"),
          "the reason replaces the shortcut while the button cannot act");
    shot("-header-disabled.png");
    leave(window);

    const auto project = folder + QStringLiteral("/Lifecycle bench/Lifecycle bench.tproj");
    if (!check(call(root, "activateProject", project, true).toBool() &&
                   await([&] { return app.project().active() && !root->property("projectChanging").toBool(); }),
               "a new project opens"))
        return finish();
    // A project brings its own layout: the Files panel is shown again.
    const auto showFiles = [&] {
        call(root, "showPanelByName", QStringLiteral("files"));
        for (const char* section : {"projectFilesSection", "deviceFilesSection"})
            if (auto* item = root->findChild<QObject*>(QLatin1String(section)))
                item->setProperty("expanded", true);
        settle(300);
    };
    const auto everyShown = [&] {
        bool all = true;
        for (const char* name : tools)
            all = all && shown(visibleItem(QLatin1String(name)));
        return all;
    };
    showFiles();
    check(enabled("projectFilesSettings") && enabled("projectFilesReveal") && enabled("projectFilesRefresh") &&
              everyShown(),
          "with a project the Project buttons act");
    reveal = visibleItem(QStringLiteral("projectFilesReveal"));
    check(reveal && expression(reveal, QStringLiteral("ToolTip.text")).toString() ==
                        QStringLiteral("Show the project file in its folder") &&
              expression(reveal, QStringLiteral("Accessible.description")).toString().isEmpty(),
          "an enabled button says no reason");

    // The emulated device, from the start card.
    call(root, "showPanelByName", QStringLiteral("watch"));
    settle(200);
    click(visibleItem(QStringLiteral("startMethod_emulated")));
    if (!check(await([&] {
                   return app.connection().ready() && files.available() && !files.loading() && files.fileCount() > 0;
               }),
               "the emulated device connects and lists its files"))
        return finish();
    showFiles();
    auto* tree = visibleItem(QStringLiteral("deviceFilesTree"));
    auto* selection = tree ? qvariant_cast<QItemSelectionModel*>(tree->property("selectionModel")) : nullptr;
    files.clearSelection();
    if (selection)
        selection->clearCurrentIndex();
    settle(100);
    check(enabled("explorerDeviceRefresh") && !enabled("explorerDeviceDownload") &&
              reasonOf("explorerDeviceDownload") == QStringLiteral("select a file first"),
          "connected with no file chosen, Download says to select a file first");
    const auto unreadable = files.indexOfPath(QStringLiteral("/telemetry/session.bin"));
    files.selectOnly(unreadable);
    settle(100);
    check(unreadable.isValid() && !enabled("explorerDeviceDownload") &&
              reasonOf("explorerDeviceDownload") == QStringLiteral("the device lets none of these be read"),
          "a selection the device lets none of be read is said so");
    const auto readable = files.indexOfPath(QStringLiteral("/config/settings.csv"));
    files.selectOnly(readable);
    settle(100);
    check(readable.isValid() && enabled("explorerDeviceDownload") && everyShown(),
          "a readable file chosen, Download acts");
    files.clearSelection();
    if (selection && unreadable.isValid()) {
        selection->setCurrentIndex(unreadable, QItemSelectionModel::NoUpdate);
        settle(100);
        check(!enabled("explorerDeviceDownload") &&
                  reasonOf("explorerDeviceDownload") == QStringLiteral("not readable"),
              "the current file alone, when the device does not let it be read: not readable");
        selection->clearCurrentIndex();
    }
    shot("-header-connected.png");

    // FL-1b: the owner's case - a descriptor copy changed in the project no
    // longer reads. It says why in words, and values.bin beside it is still
    // read with the connected device's descriptor.
    auto& open = app.openFiles();
    const auto openDevice = [&](const char* path) {
        call(root, "openDeviceFile", files.fileAt(files.indexOfPath(QString::fromLatin1(path))));
    };
    const auto deviceFolder = call(root, "deviceFolder").toString();
    const auto descriptorCopy = QDir(deviceFolder).filePath(QStringLiteral("telemetry/descriptor.bin"));
    const auto valuesCopy = QDir(deviceFolder).filePath(QStringLiteral("telemetry/values.bin"));
    openDevice("/telemetry/descriptor.bin");
    auto* descriptor = static_cast<telemetry::ux::FileContent*>(nullptr);
    check(await([&] {
              descriptor = open.contentFor(descriptorCopy);
              return descriptor && descriptor->loaded() && descriptor->codecName() == QStringLiteral("Descriptor");
          }),
          "the device's descriptor opens in its own view");
    QByteArray changed;
    {
        QFile file(descriptorCopy);
        if (file.open(QIODevice::ReadOnly))
            changed = file.readAll();
    }
    if (!changed.isEmpty()) {
        // One byte of the copy changed, as a hex edit saved in the project did.
        changed[changed.size() - 1] = static_cast<char>(changed[changed.size() - 1] ^ 0x5A);
        QFile file(descriptorCopy);
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            file.write(changed);
    }
    if (descriptor)
        descriptor->reload();
    const auto descriptorSentence =
        QStringLiteral("This descriptor cannot be read: its fingerprint does not match its content, so it was "
                       "changed after it was built. It is shown as Hex.");
    check(descriptor && descriptor->loaded() && !descriptor->decoded() &&
              descriptor->codecProblem() == descriptorSentence,
          "a changed descriptor copy says why in words, no status numbers");
    auto* problem = visibleItem(QStringLiteral("fileViewerCodecProblem"));
    check(problem && problem->property("text").toString() == descriptorSentence,
          "the viewer shows the sentence over the bytes");
    shot("-descriptor-changed.png");
    openDevice("/telemetry/values.bin");
    check(await([&] {
              auto* values = open.contentFor(valuesCopy);
              return values && values->loaded() && values->decoded() &&
                     values->decoded()->property("valid").toBool();
          }),
          "values.bin beside it is read with the connected device's descriptor");

    // FL-1c: the connection's own files are read-only in the device's
    // folder, each with the designer's reason; the broken copy is mended by
    // Restore the device's version and Save.
    const auto descriptorReason =
        QStringLiteral("Read-only: the device's firmware makes descriptor.bin. To change its bytes, save a copy "
                       "outside the device's folder.");
    check(descriptor && descriptor->readOnlyReason() == descriptorReason, "the descriptor says why it is read-only");
    call(root, "showViewerTab", open.rowOf(descriptorCopy));
    settle(300);
    auto* editTool = visibleItem(QStringLiteral("hexEdit"));
    check(editTool && !editTool->isEnabled() && editTool->property("disabledReason").toString() == descriptorReason,
          "the toolbar's Edit is off, with the reason");
    const auto menuItem = [&](const char* name) { return root->findChild<QObject*>(QLatin1String(name)); };
    auto* editMenu = menuItem("menuEditBytes");
    auto* pasteMenu = menuItem("menuPaste");
    auto* replaceMenu = menuItem("menuReplace");
    check(editMenu && pasteMenu && replaceMenu && !editMenu->property("enabled").toBool() &&
              editMenu->property("text").toString() == QStringLiteral("&Edit the bytes (read-only)") &&
              pasteMenu->property("text").toString().contains(QStringLiteral("(read-only)")) &&
              replaceMenu->property("text").toString().contains(QStringLiteral("(read-only)")) &&
              !pasteMenu->property("enabled").toBool() && !replaceMenu->property("enabled").toBool(),
          "Edit › Edit the bytes, Paste and Replace say (read-only) and are off");
    if (descriptor)
        descriptor->setEditing(true);
    check(descriptor && !descriptor->editing(), "editing a protocol file is refused however asked");
    auto* restore = visibleItem(QStringLiteral("fileViewerCodecRestore"));
    auto* readAgain = visibleItem(QStringLiteral("fileViewerCodecReadAgain"));
    check(restore && readAgain, "the broken copy offers Restore the device's version and Read again from the device");
    shot("-descriptor-read-only.png");
    // Edit › Next difference: the copy is not the device's, so it goes to
    // the first byte that differs, in Hex; Find and Go to follow the view.
    auto* frontViewer = visibleItem(QStringLiteral("fileTabsViewer"));
    auto* nextDifference = menuItem("menuNextDifference");
    auto* previousDifference = menuItem("menuPreviousDifference");
    check(frontViewer && nextDifference && previousDifference && nextDifference->property("enabled").toBool() &&
              previousDifference->property("enabled").toBool() &&
              nextDifference->property("text").toString() == QStringLiteral("&Next difference\tF8"),
          "Edit › Next and Previous difference are on while the copy differs from the device's bytes");
    if (nextDifference)
        QMetaObject::invokeMethod(nextDifference, "triggered");
    check(await([&] { return frontViewer && frontViewer->property("shownMode").toString() == QStringLiteral("hex"); }),
          "Next difference shows the bytes in Hex");
    auto* findMenu = menuItem("menuFind");
    auto* goToMenu = menuItem("menuGoTo");
    check(findMenu && goToMenu && findMenu->property("enabled").toBool() && goToMenu->property("enabled").toBool(),
          "Edit › Find and Go to are on for the bytes in Hex");
    click(restore);
    // The question of the viewer in front: the descriptor's.
    auto* restoreDialog =
        frontViewer ? frontViewer->findChild<QObject*>(QStringLiteral("restoreDeviceDialog")) : nullptr;
    check(await([&] { return restoreDialog && restoreDialog->property("visible").toBool(); }),
          "Restore asks first");
    if (restoreDialog)
        QMetaObject::invokeMethod(restoreDialog, "accept");
    check(await([&] { return descriptor && descriptor->modified(); }) && descriptor->save().isEmpty() &&
              await([&] { return descriptor->codecName() == QStringLiteral("Descriptor") && descriptor->decoded(); }),
          "restored and saved, the copy reads again");
    check(await([&] { return nextDifference && !nextDifference->property("enabled").toBool(); }),
          "the device's bytes again: Next difference is off");
    const auto readOnlyOf = [&](const char* path, const QString& local) {
        openDevice(path);
        telemetry::ux::FileContent* content = nullptr;
        await([&] {
            content = open.contentFor(local);
            return content && content->loaded();
        });
        return content ? content->readOnlyReason() : QStringLiteral("<not opened>");
    };
    check(readOnlyOf("/telemetry/identity.bin", QDir(deviceFolder).filePath(QStringLiteral("telemetry/identity.bin"))) ==
              QStringLiteral("Read-only: identity.bin holds the device's name. Use Device \u203a Rename the device\u2026"),
          "identity.bin points to the rename");
    check(readOnlyOf("/telemetry/values.bin", valuesCopy) ==
              QStringLiteral("Read-only: values.bin is one of the connection's own files."),
          "values.bin is one of the connection's own files");
    const auto settingsCopy = QDir(deviceFolder).filePath(QStringLiteral("config/settings.csv"));
    check(readOnlyOf("/config/settings.csv", settingsCopy).isEmpty(), "a device's own data file stays editable");
    if (auto* settings = open.contentFor(settingsCopy)) {
        settings->setEditing(true);
        check(settings->editing(), "and editing it is allowed");
        settings->setEditing(false);
    }

    // FL-1d: the device's file opens beside a copy saved differently, and nothing is asked; Replace your copy asks, and Cancel
    // keeps it; a copy the same as the device's is read quietly.
    auto* settings = open.contentFor(settingsCopy);
    const auto readCopy = [&] {
        QFile file(settingsCopy);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
    };
    const auto deviceSettings = readCopy();
    bool savedDifferent = false;
    if (settings) {
        settings->setEditing(true);
        settings->overwrite(0, QByteArray(1, deviceSettings.startsWith('#') ? '%' : '#'));
        savedDifferent = settings->save().isEmpty();
        settings->setEditing(false);
    }
    check(savedDifferent && readCopy() != deviceSettings, "settings.csv is saved in the project with one byte changed");
    auto* replaceDialog = root->findChild<QObject*>(QStringLiteral("replaceCopyDialog"));
    // Asked, and done opening: its buttons are laid out where they stay. A
    // click while the dialog still opens can land on another button.
    const auto asked = [&] {
        const bool shownWhole = await([&] { return replaceDialog && replaceDialog->property("opened").toBool(); }, 5000);
        settle(150);
        return shownWhole;
    };
    auto& transfers = app.fileTransfers();
    const int tabsAsked = open.count();
    const auto versionOf = [&]() -> telemetry::ux::FileContent* {
        for (int row = 0; row < open.count(); ++row) {
            const auto local = open.data(open.index(row), telemetry::ux::OpenFiles::LocalFileRole).toString();
            if (local.contains(QStringLiteral("/device versions/latest/")) && local.endsWith(QStringLiteral("settings.csv")))
                return open.contentFor(local);
        }
        return nullptr;
    };
    openDevice("/config/settings.csv");
    check(await([&] { return versionOf() && versionOf()->loaded(); }) && open.count() == tabsAsked + 1 && readCopy() != deviceSettings &&
              !replaceDialog->property("visible").toBool(),
          "Open over a saved copy asks nothing: the device's file is in a tab of its own, and the copy kept");
    auto* line = visibleItem(QStringLiteral("fileNote"));
    std::printf("line: %s\n", qPrintable(line ? line->property("words").toString() : QString()));
    check(line && line->property("words").toString().startsWith(QStringLiteral("This is the device's file.")) &&
              line->property("words").toString().endsWith(QStringLiteral("stays as it is.")),
          "the line over it says what it is, and that the copy stays");
    shot("-beside.png");
    click(visibleItem(QStringLiteral("fileNoteReplace")));
    check(asked(), "Replace your copy, in that line, asks");
    check(replaceDialog && replaceDialog->property("title").toString() == QStringLiteral("Replace your copy of settings.csv?"), "the question names the file");
    auto* body = visibleItem(QStringLiteral("replaceCopyText"));
    const auto bodyText = body ? body->property("text").toString() : QString();
    std::printf("question: %s\n", qPrintable(bodyText));
    check(bodyText.startsWith(QStringLiteral("1 byte of it was changed, last at ")) && bodyText.endsWith(QStringLiteral(". The change will be lost.")),
          "it says how many bytes were changed, when, and that they will be lost");
    auto* cancel = visibleItem(QStringLiteral("replaceCopyCancel"));
    check(cancel && cancel->hasActiveFocus(), "Cancel has the keyboard");
    shot("-replace-question.png");
    const int rowsAsked = transfers.rowCount();
    click(cancel);
    settle(300);
    check(await([&] { return !replaceDialog->property("visible").toBool(); }) && readCopy() != deviceSettings && transfers.rowCount() == rowsAsked,
          "Cancel reads nothing and keeps the copy");
    click(visibleItem(QStringLiteral("fileNoteReplace")));
    check(asked(), "asked once more");
    click(visibleItem(QStringLiteral("replaceCopyReplace")));
    check(await([&] { return readCopy() == deviceSettings && settings && settings->loaded() && !settings->modified() && open.count() == tabsAsked; }),
          "Replace reads the device's file over it, and its tab beside goes");
    const int rowsQuiet = transfers.rowCount();
    openDevice("/config/settings.csv");
    settle(300);
    check(!replaceDialog->property("visible").toBool() &&
              await([&] { return settings && settings->loaded(); }),
          "a copy the same as the device's bytes is read again without a question");
    std::printf("transfers before=%d after=%d\n", rowsQuiet, transfers.rowCount());
    // A copy of which nobody knows what the device had may hold changes: it is treated as one that does.
    telemetry::ux::DeviceBytes::forget(settingsCopy);
    openDevice("/config/settings.csv");
    check(await([&] { return versionOf() && versionOf()->loaded(); }) && visibleItem(QStringLiteral("fileNoteReplace")), "over a copy whose device's bytes are not known the device's opens beside it too");
    click(visibleItem(QStringLiteral("fileNoteReplace")));
    check(asked(), "to be replaced, it is asked about");
    body = visibleItem(QStringLiteral("replaceCopyText"));
    check(body && body->property("text").toString().startsWith(QStringLiteral("What the device had when it was read is not known")), "and it says they are not known");
    click(visibleItem(QStringLiteral("replaceCopyCancel")));
    check(await([&] { return !replaceDialog->property("visible").toBool(); }), "Cancel closes it");

    // FL-1e: the state line first, in the designer's words; the marks of
    // both trees; the same document whether opened from the device or from
    // the project; the two places' words in the menus.
    click(visibleItem(QStringLiteral("fileNoteReplace")));
    check(asked(), "settings.csv to be replaced: its device's bytes not known, asked");
    click(visibleItem(QStringLiteral("replaceCopyReplace")));
    check(await([&] { return settings && settings->loaded() && settings->hasReference() && !settings->modified(); }),
          "and read, its device's bytes known again");
    const auto viewerOf = [&](const QString& local) {
        call(root, "showViewerTab", open.rowOf(local));
        settle(250);
        return qvariant_cast<QObject*>(call(root, "currentViewer"));
    };
    // As the viewer says a time (FileViewer.timeText): the time today, the
    // date and time on another day - a run that crosses midnight included.
    const auto timeOf = [](const QDateTime& when) {
        return when.date() == QDate::currentDate() ? QLocale().toString(when.time(), QLocale::ShortFormat)
                                                   : QLocale().toString(when, QLocale::ShortFormat);
    };
    auto* settingsViewer = viewerOf(settingsCopy);
    const auto stateOf = [](QObject* viewer) { return viewer ? viewer->property("stateText").toString() : QString(); };
    std::printf("state: %s\n", qPrintable(stateOf(settingsViewer)));
    check(stateOf(settingsViewer) ==
              QStringLiteral("Same as the device's · read %1").arg(timeOf(settings->referenceAt())),
          "the state line: the same as the device's, and when it was read");
    auto* footer = visibleItem(QStringLiteral("fileViewerFooter"));
    check(footer && footer->property("text").toString().startsWith(stateOf(settingsViewer) + QStringLiteral(" · ")) &&
              footer->property("text").toString().endsWith(QStringLiteral("/config/settings.csv")) &&
              footer->property("details").toString().contains(QStringLiteral("On this computer: %1").arg(settingsCopy)),
          "then size, format and path; the project's path and the times on hover");
    // The two places' words.
    const auto menuText = [&](const char* name) {
        auto* item = menuItem(name);
        return item ? item->property("text").toString() : QStringLiteral("<missing>");
    };
    check(menuText("menuSave") == QStringLiteral("&Save on this computer\tCtrl+S") &&
              menuText("menuReload") == QStringLiteral("&Read again from the device\tCtrl+R") &&
              menuText("menuSaveAs") == QStringLiteral("Save a cop&y as…\tCtrl+Shift+S"),
          "File: Save on this computer, Read again from the device, Save a copy as…");
    auto* saveTool = visibleItem(QStringLiteral("hexSave"));
    check(saveTool && saveTool->property("text").toString() ==
                          QStringLiteral("Save settings.csv on this computer. The device's file is unchanged."),
          "the Save pictogram says where it saves");
    // Saved in the project with a byte the device's is not.
    settings->setEditing(true);
    settings->overwrite(0, QByteArray(1, deviceSettings.startsWith('#') ? '%' : '#'));
    check(stateOf(settingsViewer).startsWith(QStringLiteral("Same as the device's")),
          "an edit not saved leaves the line: it is about the saved copy");
    check(settings->save().isEmpty(), "saved");
    settings->setEditing(false);
    check(stateOf(settingsViewer) == QStringLiteral("Changed on this computer · 1 byte differs from the device's"),
          "the state line: saved in the project, 1 byte differs from the device's");
    // The Device tree marks the file; the Project tree the copy.
    showFiles();
    auto& projectFiles = app.projectFiles();
    const auto deviceFolderName = QFileInfo(deviceFolder).fileName();
    const auto settingsIndex = files.indexOfPath(QStringLiteral("/config/settings.csv"));
    check(files.copyFolder() == deviceFolder &&
              files.data(settingsIndex, telemetry::ux::DeviceFilesModel::CopyDiffersRole).toLongLong() == 1,
          "the Device tree knows the project's copy differs in 1 byte");
    QQuickItem* deviceRow = nullptr;
    check(await([&] {
              deviceRow = rowNamed("deviceFileRow", QStringLiteral("settings.csv"));
              auto* mark = below(deviceRow, QStringLiteral("deviceFileCopyDiffers"));
              return mark && mark->isVisible();
          }),
          "and marks its row with a sign after the name");
    check(deviceRow && deviceRow->property("copyTip").toString() ==
                           QStringLiteral("Your copy on this computer has 1 changed byte. Opening the file leaves it as it is.") &&
              expression(deviceRow, QStringLiteral("Accessible.name")).toString().endsWith(
                  QStringLiteral(", your copy on this computer is changed")),
          "its words on hover and in the row's spoken name");
    const auto relativeCopy = QStringLiteral("devices/%1/config/settings.csv").arg(deviceFolderName);
    const auto copyIndex = projectIndex(projectFiles, relativeCopy);
    check(copyIndex.isValid() &&
              projectFiles.data(copyIndex, telemetry_client::ProjectFilesModel::DeviceDiffersRole).toLongLong() == 1,
          "the Project tree knows its copy differs from the device's");
    auto* projectTree = visibleItem(QStringLiteral("projectFilesTree"));
    if (projectTree)
        QMetaObject::invokeMethod(projectTree, "expandToIndex", Q_ARG(QModelIndex, copyIndex));
    QQuickItem* projectRow = nullptr;
    check(await([&] {
              projectRow = rowNamed("projectFileRow", QStringLiteral("settings.csv"));
              auto* mark = below(projectRow, QStringLiteral("projectFileDeviceDiffers"));
              return mark && mark->isVisible();
          }),
          "and marks the copy's row");
    check(projectRow && expression(projectRow, QStringLiteral("Accessible.name")).toString() ==
                            QStringLiteral("settings.csv, differs from the device's") &&
              projectRow->property("differsTip").toString().startsWith(
                  QStringLiteral("This copy differs from the device's file as read at ")),
          "its spoken name and its words on hover say so");
    // The device's bytes as read are the program's record: not in the Project tree.
    const auto folderIndex = projectIndex(projectFiles, QStringLiteral("devices/%1").arg(deviceFolderName));
    const auto names = projectNames(projectFiles, folderIndex);
    std::printf("device folder: %s\n", qPrintable(names.join(QStringLiteral(", "))));
    check(QFileInfo::exists(QDir(deviceFolder).filePath(QStringLiteral(".device-bytes"))) &&
              names.contains(QStringLiteral("config")) && !names.contains(QStringLiteral(".device-bytes")),
          ".device-bytes is not shown in the Project tree");
    shot("-marks.png");
    // The same document from either tree: the open tab, then after closing
    // it, the copy opened from the Project tree as the device's file.
    const int tabsNow = open.count();
    check(call(root, "openLocalFile", settingsCopy).toInt() == open.rowOf(settingsCopy) && open.count() == tabsNow,
          "opened from the Project tree, the copy open from the device is the same tab");
    call(root, "closeViewerTab", open.rowOf(settingsCopy));
    check(await([&] { return open.rowOf(settingsCopy) < 0; }), "its tab closed");
    call(root, "openLocalFile", settingsCopy);
    auto* fromProject = static_cast<telemetry::ux::FileContent*>(nullptr);
    check(await([&] {
              fromProject = open.contentFor(settingsCopy);
              return fromProject && fromProject->loaded();
          }) && fromProject->devicePath() == QStringLiteral("/config/settings.csv") && fromProject->hasReference() &&
              fromProject->savedDiffers() == 1,
          "opened from the Project tree it is the device's settings.csv, its device's bytes known");
    auto* projectViewer = viewerOf(settingsCopy);
    check(projectViewer && projectViewer->property("reloadable").toBool() &&
              stateOf(projectViewer) == QStringLiteral("Changed on this computer · 1 byte differs from the device's"),
          "the same state line, and it can be read again from the device");
    const int tabsBefore2 = open.count();
    openDevice("/config/settings.csv");
    check(await([&] { return versionOf() && versionOf()->loaded(); }) && open.count() == tabsBefore2 + 1 && !replaceDialog->property("visible").toBool(),
          "opened from the device now, that comes beside the saved copy");
    call(root, "closeViewerTab", open.rowOf(versionOf()->localFile()));
    // The connection's own files: read-only, in a few words.
    openDevice("/telemetry/descriptor.bin");
    check(await([&] {
              auto* copy = open.contentFor(descriptorCopy);
              return copy && copy->loaded() && copy->decoded();
          }),
          "the descriptor open from the device");
    auto* descriptorViewer = viewerOf(descriptorCopy);
    check(stateOf(descriptorViewer) == QStringLiteral("Read-only · made by the device's firmware"),
          "the descriptor's state line: read-only, made by the device's firmware");

    // FL-1f: the device's firmware changed while it was away. The project's
    // copy of its descriptor, read from the earlier firmware, is kept as a
    // device version on connect, and the Log says so; its viewer says it is
    // not the connected device's, and reading the device's file replaces it.
    QByteArray deviceDescriptor;
    {
        QFile file(descriptorCopy);
        if (file.open(QIODevice::ReadOnly))
            deviceDescriptor = file.readAll();
    }
    const auto earlier = otherFirmware(deviceDescriptor);
    const auto connectedPrint = telemetry::ux::FileContent::descriptorFingerprint(deviceDescriptor);
    const auto earlierPrint = telemetry::ux::FileContent::descriptorFingerprint(earlier);
    check(!connectedPrint.isEmpty() && !earlierPrint.isEmpty() && connectedPrint != earlierPrint,
          "an earlier firmware's descriptor, of another fingerprint");
    call(root, "closeAllViewerTabs");
    check(await([&] { return open.count() == 0; }), "every tab closed");
    // Disconnect as the File menu does; the session itself if that is not found.
    if (auto* disconnect = root->findChild<QObject*>(QStringLiteral("commandDisconnect")))
        QMetaObject::invokeMethod(disconnect, "trigger");
    else
        app.connection().disconnect();
    check(await([&] { return !app.connection().ready() && !files.available(); }), "the device disconnects");
    {
        QFile file(descriptorCopy);
        check(file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(earlier) == earlier.size(),
              "the project's copy is the earlier firmware's descriptor");
    }
    const auto earlierRead = QDateTime::currentDateTime().addSecs(-3600);
    check(telemetry::ux::DeviceBytes::keepBytes(deviceFolder, descriptorCopy,
                                                QStringLiteral("/telemetry/descriptor.bin"), earlier, earlierRead)
              .isEmpty(),
          "as read from it an hour ago");
    call(root, "showPanelByName", QStringLiteral("watch"));
    settle(300);
    click(visibleItem(QStringLiteral("startMethod_emulated")));
    check(await([&] {
              return app.connection().ready() && files.available() && !files.loading() && files.fileCount() > 0;
          }),
          "the device connects again");
    const auto start = [](const QString& print) { return print.mid(2, 4).toLower(); };
    const auto logged =
        QStringLiteral("The project's descriptor is not the connected device's (%1… against %2…): the firmware changed. "
                       "It is kept as a device version in ")
            .arg(start(earlierPrint), start(connectedPrint));
    check(await([&] { return app.eventLog().text().contains(logged); }, 10000), "the Log says the firmware changed");
    QString version;
    for (QDirIterator found(QDir(deviceFolder).filePath(QStringLiteral("device versions")),
                            {QStringLiteral("descriptor.bin")}, QDir::Files, QDirIterator::Subdirectories);
         found.hasNext();) {
        const auto path = found.next();
        QFile file(path);
        if (file.open(QIODevice::ReadOnly) && file.readAll() == earlier)
            version = path;
    }
    std::printf("kept: %s\n", qPrintable(version));
    check(!version.isEmpty() &&
              telemetry::ux::DeviceBytes::devicePathOf(version) == QStringLiteral("/telemetry/descriptor.bin") &&
              telemetry::ux::DeviceBytes::compare(version).known,
          "the earlier descriptor is kept as a device version, with its device's bytes as read");
    {
        QFile file(descriptorCopy);
        check(file.open(QIODevice::ReadOnly) && file.readAll() == earlier, "the project's copy is left as it is");
    }
    // Opened from the Project tree: not the connected device's, and changed on it.
    call(root, "openLocalFile", descriptorCopy);
    telemetry::ux::FileContent* old = nullptr;
    check(await([&] {
              old = open.contentFor(descriptorCopy);
              return old && old->loaded();
          }) && old->devicePath() == QStringLiteral("/telemetry/descriptor.bin"),
          "the old copy opens as the device's descriptor");
    std::printf("old copy: decoded=%d error=%s\n", old && old->decoded(), old ? qPrintable(old->codecProblem()) : "");
    auto* oldViewer = viewerOf(descriptorCopy);
    auto* banner = visibleItem(QStringLiteral("fileViewerOtherDescriptor"));
    const auto bannerText = QStringLiteral("This descriptor is not the connected device's (%1… against %2…)")
                                .arg(start(earlierPrint), start(connectedPrint));
    check(await([&] {
              banner = visibleItem(QStringLiteral("fileViewerOtherDescriptor"));
              return banner && banner->property("text").toString() == bannerText;
          }),
          "the banner: this descriptor is not the connected device's");
    check(stateOf(oldViewer) == QStringLiteral("! The device's file changed after %1").arg(timeOf(earlierRead)),
          "the state line: the device's file changed after it was read");
    shot("-firmware-changed.png");
    // Read again from the device through the banner: the copy is the
    // device's bytes as read then, so nothing is asked; the device's own
    // descriptor replaces it.
    click(visibleItem(QStringLiteral("fileViewerOtherDescriptorReadAgain")));
    check(await([&] {
              return old && old->loaded() && old->decoded() && old->fingerprint() == connectedPrint &&
                     !visibleItem(QStringLiteral("fileViewerOtherDescriptor"));
          }) && !replaceDialog->property("visible").toBool(),
          "read again from the device, without a question: the banner goes");
    check(stateOf(oldViewer) == QStringLiteral("Read-only · made by the device's firmware"),
          "and the state line is the descriptor's again");
    // The version, opened from the Project tree, says whose it is not.
    call(root, "openLocalFile", version);
    check(await([&] {
              auto* kept = open.contentFor(version);
              return kept && kept->loaded() && kept->decoded() &&
                     kept->devicePath() == QStringLiteral("/telemetry/descriptor.bin") &&
                     !kept->readOnlyReason().isEmpty();
          }),
          "the version opens read-only as the device's descriptor");
    viewerOf(version);
    check(await([&] {
              auto* text = visibleItem(QStringLiteral("fileViewerOtherDescriptor"));
              return text && text->property("text").toString() == bannerText;
          }),
          "and says it is not the connected device's");
    return finish();
}
