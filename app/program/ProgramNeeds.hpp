// What a Qt program needs on this computer: Python, Qt, the libraries, and Qt Creator beside. MIT.
#ifndef TELEMETRY_CLIENT_PROGRAM_NEEDS_HPP
#define TELEMETRY_CLIENT_PROGRAM_NEEDS_HPP
#pragma once

#include "../AskApart.hpp"

#include <QtCore/QByteArray>
#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtCore/QVariantList>
#include <QtCore/QVariantMap>
#include <functional>

namespace telemetry_client {
class ProgramMemory;

// Where things are looked for on this computer. The folders need not be there.
struct ProgramPlaces {
    // PATH: a Python, cmake, ninja and the compiler may stand there, and a Qt kit's bin.
    QStringList path;
    // Folders a python.exe may be in beside those, as its installer puts them.
    QStringList pythons;
    // Folders that hold Qt versions (C:/Qt), and folders that may hold the libraries: first the one
    // that Install.bat of the library's archive noted for this person, in noteFile().
    QStringList qtRoots, libraries;
    static QString noteFile();
    static ProgramPlaces here();
};

// How a computer is asked, and something on it started: a check stands in for all of it. Each is
// called in a thread of its own.
struct ProgramComputer {
    std::function<ProgramPlaces()> places = &ProgramPlaces::here;
    // Runs a command to its end: its exit code, -1 when it could not be started, and what it printed.
    struct Ran { int code = -1; QByteArray output; };
    std::function<Ran(const QStringList& command, int timeoutMs)> run = &ProgramComputer::runHere;
    // Starts a program that lives on by itself; false when it could not be started.
    std::function<bool(const QStringList& command)> start = &ProgramComputer::startHere;
    // Runs a .bat in a console window of its own, until the window is closed.
    std::function<void(const QStringList& command)> console = &ProgramComputer::consoleHere;
    static Ran runHere(const QStringList& command, int timeoutMs);
    static bool startHere(const QStringList& command);
    static void consoleHere(const QStringList& command);
};

// Looks for each by itself, in threads of their own, and says what is there. Nothing is looked
// for before the first lookAgain(), nothing is installed but by the person in the console window
// that setUpPython() opens, and no variable of the environment is ever changed. GUI-thread owned.
class ProgramNeeds final : public QObject {
    Q_OBJECT
    // The three as the list shows them, python, qt, ux, in this order, each a map:
    //   key       "python", "qt", "ux"
    //   state     one of states(): there; missing; old (only an older one is here); parts
    //             (something of it is not installed); empty until it was looked for
    //   version   "3.13.1", "6.12.0", "1.8.0": of the older one too
    //   needed    the least that is enough: "3.10", "6.12", "1.8"
    //   folder    where it is, as a person knows the place: C:\Qt for C:\Qt\6.12.0\mingw_64
    //   kit       of qt: "MinGW", "GCC", "Clang"
    //   lacks     of parts: Qt6CanvasPainter, Qt6SerialPort, cmake, ninja, compiler; sdk, ux
    //   chosen    the folder the person named last, where nothing fit was found in it
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
    // Each was looked for once at least. Before that nothing is said to be missing.
    Q_PROPERTY(bool known READ known NOTIFY changed)
    Q_PROPERTY(int missingCount READ missingCount NOTIFY changed)
    // All three are there: a program can be made and built.
    Q_PROPERTY(bool complete READ complete NOTIFY changed)
    // A look is under way; slow: for longer than slowMs, so a drive may not answer. What was found
    // before stays shown meanwhile.
    Q_PROPERTY(bool looking READ looking NOTIFY changed)
    Q_PROPERTY(bool slow READ slow NOTIFY changed)
    // qtcreator.exe, empty when there is none. Nothing but opening it needs it.
    Q_PROPERTY(QString creator READ creator NOTIFY changed)
    // The libraries were installed with the serial port; true too while they are not known.
    Q_PROPERTY(bool serial READ serial NOTIFY changed)
    // The console window of setUpPython() is open.
    Q_PROPERTY(bool settingUp READ settingUp NOTIFY changed)
    // For the sheets: python.exe, and folders as the system writes them (those with cmake.exe,
    // ninja.exe and g++.exe in them; the kit with its bin and lib). Empty while unknown.
    Q_PROPERTY(QString python READ python NOTIFY changed)
    Q_PROPERTY(QString qtFolder READ qtFolder NOTIFY changed)
    Q_PROPERTY(QString compilerFolder READ compilerFolder NOTIFY changed)
    Q_PROPERTY(QString cmakeFolder READ cmakeFolder NOTIFY changed)
    Q_PROPERTY(QString ninjaFolder READ ninjaFolder NOTIFY changed)
    Q_PROPERTY(QString librariesFolder READ librariesFolder NOTIFY changed)
    Q_PROPERTY(QString sdkFolder READ sdkFolder NOTIFY changed)
    Q_PROPERTY(QString uxFolder READ uxFolder NOTIFY changed)
    Q_PROPERTY(QString qtVersion READ qtVersion NOTIFY changed)
    Q_PROPERTY(QString sdkVersion READ sdkVersion NOTIFY changed)
    Q_PROPERTY(QString uxVersion READ uxVersion NOTIFY changed)
    // create_project.py and the folder telemetry_codegen as this client carries them.
    Q_PROPERTY(QString createScript READ createScript CONSTANT)
    Q_PROPERTY(QString codegenFolder READ codegenFolder CONSTANT)
public:
    static constexpr int slowMs = 1000;
    explicit ProgramNeeds(ProgramMemory* memory, QObject* parent = nullptr,
                          ProgramComputer computer = {});

