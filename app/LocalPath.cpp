// Links and names past MAX_PATH, for every local path the client keeps. MIT.
#include "LocalPath.hpp"

#include <QtCore/QDir>
#include <QtCore/QFileInfo>

namespace telemetry_client {
bool linkedComponent(const QString& path)
{
    auto current = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    for (;;) {
        const QFileInfo info(current);
        if (info.isSymbolicLink() || info.isJunction() || info.isShortcut() || info.isAlias())
            return true;
        const auto parent = info.absolutePath();
        if (parent == current)
            return false;
        current = parent;
    }
}

// Qt's own file APIs reach past MAX_PATH because Qt hands Windows an
// extended-length name (\\?\C:\... or \\?\UNC\server\share\...). SQLite opens
// the name it is given, so a plain one fails once the database, or the -wal,
// -shm or -journal name SQLite makes by appending to it, passes 260
// characters. QLockFile creates its file under the extended name but deletes
// it under the plain one, so past MAX_PATH it leaves the lock behind and the
// next owner - a project's, or a recording's - finds it taken; given the
// extended name, it deletes what it made. The path must be absolute and clean:
// Windows does not normalise a name with this prefix. Always, not only when
// long: one spelling for every caller, as Qt's own, rather than a threshold
// that a suffix would make easy to get wrong by a few characters.
QString extendedLengthPath(const QString& path)
{
#ifdef Q_OS_WIN
    const auto native = QDir::toNativeSeparators(QDir::cleanPath(QFileInfo(path).absoluteFilePath()));
    if (native.startsWith(QLatin1String("\\\\")))
        return QStringLiteral("\\\\?\\UNC\\") + native.mid(2);
    return QStringLiteral("\\\\?\\") + native;
#else
    return path;
#endif
}
} // namespace telemetry_client
