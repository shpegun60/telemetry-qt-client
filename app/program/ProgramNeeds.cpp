// Python by running it, Qt and the libraries by the files a build would look for. MIT.
#include "ProgramNeeds.hpp"
#include "ProgramMemory.hpp"
#include "ProgramScripts.hpp"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QProcess>
#include <QtCore/QProcessEnvironment>
#include <QtCore/QRegularExpression>
#include <QtCore/QStandardPaths>
#include <QtCore/QVersionNumber>
#include <algorithm>
#include <utility>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace telemetry_client {
namespace {
#ifdef Q_OS_WIN
constexpr QLatin1StringView programSuffix{".exe"};
#else
constexpr QLatin1StringView programSuffix{};
#endif
constexpr int pythonAnswersMs = 20000;
const auto leastPython = QVersionNumber(3, 10);
constexpr QLatin1StringView foldersKey{"folders"}, qtKey{"qt"}, uxKey{"ux"};

QString text(const char* word) { return QString::fromLatin1(word); }

QString native(const QString& path) { return QDir::toNativeSeparators(path); }

QString under(const QString& folder, const QString& path)
{
    return folder.isEmpty() ? QString() : QDir::cleanPath(folder + u'/' + path);
}

bool isFile(const QString& path) { return !path.isEmpty() && QFileInfo(path).isFile(); }

QString contentOf(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.read(1024 * 1024)) : QString();
}

QString captured(const QString& content, const QString& pattern)
{
    const auto match = QRegularExpression(pattern).match(content);
    return match.hasMatch() ? match.captured(1) : QString();
}

// --- CMake packages, where create_project.py looks for them.

// The folder of a package's CMake files in a prefix; empty when it is not there.
QString packageIn(const QString& prefix, const QString& package)
{
    if (prefix.isEmpty())
        return {};
    QStringList libs{text("lib"), text("lib64")};
    // Of Debian and Ubuntu: lib/x86_64-linux-gnu.
#ifndef Q_OS_WIN
    for (const auto& name : QDir(under(prefix, text("lib"))).entryList({text("*-linux-*")}, QDir::Dirs))
        libs.append(text("lib/") + name);
#endif
    for (const auto& lib : libs)
        if (const auto place = under(prefix, lib + text("/cmake/") + package); isFile(under(place, package + text("Config.cmake"))))
            return place;
    return {};
}

QString versionIn(const QString& place, const QString& package)
{
    static const auto pattern = text(R"re(set\(PACKAGE_VERSION "([\d.]+)"\))re");
    for (const auto* suffix : {"ConfigVersionImpl.cmake", "ConfigVersion.cmake"})
        if (const auto version = captured(contentOf(under(place, package + text(suffix))), pattern); !version.isEmpty())
            return version;
    return {};
}

bool enough(const QString& found, const QString& needed)
{
    return found.isEmpty() || QVersionNumber::fromString(found) >= QVersionNumber::fromString(needed);
}

// What the program that is made asks for: its own CMakeLists.txt says it, so nothing here can be another.
struct Needed { QString qt, sdk, ux; };
Needed needed()
{
    const auto lists = contentOf(under(ProgramScripts::folder(), text("examples/qt_device/CMakeLists.txt")));
    return {captured(lists, text(R"(find_package\(Qt6 ([\d.]+))")), captured(lists, text(R"(Telemetry_VERSION VERSION_LESS ([\d.]+))")),
            captured(lists, text(R"(find_package\(TelemetryUX ([\d.]+))"))};
}

// --- Qt

bool isKit(const QString& folder) { return !packageIn(folder, text("Qt6")).isEmpty(); }

