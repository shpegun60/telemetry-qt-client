// Looks at each program in a thread of its own, and changes one file of it at most. MIT.
#include "OwnPrograms.hpp"
#include "ProgramMemory.hpp"
#include "ProgramNeeds.hpp"

#include <Telemetry/DescriptionRows.hpp>
#include <integration/qt/DescriptionChanges.hpp>
#include <telemetry/runtime/OwnedSchema.hpp>

#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>
#include <QtCore/QStorageInfo>
#include <QtCore/QUuid>
#include <algorithm>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>

namespace telemetry_client {
using telemetry::integration::qt::descriptionChanges;
namespace {
constexpr QLatin1StringView programsKey{"programs"};
constexpr int slowMs = 1000, patienceMs = 10000;
#ifdef Q_OS_WIN
constexpr auto pathCase = Qt::CaseInsensitive;
#else
constexpr auto pathCase = Qt::CaseSensitive;
#endif

QString text(const char* word) { return QString::fromLatin1(word); }

QString under(const QString& folder, const QString& path) { return QDir::cleanPath(folder + u'/' + path); }

QString pathOf(const QUrl& folder)
{
    return folder.isEmpty() ? QString()
                            : QDir::cleanPath(folder.isLocalFile() ? folder.toLocalFile() : QDir::fromNativeSeparators(folder.toString()));
}

bool same(const QString& a, const QString& b) { return a.compare(b, pathCase) == 0; }

// The bytes of a file; nothing when it is not there or cannot be read.
std::optional<QByteArray> contentOf(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    auto bytes = file.readAll();
    return file.error() == QFileDevice::NoError ? std::optional(std::move(bytes)) : std::nullopt;
}

// Which bytes they are; empty for no file.
QString sumOf(const std::optional<QByteArray>& bytes)
{
    return bytes ? QString::fromLatin1(QCryptographicHash::hash(*bytes, QCryptographicHash::Sha256).toHex()) : QString();
}

// Every path of a description: its Fields, Commands and Services. Nothing for bytes that are none.
std::optional<std::set<std::string>> pathsOf(const QByteArray& bytes)
{
    using telemetry::descriptor::Category;
    const telemetry::runtime::OwnedSchema owned({reinterpret_cast<const std::byte*>(bytes.constData()), std::size_t(bytes.size())});
    if (!owned)
        return std::nullopt;
    const auto& schema = owned.schema();
    std::set<std::string> paths;
    for (const auto category : {Category::Field, Category::Command, Category::Service})
        for (const auto& endpoint : schema.endpoints(category)) {
            std::string path(schema.endpointPath(endpoint, {}), '\0');
            (void)schema.endpointPath(endpoint, path);
            paths.insert(std::move(path));
        }
    return paths;
}

// CMakeLists.txt without what stands behind a #.
QString commands(const QString& lists)
{
    static const QRegularExpression comment(text(R"re(("(?:\\.|[^"\\])*")|#[^\n]*)re"));
    auto plain = lists;
    return plain.replace(comment, text("\\1"));
}

QString captured(const QString& content, const char* pattern)
{
    const auto match = QRegularExpression(text(pattern), QRegularExpression::CaseInsensitiveOption).match(content);
    return match.hasMatch() ? match.captured(1) : QString();
}

// Why a file could not be written or taken away: {state, ...}.
QVariantMap failure(const QString& state, QVariantMap facts = {})
{
    facts.insert(text("state"), state);
    return facts;
}

QVariantMap whyNot(const QString& path, qsizetype need, QFileDevice::FileError error, const QString& reason)
{
    const QFileInfo info(path), folder(info.absolutePath());
    if (!folder.isDir())
        return failure(text("gone"), {{text("folder"), QDir::toNativeSeparators(folder.absoluteFilePath())}});
    const QStorageInfo disk(folder.absoluteFilePath());
    if (disk.isValid() && disk.bytesAvailable() >= 0 && disk.bytesAvailable() < need)
        return failure(text("disk-full"), {{text("disk"), QDir::toNativeSeparators(disk.rootPath())}});
    if (error == QFileDevice::PermissionsError || error == QFileDevice::OpenError || error == QFileDevice::RenameError || error == QFileDevice::RemoveError)
        return failure(text("not-permitted"), {{text("folder"), QDir::toNativeSeparators(folder.absoluteFilePath())}, {text("reason"), reason}});
    return failure(text("failed"), {{text("reason"), reason}});
}

// The file for the bytes of one Undo is called after what is in it: a change that is refused leaves the one before it
// alone, and that goes once the change is done.
QString undoFile(const QString& folder, const QString& id, const QString& sum)
{
    return under(folder, id + u'-' + sum.first(16) + text(".bin"));
}

void clearUndo(const QString& folder, const QString& id, const QString& but = {})
{
    if (folder.isEmpty())
        return;
    for (const auto& each : QDir(folder).entryInfoList({id + text("-*.bin")}, QDir::Files))
        if (but.isEmpty() || each.absoluteFilePath() != QFileInfo(but).absoluteFilePath())
            QFile::remove(each.absoluteFilePath());
}

// Puts the bytes in the file's place whole or not at all; empty when it did.
QVariantMap put(const QString& path, const QByteArray& bytes)
{
    // Asked before: Windows would take the new file and leave the old one where it is.
    if (const QFileInfo info(path); info.exists() && !info.isWritable())
        return failure(text("read-only"));
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit())
        return {};
    return whyNot(path, bytes.size(), file.error(), file.errorString());
}

QVariantMap takeAway(const QString& path)
{
    if (const QFileInfo info(path); info.exists() && !info.isWritable())
        return failure(text("read-only"));
    QFile file(path);
    return !file.exists() || file.remove() ? QVariantMap() : whyNot(path, 0, file.error(), file.errorString());
}
} // namespace

// Undo of the last change: what the file was, and what it became then. It counts only while the
// file still is what it became.
struct Undo {
    QString kind;      // update, any, only; empty: nothing to take back
    QString file;      // of the project: device/descriptor.bin
    QString was, now;  // sums; empty for no file
    QString firmware, device; // said of the old one
    bool madeFolder = false;  // the folder device was made for it
};

struct OwnPrograms::Program {
    // Kept in the file.
    QString id, folder, name;
    QString sum, firmware, device; // the description the client put there or knew, and what it is of
    Undo undo;
    QByteArray undoBytes; // only without a file to keep them in

    // What its thread saw last.
    QString state = text("checking"), description, target;
    QVariantList changes;
    int common = 0, total = 0;
    bool known = false, several = false, needsLine = false, needsPresets = false, undoBlocked = false;

    // What is under way.
    bool busy = false, slow = false, again = false;
    Turns turns{patienceMs};
    QElapsedTimer since;
    QString said, saidIn; // saidIn: the state it was said in
    QVariantMap failed;
};

struct OwnPrograms::Task {
    enum class Kind { Look, Update, Any, Only, Undo, Presets } kind = Kind::Look;
    // Copies: the thread knows neither the window nor the list.
    QString id, folder, undoFolder, sum, firmware, device; // undoFolder: empty without a file to keep them in
    telemetry_client::Undo undo;
    QByteArray undoBytes;
    std::optional<DescribedDevice> with;
    QString python;
    QStringList libraries;
    ProgramScripts::Ask ask;
};

struct OwnPrograms::Outcome {
    Task::Kind kind = Task::Kind::Look;
    Program seen;                 // what is looked at, and what is kept of it
    bool keeps = false;           // something of what is kept is otherwise
    QVariantMap failed;
    bool done = false;
};

namespace {
// The program's descriptions, as paths in it: device/descriptor.bin, or one in each folder of device.
QStringList descriptionsIn(const QString& folder)
{
    QStringList found;
    if (QFileInfo(under(folder, text("device/descriptor.bin"))).isFile())
        found.append(text("device/descriptor.bin"));
    for (const auto& each : QDir(under(folder, text("device"))).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
        if (const auto file = text("device/%1/descriptor.bin").arg(each); QFileInfo(under(folder, file)).isFile())
            found.append(file);
    return found;
}

// Its description against the device there is now. Reads, and writes nothing.
void lookAt(OwnPrograms::Program& program, const std::optional<DescribedDevice>& with)
{
    program.changes.clear();
    program.common = program.total = 0;
    program.description.clear();
    program.several = program.needsLine = program.needsPresets = program.undoBlocked = false;
    program.known = true;
    if (!QFileInfo(program.folder).isDir()) {
        program.state = text("gone");
        return;
    }
    const auto lists = contentOf(under(program.folder, text("CMakeLists.txt")));
    if (!lists) {
        program.state = text("not-a-program");
        return;
    }
    const auto cmake = commands(QString::fromUtf8(*lists));
    if (const auto name = captured(cmake, R"(\bproject\s*\(\s*"?([^\s")$]+))"); !name.isEmpty())
        program.name = name;
    program.target = captured(cmake, R"(\b(?:qt_|qt6_)?add_executable\s*\(\s*"?([^\s")$]+))");
    const auto undone = under(program.folder, program.undo.file);
    program.undoBlocked = !program.undo.kind.isEmpty() && sumOf(contentOf(undone)) != program.undo.now;
    if (!cmake.contains(text("telemetry"), Qt::CaseInsensitive)) {
        program.state = text("no-telemetry");
        return;
    }
    program.needsLine = captured(cmake, R"(\b(telemetry_(?:program|device_types))\s*\()").isEmpty();
    const auto presets = contentOf(under(program.folder, text("CMakePresets.json"))).value_or(QByteArray());
    // One that says itself where they are, or has the libraries inside, needs no such file.
    program.needsPresets = !QFileInfo::exists(under(program.folder, text("CMakeUserPresets.json"))) &&
                           !captured(cmake, R"(\bfind_package\s*\(\s*(Telemetry))").isEmpty() &&
                           !cmake.contains(text("CMAKE_PREFIX_PATH")) && !presets.contains("CMAKE_PREFIX_PATH");

    const auto files = descriptionsIn(program.folder);
    program.several = files.size() > 1;
    if (files.isEmpty()) {
        program.state = text("any");
        return;
    }
    // Of two devices the one that fits this device; of one that fits none, or without a device, the first.
    struct Against { QString file; QByteArray bytes; bool readable = false, other = false; QVariantList changes; int common = 0, total = 0; };
    std::optional<Against> best;
    const auto now = with ? pathsOf(with->descriptor) : std::nullopt;
    for (const auto& file : files) {
        Against each;
        each.file = file;
        each.bytes = contentOf(under(program.folder, file)).value_or(QByteArray());
        const auto paths = pathsOf(each.bytes);
        each.readable = paths.has_value();
        if (paths && now) {
            const auto changes = descriptionChanges(each.bytes, with->descriptor);
            each.other = changes.otherDevice;
            each.changes = telemetry::ux::descriptionRows(changes);
            each.total = int(paths->size());
            each.common = int(std::ranges::count_if(*paths, [&](const std::string& path) { return now->contains(path); }));
        }
        const auto better = [&](const Against& a, const Against& b) {
            if (a.readable != b.readable)
                return a.readable;
            return a.other != b.other ? !a.other : a.changes.size() < b.changes.size();
        };
        if (!best || better(each, *best))
            best = std::move(each);
    }
    program.description = best->file;
    const auto sum = sumOf(best->bytes);
    if (sum != program.sum) {
        // Somebody else put it there: whose it is, the client knows only of the device it sees.
        program.sum.clear();
        program.firmware.clear();
        program.device.clear();
        if (with && best->bytes == with->descriptor) {
            program.sum = sum;
            program.firmware = with->firmware;
            program.device = with->name;
        }
    }
    if (!best->readable) {
        program.state = text("unreadable");
    } else if (!now) {
        program.state = text("not-connected");
    } else if (best->other) {
        program.state = text("other");
        program.common = best->common;
        program.total = best->total;
    } else {
        program.changes = best->changes;
        program.state = best->changes.isEmpty() ? text("agrees") : text("changed");
    }
}
} // namespace

OwnPrograms::OwnPrograms(ProgramSource* source, ProgramNeeds* needs, ProgramMemory* memory, QObject* parent, ProgramScripts::Ask ask)
    : QAbstractListModel(parent), source_(source), needs_(needs), memory_(memory),
      ask_(ask ? std::move(ask) : ProgramScripts::Ask(&ProgramScripts::ask))
{
    slowTimer_.setSingleShot(true);
    connect(&slowTimer_, &QTimer::timeout, this, &OwnPrograms::watchSlow);
    connect(source_, &ProgramSource::changed, this, [this] {
        if (active_)
            check();
    });
}

QStringList OwnPrograms::states()
{
    return {text("checking"), text("agrees"), text("changed"), text("any"), text("other"), text("not-connected"),
            text("gone"), text("not-a-program"), text("no-telemetry"), text("unreadable")};
}

QStringList OwnPrograms::failures()
{
    return {text("read-only"), text("not-permitted"), text("disk-full"), text("gone"), text("changed-since"), text("other-device"), text("failed"),
            text("already-there"), text("not-a-program"), text("no-library"), text("library-older"), text("library-without-serial"),
            text("refused"), text("no-answer")};
}

QStringList OwnPrograms::answers()
{
    return {text("added"), text("moved"), text("there-already"), text("not-a-program"), text("gone")};
}

QHash<int, QByteArray> OwnPrograms::roleNames() const
{
    return {{NameRole, "name"}, {FolderRole, "folder"}, {StateRole, "state"}, {SlowRole, "slow"}, {FirmwareRole, "firmware"},
            {DeviceRole, "device"}, {ChangesRole, "changes"}, {ChangeCountRole, "changeCount"}, {CommonRole, "common"},
            {TotalRole, "total"}, {DescriptionRole, "description"}, {OnlyRole, "only"}, {CanChangeRole, "canChange"},
            {NeedsLineRole, "needsLine"}, {CmakeTargetRole, "cmakeTarget"}, {NeedsPresetsRole, "needsPresets"}, {BusyRole, "busy"},
            {SaidRole, "said"}, {FailedRole, "failed"}, {UndoRole, "undoes"}, {UndoBlockedRole, "undoBlocked"}};
}

QVariant OwnPrograms::data(const QModelIndex& index, int role) const
{
    if (index.row() < 0 || index.row() >= programs_.size())
        return {};
    const auto& program = *programs_.at(index.row());
    switch (role) {
    case NameRole: return program.name;
    case FolderRole: return QDir::toNativeSeparators(program.folder);
    case StateRole: return program.state;
    case SlowRole: return program.slow;
    case FirmwareRole: return program.firmware;
    case DeviceRole: return program.device;
    case ChangesRole: return program.changes;
    case ChangeCountRole: return int(program.changes.size());
    case CommonRole: return program.common;
    case TotalRole: return program.total;
    case DescriptionRole: return QDir::toNativeSeparators(program.description);
    case OnlyRole: return !program.description.isEmpty();
    case CanChangeRole:
        return program.known && !program.several && program.state != text("gone") && program.state != text("not-a-program") &&
               program.state != text("no-telemetry") && (!program.description.isEmpty() || source_->device().has_value());
    case NeedsLineRole: return program.needsLine;
    case CmakeTargetRole: return program.target;
    case NeedsPresetsRole: return program.needsPresets;
    case BusyRole: return program.busy;
    case SaidRole: return program.said;
    case FailedRole: return program.failed;
    case UndoRole: return program.undo.kind;
    case UndoBlockedRole: return program.undoBlocked;
    default: return {};
    }
}

QVariantMap OwnPrograms::get(int row) const
{
    QVariantMap map;
    const auto names = roleNames();
    for (auto role = names.begin(); role != names.end(); ++role)
        map.insert(QString::fromLatin1(role.value()), data(index(row, 0), role.key()));
    return map;
}

int OwnPrograms::rowOf(const QString& folder) const
{
    const auto path = QDir::cleanPath(QDir::fromNativeSeparators(folder));
    for (int row = 0; row < programs_.size(); ++row)
        if (same(programs_.at(row)->folder, path))
            return row;
    return -1;
}

int OwnPrograms::changedCount() const
{
    return int(std::ranges::count_if(programs_, [](const Ref& program) { return program->state == text("changed"); }));
}

void OwnPrograms::tell(const Ref& program)
{
    if (const int row = indexOf(program); row >= 0)
        Q_EMIT dataChanged(index(row, 0), index(row, 0));
    Q_EMIT changed();
}

// --- What is kept

namespace {
QJsonObject keptOf(const OwnPrograms::Program& program)
{
    QJsonObject kept{{text("id"), program.id}, {text("folder"), program.folder}, {text("name"), program.name},
                     {text("sum"), program.sum}, {text("firmware"), program.firmware}, {text("device"), program.device}};
    const auto& undo = program.undo;
    if (!undo.kind.isEmpty())
        kept.insert(text("undo"), QJsonObject{{text("kind"), undo.kind}, {text("file"), undo.file}, {text("was"), undo.was},
                                              {text("now"), undo.now}, {text("firmware"), undo.firmware}, {text("device"), undo.device},
                                              {text("madeFolder"), undo.madeFolder}});
    return kept;
}

void takeKept(OwnPrograms::Program& program, const QJsonObject& kept)
{
    const auto word = [](const QJsonObject& of, const char* key) { return of.value(text(key)).toString(); };
    program.folder = QDir::cleanPath(word(kept, "folder"));
    program.name = word(kept, "name");
    program.sum = word(kept, "sum");
    program.firmware = word(kept, "firmware");
    program.device = word(kept, "device");
    const auto undo = kept.value(text("undo")).toObject();
    program.undo = {word(undo, "kind"), word(undo, "file"), word(undo, "was"), word(undo, "now"),
                    word(undo, "firmware"), word(undo, "device"), undo.value(text("madeFolder")).toBool()};
}
} // namespace

// The list as the file has it now: another window may have added a program or taken one off.
void OwnPrograms::load()
{
    if (!memory_)
        return;
    const auto kept = memory_->read().value(programsKey).toArray();
    QList<Ref> list;
    for (const auto& each : kept) {
        const auto of = each.toObject();
        const auto id = of.value(text("id")).toString();
        if (id.isEmpty() || of.value(text("folder")).toString().isEmpty())
            continue;
        const auto there = std::ranges::find_if(programs_, [&](const Ref& program) { return program->id == id; });
        auto program = there != programs_.end() ? *there : std::make_shared<Program>();
        program->id = id;
        // While something is done to it here, what is done here counts.
        if (!program->busy)
            takeKept(*program, of);
        list.append(std::move(program));
    }
    if (list == programs_)
        return;
    beginResetModel();
    programs_ = std::move(list);
    endResetModel();
    Q_EMIT changed();
}

void OwnPrograms::store(const Ref& program)
{
    if (!memory_)
        return;
    memory_->change([&](QJsonObject& all) {
        auto list = all.value(programsKey).toArray();
        for (auto each : list)
            if (each.toObject().value(text("id")).toString() == program->id) {
                each = keptOf(*program);
                all.insert(programsKey, list);
                return;
            }
        // Taken off in another window meanwhile: it stays off.
    });
}

void OwnPrograms::setActive(bool active)
{
    if (active == active_)
        return;
    active_ = active;
    Q_EMIT changed();
    if (active)
        check();
}

void OwnPrograms::check()
{
    load();
    for (const auto& program : std::as_const(programs_))
        look(program);
}

// --- One program and its thread

void OwnPrograms::look(const Ref& program)
{
    // Its drive did not answer the last question yet, or something is done to it: once more after that.
    if (program->busy || !program->turns.free()) {
        program->again = true;
        return;
    }
    run(program, {});
}

void OwnPrograms::run(const Ref& program, Task task)
{
    task.folder = program->folder;
    task.sum = program->sum;
    task.firmware = program->firmware;
    task.device = program->device;
    task.undo = program->undo;
    task.undoBytes = program->undoBytes;
    task.with = source_->device();
    task.id = program->id;
    if (memory_)
        task.undoFolder = memory_->folder();
    program->again = false;
    if (task.kind != Task::Kind::Look) {
        program->busy = true;
        program->said.clear();
        program->failed.clear();
    }
    program->since.start();
    if (!slowTimer_.isActive())
        slowTimer_.start(slowMs);
    const auto kind = task.kind;
    askApart(QStringLiteral("One of your programs"), [task = std::move(task)] { return work(task); })
        .then(this, [this, program, kind, folder = program->folder, number = program->turns.next()](const Outcome& outcome) {
            // A look that was overtaken: by a newer one, or by a change that looks itself.
            if (!program->turns.take(number) || (kind == Task::Kind::Look && program->busy))
                return;
            // Of the place where it was before it was found elsewhere. What was asked for meanwhile is of
            // the new one.
            if (folder != program->folder) {
                if (program->again && indexOf(program) >= 0)
                    look(program);
                return;
            }
            take(program, outcome);
        });
    tell(program);
}

OwnPrograms::Outcome OwnPrograms::work(const Task& task)
{
    Outcome outcome;
    outcome.kind = task.kind;
    auto& seen = outcome.seen;
    seen.folder = task.folder;
    seen.sum = task.sum;
    seen.firmware = task.firmware;
    seen.device = task.device;
    seen.undo = task.undo;
    seen.undoBytes = task.undoBytes;
    lookAt(seen, task.with);
    if (task.kind == Task::Kind::Look) {
        outcome.keeps = seen.sum != task.sum;
        return outcome;
    }
    using Kind = Task::Kind;
    bool needless = false; // there was nothing to do, so nothing is said
    switch (task.kind) {
    case Kind::Look:
        break;
    case Kind::Presets: {
        const auto answer = task.ask(task.python, QStringList{text("--here=") + QDir::toNativeSeparators(task.folder)} + task.libraries);
        if (answer.state != text("created")) {
            outcome.failed = failure(answer.state, answer.facts);
            outcome.failed.insert(text("detail"), answer.detail);
        }
        break;
    }
    case Kind::Update:
    case Kind::Only:
    case Kind::Any: {
        const bool any = task.kind == Kind::Any;
        if (seen.state == text("gone") || seen.state == text("not-a-program")) {
            outcome.failed = failure(text("gone"), {{text("folder"), QDir::toNativeSeparators(task.folder)}});
            break;
        }
        // What the row said when it was pressed may be of another device, or of a file that somebody changed since.
        if (task.kind == Kind::Update && seen.state != text("changed") && seen.state != text("unreadable")) {
            needless = seen.state == text("agrees");
            if (seen.state == text("other"))
                outcome.failed = failure(text("other-device"), {{text("device"), task.with->name}});
            else if (!needless)
                outcome.failed = failure(text("changed-since"));
            break;
        }
        // It has a description by now, or none, or one for each of two devices.
        if (task.kind == Kind::Only ? !seen.description.isEmpty() : any && (seen.description.isEmpty() || seen.several)) {
            outcome.failed = failure(text("changed-since"));
            break;
        }
        const auto file = seen.description.isEmpty() ? text("device/descriptor.bin") : seen.description;
        const auto path = under(task.folder, file);
        const auto old = contentOf(path);
        telemetry_client::Undo undo{any ? text("any") : task.kind == Kind::Only ? text("only") : text("update"), file, sumOf(old), {},
                                    seen.firmware, seen.device, false};
        if (!old && QFileInfo::exists(path)) {
            outcome.failed = failure(text("not-permitted"), {{text("folder"), QDir::toNativeSeparators(QFileInfo(path).absolutePath())}});
            break;
        }
        // First what Undo needs, beside what the last one needs: no change that cannot be taken back.
        QString bytes;
        if (old && !task.undoFolder.isEmpty()) {
            QDir().mkpath(task.undoFolder);
            bytes = undoFile(task.undoFolder, task.id, undo.was);
            outcome.failed = put(bytes, *old);
        }
        if (!outcome.failed.isEmpty())
            break;
        if (any) {
            outcome.failed = takeAway(path);
        } else {
            undo.madeFolder = !QFileInfo::exists(QFileInfo(path).absolutePath());
            if (undo.madeFolder)
                QDir().mkpath(QFileInfo(path).absolutePath());
            outcome.failed = put(path, task.with->descriptor);
            if (!outcome.failed.isEmpty() && undo.madeFolder)
                QDir().rmdir(QFileInfo(path).absolutePath());
        }
        if (!outcome.failed.isEmpty()) {
            if (undo.was != task.undo.was)
                QFile::remove(bytes);
            break;
        }
        clearUndo(task.undoFolder, task.id, bytes);
        seen.undoBytes = task.undoFolder.isEmpty() ? old.value_or(QByteArray()) : QByteArray();
        undo.now = any ? QString() : sumOf(task.with->descriptor);
        seen.undo = undo;
        seen.sum = undo.now;
        seen.firmware = any ? QString() : task.with->firmware;
        seen.device = any ? QString() : task.with->name;
        break;
    }
    case Kind::Undo: {
        if (seen.state == text("gone")) {
            outcome.failed = failure(text("gone"), {{text("folder"), QDir::toNativeSeparators(task.folder)}});
            break;
        }
        const auto path = under(task.folder, task.undo.file);
        const auto there = contentOf(path);
        if (sumOf(there) != task.undo.now || (!there && QFileInfo::exists(path))) {
            outcome.failed = failure(text("changed-since"));
            break;
        }
        if (task.undo.was.isEmpty()) {
            outcome.failed = takeAway(path);
            if (outcome.failed.isEmpty() && task.undo.madeFolder)
                QDir().rmdir(QFileInfo(path).absolutePath()); // only an empty one goes
        } else {
            const auto kept = task.undoFolder.isEmpty() ? QString() : undoFile(task.undoFolder, task.id, task.undo.was);
            const auto bytes = kept.isEmpty() ? std::optional(task.undoBytes) : contentOf(kept);
            if (sumOf(bytes) != task.undo.was) {
                outcome.failed = failure(text("failed"), {{text("reason"), QDir::toNativeSeparators(kept)}});
            } else {
                // Git keeps no empty folder: the one it stood in may be gone.
                const auto folder = QFileInfo(path).absolutePath();
                const bool made = !QFileInfo::exists(folder) && QDir().mkpath(folder);
                outcome.failed = put(path, *bytes);
                if (!outcome.failed.isEmpty() && made)
                    QDir().rmdir(folder);
            }
        }
        if (!outcome.failed.isEmpty())
            break;
        seen.sum = task.undo.was;
        seen.firmware = task.undo.firmware;
        seen.device = task.undo.device;
        seen.undo = {};
        seen.undoBytes.clear();
        clearUndo(task.undoFolder, task.id);
        break;
    }
    }
    outcome.done = outcome.failed.isEmpty() && !needless;
    outcome.keeps = outcome.done && task.kind != Kind::Presets;
    if (!outcome.failed.isEmpty()) {
        static const QHash<int, QString> named{{int(Kind::Update), text("update")}, {int(Kind::Any), text("change")}, {int(Kind::Only), text("change")},
                                               {int(Kind::Undo), text("undo")}, {int(Kind::Presets), text("presets")}};
        outcome.failed.insert(text("what"), named.value(int(task.kind)));
        if (task.kind == Kind::Only || task.kind == Kind::Any)
            outcome.failed.insert(text("only"), task.kind == Kind::Only);
    }
    lookAt(seen, task.with);
    return outcome;
}

void OwnPrograms::take(const Ref& program, const Outcome& outcome)
{
    const auto& seen = outcome.seen;
    using Kind = Task::Kind;
    const bool kept = outcome.keeps || (!seen.name.isEmpty() && seen.name != program->name);
    // Another window may have changed it since: then its look is of what is no more.
    program->state = seen.state;
    program->description = seen.description;
    program->target = seen.target;
    program->changes = seen.changes;
    program->common = seen.common;
    program->total = seen.total;
    program->known = true;
    program->several = seen.several;
    program->needsLine = seen.needsLine;
    program->needsPresets = seen.needsPresets;
    program->undoBlocked = seen.undoBlocked;
    if (!seen.name.isEmpty())
        program->name = seen.name;
    program->sum = seen.sum;
    program->firmware = seen.firmware;
    program->device = seen.device;
    program->undo = seen.undo;
    program->undoBytes = seen.undoBytes;
    program->slow = false;
    if (outcome.kind != Kind::Look) {
        program->busy = false;
        program->failed = outcome.failed;
        if (outcome.done)
            program->said = outcome.kind == Kind::Update ? text("updated") : outcome.kind == Kind::Any ? text("works-with-any")
                          : outcome.kind == Kind::Only ? text("works-with-only") : outcome.kind == Kind::Undo ? text("undone") : text("presets-created");
        program->saidIn = program->state;
    } else if (program->state != program->saidIn) {
        // Another device, or somebody changed it: what was said is of before.
        program->said.clear();
        program->failed.clear();
        program->saidIn = program->state;
    }
    if (kept)
        store(program);
    if (program->again && indexOf(program) >= 0)
        look(program);
    tell(program);
}

void OwnPrograms::watchSlow()
{
    bool waits = false;
    for (const auto& program : std::as_const(programs_)) {
        if (!program->turns.waiting())
            continue;
        const bool slow = program->since.elapsed() >= slowMs;
        waits = waits || !slow;
        if (slow && !std::exchange(program->slow, true))
            tell(program);
    }
    if (waits)
        slowTimer_.start(slowMs / 4);
}

void OwnPrograms::update(int row)
{
    const auto program = programs_.value(row);
    if (!program || program->busy || !source_->device() || (program->state != text("changed") && program->state != text("unreadable")))
        return;
    Task task;
    task.kind = Task::Kind::Update;
    run(program, std::move(task));
}

void OwnPrograms::changeFirmware(int row, bool only)
{
    const auto program = programs_.value(row);
    if (!program || program->busy || !data(index(row, 0), CanChangeRole).toBool() || only == !program->description.isEmpty())
        return;
    Task task;
    task.kind = only ? Task::Kind::Only : Task::Kind::Any;
    run(program, std::move(task));
}

void OwnPrograms::undo(int row)
{
    const auto program = programs_.value(row);
    if (!program || program->busy || program->undo.kind.isEmpty())
        return;
    Task task;
    task.kind = Task::Kind::Undo;
    run(program, std::move(task));
}

void OwnPrograms::createPresets(int row)
{
    const auto program = programs_.value(row);
    if (!program || program->busy || !program->needsPresets || needs_->python().isEmpty() || needs_->libraryOptions().isEmpty())
        return;
    Task task;
    task.kind = Task::Kind::Presets;
    task.python = needs_->python();
    task.libraries = needs_->libraryOptions();
    task.ask = ask_;
    run(program, std::move(task));
}

// --- The list

void OwnPrograms::add(const QUrl& folder) { inspect(folder, {}); }

void OwnPrograms::find(int row, const QUrl& folder)
{
    if (const auto program = programs_.value(row))
        inspect(folder, program->id);
}

void OwnPrograms::inspect(const QUrl& folder, const QString& moved)
{
    const auto path = pathOf(folder);
    if (path.isEmpty())
        return;
    asking_ = true;
    answer_.clear();
    Q_EMIT answered();
    askApart(QStringLiteral("A program to add"), [path] {
        if (!QFileInfo(path).isDir())
            return text("gone");
        return QFileInfo(under(path, text("CMakeLists.txt"))).isFile() ? text("added") : text("not-a-program");
    }).then(this, [this, path, moved, number = ++asked_](QString state) {
        // Another folder was chosen since.
        if (number != asked_)
            return;
        asking_ = false;
        int row = rowOf(path);
        const auto program = std::ranges::find_if(programs_, [&](const Ref& each) { return each->id == moved; });
        if (state == text("added") && row >= 0 && (moved.isEmpty() || programs_.at(row)->id != moved)) {
            state = text("there-already");
        } else if (state == text("added") && !moved.isEmpty()) {
            if (program == programs_.end())
                return;
            state = text("moved");
            (*program)->folder = path;
            (*program)->state = text("checking");
            (*program)->known = false;
            // What was still under way is of the old place.
            (*program)->busy = false;
            (*program)->said.clear();
            (*program)->failed.clear();
            store(*program);
            row = indexOf(*program);
            // Beside the question to its old place, which may never be answered.
            run(*program, {});
        } else if (state == text("added")) {
            addCreated(path, QFileInfo(path).fileName(), {}, {});
            row = rowOf(path);
        }
        answer_ = {{text("state"), state}, {text("folder"), QDir::toNativeSeparators(path)}, {text("row"), row}};
        Q_EMIT answered();
    });
}

void OwnPrograms::addCreated(const QString& folder, const QString& name, const QString& device, const QString& firmware)
{
    const auto path = QDir::cleanPath(QDir::fromNativeSeparators(folder));
    if (rowOf(path) >= 0)
        remove(rowOf(path));
    auto program = std::make_shared<Program>();
    program->id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    program->folder = path;
    program->name = name;
    program->device = device;
    program->firmware = firmware;
    if (!device.isEmpty() || !firmware.isEmpty())
        if (const auto with = source_->device())
            program->sum = sumOf(with->descriptor);
    if (memory_)
        memory_->change([&](QJsonObject& all) {
            auto list = all.value(programsKey).toArray();
            list.prepend(keptOf(*program));
            all.insert(programsKey, list);
        });
    beginInsertRows({}, 0, 0);
    programs_.prepend(program);
    endInsertRows();
    if (active_)
        run(program, {});
    Q_EMIT changed();
}

void OwnPrograms::remove(int row)
{
    const auto program = programs_.value(row);
    if (!program)
        return;
    beginRemoveRows({}, row, row);
    programs_.removeAt(row);
    endRemoveRows();
    if (memory_) {
        memory_->change([&](QJsonObject& all) {
            auto list = all.value(programsKey).toArray();
            for (auto at = list.begin(); at != list.end(); ++at)
                if (at->toObject().value(text("id")).toString() == program->id) {
                    list.erase(at);
                    break;
                }
            all.insert(programsKey, list);
        });
        clearUndo(memory_->folder(), program->id);
    }
    Q_EMIT changed();
}
} // namespace telemetry_client
