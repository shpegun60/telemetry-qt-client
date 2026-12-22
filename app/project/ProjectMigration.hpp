// Projects from before the project file: a folder with .telemetry/project.json.
// Opening one converts it to a .tproj, once. Everything that knows the older
// form lives here, so it can be removed as one file. MIT.
#ifndef TELEMETRY_CLIENT_PROJECT_MIGRATION_HPP
#define TELEMETRY_CLIENT_PROJECT_MIGRATION_HPP
#pragma once

#include <QtCore/QString>

namespace telemetry_client::migration {
// The folder of an older project from its manifest's path
// (<folder>/.telemetry/project.json), else empty.
QString folderOfManifest(const QString& path);
// Whether folder holds an older project: its .telemetry/project.json.
bool holdsOlderProject(const QString& folder);
// The older project's name: its display alias, else its folder's name.
QString olderName(const QString& folder);
// The name its .tproj gets: the older name without the characters a file
// name cannot hold, followed by .tproj.
QString convertedFileName(const QString& folder);
// Converts the older project in root, whose project lock the caller holds:
// reads the version 1 manifest, writes <name>.tproj, reads it back and compares,
// and only then removes the manifest. Returns the .tproj's path, or empty with
// error and nothing removed. Running it again after any interruption is safe.
QString convert(const QString& root, QString& error);
// A conversion interrupted after its .tproj was published left the manifest:
// the .tproj is the project now, and the manifest goes.
void finishInterrupted(const QString& root);
} // namespace telemetry_client::migration
#endif