    QVariantList rows() const;
    bool known() const { return python_.looked && kits_.looked; }
    int missingCount() const;
    bool complete() const { return known() && missingCount() == 0; }
    bool looking() const { return looksPython_.waiting() || looksKits_.waiting(); }
    bool slow() const { return slow_; }
    QString creator() const { return kits_.creator; }
    bool serial() const { return kits_.serial; }
    bool settingUp() const { return settingUp_; }
    QString python() const { return python_.row.value(QStringLiteral("state")) == QStringLiteral("there") ? python_.program : QString(); }
    QString qtFolder() const { return kits_.qtFolder; }
    QString compilerFolder() const { return kits_.compilerFolder; }
    QString cmakeFolder() const { return kits_.cmakeFolder; }
    QString ninjaFolder() const { return kits_.ninjaFolder; }
    QString librariesFolder() const { return kits_.librariesFolder; }
    QString sdkFolder() const { return kits_.sdkFolder; }
    QString uxFolder() const { return kits_.uxFolder; }
    QString qtVersion() const { return kits_.qtVersion; }
    QString sdkVersion() const { return kits_.sdkVersion; }
    QString uxVersion() const { return kits_.uxVersion; }
    QString createScript() const;
    QString codegenFolder() const;
    Q_INVOKABLE static QStringList states();

    // Looks for all of it again. Asked while a look is under way, once more after it.
    Q_INVOKABLE void lookAgain();
    // "Its folder…": key is "qt" or "ux". A folder above or below the right one is taken as it is
    // meant (C:\Qt, C:\Qt\6.12.0). Kept for the next start when something fit was in it.
    Q_INVOKABLE void choose(const QString& key, const QUrl& folder);
    // "Set it up…": opens the console window that asks before it downloads or installs anything:
    // the SDK's CreateClientCode.bat --python-only. Looks again when it ends. False where there is
    // none to open: only Windows has it.
    Q_INVOKABLE bool setUpPython();
    // Opens CMakeLists.txt of this folder in Qt Creator, and the folder itself in the system's
    // file window. opened() says how it went.
    Q_INVOKABLE void openInCreator(const QString& folder);
    Q_INVOKABLE void showFolder(const QString& folder);

    // What the scripts take of the two: --libraries, and --qt-prefix where the libraries' own note
    // names another kit or none. Empty while either is not there.
    QStringList libraryOptions() const;
Q_SIGNALS:
    void changed();
    // what: "creator" or "folder".
    void opened(const QString& what, const QString& folder, bool done);
private:
    struct Python { bool looked = false; QVariantMap row; QString program; };
    struct Kits {
        bool looked = false, serial = true;
        QVariantMap qt, ux;
        // Whether what was found is in the folder the person named.
        bool qtAsChosen = false, uxAsChosen = false;
        QString creator, qtFolder, compilerFolder, cmakeFolder, ninjaFolder, librariesFolder, sdkFolder, uxFolder,
            qtVersion, sdkVersion, uxVersion;
        QString notedQt; // the kit the libraries' own note names
    };
    static Python findPython(const ProgramComputer& computer);
    static Kits findKits(const ProgramPlaces& places, const QString& chosenQt, const QString& chosenLibraries);
    void lookForPython();
    void lookForKits();
    void began();
    void ended();
    ProgramMemory* memory_;
    ProgramComputer computer_;
    Python python_;
    Kits kits_;
    QString chosenQt_, chosenLibraries_;
    bool remembered_ = false; // what was chosen before was read
    Turns looksPython_{10000}, looksKits_{10000};
    bool againPython_ = false, againKits_ = false, slow_ = false, settingUp_ = false;
    QTimer slowTimer_;
};
} // namespace telemetry_client
#endif
