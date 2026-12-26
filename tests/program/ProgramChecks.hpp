// What the checks of "Your own Qt program" share: devices, folders made for a check, waiting. MIT.
#ifndef TELEMETRY_CLIENT_PROGRAM_CHECKS_HPP
#define TELEMETRY_CLIENT_PROGRAM_CHECKS_HPP
#pragma once

#include "program/ProgramScripts.hpp"
#include "program/ProgramSource.hpp"

#include <QtCore/QByteArray>
#include <QtCore/QMap>
#include <QtCore/QMutex>
#include <QtCore/QSemaphore>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QUrl>
#include <functional>
#include <memory>
#include <optional>

namespace program_checks {
void check(bool ok, int line, const char* file, const QString& said = {});
#define CHECK(...) ::program_checks::check(bool(__VA_ARGS__), __LINE__, __FILE__)
#define CHECK_SAID(value, said) ::program_checks::check(bool(value), __LINE__, __FILE__, said)
unsigned failures();
unsigned checks();

// Turns the event loop until it is so; false after the time.
bool await(const std::function<bool()>& done, int timeoutMs = 20000);
void turn(int ms);

// A motor drive with two firmwares, and a pump. 1.4.0 has another range, unit and order of a
// struct's members than 1.3.0, and no Current.
telemetry_client::DescribedDevice drive130(), drive140(), pump();

void write(const QString& path, const QByteArray& bytes);
QByteArray read(const QString& path);
// Every file of a folder with its bytes and its time.
QMap<QString, QPair<QByteArray, qint64>> treeOf(const QString& folder);
// A Qt program for a device, as the script makes one, with this description or none.
void makeProgram(const QString& folder, const QByteArray& description = {});
QUrl url(const QString& path);

// A gate that holds up whoever stands in for a disk or a script, until it is opened.
struct Gate {
    QMutex lock;
    QSemaphore open;
    int asked = 0;
    void pass();
    int count();
};

// The Python the checks run with, for the real script; empty when it was not given.
extern QString python;

void sourceChecks();
void needsChecks();
void makerChecks();
void programsChecks();
void scriptChecks();
void followChecks();
} // namespace program_checks
#endif