// The kits a folder means: it is one, or C:\Qt\6.12.0, or C:\Qt. The newest version first.
QStringList kitsIn(const QString& folder)
{
    if (folder.isEmpty())
        return {};
    if (isKit(folder))
        return {QDir::cleanPath(folder)};
#ifdef Q_OS_WIN
    // MSVC has not been tried; the kit of a person who names it is taken all the same, above.
    const QStringList names{text("mingw*")};
#elif defined(Q_OS_MACOS)
    const QStringList names{text("macos")};
#else
    const QStringList names{text("gcc_*"), text("linux_*")};
#endif
    QStringList kits;
    const auto take = [&](const QString& version) {
        for (const auto& name : QDir(version).entryList(names, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
            if (const auto kit = under(version, name); isKit(kit))
                kits.append(kit);
    };
    take(folder);
    if (!kits.isEmpty())
        return kits;
    auto versions = QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    versions.removeIf([](const QString& name) { return QVersionNumber::fromString(name).majorVersion() != 6; });
    std::ranges::sort(versions, [](const QString& a, const QString& b) { return QVersionNumber::fromString(a) > QVersionNumber::fromString(b); });
    for (const auto& version : std::as_const(versions))
        take(under(folder, version));
    return kits;
}

// C:\Qt of C:\Qt\6.12.0\mingw_64, where the installer keeps its tools too; empty for another kit.
QString installerOf(const QString& kit)
{
    const auto version = QFileInfo(kit).absolutePath();
    return QVersionNumber::fromString(QFileInfo(version).fileName()).majorVersion() == 6 ? QFileInfo(version).absolutePath() : QString();
}

QString compilerWord(const QString& kit)
{
    const auto name = QFileInfo(kit).fileName();
    return name.startsWith(text("mingw")) ? text("MinGW") : name.startsWith(text("msvc")) ? text("MSVC")
         : name.startsWith(text("macos")) ? text("Clang") : name.startsWith(text("gcc")) || name.startsWith(text("linux")) ? text("GCC") : QString();
}

// The first of these folders with this program in it.
QString folderWith(const QStringList& folders, const QStringList& programs)
{
    for (const auto& folder : folders)
        for (const auto& program : programs)
            if (isFile(under(folder, program + programSuffix)))
                return QDir::cleanPath(folder);
    return {};
}

QString compilerFor(const QString& kit, [[maybe_unused]] const QString& tools, const QStringList& path)
{
    const auto word = compilerWord(kit);
    if (word == text("MSVC"))
        return {};
    QStringList folders;
#ifdef Q_OS_WIN
    // Qt says which GCC built it, and Tools has one for each: mingw1510_64 is 15.1.0, mingw810_64 is 8.1.0.
    const auto major = captured(contentOf(under(kit, text("mkspecs/qconfig.pri"))), text(R"(QT_GCC_MAJOR_VERSION\s*=\s*(\d+))"));
    for (const auto& name : tools.isEmpty() ? QStringList() : QDir(tools).entryList({text("mingw*")}, QDir::Dirs, QDir::Name | QDir::Reversed)) {
        const auto digits = captured(name, text(R"(^mingw(\d+)_)"));
        if (major.isEmpty() || digits.chopped(std::min<qsizetype>(2, digits.size())) == major)
            folders.append(under(tools, name + text("/bin")));
    }
#endif
    return folderWith(folders + path, {text("g++"), text("clang++"), text("c++")});
}

// --- The libraries

// The folder of the libraries that a folder means: with sdk and ux in it, or one of these two.
QString librariesIn(const QString& folder)
{
    if (folder.isEmpty())
        return {};
    for (const auto& each : {folder, under(folder, text("installed")), under(folder, text(".."))})
        if (isFile(under(each, text("installed.json"))) || !packageIn(under(each, text("ux")), text("TelemetryUX")).isEmpty())
            return QDir::cleanPath(each);
    return {};
}

// What is said of something that was looked for: the better of two answers stays.
int rank(const QVariantMap& row)
{
    static const QStringList order{text("missing"), text("old"), text("parts"), text("there")};
    return int(order.indexOf(row.value(text("state")).toString()));
}

QVariantMap rowOf(const char* key, const char* state, const QString& needed)
{
    return {{text("key"), text(key)}, {text("state"), text(state)}, {text("needed"), needed}};
}
} // namespace

// --- This computer

// { "format": 1, "libraries": "C:/Telemetry" }, written by telemetry-ux's packaging/archive/install.py.
QString ProgramPlaces::noteFile()
{
    return under(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation), text("Telemetry/libraries.json"));
}

