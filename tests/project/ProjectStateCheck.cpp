// QtCore-only project file, ownership, refusal and state publication checks. MIT.
#include "project/ProjectState.hpp"
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QProcess>
#include <QtCore/QTemporaryDir>
#include <algorithm>
#include <cstdio>

namespace {
unsigned checks = 0, failures = 0;
void check(bool value, const char* message)
{
    ++checks;
    if (!value) {
        ++failures;
        std::fprintf(stderr, "Project check %u failed: %s\n", checks, message);
    }
}
QByteArray read(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
bool write(const QString& path, const QByteArray& bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}
QString native(const QString& path) { return QDir::toNativeSeparators(path); }
QString canonical(const QString& path) { return QFileInfo(path).canonicalFilePath(); }
QVariantMap withFile(const QString& path)
{
    return {{QStringLiteral("openFiles"), QVariantList{QVariantMap{
        {QStringLiteral("path"), path}, {QStringLiteral("devicePath"), QStringLiteral("config/settings.bin")},
        {QStringLiteral("viewMode"), QStringLiteral("hex")}}}}};
}
QByteArray projectFile(int version, const QByteArray& state = "{}")
{
    return "{\"format\":\"telemetry-project\",\"version\":" + QByteArray::number(version) + ",\"state\":" + state + "}";
}
bool directoryLink(const QString& target, const QString& link)
{
#ifdef Q_OS_WIN
    // Fixture-only NTFS junction, no privilege requirement. No path is removed
    // through a second shell; QDir::rmdir below removes only the junction itself.
    const auto paths = target + link;
    if (paths.contains(QChar(u'"')) || paths.contains(QChar(u'%')) ||
        paths.contains(QChar(u'\r')) || paths.contains(QChar(u'\n')))
        return false;
    QProcess process;
    process.setProgram(QStringLiteral("cmd.exe"));
    process.setNativeArguments(QStringLiteral("/d /c mklink /J \"") + QDir::toNativeSeparators(link) +
        QStringLiteral("\" \"") + QDir::toNativeSeparators(target) + QChar(u'"'));
    process.start();
    return process.waitForFinished(10000) && process.exitCode() == 0 && QFileInfo(link).isJunction();
#else
    return QFile::link(target, link) && QFileInfo(link).isSymbolicLink();
#endif
}
} // namespace

int main(int argc, char** argv)
{
    using telemetry_client::ProjectState;
    QCoreApplication app(argc, argv);
    QTemporaryDir fixture;
    if (!fixture.isValid())
        return 2;
    const auto home = canonical(fixture.path());
    const auto a = home + QStringLiteral("/A");
    const auto aFile = a + QStringLiteral("/A.tproj");
    const auto b = home + QStringLiteral("/B");
    const auto bFile = b + QStringLiteral("/B.tproj");
    const auto alreadyOpen = QStringLiteral("A is already open in another Telemetry Client window. Switch to that window to work with it.");

    // Nothing open: no paths, no saving, nothing made by a refused open.
    ProjectState first;
    int generations = 0;
    QObject::connect(&first, &ProjectState::generationChanged, &app, [&] { ++generations; });
    check(!first.active() && first.rootPath().isEmpty() && first.file().isEmpty() && first.name().isEmpty() &&
          first.documentsRoot().isEmpty() && first.deviceFilesRoot().isEmpty() && first.stateRoot().isEmpty() &&
          first.generation() == 0, "inactive creates no storage paths");
    check(!first.saveState({}) && !first.error().isEmpty(), "cannot save before choosing project");
    check(!first.open(aFile) && !QFileInfo::exists(a) && first.error() == QStringLiteral("Could not find %1.").arg(native(aFile)),
          "opening a missing project creates nothing and says so");
    check(!first.open(home) && first.error() == QStringLiteral("%1 holds no Telemetry project.").arg(native(home)) &&
          !QFileInfo::exists(home + QStringLiteral("/.telemetry")),
          "a folder without a project is not opened, and nothing is made in it");

    // Create: the file inside its folder, made with it.
    check(!first.create(a) && !QFileInfo::exists(a), "create takes a .tproj, never a bare folder");
    check(!first.create(home + QStringLiteral("/bad/a<b.tproj")) &&
          first.error() == QStringLiteral("Use a name without \\ / : * ? \" < > |.") &&
          !QFileInfo::exists(home + QStringLiteral("/bad")), "a name a file cannot carry is refused before anything is made");
    check(first.create(aFile) && first.active() && first.name() == QLatin1String("A") && first.error().isEmpty() &&
          first.generation() == 1 && generations == 1, "new project becomes active, in a new generation");
    check(first.rootPath() == canonical(a) && first.file() == canonical(aFile) && QFileInfo(first.documentsRoot()).isDir() &&
          QFileInfo(first.deviceFilesRoot()).isDir() && QFileInfo(first.stateRoot()).isDir() &&
          QFileInfo(a + QStringLiteral("/imports")).isDir() && !first.alone(),
          "the root is the file's folder, and every storage directory is under it");
    const auto initial = QJsonDocument::fromJson(read(aFile)).object();
    check(initial.value(QStringLiteral("format")) == QJsonValue(QStringLiteral("telemetry-project")) &&
          initial.value(QStringLiteral("version")).toInt() == 2 && initial.value(QStringLiteral("state")).isObject() &&
          !QFileInfo::exists(a + QStringLiteral("/.telemetry/project.json")),
          "the .tproj is published as version 2, and no project.json is made");
    check(QFileInfo::exists(first.filePath(QStringLiteral(".telemetry/project.lock"))), "session lock lives in .telemetry");
    check(first.relativePath(first.filePath(QStringLiteral("files/a.bin"))) == QLatin1String("files/a.bin") &&
          first.relativePath(home + QStringLiteral("/outside.bin")).isEmpty() &&
          first.relativePath(first.filePath(QStringLiteral(".telemetry/layout.json"))).isEmpty() &&
          first.relativePath(first.file()).isEmpty() && first.relativePath(QStringLiteral("files/a.bin")).isEmpty(),
          "saved document paths are project-relative and exclude the project file and .telemetry");
    const auto goodState = withFile(QStringLiteral("files/not-downloaded-yet.bin"));
    check(first.saveState(goodState) && first.state() == goodState && first.generation() == 1 && generations == 1,
          "valid relative document state saved; saving keeps the generation");
    const auto saved = read(aFile);
    for (const auto& path : {QStringLiteral("/outside.bin"), QStringLiteral("C:/outside.bin"),
             QStringLiteral("../outside.bin"), QStringLiteral("files/../../outside.bin"),
             QStringLiteral("files\\..\\outside.bin"), QStringLiteral("files//name.bin"),
             QStringLiteral("files/./name.bin"), QStringLiteral("files/name.bin:stream")}) {
        check(first.filePath(path).isEmpty(), "unsafe relative lookup refused");
        check(!first.saveState(withFile(path)) && first.state() == goodState && read(aFile) == saved,
              "unsafe document path leaves state and file intact");
    }
    check(!first.saveState({{QStringLiteral("openFiles"), QStringLiteral("not an array")}}) &&
          read(aFile) == saved, "wrong openFiles shape refused atomically");
    check(!first.saveState({{QStringLiteral("openFiles"), QVariantList{QVariantMap{}}}}) &&
          read(aFile) == saved, "missing document path refused atomically");
    check(!first.saveState(withFile(QStringLiteral(".telemetry/project.lock"))) &&
          !first.saveState(withFile(QStringLiteral("A.tproj"))) && read(aFile) == saved,
          "neither .telemetry nor the project file can be restored as an editable document");
    check(!first.saveState({{QStringLiteral("large"), QString(8 * 1024 * 1024 + 1, QChar(u'x'))}}) &&
          first.state() == goodState && read(aFile) == saved, "oversized save keeps previous bytes");
    // A full Watchlist, 8,192 values under paths of 200 characters, each with a format of its own:
    // saved without spaces, and opened again as it was. A file with the spaces an older Client
    // wrote opens the same.
    {
        QVariantList fields;
        QVariantMap formats;
        const QString group(190, QChar(u'g'));
        for (int i = 0; i < 8192; ++i) {
            const auto name = QStringLiteral("Value%1").arg(i, 6, 10, QChar(u'0'));
            fields << QVariantMap{{QStringLiteral("group"), group}, {QStringLiteral("name"), name}};
            formats.insert(group + QLatin1Char('/') + name, QStringLiteral("hex"));
        }
        const QVariantMap full{{QStringLiteral("watchlist"), QVariantMap{{QStringLiteral("fields"), fields},
            {QStringLiteral("view"), QVariantMap{{QStringLiteral("rowFormats"), formats}}}}}};
        const auto folder = home + QStringLiteral("/Full");
        const auto file = folder + QStringLiteral("/Full.tproj");
        ProjectState whole, again, older;
        check(whole.create(file), "a project for a full Watchlist");
        const bool taken = whole.saveState(full);
        check(taken && whole.state() == full, "a full Watchlist with every value's own format is saved");
        const auto bytes = read(file);
        std::printf("a full Watchlist: %s, a file of %lld bytes\n", taken ? "saved" : qPrintable(whole.error()),
                    static_cast<long long>(bytes.size()));
        check(bytes.size() > 1024 * 1024 && !bytes.contains('\n'), "its file is past 1 MiB, without a line break or indent");
        check(whole.close() && again.open(file) && again.state() == full && again.close(), "and opens as it was saved");
        const auto indented = home + QStringLiteral("/Indented/Indented.tproj");
        check(write(indented, QJsonDocument::fromJson(bytes).toJson(QJsonDocument::Indented)) &&
              older.open(indented) && older.state() == full && older.close(),
              "a file as an older Client wrote it, with line breaks and indents, opens the same");
    }

    // One writer: the lock, in the designer's words.
    ProjectState second;
    check(QDir().rmdir(first.filePath(QStringLiteral("imports"))), "remove an unused ordinary directory while owner holds lock");
    check(!second.open(aFile) && !second.active() && second.error() == alreadyOpen,
          "another writer cannot open a locked project, and is told where it is open");
    check(!second.open(a) && second.error() == alreadyOpen, "nor through its folder");
    check(!QFileInfo::exists(first.filePath(QStringLiteral("imports"))),
          "refused second writer does not recreate ordinary project directories");
    check(!second.create(a + QStringLiteral("/Other.tproj")) && !second.active() && read(aFile) == saved &&
          second.error() == QStringLiteral("%1 already holds a project.").arg(native(a)) &&
          !QFileInfo::exists(a + QStringLiteral("/Other.tproj")), "create cannot put a second project in a project's folder");
    check(!second.create(a + QStringLiteral("/files/inner/inner.tproj")) &&
          second.error() == QStringLiteral("This location is inside the project A. Choose one outside it.") &&
          !QFileInfo::exists(a + QStringLiteral("/files/inner")), "nor one inside a project's folder");
    check(first.open(aFile) && first.state() == goodState && first.generation() == 2 && generations == 2,
          "owner can reopen its own locked project, in a new generation");
    check(first.create(bFile) && first.name() == QLatin1String("B") && first.generation() == 3,
          "new project switches only on success");
    check(second.open(a) && second.file() == canonical(aFile) && second.state() == goodState,
          "switch releases previous project lock; a folder opens its one .tproj");
    // A staging copy that a killed import left is removed when the project opens, and nothing else is.
    const auto stale = a + QStringLiteral("/.telemetry/import-00000000.part");
    // Cut off while it was still written: QSaveFile's own temporary name.
    const auto cut = stale + QStringLiteral(".aBcDeF");
    const QStringList kept{a + QStringLiteral("/files/import-00000000.part"), a + QStringLiteral("/files/import-00000000.part.aBcDeF"),
                           a + QStringLiteral("/.telemetry/import-notes.txt"), a + QStringLiteral("/.telemetry/import-1.part.keep.txt")};
    const auto all = [](const QStringList& files) { return std::ranges::all_of(files, [](const QString& file) { return QFileInfo::exists(file); }); };
    check(write(stale, "half a copy") && write(cut, "half a copy") &&
          std::ranges::all_of(kept, [](const QString& file) { return write(file, "the user's own"); }), "a killed import's copies, and other files");
    check(!first.open(a) && first.name() == QLatin1String("B") && all({stale, cut}),
          "a window refused the project removes none: an import may be running in the one that has it");
    check(second.close() && second.open(a) && !QFileInfo::exists(stale) && !QFileInfo::exists(cut),
          "a staging copy left by a killed import is removed when the project opens");
    check(all(kept), "and nothing else is");

    // Several .tproj in one folder: the one named is opened, the folder alone is refused with a way on.
    const auto two = home + QStringLiteral("/two");
    const auto twoA = two + QStringLiteral("/a.tproj"), twoB = two + QStringLiteral("/b.tproj");
    const auto wayOn = QStringLiteral(" Open the one you want by its file: choose it in File > Open project, or double-click it.");
    check(write(twoA, projectFile(2, "{\"mine\":\"a\"}")) && write(twoB, projectFile(2, "{\"mine\":\"b\"}")),
          "a folder with two project files");
    check(!first.open(two) && first.rootPath() == canonical(b) &&
          first.error() == QStringLiteral("%1 holds two project files, a.tproj and b.tproj.").arg(native(two)) + wayOn &&
          !QFileInfo::exists(two + QStringLiteral("/.telemetry")),
          "the folder alone does not say which: it is refused, naming both and the way on");
    {
        const auto mine = [](const ProjectState& project) { return project.state().value(QStringLiteral("mine")).toString(); };
        ProjectState named, other;
        const bool opened = named.open(twoB);
        if (!opened) std::printf("b.tproj by its name: %s\n", qPrintable(named.error()));
        check(opened && named.file() == canonical(twoB) && named.name() == QLatin1String("b") && mine(named) == QLatin1String("b"),
              "the one named by its file is opened, with its own state");
#ifdef Q_OS_WIN
        check(named.open(two + QStringLiteral("/B.TPROJ")) && named.file() == canonical(twoB), "in any case, as Windows takes it");
#endif
        // The folder is one window's at a time; which of its projects is open there, the lock does not say.
        check(!other.open(twoA) && !other.active() &&
              other.error() == QStringLiteral("Another Telemetry Client window has a project in %1 open. Close it there, then open a here.")
                                   .arg(native(canonical(two))),
              "a second window is kept out of the other one, in words that are true");
        const auto untouched = read(twoB);
        check(named.open(twoA) && named.name() == QLatin1String("a") && mine(named) == QLatin1String("a") &&
              named.saveState({{QStringLiteral("mine"), QStringLiteral("a, saved")}}) && read(twoB) == untouched,
              "the window that has the folder goes over to the other, and saves that one alone");
        check(named.renameProblem(QStringLiteral("b")) == QStringLiteral("%1 already holds b.tproj.").arg(native(canonical(two))),
              "neither can take the other's name");
        check(named.close() && other.open(twoA) && mine(other) == QLatin1String("a, saved") && other.close(), "closed, the folder is free");
        check(write(two + QStringLiteral("/.telemetry/project.lock"), "4242\nTelemetry Client\nBENCH-PC-2\n") && !other.open(twoB) &&
              other.error() == QStringLiteral("A project in %1 is open on BENCH-PC-2. Close it there, then open b here.")
                                   .arg(native(canonical(two))) && QFile::remove(two + QStringLiteral("/.telemetry/project.lock")),
              "open on another computer, that one is named");
        // Gone since it was listed: said so, not another one opened in its place.
        check(QFile::rename(twoB, two + QStringLiteral("/aside.txt")) && !other.open(twoB) &&
              other.error() == QStringLiteral("Could not find %1.").arg(native(twoB)) &&
              QFile::rename(two + QStringLiteral("/aside.txt"), twoB), "a file that is gone is not replaced by the other one");
    }
    check(write(two + QStringLiteral("/c.tproj"), projectFile(2)) && !first.open(two) &&
          first.error() == QStringLiteral("%1 holds 3 project files, a.tproj, b.tproj and c.tproj.").arg(native(two)) + wayOn,
          "three are named too");

    // A malformed or unsupported file leaves the open project.
    const auto bad = home + QStringLiteral("/bad");
    const auto badFile = bad + QStringLiteral("/bad.tproj");
    check(write(badFile, QByteArray("{broken")), "write malformed fixture");
    check(!first.open(badFile) && first.rootPath() == canonical(b) && first.generation() == 3,
          "malformed target leaves previous active project");
    for (const auto& bytes : {QByteArray("[]"), QByteArray("{\"format\":\"other\",\"version\":2,\"state\":{}}"),
             projectFile(1), projectFile(3), QByteArray("{\"format\":\"telemetry-project\",\"version\":true,\"state\":{}}"),
             projectFile(2, "{\"openFiles\":[{\"path\":\"../evil\"}]}")}) {
        check(write(badFile, bytes) && !first.open(badFile) && first.rootPath() == canonical(b),
              "unsupported or escaping project file refused before publication");
    }
    check(write(badFile, QByteArray(8 * 1024 * 1024 + 1, 'x')) && !first.open(badFile) &&
          first.rootPath() == canonical(b) && first.error().contains(QStringLiteral("of at most 8 MiB is required")),
          "oversized input refused before publication, with the bound in words");
    check(QFile::remove(badFile) && write(bad + QStringLiteral("/other.json"), "{}") &&
          !first.open(bad + QStringLiteral("/other.json")), "a file that is not a project is refused");

    // Saving never makes a vanished file again.
    const auto aside = home + QStringLiteral("/B-aside.tproj");
    check(QFile::rename(canonical(bFile), aside), "the project file moved away");
    check(!first.saveState({{QStringLiteral("changed"), true}}) && first.state().isEmpty() && !QFileInfo::exists(bFile) &&
          first.error() == QStringLiteral("B.tproj is no longer in %1, so the project cannot be saved there. If you renamed or "
                                          "moved it, close the project and open the file from its new place.").arg(native(canonical(b))),
          "a save finds the file gone, writes nothing, and says what happened");
    check(!first.rename(QStringLiteral("C")) && !QFileInfo::exists(b + QStringLiteral("/C.tproj")),
          "nor can a vanished file be renamed");
    check(QFile::rename(aside, bFile) && first.saveState({}), "back in place, it saves");

    // Rename: the file, in place.
    const auto renamed = b + QStringLiteral("/Bench B.tproj");
    check(first.rename(QStringLiteral("  Bench B  ")) && first.name() == QStringLiteral("Bench B") &&
          first.file() == canonical(renamed) && !QFileInfo::exists(bFile) && first.rootPath() == canonical(b) &&
          first.generation() == 3, "rename trims the name and renames the file; the folder and generation stay");
    for (const auto& invalid : {QString(), QStringLiteral("   "), QString(121, QChar(u'x')), QStringLiteral("bad/name"),
             QStringLiteral("bad\nname"), QStringLiteral("bad\tname"), QStringLiteral("CON"), QStringLiteral("name."),
             QStringLiteral("bad") + QChar(0x2028) + QStringLiteral("name")}) {
        check(!first.rename(invalid) && first.name() == QStringLiteral("Bench B") && QFileInfo::exists(renamed),
              "an invalid name keeps the file and its name");
    }
    check(write(b + QStringLiteral("/Taken.tproj"), projectFile(2)) &&
          first.renameProblem(QStringLiteral("Taken")) == QStringLiteral("%1 already holds Taken.tproj.").arg(native(canonical(b))) &&
          !first.rename(QStringLiteral("Taken")) && QFile::remove(b + QStringLiteral("/Taken.tproj")),
          "a rename never replaces another file");
    check(first.rename(QStringLiteral("bench b")) && first.file().endsWith(QStringLiteral("/bench b.tproj")) &&
          ProjectState::projectFiles(b).size() == 1, "a rename that changes only the case");
    check(first.rename(QStringLiteral("Bench B")) && first.file() == canonical(renamed), "and back");
    const auto boundary = QString::fromUtf8("\xF0\x9F\x98\x80").repeated(60);
    check(boundary.size() == 120 && first.renameProblem(boundary).isEmpty() &&
          !first.renameProblem(boundary + QStringLiteral("x")).isEmpty(), "a name is at most 120 UTF-16 code units");

    // Where New may put a project, in the designer's words.
    const auto plan = [&](const QString& name, const QString& location, bool newFolder) {
        return first.plan(name, location, newFolder);
    };
    const auto problem = QStringLiteral("problem");
    check(plan(QString(), home, true).value(problem) == QStringLiteral("Enter a name."), "plan: a name first");
    check(plan(QStringLiteral("x|y"), home, true).value(problem) == QStringLiteral("Use a name without \\ / : * ? \" < > |."),
          "plan: a file's characters");
    check(plan(QStringLiteral("rig"), QStringLiteral("relative"), true).value(problem) == QStringLiteral("Choose a location."),
          "plan: an absolute location");
    const auto good = plan(QStringLiteral("rig"), native(home), true);
    check(good.value(QStringLiteral("file")) == native(home + QStringLiteral("/rig/rig.tproj")) && !good.contains(problem) &&
          !QFileInfo::exists(home + QStringLiteral("/rig")), "plan: a folder of its own; asking makes nothing");
    check(plan(QStringLiteral("rig"), native(home), false).value(QStringLiteral("file")) == native(home + QStringLiteral("/rig.tproj")),
          "plan: in the location itself");
    const auto held = plan(QStringLiteral("B"), home, true);
    check(held.value(problem) == QStringLiteral("%1 already holds a project.").arg(native(canonical(b))) &&
          held.value(QStringLiteral("openable")) == native(canonical(b)), "plan: a folder that holds a project, offered to open");
    const auto location = plan(QStringLiteral("rig"), canonical(b), false);
    check(location.value(problem) ==
              QStringLiteral("%1 already holds the project Bench B. Choose another location.").arg(native(canonical(b))) &&
          location.value(QStringLiteral("openable")) == native(canonical(b)), "plan: a location that holds a project names it");
    check(plan(QStringLiteral("rig"), canonical(b), true).value(problem) ==
              QStringLiteral("This location is inside the project Bench B. Choose one outside it.") &&
          plan(QStringLiteral("rig"), b + QStringLiteral("/files"), false).value(problem) ==
              QStringLiteral("This location is inside the project Bench B. Choose one outside it."),
          "plan: no project inside a project's folder");

    // A file without its folder.
    const auto lone = home + QStringLiteral("/lone");
    check(QDir().mkpath(lone) && QFile::copy(canonical(renamed), lone + QStringLiteral("/Bench B.tproj")),
          "a project file copied alone");
    ProjectState third;
    check(third.open(lone + QStringLiteral("/Bench B.tproj")) && third.alone() && third.name() == QStringLiteral("Bench B"),
          "it opens, and knows it came without its folder");
    check(third.open(lone) && !third.alone(), "once opened, its folders are there");

    // Links: refused at every boundary.
    const auto outside = home + QStringLiteral("/outside");
    check(QDir().mkpath(outside), "prepare outside directory");
    const auto link = canonical(b) + QStringLiteral("/escape");
    check(directoryLink(outside, link), "create real directory link escape fixture");
    check(first.filePath(QStringLiteral("escape/future.bin")).isEmpty() &&
          !first.saveState(withFile(QStringLiteral("escape/future.bin"))) &&
          first.relativePath(QDir(link).filePath(QStringLiteral("future.bin"))).isEmpty(),
          "existing junction or symlink cannot escape project for a nonexistent file");
    check(!third.create(QDir(link).filePath(QStringLiteral("new-project/new-project.tproj"))) &&
          !QFileInfo::exists(QDir(outside).filePath(QStringLiteral("new-project"))),
          "creation refuses a linked ancestor before creating any outside folder");
#ifdef Q_OS_WIN
    check(QDir().rmdir(link) && QFileInfo(outside).isDir(), "remove only fixture junction; target stays intact");
#else
    check(QFile::remove(link) && QFileInfo(outside).isDir(), "remove only fixture symlink; target stays intact");
#endif
    // A failed target did not release the lock in use.
    ProjectState fourth;
    check(!fourth.open(renamed) && fourth.error() ==
              QStringLiteral("Bench B is already open in another Telemetry Client window. Switch to that window to work with it."),
          "refused target keeps current writer lock");
    // A lock held on another computer: the designer's other words.
    {
        ProjectState released;
        check(released.create(home + QStringLiteral("/remote/remote.tproj")), "a project to be held elsewhere");
    }
    check(write(home + QStringLiteral("/remote/.telemetry/project.lock"), "4242\nTelemetry Client\nBENCH-PC-2\n") &&
          !fourth.open(home + QStringLiteral("/remote")) &&
          fourth.error() == QStringLiteral("remote is open on BENCH-PC-2. Close it there, then open it here."),
          "a project open on another computer names that computer");
    // Close: the lock released, no paths, another generation; nothing saved.
    const auto beforeClose = first.generation();
    const auto closedBytes = read(first.file());
    check(!first.fileMissing() && first.close() && !first.active() && first.file().isEmpty() && first.rootPath().isEmpty() &&
          first.state().isEmpty() && first.generation() == beforeClose + 1 && read(renamed) == closedBytes &&
          !QFileInfo::exists(b + QStringLiteral("/.telemetry/project.lock")),
          "close releases the lock and every path, in a new generation, writing nothing");
    check(first.close() && first.generation() == beforeClose + 1 && !first.fileMissing(), "closing nothing changes nothing");
    check(fourth.open(renamed) && fourth.name() == QStringLiteral("Bench B"), "another owner may open it now");
    check(QFile::rename(renamed, aside) && fourth.fileMissing() && QFile::rename(aside, renamed) && !fourth.fileMissing(),
          "fileMissing follows the file on disk");
    // A project past MAX_PATH: its lock, past 260 characters too, is taken and
    // given back, so the same process opens it again (PF-1a).
    auto deep = home + QStringLiteral("/deep");
    while (deep.size() < 260)
        deep += QStringLiteral("/a-folder-deep-in-the-measurements");
    const auto deepFile = deep + QStringLiteral("/far/far.tproj");
    const auto deepLock = deep + QStringLiteral("/far/.telemetry/project.lock");
    {
        ProjectState far;
        check(deepLock.size() > 260 && far.create(deepFile) && QFileInfo::exists(deepLock) &&
              far.saveState(withFile(QStringLiteral("files/deep.bin"))), "a project deeper than MAX_PATH is made and saved");
        check(far.close() && !QFileInfo::exists(deepLock), "closing it removes its lock");
        check(far.open(deepFile) && far.state() == withFile(QStringLiteral("files/deep.bin")),
              "the same owner opens it again");
    }
    check(!QFileInfo::exists(deepLock), "its owner gone, no lock is left behind");
    {
        ProjectState again;
        check(again.open(deep + QStringLiteral("/far")) && again.name() == QStringLiteral("far"),
              "another owner in the same process opens it by its folder");
        ProjectState third;
        check(!third.open(deepFile) && third.error() ==
                  QStringLiteral("far is already open in another Telemetry Client window. Switch to that window to work with it."),
              "and the lock past MAX_PATH still keeps a second writer out");
    }
    std::printf("ProjectState: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
