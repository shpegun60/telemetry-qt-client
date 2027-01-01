// In every program of the checks, before its main(): the names that a person gave to devices on this computer are not
// theirs (Telemetry/device-names.json, telemetry::ux::DeviceNames). Each has a list of its own, which is not there
// at first and goes with it. Who starts the client itself does the same (own_names.py of the library's checks). MIT.
#include <QtCore/QByteArray>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>

namespace {
struct OwnNames {
    QString folder;
    OwnNames()
    {
        if (qEnvironmentVariableIsSet("TELEMETRY_DEVICE_NAMES"))
            return;
        folder = QDir::temp().filePath(QStringLiteral("telemetry-names-%1").arg(QCoreApplication::applicationPid()));
        qputenv("TELEMETRY_DEVICE_NAMES", QDir(folder).filePath(QStringLiteral("device-names.json")).toLocal8Bit());
    }
    ~OwnNames()
    {
        if (!folder.isEmpty())
            QDir(folder).removeRecursively();
    }
} const ownNames;
} // namespace