ProgramPlaces ProgramPlaces::here()
{
    const auto environment = QProcessEnvironment::systemEnvironment();
    ProgramPlaces places;
    for (const auto& folder : environment.value(text("PATH")).split(QDir::listSeparator(), Qt::SkipEmptyParts))
        if (const auto clean = QDir::cleanPath(QDir::fromNativeSeparators(folder.trimmed().remove(u'"'))); QDir::isAbsolutePath(clean))
            places.path.append(clean);
    const auto prefixes = environment.value(text("CMAKE_PREFIX_PATH")).split(QDir::listSeparator(), Qt::SkipEmptyParts);
#ifdef Q_OS_WIN
    const auto drive = environment.value(text("SystemDrive"), text("C:")) + u'/';
    for (const auto* where : {"LocalAppData", "ProgramFiles"}) {
        const auto folder = environment.value(text(where));
        const auto pythons = folder.isEmpty() ? QString() : text(where) == text("LocalAppData") ? under(folder, text("Programs/Python")) : folder;
        if (!pythons.isEmpty())
            for (const auto& name : QDir(pythons).entryList({text("Python3*")}, QDir::Dirs, QDir::Name | QDir::Reversed))
                places.pythons.append(under(pythons, name));
    }
#else
    const auto drive = text("/opt/");
#endif
    if (const auto noted = QJsonDocument::fromJson(contentOf(noteFile()).toUtf8()).object().value(text("libraries")).toString(); QDir::isAbsolutePath(noted))
        places.libraries.append(QDir::cleanPath(noted));
    places.qtRoots = {drive + text("Qt"), QDir::home().filePath(text("Qt"))};
    // One given to CMake by hand is as good.
    for (const auto& prefix : prefixes) {
        places.qtRoots.append(QDir::fromNativeSeparators(prefix));
        places.libraries.append(QDir::fromNativeSeparators(prefix));
    }
    places.libraries << drive + text("Telemetry") << QDir::home().filePath(text("Telemetry"));
    return places;
}

ProgramComputer::Ran ProgramComputer::runHere(const QStringList& command, int timeoutMs)
{
    QProcess process;
    // Windows' own `py` and `python` can install a Python when they are only asked for one.
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(text("PYTHON_MANAGER_AUTOMATIC_INSTALL"), text("false"));
    environment.remove(text("PYLAUNCHER_ALLOW_INSTALL"));
    environment.remove(text("PYLAUNCHER_ALWAYS_INSTALL"));
    process.setProcessEnvironment(environment);
    process.setStandardInputFile(QProcess::nullDevice());
    process.start(command.first(), command.mid(1));
    if (!process.waitForStarted(timeoutMs))
        return {};
    if (!process.waitForFinished(timeoutMs)) {
        process.kill();
        process.waitForFinished(1000);
        return {};
    }
    return {process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1, process.readAllStandardOutput()};
}

bool ProgramComputer::startHere(const QStringList& command)
{
    return QProcess::startDetached(command.first(), command.mid(1));
}

void ProgramComputer::consoleHere([[maybe_unused]] const QStringList& command)
{
#ifdef Q_OS_WIN
    QProcess process;
    process.setProgram(text("cmd.exe"));
    process.setNativeArguments(text("/d /c \"%1\"").arg(ProgramScripts::commandLine(command)));
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* arguments) {
        arguments->flags |= CREATE_NEW_CONSOLE;
        arguments->flags &= ~DWORD(CREATE_NO_WINDOW);
        // The window's own: a person answers in it.
        arguments->startupInfo->dwFlags &= ~DWORD(STARTF_USESTDHANDLES);
    });
    process.start();
    if (process.waitForStarted(-1))
        process.waitForFinished(-1);
#endif
}

// --- The looks, each in a thread

ProgramNeeds::Python ProgramNeeds::findPython(const ProgramComputer& computer)
{
    const auto places = computer.places();
    // In the order of the SDK's CreateClientCode.bat: what is set up there is found here.
    QList<QStringList> commands;
    const auto find = [&](const QStringList& folders, const char* name, const QStringList& options) {
        const auto program = text(name) + programSuffix;
        // By the folder's list: the file Windows keeps for the Store is none to be looked at.
        for (const auto& folder : folders)
            if (!QDir(folder).entryList({program}, QDir::AllEntries | QDir::System | QDir::Hidden).isEmpty())
                commands.append(QStringList{under(folder, program)} + options);
    };
#ifdef Q_OS_WIN
    find(places.path, "py", {text("-3")});
#endif
    find(places.path, "python", {});
    find(places.path, "python3", {});
    find(places.pythons, "python", {});

    Python found{true, rowOf("python", "missing", leastPython.toString()), {}};
    QVersionNumber best;
    QStringList asked;
    for (const auto& command : std::as_const(commands)) {
        if (asked.contains(command.first()))
            continue;
        asked.append(command.first());
        const auto ran = computer.run(command + QStringList{text("-I"), text("-c"),
            text("import sys; sys.stdout.buffer.write(('.'.join(map(str, sys.version_info[:3])) + '\\n' + sys.executable).encode('utf8'))")},
            pythonAnswersMs);
        const auto said = QString::fromUtf8(ran.output).split(u'\n');
        const auto version = QVersionNumber::fromString(said.first().trimmed());
        if (ran.code != 0 || version.isNull() || said.size() < 2)
            continue;
        const bool good = version >= leastPython;
        if (!good && !best.isNull() && version <= best)
            continue;
        best = version;
        found.program = said.at(1).trimmed();
        found.row = rowOf("python", good ? "there" : "old", leastPython.toString());
        found.row.insert(text("version"), version.toString());
        found.row.insert(text("folder"), native(QFileInfo(found.program).absolutePath()));
        if (good)
            break;
    }
    return found;
}

