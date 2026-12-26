// The tab "New program": the choices, what the script says would be made of them, and the making. MIT.
#ifndef TELEMETRY_CLIENT_PROGRAM_MAKER_HPP
#define TELEMETRY_CLIENT_PROGRAM_MAKER_HPP
#pragma once

#include "../AskApart.hpp"
#include "ProgramScripts.hpp"

#include <QtCore/QAbstractListModel>
#include <QtCore/QHash>
#include <QtCore/QObject>
#include <QtCore/QSet>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtCore/QVariantList>
#include <QtCore/QVariantMap>
#include <memory>
#include <optional>

namespace telemetry::ux { class DynamicConfiguratorProvider; }

namespace telemetry_client {
class ProgramMemory;
class ProgramNeeds;
class ProgramSource;

// What each value of the Watchlist becomes, as the script said it last, in the Watchlist's order.
// A tick shows at once, before the script has answered.
class ProgramFields final : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Role {
        // "motor/Speed".
        PathRole = Qt::UserRole + 1,
        // number, slider, entry, check, list, word, line (in the list beside the plot), nothing; empty
        // until the script has said it (without Python it never does).
        BecomesRole,
        UnitRole,
        // Numbers, undefined where the device says none; step is a slider's.
        LowRole, HighRole, StepRole,
        // Of a list or a word: the names it can have.
        NamesRole,
        // Of nothing: array (with how many numbers in `count`), absent (this device does not have it).
        WhyRole, CountRole,
        // It has a place of its own in the window, or a line in the list beside the plot. canPlace:
        // its box can be used: there is something to place, and room for one more or it is ticked.
        PlacedRole, CanPlaceRole,
        // It has a curve; plotable: a number that can have one, with room for one more or ticked.
        PlotRole, PlotableRole,
        // Its place among the curves, which the colour follows; -1 without one.
        CurveRole
    };
    struct Row {
        QString path, becomes, unit, why;
        QVariant low, high, step;
        QStringList names;
        int count = 0, curve = -1;
        bool placed = false, canPlace = false, plot = false, plotable = false;
        bool operator==(const Row&) const = default;
    };
    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : int(rows_.size()); }
    int count() const { return int(rows_.size()); }
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    // The row as a map by the names of the roles.
    Q_INVOKABLE QVariantMap get(int row) const;
    const QList<Row>& rows() const { return rows_; }
    // Keeps the rows whose paths stay, so a list does not jump.
    void setRows(QList<Row> rows);
Q_SIGNALS:
    void countChanged();
private:
    QList<Row> rows_;
};

