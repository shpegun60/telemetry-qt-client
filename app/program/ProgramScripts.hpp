// The Python scripts that make a program, carried along with the client, and one question to them. MIT.
#ifndef TELEMETRY_CLIENT_PROGRAM_SCRIPTS_HPP
#define TELEMETRY_CLIENT_PROGRAM_SCRIPTS_HPP
#pragma once

#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QVariantMap>
#include <functional>

namespace telemetry_client {
// What create_project.py answered: a state by its fixed name, its facts, and the words for a
// person at a console. A script that could not be started, broke off or answered with something
// else is `no-answer` with {reason}: what the system or Python said, not made for a window.
struct ProgramAnswer {
    QString state;
    QVariantMap facts;
    QString detail;
};

struct ProgramScripts {
    // The folder own-program beside the program: tools/create_project.py and all it needs. How it
    // comes there: app/CMakeLists.txt.
    static QString folder();
    // Every state create_project.py has, and no-answer. A check holds the list to the script's.
    static QStringList states();
    // Runs create_project.py with these options and --json, to its end. Called in a thread; a
    // check stands in for it.
    using Ask = std::function<ProgramAnswer(const QString& python, const QStringList& options)>;
    static ProgramAnswer ask(const QString& python, const QStringList& options);
    // One line as a Command Prompt or a shell takes it.
    static QString commandLine(const QStringList& words);
};
} // namespace telemetry_client
#endif