ProgramNeeds::Kits ProgramNeeds::findKits(const ProgramPlaces& places, const QString& chosenQt, const QString& chosenLibraries)
{
    const auto least = needed();
    Kits kits;
    kits.looked = true;

    // The libraries: they say which Qt they were built with, and what of it they need.
    kits.ux = rowOf("ux", "missing", least.ux);
    bool canvas = true;
    for (const auto& candidate : QStringList{chosenLibraries} + places.libraries) {
        const auto folder = librariesIn(candidate);
        if (folder.isEmpty())
            continue;
        const auto sdk = under(folder, text("sdk")), ux = under(folder, text("ux"));
        const auto sdkPlace = packageIn(sdk, text("Telemetry")), uxPlace = packageIn(ux, text("TelemetryUX"));
        const auto note = QJsonDocument::fromJson(contentOf(under(folder, text("installed.json"))).toUtf8()).object();
        const auto version = [&](const QString& place, const QString& package, const char* key) {
            const auto said = versionIn(place, package);
            return said.isEmpty() ? note.value(text(key)).toString() : said;
        };
        const auto sdkVersion = version(sdkPlace, text("Telemetry"), "sdk"), uxVersion = version(uxPlace, text("TelemetryUX"), "ux");
        QStringList lacks;
        if (sdkPlace.isEmpty())
            lacks.append(text("sdk"));
        if (uxPlace.isEmpty())
            lacks.append(text("ux"));
        // telemetry_program(), without which no version of the UX is new enough.
        const bool old = !enough(uxVersion, least.ux) || !enough(sdkVersion, least.sdk) ||
                         (!uxPlace.isEmpty() && !isFile(under(uxPlace, text("TelemetryProgram.cmake"))));
        auto row = rowOf("ux", old ? "old" : lacks.isEmpty() ? "there" : "parts", least.ux);
        if (rank(row) <= rank(kits.ux))
            continue;
        row.insert(text("version"), uxVersion);
        row.insert(text("folder"), native(folder));
        if (!old && !lacks.isEmpty())
            row.insert(text("lacks"), lacks);
        kits.ux = row;
        kits.uxAsChosen = candidate == chosenLibraries && !chosenLibraries.isEmpty();
        kits.librariesFolder = native(folder);
        kits.sdkFolder = native(sdk);
        kits.uxFolder = native(ux);
        kits.sdkVersion = sdkVersion;
        kits.uxVersion = uxVersion;
        kits.notedQt = QDir::fromNativeSeparators(note.value(text("qt")).toString());
        kits.serial = uxPlace.isEmpty() || isFile(under(uxPlace, text("TelemetryUXQmlSerialTargets.cmake")));
        canvas = uxPlace.isEmpty() || contentOf(under(uxPlace, text("TelemetryUXConfig.cmake"))).contains(text("CanvasPainter"));
        // The one the person named is not passed over for another that is no better.
        if (rank(row) == rank({{text("state"), text("there")}}))
            break;
    }

    // Qt: the kit named last, the one the libraries were built with, else the newest.
    kits.qt = rowOf("qt", "missing", least.qt);
    const auto chosenKits = kitsIn(chosenQt);
    auto candidates = chosenKits + kitsIn(kits.notedQt);
    for (const auto& root : places.qtRoots)
        candidates += kitsIn(root);
    for (const auto& folder : places.path)
        if (QFileInfo(folder).fileName() == text("bin") && isKit(under(folder, text(".."))))
            candidates.append(under(folder, text("..")));
    candidates.removeDuplicates();
    for (const auto& kit : std::as_const(candidates)) {
        const auto place = packageIn(kit, text("Qt6")), beside = QFileInfo(place).absolutePath();
        const auto version = versionIn(place, text("Qt6"));
        const auto installer = installerOf(kit), tools = installer.isEmpty() ? QString() : under(installer, text("Tools"));
        const auto inTools = [&](std::initializer_list<const char*> names) {
            QStringList folders;
            for (const auto* name : names)
                if (!tools.isEmpty())
                    folders.append(under(tools, text(name)));
            return folders + places.path;
        };
        const auto cmake = folderWith(inTools({"CMake_64/bin", "CMake/bin", "CMake/CMake.app/Contents/bin"}), {text("cmake")});
        const auto ninja = folderWith(inTools({"Ninja"}), {text("ninja")});
        const auto compiler = compilerFor(kit, tools, places.path);
        const bool old = !enough(version, least.qt);
        QStringList lacks;
        const auto module = [&](const char* name, bool wanted) {
            if (wanted && !isFile(under(beside, text(name) + u'/' + text(name) + text("Config.cmake"))))
                lacks.append(text(name));
        };
        module("Qt6CanvasPainter", canvas);
        module("Qt6SerialPort", kits.serial);
        if (cmake.isEmpty())
            lacks.append(text("cmake"));
        if (ninja.isEmpty())
            lacks.append(text("ninja"));
        if (compiler.isEmpty() && compilerWord(kit) != text("MSVC"))
            lacks.append(text("compiler"));
        auto row = rowOf("qt", old ? "old" : lacks.isEmpty() ? "there" : "parts", least.qt);
        if (rank(row) <= rank(kits.qt))
            continue;
        row.insert(text("version"), version);
        row.insert(text("folder"), native(installer.isEmpty() ? kit : installer));
        row.insert(text("kit"), compilerWord(kit));
        if (!old && !lacks.isEmpty())
            row.insert(text("lacks"), lacks);
        kits.qt = row;
        kits.qtAsChosen = chosenKits.contains(kit);
        kits.qtFolder = native(kit);
        kits.qtVersion = version;
        kits.cmakeFolder = native(cmake);
        kits.ninjaFolder = native(ninja);
        kits.compilerFolder = native(compiler);
        // A kit that was named, or that the libraries stand on, is not passed over for a newer one
        // because something of it is missing: that is what has to be said.
        if (!old && (kits.qtAsChosen || kit == kits.notedQt || lacks.isEmpty()))
            break;
    }

    QStringList creators;
    for (const auto& root : QStringList{kits.qt.value(text("folder")).toString()} + places.qtRoots)
        creators << under(QDir::fromNativeSeparators(root), text("Tools/QtCreator/bin"));
    if (const auto folder = folderWith(creators + places.path, {text("qtcreator")}); !folder.isEmpty())
        kits.creator = native(under(folder, text("qtcreator") + programSuffix));
    return kits;
}