// Asks create_project.py --plan restMs after the last change and drops the answer to an older
// question; create() asks the same without --plan. It decides nothing itself but which values
// get one of the few places. The script runs in a thread of its own. GUI-thread owned.
class ProgramMaker final : public QObject {
    Q_OBJECT
    // The window is open. Nothing is asked and nothing read before it was, or while it is closed.
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY changed)

    // --- The choices. All but the name and the ticks are kept for the next start.
    // The name of the program: what the device's own gives, until the person types one. An empty
    // one typed is a name too (bad-name, why: empty); useProposedName() takes the device's again.
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed)
    Q_PROPERTY(bool nameTyped READ nameTyped NOTIFY changed)
    // The folder the program's own is made in, and that one: "C:\Projects\MotorDrive", empty while
    // there is no name.
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY changed)
    Q_PROPERTY(QString target READ target NOTIFY changed)
    Q_PROPERTY(bool network READ network WRITE setNetwork NOTIFY changed)
    // Off, whatever was chosen, while the libraries have no serial port (ProgramNeeds.serial).
    Q_PROPERTY(bool serialPort READ serialPort WRITE setSerialPort NOTIFY changed)
    Q_PROPERTY(bool onlyThisFirmware READ onlyThisFirmware WRITE setOnlyThisFirmware NOTIFY changed)
    Q_PROPERTY(bool allowWriting READ allowWriting WRITE setAllowWriting NOTIFY changed)
    Q_PROPERTY(bool examples READ examples WRITE setExamples NOTIFY changed)
    Q_PROPERTY(bool takeWatchlist READ takeWatchlist WRITE setTakeWatchlist NOTIFY changed)

    // --- What the script says of them.
    // How many values the Watchlist has; those taken stand in fields, also while takeWatchlist is off.
    Q_PROPERTY(int watched READ watched NOTIFY changed)
    Q_PROPERTY(telemetry_client::ProgramFields* fields READ fields CONSTANT)
    // Of a very long Watchlist: how many of its last values go beyond what one command line takes,
    // and are in neither the table nor the program.
    Q_PROPERTY(int leftOut READ leftOut NOTIFY changed)
    Q_PROPERTY(int placedCount READ placedCount NOTIFY changed)
    Q_PROPERTY(int mostPlaced READ mostPlaced CONSTANT)
    Q_PROPERTY(int plottedCount READ plottedCount NOTIFY changed)
    // How many of the values taken the device lets be written, whatever allowWriting says; -1 while
    // the program is for the training thermostat.
    Q_PROPERTY(int writable READ writable NOTIFY changed)
    Q_PROPERTY(int commands READ commands NOTIFY changed)
    Q_PROPERTY(int services READ services NOTIFY changed)
    // {name of the device: as typed C++ writes it}: {"signals": "signals_"}.
    Q_PROPERTY(QVariantMap inCpp READ inCpp NOTIFY changed)
    // Everything in the way at once, each {state, about, ...the script's facts}. state is one of
    // problemStates(); about says where in the form it belongs: name, folder, connection, source,
    // libraries, fields, script. Those with `propose` can be mended by takeProposal(). `detail` is
    // the script's own English, for what has no better words here (refused, failed). A value the
    // device does not have is no problem here: it is left out and its row says so.
    Q_PROPERTY(QVariantList problems READ problems NOTIFY changed)
    // The same by hand: the words after python, the script's whole path first. The description is
    // called descriptor.bin where it is the connected device's: the step before saves it.
    Q_PROPERTY(QStringList command READ command NOTIFY changed)
    // The answer is not here yet for the choices as they are now; slow: for longer than slowMs, so
    // a drive may not answer. The last answer stays shown.
    Q_PROPERTY(bool planning READ planning NOTIFY changed)
    Q_PROPERTY(bool slow READ slow NOTIFY changed)

    // --- The making.
    // The plan is the one for these choices, nothing is in its way, everything needed is there.
    Q_PROPERTY(bool canCreate READ canCreate NOTIFY changed)
    // The files are being made.
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // What became of create(): empty until then and after again(); created, or why not: one of
    // problemStates(). It goes with the next change of a choice, unless it is created.
    Q_PROPERTY(QString state READ state NOTIFY changed)
    // The script's facts of it. Of created: {name, folder, files, onlyThisFirmware, firmware, ...};
    // of a failure {left, ...}: what could not be taken away again, there only when it was checked.
    Q_PROPERTY(QVariantMap facts READ facts NOTIFY changed)
