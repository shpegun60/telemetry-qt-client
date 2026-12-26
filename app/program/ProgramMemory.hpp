// What "Your own Qt program" keeps between two starts: one small JSON file of its own. MIT.
#ifndef TELEMETRY_CLIENT_PROGRAM_MEMORY_HPP
#define TELEMETRY_CLIENT_PROGRAM_MEMORY_HPP
#pragma once

#include <QtCore/QJsonObject>
#include <QtCore/QString>
#include <functional>

namespace telemetry_client {
// The programs, the choices made last and the folders of Qt and the libraries, in one file that
// every window of the program shares; beside it a folder of the same name for the bytes that
// Undo puts back. A change is made to the file as it is at that moment, never to a copy read
// earlier. Without a file everything stays in memory. The file lies with this person's settings
// on this computer, and is small: it is read and written where it is asked for, as the recent
// projects are. GUI-thread owned.
class ProgramMemory final {
public:
    explicit ProgramMemory(const QString& file = {});
    QString file() const { return file_; }
    // Where the bytes for Undo and the device's description lie; empty without a file. Not made
    // before something is put there.
    QString folder() const;
    // As the file has it now; what this window holds where it cannot be read.
    QJsonObject read();
    // False when the file could not be written: the change then lives in this window alone.
    bool change(const std::function<void(QJsonObject& all)>& change);
private:
    QString file_;
    QJsonObject held_;
};
} // namespace telemetry_client
#endif
