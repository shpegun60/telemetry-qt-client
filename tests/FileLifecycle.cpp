// The lifecycle of a device's files, as the owner asked on 15 November 2026:
// the Files explorer's buttons always shown, each saying why when it cannot
// act. Drives the real window and the emulated device in this process. MIT.
#include "FileLifecycle.hpp"
#include "App.hpp"
#include <Telemetry/UX/DeviceBytes.hpp>
#include <Telemetry/UX/DeviceFileTransfers.hpp>
#include <Telemetry/UX/DeviceFilesModel.hpp>
#include <Telemetry/UX/FileContent.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QItemSelectionModel>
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
    check(tipShown && tip == QStringLiteral("Show the project folder (no project open)"),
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

    const auto project = folder + QStringLiteral("/Lifecycle bench");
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
                        QStringLiteral("Show the project folder") &&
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
              descriptor->codecError() == descriptorSentence,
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
    click(restore);
    // The question of the viewer in front: the descriptor's.
    auto* frontViewer = visibleItem(QStringLiteral("fileViewer"));
    auto* restoreDialog =
        frontViewer ? frontViewer->findChild<QObject*>(QStringLiteral("restoreDeviceDialog")) : nullptr;
    check(await([&] { return restoreDialog && restoreDialog->property("visible").toBool(); }),
          "Restore asks first");
    if (restoreDialog)
        QMetaObject::invokeMethod(restoreDialog, "accept");
    check(await([&] { return descriptor && descriptor->modified(); }) && descriptor->save().isEmpty() &&
              await([&] { return descriptor->codecName() == QStringLiteral("Descriptor") && descriptor->decoded(); }),
          "restored and saved, the copy reads again");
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

    // FL-1d: reading the device's file over a copy saved differently asks
    // first; Cancel keeps it, Open the device's version reads beside it,
    // Replace reads over it; a copy the same as the device's is read quietly.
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
    const int rowsBefore = transfers.rowCount();
    const int tabsAsked = open.count();
    openDevice("/config/settings.csv");
    check(asked(), "Open over a saved copy asks first");
    check(replaceDialog && replaceDialog->property("title").toString() ==
                               QStringLiteral("Replace the project's copy of settings.csv?"),
          "the question names the file");
    auto* body = visibleItem(QStringLiteral("replaceCopyText"));
    const auto bodyText = body ? body->property("text").toString() : QString();
    std::printf("question: %s\n", qPrintable(bodyText));
    check(bodyText.startsWith(QStringLiteral("The project's copy differs from the device's file in 1 byte. It was "
                                             "saved at ")) &&
              bodyText.endsWith(QStringLiteral(" and not written to the device. Reading the device's file replaces it.")),
          "it says how many bytes differ, when the copy was saved, and what reading does");
    auto* cancel = visibleItem(QStringLiteral("replaceCopyCancel"));
    check(cancel && cancel->hasActiveFocus(), "Cancel has the keyboard");
    auto* openDeviceButton = visibleItem(QStringLiteral("replaceCopyOpenDevice"));
    check(openDeviceButton && openDeviceButton->property("accented").toBool() &&
              visibleItem(QStringLiteral("replaceCopyReplace")),
          "Open the device's version is the primary button, Replace the project's copy beside it");
    shot("-replace-question.png");
    click(cancel);
    settle(300);
    check(await([&] { return !replaceDialog->property("visible").toBool(); }) && readCopy() != deviceSettings &&
              transfers.rowCount() == rowsBefore && open.count() == tabsAsked,
          "Cancel reads nothing, opens nothing and keeps the copy");
    const int tabsBefore = open.count();
    openDevice("/config/settings.csv");
    check(asked(), "asked again");
    click(visibleItem(QStringLiteral("replaceCopyOpenDevice")));
    check(await([&] {
              if (open.count() != tabsBefore + 1)
                  return false;
              for (int row = 0; row < open.count(); ++row) {
                  const auto local = open.data(open.index(row), telemetry::ux::OpenFiles::LocalFileRole).toString();
                  if (local.contains(QStringLiteral("/device versions/")) && local.endsWith(QStringLiteral("settings.csv")))
                      return open.contentFor(local) && open.contentFor(local)->loaded();
              }
              return false;
          }) && readCopy() != deviceSettings,
          "Open the device's version reads it into a tab of its own, the copy kept");
    openDevice("/config/settings.csv");
    check(asked(), "asked once more");
    click(visibleItem(QStringLiteral("replaceCopyReplace")));
    check(await([&] { return readCopy() == deviceSettings && settings && settings->loaded() && !settings->modified(); }),
          "Replace the project's copy reads the device's file over it");
    const int rowsQuiet = transfers.rowCount();
    openDevice("/config/settings.csv");
    settle(300);
    check(!replaceDialog->property("visible").toBool() &&
              await([&] { return settings && settings->loaded(); }),
          "a copy the same as the device's bytes is read again without a question");
    std::printf("transfers before=%d after=%d\n", rowsQuiet, transfers.rowCount());
    // A copy whose device's bytes are not known is asked about too.
    telemetry::ux::DeviceBytes::forget(settingsCopy);
    openDevice("/config/settings.csv");
    check(asked(), "a copy whose device's bytes are not known asks too");
    body = visibleItem(QStringLiteral("replaceCopyText"));
    check(body && body->property("text").toString().startsWith(
                      QStringLiteral("The device's bytes are not known for the project's copy")),
          "and says they are not known");
    click(visibleItem(QStringLiteral("replaceCopyCancel")));
    check(await([&] { return !replaceDialog->property("visible").toBool(); }), "Cancel closes it");
    return finish();
}
