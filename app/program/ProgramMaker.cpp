// One question to the script at a time, for the choices as they are when the typing rests. MIT.
#include "ProgramMaker.hpp"
#include "ProgramMemory.hpp"
#include "ProgramNeeds.hpp"
#include "ProgramSource.hpp"

#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/WatchTraces.hpp>

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QStandardPaths>
#include <QtCore/QTemporaryDir>
#include <algorithm>
#include <mutex>
#include <utility>

namespace telemetry_client {
namespace {
constexpr QLatin1StringView choicesKey{"choices"};
// What one command line takes on Windows is 32,767 letters.
#ifdef Q_OS_WIN
constexpr qsizetype lineMost = 31000;
#else
constexpr qsizetype lineMost = 1000000;
#endif

QString text(const char* word) { return QString::fromLatin1(word); }

[[maybe_unused]] bool latin(const QString& path)
{
    return std::ranges::all_of(path, [](QChar letter) { return letter.unicode() < 0x80; });
}

QString firstFolder()
{
    const auto documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
#ifdef Q_OS_WIN
    // Qt's own tool does not find a folder with other letters.
    if (!latin(documents))
        return qEnvironmentVariable("SystemDrive", QStringLiteral("C:")) + text("\\Projects");
#endif
    return QDir::toNativeSeparators(documents);
}

// Why no folder can be called so, told without a disk: {why, part}, empty when one can.
QVariantMap folderRefusal(const QString& typed)
{
    const auto because = [](const char* why, const QString& part = {}) {
        return QVariantMap{{text("why"), text(why)}, {text("part"), part}};
    };
    const auto folder = QDir::fromNativeSeparators(typed.trimmed());
    if (folder.isEmpty())
        return because("empty");
    if (folder.startsWith(text("//")))
        return because("network", typed.trimmed());
    if (!QDir::isAbsolutePath(folder))
        return because("relative", typed.trimmed());
#ifdef Q_OS_WIN
    static const QRegularExpression never(text(R"re([<>:"|?*;$\x00-\x1f])re"));
    static const QRegularExpression reserved(text(R"(^(con|prn|aux|nul|clock\$|com[1-9]|lpt[1-9])(\..*)?$)"), QRegularExpression::CaseInsensitiveOption);
#else
    static const QRegularExpression never(text(R"re([<>:"|?*;$\x00-\x1f])re"));
    static const QRegularExpression reserved(text("^$^"));
#endif
    auto parts = folder.split(u'/', Qt::SkipEmptyParts);
#ifdef Q_OS_WIN
    if (!parts.isEmpty())
        parts.removeFirst(); // C:
#endif
    for (const auto& part : std::as_const(parts)) {
        if (part == text("..") || part == text("."))
            return because("relative", typed.trimmed());
        if (part.contains(never))
            return because("characters", part);
        if (part.endsWith(u'.') || part.endsWith(u' ') || part.contains(reserved))
            return because("reserved", part);
    }
    return {};
}

// Where in the form a state of the script belongs.
QString placeOf(const QString& state)
{
    static const QHash<QString, QString> places{
        {text("bad-name"), text("name")}, {text("name-taken"), text("name")},
        {text("folder-there"), text("folder")}, {text("folder-letters"), text("folder")}, {text("not-permitted"), text("folder")},
        {text("disk-full"), text("folder")}, {text("folder-not-possible"), text("folder")},
        {text("no-connection"), text("connection")}, {text("not-a-description"), text("source")},
        {text("no-such-field"), text("fields")}, {text("too-many-fields"), text("fields")},
        {text("no-library"), text("libraries")}, {text("library-older"), text("libraries")},
        {text("library-without-serial"), text("libraries")}};
    return places.value(state, text("script"));
}

QVariantMap problem(const QString& state, QVariantMap facts)
{
    facts.insert(text("state"), state);
    facts.insert(text("about"), placeOf(state));
    return facts;
}

// The options a person did not give are not said either: --name=-x, so that a name is never an option.
void give(QStringList& options, const char* option, const QString& value)
{
    if (!value.isEmpty())
        options.append(text(option) + u'=' + value);
}
} // namespace

struct ProgramMaker::Description {
    explicit Description(QByteArray content) : bytes(std::move(content)) {}
    const QByteArray bytes;
    // Its file; empty when there can be none. Called in a thread.
    QString file()
    {
        std::call_once(once, [this] {
            folder.emplace();
            const auto path = folder->filePath(QStringLiteral("descriptor.bin"));
            QFile out(path);
            if (folder->isValid() && out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.flush())
                written = path;
        });
        return written;
    }
private:
    std::once_flag once;
    std::optional<QTemporaryDir> folder;
    QString written;
};

// --- The table

QHash<int, QByteArray> ProgramFields::roleNames() const
{
    return {{PathRole, "path"}, {BecomesRole, "becomes"}, {UnitRole, "unit"}, {LowRole, "low"}, {HighRole, "high"},
            {StepRole, "step"}, {NamesRole, "names"}, {WhyRole, "why"}, {CountRole, "count"}, {PlacedRole, "placed"},
            {CanPlaceRole, "canPlace"}, {PlotRole, "plot"}, {PlotableRole, "plotable"}, {CurveRole, "curve"}};
}

QVariant ProgramFields::data(const QModelIndex& index, int role) const
{
    if (index.row() < 0 || index.row() >= rows_.size())
        return {};
    const auto& row = rows_.at(index.row());
    switch (role) {
    case PathRole: return row.path;
    case BecomesRole: return row.becomes;
    case UnitRole: return row.unit;
    case LowRole: return row.low;
    case HighRole: return row.high;
    case StepRole: return row.step;
    case NamesRole: return row.names;
    case WhyRole: return row.why;
    case CountRole: return row.count;
    case PlacedRole: return row.placed;
    case CanPlaceRole: return row.canPlace;
    case PlotRole: return row.plot;
    case PlotableRole: return row.plotable;
    case CurveRole: return row.curve;
    default: return {};
    }
}

QVariantMap ProgramFields::get(int row) const
{
    QVariantMap map;
    const auto names = roleNames();
    for (auto role = names.begin(); role != names.end(); ++role)
        map.insert(QString::fromLatin1(role.value()), data(index(row, 0), role.key()));
    return map;
}

void ProgramFields::setRows(QList<Row> rows)
{
    // The same values in the same order: only what is said of them is new, and a list stays where it is.
    const bool same = std::ranges::equal(rows, rows_, {}, &Row::path, &Row::path);
    if (!same) {
        beginResetModel();
        rows_ = std::move(rows);
        endResetModel();
        Q_EMIT countChanged();
        return;
    }
    for (int row = 0; row < rows.size(); ++row)
        if (rows.at(row) != rows_.at(row)) {
            rows_[row] = std::move(rows[row]);
            Q_EMIT dataChanged(index(row, 0), index(row, 0));
        }
}

// --- The choices

ProgramMaker::ProgramMaker(ProgramSource* source, ProgramNeeds* needs, ProgramMemory* memory, QObject* parent, ProgramScripts::Ask ask)
    : QObject(parent), source_(source), needs_(needs), memory_(memory), ask_(ask ? std::move(ask) : ProgramScripts::Ask(&ProgramScripts::ask))
{
    rest_.setSingleShot(true);
    rest_.setInterval(restMs);
    connect(&rest_, &QTimer::timeout, this, &ProgramMaker::send);
    slowTimer_.setSingleShot(true);
    slowTimer_.setInterval(slowMs);
    connect(&slowTimer_, &QTimer::timeout, this, [this] {
        slow_ = planning_;
        if (slow_)
            Q_EMIT changed();
    });
    // Both say "changed" for much that is nothing to the program.
    const auto look = [this] {
        const auto device = source_->device();
        const QVariantMap now{{text("source"), source_->state()}, {text("name"), source_->name()}, {text("link"), source_->link()},
                              {text("descriptor"), device ? device->descriptor : QByteArray()}, {text("python"), needs_->python()},
                              {text("serial"), needs_->serial()}, {text("libraries"), needs_->libraryOptions()}};
        if (now == asked_) {
            Q_EMIT changed(); // canCreate
            return;
        }
        if (now.value(text("descriptor")) != asked_.value(text("descriptor")) || !description_) {
            description_ = device ? std::make_shared<Description>(device->descriptor) : nullptr;
            // What this device has and what it becomes is another matter; so is its name.
            absent_.clear();
            arrays_.clear();
            said_.clear();
            own_ = !description_;
        }
        if (now.value(text("source")) != asked_.value(text("source")) || now.value(text("name")) != asked_.value(text("name")))
            proposed_.clear();
        asked_ = now;
        choicesChanged();
    };
    connect(source_, &ProgramSource::changed, this, look);
    connect(needs_, &ProgramNeeds::changed, this, look);
    look();
}

QStringList ProgramMaker::problemStates()
{
    auto states = ProgramScripts::states();
    states.removeAll(text("created"));
    states.removeAll(text("ready"));
    return states << text("no-connection") << text("folder-not-possible");
}

void ProgramMaker::follow(telemetry::ux::DynamicConfiguratorProvider* provider)
{
    auto* traces = qobject_cast<telemetry::ux::WatchTraces*>(provider->watchTraces());
    const auto look = [this, provider, traces](bool always) {
        // It says "changed" with every reading; the names move with its revision alone.
        if (!always && provider->watchRevision() == revision_)
            return;
        revision_ = provider->watchRevision();
        setWatched(provider->watchPaths(), traces ? traces->plotted() : QStringList());
    };
    connect(provider, &telemetry::ux::DynamicConfiguratorProvider::stateChanged, this, [look] { look(false); });
    if (traces)
        connect(traces, &telemetry::ux::WatchTraces::plottedChanged, this, [look] { look(true); });
    look(true);
}

void ProgramMaker::setWatched(const QStringList& watched, const QStringList& plotted)
{
    if (watched == watched_ && plotted == plottedThere_)
        return;
    watched_ = watched;
    plottedThere_ = plotted;
    const QSet<QString> there(watched.begin(), watched.end());
    for (auto* ticks : {&places_, &curves_})
        if (*ticks)
            (*ticks)->removeIf([&](const QString& path) { return !there.contains(path); });
    choicesChanged();
}

void ProgramMaker::setActive(bool active)
{
    if (active == active_)
        return;
    active_ = active;
    if (active && !remembered_) {
        remembered_ = true;
        const auto kept = memory_ ? memory_->read().value(choicesKey).toObject() : QJsonObject();
        if (folder_.isEmpty())
            folder_ = kept.value(text("folder")).toString(firstFolder());
        network_ = kept.value(text("network")).toBool(network_);
        serial_ = kept.value(text("serial")).toBool(serial_);
        only_ = kept.value(text("onlyThisFirmware")).toBool(only_);
        writing_ = kept.value(text("allowWriting")).toBool(writing_);
        examples_ = kept.value(text("examples")).toBool(examples_);
    }
    if (active)
        // The folders may have changed while the window was closed.
        planAgain();
    else
        rest_.stop();
    Q_EMIT changed();
}

void ProgramMaker::remember()
{
    if (memory_)
        memory_->change([&](QJsonObject& all) {
            all.insert(choicesKey, QJsonObject{{text("folder"), folder_}, {text("network"), network_}, {text("serial"), serial_},
                                               {text("onlyThisFirmware"), only_}, {text("allowWriting"), writing_},
                                               {text("examples"), examples_}});
        });
}

void ProgramMaker::setName(const QString& name)
{
    if (typed_ == name)
        return;
    typed_ = name;
    choicesChanged();
}

void ProgramMaker::useProposedName()
{
    if (!typed_)
        return;
    typed_.reset();
    choicesChanged();
}

void ProgramMaker::setFolder(const QString& folder)
{
    if (folder == folder_)
        return;
    folder_ = folder;
    choicesChanged();
}

void ProgramMaker::chooseFolder(const QUrl& folder)
{
    if (!folder.isEmpty())
        setFolder(QDir::toNativeSeparators(folder.isLocalFile() ? folder.toLocalFile() : folder.toString()));
}

QString ProgramMaker::target() const
{
    if (name().isEmpty() || !folderRefusal(folder_).isEmpty())
        return {};
    return QDir::toNativeSeparators(QDir::cleanPath(QDir::fromNativeSeparators(folder_.trimmed()) + u'/' + name()));
}

bool ProgramMaker::serialPort() const { return serial_ && needs_->serial(); }

void ProgramMaker::setNetwork(bool on)
{
    if (std::exchange(network_, on) != on)
        choicesChanged();
}

void ProgramMaker::setSerialPort(bool on)
{
    if (std::exchange(serial_, on) != on)
        choicesChanged();
}

void ProgramMaker::setOnlyThisFirmware(bool on)
{
    if (std::exchange(only_, on) != on)
        choicesChanged();
}

void ProgramMaker::setAllowWriting(bool on)
{
    if (std::exchange(writing_, on) != on)
        choicesChanged();
}

void ProgramMaker::setExamples(bool on)
{
    if (std::exchange(examples_, on) != on)
        choicesChanged();
}

void ProgramMaker::setTakeWatchlist(bool on)
{
    if (std::exchange(take_, on) != on)
        choicesChanged();
}

// --- The ticks

// Something can stand for it in the window: it is there, and no array. Until the script has answered every one may.
bool ProgramMaker::showable(const QString& path) const
{
    return !absent_.contains(path) && !arrays_.contains(path);
}

QStringList ProgramMaker::placed() const
{
    // What the person chose stays chosen where this device does not have it, and takes nobody's place.
    QStringList places;
    for (const auto& path : places_ ? *places_ : watched_) {
        if (places.size() >= placesMost)
            break;
        if (showable(path))
            places.append(path);
    }
    return places;
}

// The curves in the order of their colours; nothing while the script chooses: the numbers in the
// unit of the first.
std::optional<QStringList> ProgramMaker::plotted() const
{
    QStringList there;
    for (const auto& path : curves_ ? *curves_ : plottedThere_)
        if (watched_.contains(path) && showable(path) && there.size() < curvesMost)
            there.append(path);
    return there.isEmpty() && !curves_ ? std::nullopt : std::optional(there);
}

void ProgramMaker::setPlaced(const QString& path, bool on)
{
    auto places = placed();
    if (own_ || !watched_.contains(path) || places.contains(path) == on || (on && places.size() >= placesMost))
        return;
    if (on)
        places.append(path);
    else
        places.removeAll(path);
    places_ = places;
    choicesChanged();
}

void ProgramMaker::setPlotted(const QString& path, bool on)
{
    QStringList curves;
    if (const auto known = plotted()) {
        curves = *known;
    } else {
        // What the script chose is the person's from here on.
        QMap<int, QString> chosen;
        for (const auto& row : fields_.rows())
            if (row.curve >= 0)
                chosen.insert(row.curve, row.path);
        curves = chosen.values();
    }
    if (own_ || !watched_.contains(path) || curves.contains(path) == on || (on && curves.size() >= curvesMost))
        return;
    if (on)
        curves.append(path);
    else
        curves.removeAll(path);
    curves_ = curves;
    choicesChanged();
}

int ProgramMaker::placedCount() const
{
    return int(std::ranges::count_if(fields_.rows(), &ProgramFields::Row::placed));
}

int ProgramMaker::plottedCount() const
{
    return int(std::ranges::count_if(fields_.rows(), &ProgramFields::Row::plot));
}

// The table as the ticks are now, with what the script last said of each value.
void ProgramMaker::showTicks()
{
    const auto places = placed();
    const auto curves = plotted();
    const QSet<QString> placedNow(places.begin(), places.end());
    // Of the training thermostat the script has the rows; else the Watchlist, but for what one
    // command line does not take.
    const auto order = [&](const QString& path) { return said_.value(path).value(text("order")).toInt(); };
    auto paths = own_ ? QStringList(said_.keys()) : watched_.first(std::max<qsizetype>(0, watched_.size() - leftOut_));
    if (own_)
        std::ranges::sort(paths, {}, order);
    // Where the script chose the curves, their colours follow its order.
    QStringList chosen = curves.value_or(QStringList());
    if (!curves) {
        for (const auto& path : std::as_const(paths))
            if (said_.value(path).value(text("plot")).toBool())
                chosen.append(path);
        std::ranges::sort(chosen, {}, order);
    }
    QList<ProgramFields::Row> rows;
    rows.reserve(paths.size());
    for (const auto& path : std::as_const(paths)) {
        const auto said = said_.value(path);
        ProgramFields::Row row;
        row.path = path;
        row.becomes = said.value(text("becomes")).toString();
        row.unit = said.value(text("unit")).toString();
        row.low = said.value(text("low"));
        row.high = said.value(text("high"));
        row.step = said.value(text("step"));
        row.names = said.value(text("names")).toStringList();
        row.why = said.value(text("why")).toString();
        row.count = said.value(text("count")).toInt();
        const bool something = row.why.isEmpty();
        row.placed = something && (own_ || placedNow.contains(path));
        row.canPlace = something && !own_ && (row.placed || places.size() < placesMost);
        row.curve = something ? int(chosen.indexOf(path)) : -1;
        row.plot = row.curve >= 0;
        const bool number = something && !row.becomes.isEmpty() && row.names.isEmpty() && row.becomes != text("word") && row.becomes != text("check");
        row.plotable = !own_ && (row.plot || (number && chosen.size() < curvesMost));
        rows.append(std::move(row));
    }
    fields_.setRows(std::move(rows));
    writable_ = own_ ? -1 : int(std::ranges::count_if(fields_.rows(), [&](const ProgramFields::Row& row) {
        return row.why.isEmpty() && source_->writable(row.path);
    }));
}

// --- The question

QVariantList ProgramMaker::formProblems() const
{
    QVariantList found;
    if (const auto refusal = folderRefusal(folder_); !refusal.isEmpty())
        found.append(problem(text("folder-not-possible"), refusal));
    if (!network_ && !serialPort())
        found.append(problem(text("no-connection"), {}));
    return found;
}

ProgramMaker::Question ProgramMaker::question(bool plan) const
{
    Question ask;
    ask.plan = plan;
    ask.words = words_;
    ask.python = needs_->python();
    ask.description = description_;
    auto& options = ask.options;
    options.append(text("--target=qt-device"));
    if (plan)
        options.append(text("--plan"));
    ask.proposes = !typed_ && proposed_.isEmpty();
    if (!ask.proposes) {
        options.append(text("--name=") + name());
        ask.folder = target();
        give(options, "--output", ask.folder);
    }
    if (description_)
        give(options, "--device-name", source_->name());
    options += needs_->libraryOptions();
    if (network_ || serialPort()) {
        options.append(text("--connection"));
        if (network_)
            options.append(text("network"));
        if (serialPort())
            options.append(text("serial"));
    }
    const auto link = source_->state() == text("device") ? source_->link() : QVariantMap();
    const auto method = link.value(text("method")).toString();
    if (method == text("tcp") && network_) {
        give(options, "--address", link.value(text("host")).toString());
        give(options, "--port", link.value(text("port")).toString());
    } else if (method == text("serial") && serialPort()) {
        give(options, "--serial-port", link.value(text("port")).toString());
        give(options, "--baud", link.value(text("baud")).toString());
    }
    if (writing_)
        options.append(text("--allow-writing"));
    if (only_ && description_)
        options.append(text("--only-this-firmware"));
    if (examples_)
        options.append(text("--examples"));
    if (!description_ || !take_)
        return ask;

    // The Watchlist: those with a place, the others in the list, as many as one line takes.
    const auto length = [](const QString& word) { return ProgramScripts::commandLine({word}).size() + 1; };
    qsizetype room = lineMost;
    for (const auto& word : std::as_const(options))
        room -= length(word);
    QStringList curves = plotted().value_or(QStringList());
    for (const auto& path : std::as_const(curves))
        room -= length(path);
    const auto places = placed();
    const QSet<QString> placedNow(places.begin(), places.end());
    QStringList fields, lines;
    qsizetype last = 0;
    for (; last < watched_.size(); ++last) {
        const auto& path = watched_.at(last);
        // A name that begins with a dash would be read as an option.
        if (absent_.contains(path) || path.startsWith(u'-'))
            continue;
        room -= length(path);
        if (room < 0)
            break;
        (placedNow.contains(path) ? fields : lines).append(path);
    }
    ask.leftOut = int(watched_.size() - last);
    ask.taken = fields + lines;
    if (ask.taken.isEmpty())
        return ask;
    curves.removeIf([&](const QString& path) { return !ask.taken.contains(path); });
    if (!fields.isEmpty())
        options += QStringList{text("--fields")} + fields;
    if (!lines.isEmpty())
        options += QStringList{text("--list")} + lines;
    if (plotted())
        options += QStringList{text("--plot")} + curves;
    return ask;
}

void ProgramMaker::choicesChanged()
{
    ++words_;
    // The page of a program that was made stays; what went wrong was about other choices.
    if (state_ != text("created")) {
        state_.clear();
        facts_.clear();
    }
    showTicks();
    begin();
    if (planning_)
        rest_.start();
    Q_EMIT changed();
}

void ProgramMaker::planAgain()
{
    ++words_;
    begin();
    send();
    Q_EMIT changed();
}

// What is known without the script; and whether it is asked.
void ProgramMaker::begin()
{
    due_ = false;
    rest_.stop();
    const auto source = source_->state();
    const bool possible = source != text("undescribed") && source != text("not-a-description");
    planning_ = active_ && possible && !needs_->python().isEmpty() && state_ != text("created");
    ready_ = ready_ && planning_;
    if (!planning_) {
        slowTimer_.stop();
        slow_ = false;
        problems_ = possible ? formProblems() : QVariantList();
        command_.clear();
    } else if (!slowTimer_.isActive() && !slow_) {
        slowTimer_.start();
    }
}

void ProgramMaker::send()
{
    rest_.stop();
    if (!planning_ || busy_)
        return;
    due_ = !turns_.free();
    if (due_) {
        rest_.start(int(turns_.remainingMs()) + 1);
        return;
    }
    const auto question = this->question(true);
    askApart(QStringLiteral("Plan of a program"), [ask = ask_, question] { return asked(ask, question); })
        .then(this, [this, question, number = turns_.next()](const ProgramAnswer& answer) {
            (void)turns_.take(number);
            if (question.words == words_)
                take(question, answer);
            else if (due_)
                send();
        });
}

ProgramAnswer ProgramMaker::asked(const ProgramScripts::Ask& ask, const Question& question)
{
    auto options = question.options;
    if (question.description) {
        const auto file = question.description->file();
        if (file.isEmpty())
            return {text("no-answer"), {{text("reason"), text("no room for a file of %1 bytes in the system's temporary folder")
                                                             .arg(question.description->bytes.size())}}, {}};
        options.append(text("--description=") + file);
    }
#ifdef Q_OS_WIN
    // The script says it in a sentence, and this has a name.
    if (const auto drive = question.folder.first(std::min<qsizetype>(3, question.folder.size())); !drive.isEmpty() && !QDir(drive).exists()) {
        options.removeIf([](const QString& option) { return option.startsWith(text("--output=")); });
        if (!question.plan)
            return {text("folder-not-possible"), {{text("why"), text("drive")}, {text("part"), drive}}, {}};
        auto answer = ask(question.python, options);
        auto problems = answer.facts.value(text("problems")).toList();
        problems.prepend(QVariantMap{{text("state"), text("folder-not-possible")}, {text("why"), text("drive")}, {text("part"), drive}});
        answer.facts.insert(text("problems"), problems);
        return answer;
    }
#endif
    return ask(question.python, options);
}

void ProgramMaker::take(const Question& question, const ProgramAnswer& answer)
{
    const auto& facts = answer.facts;
    leftOut_ = question.leftOut;
    if (answer.state == text("ready")) {
        const auto absentBefore = absent_.size();
        const auto placedBefore = placed();
        own_ = !question.description;
        said_.clear();
        for (const auto& path : std::as_const(absent_))
            said_.insert(path, {{text("becomes"), text("nothing")}, {text("why"), text("absent")}});
        const auto rows = facts.value(text("fields")).toList();
        for (int order = 0; order < rows.size(); ++order) {
            auto row = rows.at(order).toMap();
            row.insert(text("order"), order);
            const auto path = row.value(text("path")).toString();
            const auto why = row.value(text("why")).toString();
            // Called and not read, or not there: for the window both are "this device does not have it".
            if (why == text("array"))
                arrays_.insert(path);
            if (!why.isEmpty() && why != text("array")) {
                row.insert(text("why"), text("absent"));
                absent_.insert(path);
            }
            said_.insert(path, row);
        }
        commands_ = facts.value(text("commands")).toInt();
        services_ = facts.value(text("services")).toInt();
        inCpp_ = facts.value(text("inCpp")).toMap();
        if (question.proposes)
            proposed_ = facts.value(text("name")).toString();
        // Once more: with the name it proposes, without what this device does not have, or with another in an array's place.
        if ((question.proposes && !proposed_.isEmpty()) || absent_.size() != absentBefore || placed() != placedBefore) {
            showTicks();
            planAgain();
            return;
        }
        problems_.clear();
        for (const auto& each : facts.value(text("problems")).toList()) {
            const auto found = each.toMap();
            problems_.append(problem(found.value(text("state")).toString(), found));
        }
        problems_ = formProblems() + problems_;
        command_ = commandOf(facts, question);
        ready_ = !question.folder.isEmpty();
    } else {
        problems_ = formProblems();
        auto why = facts;
        why.insert(text("detail"), answer.detail);
        problems_.append(problem(answer.state, why));
        command_.clear();
        ready_ = false;
    }
    planning_ = slow_ = false;
    slowTimer_.stop();
    showTicks();
    Q_EMIT changed();
}

QStringList ProgramMaker::commandOf(const QVariantMap& facts, const Question& question) const
{
    auto words = facts.value(text("command")).toStringList();
    if (words.isEmpty())
        return {};
    words.first() = needs_->createScript();
    if (question.description) {
        // The window's own file is gone when somebody types this.
        const auto at = words.indexOf(text("--description"));
        if (at >= 0 && at + 1 < words.size())
            words[at + 1] = source_->file().isEmpty() ? text("descriptor.bin") : source_->file();
    }
    return words;
}

void ProgramMaker::takeProposal(int row)
{
    const auto of = problems_.value(row).toMap();
    const auto propose = of.value(text("propose")).toString();
    if (propose.isEmpty())
        return;
    if (of.value(text("state")) == text("folder-letters"))
        setFolder(QDir::toNativeSeparators(propose));
    else
        setName(propose);
}

// --- The making

bool ProgramMaker::canCreate() const
{
    // While a file is read the plan is still of the source before it.
    return active_ && ready_ && !planning_ && !busy_ && !source_->reading() && problems_.isEmpty() && needs_->complete() && state_ != text("created");
}

bool ProgramMaker::create()
{
    if (!canCreate())
        return false;
    busy_ = true;
    state_.clear();
    facts_.clear();
    remember();
    const auto question = this->question(false);
    askApart(QStringLiteral("Making a program"), [ask = ask_, question] { return asked(ask, question); })
        .then(this, [this, question, only = only_ && description_, device = source_->name(), firmware = source_->firmware()](const ProgramAnswer& answer) {
            busy_ = false;
            state_ = answer.state;
            facts_ = answer.facts;
            if (answer.state == text("created")) {
                facts_.insert(text("folder"), QDir::toNativeSeparators(facts_.value(text("folder")).toString()));
                facts_.insert(text("onlyThisFirmware"), only);
                facts_.insert(text("firmware"), firmware);
                facts_.insert(text("command"), commandOf(answer.facts, question));
                begin();
                Q_EMIT created(facts_.value(text("folder")).toString(), facts_.value(text("name")).toString(),
                               only ? device : QString(), only ? firmware : QString());
            } else {
                facts_.insert(text("detail"), answer.detail);
                // The form may say by now what stands in the way.
                planAgain();
            }
            Q_EMIT changed();
        });
    Q_EMIT changed();
    return true;
}

void ProgramMaker::again()
{
    if (state_.isEmpty())
        return;
    state_.clear();
    facts_.clear();
    typed_.reset();
    choicesChanged();
}
} // namespace telemetry_client
