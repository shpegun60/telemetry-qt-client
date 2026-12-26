// The tab "Your programs": the programs made or added, each against the device there is now. MIT.
#ifndef TELEMETRY_CLIENT_OWN_PROGRAMS_HPP
#define TELEMETRY_CLIENT_OWN_PROGRAMS_HPP
#pragma once

#include "../AskApart.hpp"
#include "ProgramScripts.hpp"
#include "ProgramSource.hpp"

#include <QtCore/QAbstractListModel>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtCore/QVariantList>
#include <QtCore/QVariantMap>
#include <functional>
#include <memory>

namespace telemetry_client {
class ProgramMemory;
class ProgramNeeds;

// Knows a program by its CMakeLists.txt and its folder device, by no mark of ours. Writes only
// device\descriptor.bin, after update(), changeFirmware() and undo(), beside and renamed, and has
// the script write CMakeUserPresets.json after createPresets(). It only reads everything else.
// Each program is asked in a thread of its own, so one on a drive that does not answer holds up
// neither the window nor the others. Every window of the client shares the list. GUI-thread owned.
class OwnPrograms final : public QAbstractListModel {
    Q_OBJECT
    // The window is open. No disk is asked before it was, or while it is closed.
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY changed)
    // How many have changes to look at.
    Q_PROPERTY(int changedCount READ changedCount NOTIFY changed)
    // What became of the last add() or find(): {state, folder, row}, empty while it is asked and
    // after the next one begins. state is one of answers(): added, moved (find), there-already
    // (row says which), not-a-program (no CMakeLists.txt in it), gone (no such folder).
    Q_PROPERTY(QVariantMap answer READ answer NOTIFY answered)
    // add() or find() waits for the disk.
    Q_PROPERTY(bool asking READ asking NOTIFY answered)
public:
    enum Role {
        // As CMakeLists.txt says it in project(), else the folder's; and the folder as the system writes it.
        NameRole = Qt::UserRole + 1, FolderRole,
        // One of states():
        //   checking        not known yet; `slow` with it: its drive may not answer
        //   agrees          its device describes itself as the program has it
        //   changed         otherwise, and it is the same device: changes has the rows
        //   any             the program has no description: it is for any firmware
        //   other           for another device: `common` of its `total` names are in this one
        //   not-connected   nothing to compare with
        //   gone            the folder is not there
        //   not-a-program   the folder is there, with no CMakeLists.txt in it any more
        //   no-telemetry    a Qt program with nothing of Telemetry in its CMakeLists.txt
        //   unreadable      its device\descriptor.bin is no description
        StateRole, SlowRole,
        // The firmware and the device its description is of; empty where the client did not put it there.
        FirmwareRole, DeviceRole,
        // descriptionRows() of the UX, for its table; and how many.
        ChangesRole, ChangeCountRole, CommonRole, TotalRole,
        // The file compared: "device\descriptor.bin", "device\kitchen\descriptor.bin" of two devices.
        DescriptionRole,
        // It works with only one firmware.
        OnlyRole,
        // changeFirmware() can be asked for: not for a program of two devices, and to only one
        // firmware not without a device.
        CanChangeRole,
        // Its CMakeLists.txt has neither telemetry_program() nor telemetry_device_types(), so a
        // description alone does nothing; and the target to name there: "motorservice".
        NeedsLineRole, CmakeTargetRole,
        // It does not say where Qt and the libraries are on this computer.
        NeedsPresetsRole,
        // One of update, changeFirmware, undo, createPresets is under way.
        BusyRole,
        // What the last of them did here: updated, works-with-any, works-with-only, undone,
        // presets-created; empty for nothing yet. It goes when the row's state changes by itself.
        SaidRole,
        // Why it did not: {what: update, change, undo or presets, state, ...facts}, empty when it did.
        // state is one of failures(); nothing was changed then.
        FailedRole,
        // Undo can put the old file back: "update", "any" or "only", what it takes back; empty when
        // there is nothing. undoBlocked: somebody else has changed the file since.
        UndoRole, UndoBlockedRole
    };
    OwnPrograms(ProgramSource* source, ProgramNeeds* needs, ProgramMemory* memory, QObject* parent = nullptr,
                ProgramScripts::Ask ask = {});

    bool active() const { return active_; }
    void setActive(bool active);
    int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : int(programs_.size()); }
    int count() const { return int(programs_.size()); }
    int changedCount() const;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    // The row as a map by the names of the roles.
    Q_INVOKABLE QVariantMap get(int row) const;
    Q_INVOKABLE int rowOf(const QString& folder) const;
    QVariantMap answer() const { return answer_; }
    bool asking() const { return asking_; }
    Q_INVOKABLE static QStringList states();
    Q_INVOKABLE static QStringList failures();
    Q_INVOKABLE static QStringList answers();

    // Looks at every program again, as when the window comes to the front.
    Q_INVOKABLE void check();
    // Puts the description of the device there is now into the program.
    Q_INVOKABLE void update(int row);
    // Works with only the firmware there is now, or with any: puts the description there, or
    // deletes it. The question before it is the window's.
    Q_INVOKABLE void changeFirmware(int row, bool only);
    Q_INVOKABLE void undo(int row);
    Q_INVOKABLE void createPresets(int row);
    // "Add a program…", "Find it…": the folder as a dialog gives it. answered() follows.
    Q_INVOKABLE void add(const QUrl& folder);
    Q_INVOKABLE void find(int row, const QUrl& folder);
    // Off the list; its folder stays as it is.
    Q_INVOKABLE void remove(int row);
    // A program just made: it goes first.
    void addCreated(const QString& folder, const QString& name, const QString& device, const QString& firmware);
Q_SIGNALS:
    void changed();
    void answered();
public:
    // One program as its thread left it; only OwnPrograms.cpp looks inside.
    struct Program;
private:
    // A question or a change, run in the program's own thread.
    struct Task;
    struct Outcome;
    using Ref = std::shared_ptr<Program>;
    static Outcome work(const Task& task);
    void load();
    void look(const Ref& program);
    void run(const Ref& program, Task task);
    void take(const Ref& program, const Outcome& outcome);
    void inspect(const QUrl& folder, const QString& moved);
    void store(const Ref& program);
    void watchSlow();
    void tell(const Ref& program);
    int indexOf(const Ref& program) const { return int(programs_.indexOf(program)); }
    QList<Ref> programs_;
    ProgramSource* source_;
    ProgramNeeds* needs_;
    ProgramMemory* memory_;
    ProgramScripts::Ask ask_;
    bool active_ = false, asking_ = false;
    int asked_ = 0; // the last folder asked for
    QVariantMap answer_;
    QTimer slowTimer_;
};
} // namespace telemetry_client
#endif