public:
    static constexpr int restMs = 300, slowMs = 1000, placesMost = 12, curvesMost = 16;
    ProgramMaker(ProgramSource* source, ProgramNeeds* needs, ProgramMemory* memory, QObject* parent = nullptr,
                 ProgramScripts::Ask ask = {});

    // Follows the Watchlist and the Plot of the client.
    void follow(telemetry::ux::DynamicConfiguratorProvider* provider);
    // The same by hand, for a check: the paths in the Watchlist's order and in the Plot's.
    void setWatched(const QStringList& watched, const QStringList& plotted);

    bool active() const { return active_; }
    void setActive(bool active);
    QString name() const { return typed_ ? *typed_ : proposed_; }
    void setName(const QString& name);
    bool nameTyped() const { return typed_.has_value(); }
    Q_INVOKABLE void useProposedName();
    QString folder() const { return folder_; }
    void setFolder(const QString& folder);
    // As a dialog gives it.
    Q_INVOKABLE void chooseFolder(const QUrl& folder);
    QString target() const;
    bool network() const { return network_; }
    void setNetwork(bool on);
    bool serialPort() const;
    void setSerialPort(bool on);
    bool onlyThisFirmware() const { return only_; }
    void setOnlyThisFirmware(bool on);
    bool allowWriting() const { return writing_; }
    void setAllowWriting(bool on);
    bool examples() const { return examples_; }
    void setExamples(bool on);
    bool takeWatchlist() const { return take_; }
    void setTakeWatchlist(bool on);

    int watched() const { return int(watched_.size()); }
    ProgramFields* fields() { return &fields_; }
    int leftOut() const { return leftOut_; }
    int placedCount() const;
    static constexpr int mostPlaced() { return placesMost; }
    int plottedCount() const;
    int writable() const { return writable_; }
    int commands() const { return commands_; }
    int services() const { return services_; }
    QVariantMap inCpp() const { return inCpp_; }
    QVariantList problems() const { return problems_; }
    QStringList command() const { return command_; }
    bool planning() const { return planning_; }
    bool slow() const { return slow_; }
    bool canCreate() const;
    bool busy() const { return busy_; }
    QString state() const { return state_; }
    QVariantMap facts() const { return facts_; }
    // What stands in the way or went wrong: the script's states but ready and created, and two of
    // the form's own: no-connection (neither network nor serial port chosen), folder-not-possible
    // {why: empty, relative, network, characters, reserved, drive; part}.
    Q_INVOKABLE static QStringList problemStates();

    Q_INVOKABLE void setPlaced(const QString& path, bool on);
    Q_INVOKABLE void setPlotted(const QString& path, bool on);
    // "Use TestPanel", "Use C:\Projects": what problems[problem].propose says, where it belongs.
    Q_INVOKABLE void takeProposal(int problem);
    // Asks once more at once: a folder may have been made or emptied, an answer not have come.
    Q_INVOKABLE void planAgain();
    // Makes the program; false, and nothing happens, unless canCreate.
    Q_INVOKABLE bool create();
    // "Make another": the page of the made one goes, a name typed for it too.
    Q_INVOKABLE void again();
    // The words as one line for a Command Prompt.
    Q_INVOKABLE static QString commandLine(const QStringList& words) { return ProgramScripts::commandLine(words); }
Q_SIGNALS:
    void changed();
    // A program was made, for the list of programs (OwnPrograms::addCreated): the device and its
    // firmware where it has its description, empty for any firmware.
    void created(const QString& folder, const QString& name, const QString& device, const QString& firmware);
private:
    // The device's description as the script takes it: a file of this window's own, written in the
    // thread that asks first and gone with the last question about it.
    struct Description;
    struct Question {
        bool plan = true, proposes = false; // proposes: no name yet, the answer has one
        QString python, folder;             // folder: the program's, whose drive is looked for first
        QStringList options, taken;         // taken: the values asked for
        std::shared_ptr<Description> description;
        int words = 0, leftOut = 0;
    };
    void choicesChanged();
    void ask();
    void send();
    void take(const Question& question, const ProgramAnswer& answer);
    void showTicks();
    void begin();
    void remember();
    Question question(bool plan) const;
    QVariantList formProblems() const;
    bool showable(const QString& path) const;
    QStringList placed() const;
    std::optional<QStringList> plotted() const;
    static ProgramAnswer asked(const ProgramScripts::Ask& ask, const Question& question);
    QStringList commandOf(const QVariantMap& facts, const Question& question) const;
    ProgramSource* source_;
    ProgramNeeds* needs_;
    ProgramMemory* memory_;
    ProgramScripts::Ask ask_;
    bool active_ = false;
    std::optional<QString> typed_;
    QString proposed_, folder_;
    bool network_ = true, serial_ = true, only_ = false, writing_ = true, examples_ = false, take_ = true;
    QStringList watched_, plottedThere_;
    int revision_ = -1; // of the provider's Watchlist
    // For the training thermostat the script says what is shown: these are its rows.
    bool own_ = false;
    // What the person ticked otherwise than it is at first.
    std::optional<QStringList> places_, curves_;
    QSet<QString> absent_, arrays_; // of the values asked about: not there, and not to be shown as one
    ProgramFields fields_;
    int leftOut_ = 0, writable_ = 0, commands_ = 0, services_ = 0;
    QVariantMap inCpp_, facts_;
    QVariantList problems_;
    QHash<QString, QVariantMap> said_; // the script's rows by their paths
    std::shared_ptr<Description> description_;
    QVariantMap asked_; // what of the source and the needs the last question was about
    bool ready_ = false; // the last answer is a plan for a name and a folder
    QStringList command_;
    QString state_;
    bool planning_ = false, slow_ = false, busy_ = false, due_ = false, remembered_ = false;
    QTimer rest_, slowTimer_;
    Turns turns_{10000};
    int words_ = 0;
};
} // namespace telemetry_client
#endif