// --- The window's side

ProgramNeeds::ProgramNeeds(ProgramMemory* memory, QObject* parent, ProgramComputer computer)
    : QObject(parent), memory_(memory), computer_(std::move(computer))
{
    slowTimer_.setSingleShot(true);
    slowTimer_.setInterval(slowMs);
    connect(&slowTimer_, &QTimer::timeout, this, [this] {
        slow_ = looking();
        if (slow_)
            Q_EMIT changed();
    });
}

QStringList ProgramNeeds::states()
{
    return {text("there"), text("missing"), text("old"), text("parts")};
}

QVariantList ProgramNeeds::rows() const
{
    const auto row = [](const QVariantMap& known, const char* key) {
        return known.isEmpty() ? QVariantMap{{text("key"), text(key)}, {text("state"), QString()}} : known;
    };
    return {row(python_.row, "python"), row(kits_.qt, "qt"), row(kits_.ux, "ux")};
}

int ProgramNeeds::missingCount() const
{
    const auto all = rows();
    return known() ? int(std::ranges::count_if(all, [](const QVariant& row) { return row.toMap().value(text("state")) != text("there"); })) : 0;
}

QString ProgramNeeds::createScript() const
{
    return native(under(ProgramScripts::folder(), text("tools/create_project.py")));
}

QString ProgramNeeds::codegenFolder() const
{
    return native(under(ProgramScripts::folder(), text("tools/telemetry_codegen")));
}

void ProgramNeeds::began()
{
    if (!slowTimer_.isActive() && !slow_)
        slowTimer_.start();
    Q_EMIT changed();
}

void ProgramNeeds::ended()
{
    if (!looking()) {
        slowTimer_.stop();
        slow_ = false;
    }
    Q_EMIT changed();
}

