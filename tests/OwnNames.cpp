// In every program of the checks, before its main(): the names that a person gave to devices on this computer are not
// theirs (Telemetry/device-names.json, telemetry::ux::DeviceNames), and neither are the descriptions that his programs
// have read (TelemetrySession.descriptionFolder). Each has a list of its own, which is not there at first and goes with
// it, and keeps no description, or a second one would read fewer bytes of its device than the first. Who starts the
// client itself does the same (own_names.py of the library's checks). MIT.
#include <QtCore/QByteArray>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>

namespace {
struct OwnNames {
    QString folder;
    OwnNames()
    {
        const bool named = qEnvironmentVariableIsSet("TELEMETRY_DEVICE_NAMES"), kept = qEnvironmentVariableIsSet("TELEMETRY_DESCRIPTIONS");
        if (named && kept)
            return;
        folder = QDir::temp().filePath(QStringLiteral("telemetry-names-%1").arg(QCoreApplication::applicationPid()));
        if (!named)
            qputenv("TELEMETRY_DEVICE_NAMES", QDir(folder).filePath(QStringLiteral("device-names.json")).toLocal8Bit());
        if (kept)
            return;
        // A file, where no folder can be made. An empty variable says the same, and is none on Windows.
        QFile none(QDir(folder).filePath(QStringLiteral("no-descriptions")));
        if (QDir().mkpath(folder) && none.open(QIODevice::WriteOnly))
            qputenv("TELEMETRY_DESCRIPTIONS", none.fileName().toLocal8Bit());
    }
    ~OwnNames()
    {
        if (!folder.isEmpty())
            QDir(folder).removeRecursively();
    }
} const ownNames;
} // namespace
