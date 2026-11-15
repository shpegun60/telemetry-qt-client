// Local paths as the client checks and hands them on: one place for links and
// for names past MAX_PATH. MIT.
#ifndef TELEMETRY_CLIENT_LOCAL_PATH_HPP
#define TELEMETRY_CLIENT_LOCAL_PATH_HPP
#pragma once

#include <QtCore/QString>

namespace telemetry_client {
// Whether path, or any folder above it, is a symbolic link, a junction, a
// shortcut or an alias: projects, imports and recordings never pass one.
bool linkedComponent(const QString& path);

// A project may lie deeper than Windows' MAX_PATH (260). Qt's file APIs reach
// it; SQLite and QLockFile's unlock need this name (LocalPath.cpp says why).
// Hand it only to SQLite and QLockFile; show and compare the plain path.
QString extendedLengthPath(const QString& path);
} // namespace telemetry_client
#endif