void ProgramNeeds::lookAgain()
{
    if (!remembered_) {
        remembered_ = true;
        const auto folders = memory_ ? memory_->read().value(foldersKey).toObject() : QJsonObject();
        chosenQt_ = folders.value(qtKey).toString();
        chosenLibraries_ = folders.value(uxKey).toString();
    }
    // The window asks each time it comes to the front, and a drive that is gone takes long to answer.
    againPython_ = !looksPython_.free();
    if (!againPython_)
        lookForPython();
    againKits_ = !looksKits_.free();
    if (!againKits_)
        lookForKits();
}

void ProgramNeeds::lookForPython()
{
    askApart(text("Looking for Python"), [computer = computer_] { return findPython(computer); })
        .then(this, [this, number = looksPython_.next()](const Python& found) {
            if (!looksPython_.take(number))
                return;
            python_ = found;
            if (std::exchange(againPython_, false))
                lookForPython();
            ended();
        });
    began();
}

void ProgramNeeds::lookForKits()
{
    askApart(text("Looking for Qt and the libraries"),
             [places = computer_.places, qt = chosenQt_, libraries = chosenLibraries_] { return findKits(places(), qt, libraries); })
        .then(this, [this, number = looksKits_.next(), qt = chosenQt_, libraries = chosenLibraries_](const Kits& found) {
            if (!looksKits_.take(number))
                return;
            kits_ = found;
            const auto say = [&](QVariantMap& row, const QString& chosen, bool asChosen, QLatin1StringView key) {
                if (chosen.isEmpty())
                    return;
                if (!asChosen)
                    row.insert(text("chosen"), native(chosen));
                else if (memory_ && memory_->read().value(foldersKey).toObject().value(key).toString() != chosen)
                    memory_->change([&](QJsonObject& all) {
                        auto folders = all.value(foldersKey).toObject();
                        folders.insert(key, chosen);
                        all.insert(foldersKey, folders);
                    });
            };
            say(kits_.qt, qt, found.qtAsChosen, qtKey);
            say(kits_.ux, libraries, found.uxAsChosen, uxKey);
            if (std::exchange(againKits_, false))
                lookForKits();
            ended();
        });
    began();
}

void ProgramNeeds::choose(const QString& key, const QUrl& folder)
{
    const auto path = QDir::cleanPath(folder.isLocalFile() ? folder.toLocalFile() : QDir::fromNativeSeparators(folder.toString()));
    if (folder.isEmpty() || (key != qtKey && key != uxKey))
        return;
    (key == qtKey ? chosenQt_ : chosenLibraries_) = path;
    // At once, though an earlier look may stand before a drive that does not answer: its answer no
    // longer counts once this one is here.
    lookForKits();
}

bool ProgramNeeds::setUpPython()
{
    const auto file = under(ProgramScripts::folder(), text("CreateClientCode.bat"));
    if (settingUp_ || !isFile(file))
        return false;
    settingUp_ = true;
    askApart(text("Setting up Python"), [console = computer_.console, file] {
        console({native(file), text("--python-only")});
        return true;
    }).then(this, [this](bool) {
        settingUp_ = false;
        lookAgain();
    });
    Q_EMIT changed();
    return true;
}

void ProgramNeeds::openInCreator(const QString& folder)
{
    askApart(text("Opening Qt Creator"), [start = computer_.start, creator = kits_.creator, folder] {
        const auto lists = under(QDir::fromNativeSeparators(folder), text("CMakeLists.txt"));
        return !creator.isEmpty() && isFile(lists) && start({creator, native(lists)});
    }).then(this, [this, folder](bool done) { Q_EMIT opened(text("creator"), folder, done); });
}

void ProgramNeeds::showFolder(const QString& folder)
{
    askApart(text("Showing a folder"), [start = computer_.start, folder] {
#ifdef Q_OS_WIN
        const auto files = text("explorer.exe");
#elif defined(Q_OS_MACOS)
        const auto files = text("open");
#else
        const auto files = text("xdg-open");
#endif
        // Asked for one that is not there, the file window shows another without a word.
        return QFileInfo(folder).isDir() && start({files, native(folder)});
    }).then(this, [this, folder](bool done) { Q_EMIT opened(text("folder"), folder, done); });
}

QStringList ProgramNeeds::libraryOptions() const
{
    if (kits_.ux.value(text("state")) != text("there") || kits_.qt.value(text("state")) != text("there"))
        return {};
    QStringList options{text("--libraries"), kits_.librariesFolder};
    if (native(QDir::cleanPath(kits_.notedQt)).compare(kits_.qtFolder, Qt::CaseInsensitive) != 0)
        options << text("--qt-prefix") << kits_.qtFolder;
    return options;
}
} // namespace telemetry_client
