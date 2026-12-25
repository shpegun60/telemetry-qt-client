// Writes the copy under the project's .telemetry/models and finds the newest one there. MIT.
#include "DeviceModelCopy.hpp"

#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>

namespace telemetry_client {
DeviceModelCopy::DeviceModelCopy(telemetry::integration::qt::ConnectionSession* connection, QObject* parent)
    : QObject(parent), connection_(connection)
{
}

QString DeviceModelCopy::modelsFolder(const QString& projectRoot)
{
    return projectRoot.isEmpty() ? QString() : QDir(projectRoot).filePath(QStringLiteral(".telemetry/models"));
}

QString DeviceModelCopy::keep(const QString& projectRoot, const QString& deviceName)
{
    using State = telemetry::integration::qt::ConnectionSession::ModbusMapState;
    const auto storage = connection_ && connection_->ready() ? connection_->storage() : nullptr;
    if (!storage || storage->descriptor.isEmpty())
        return tr("no device is connected");
    auto name = deviceName.trimmed();
    for (const auto refused = QStringLiteral("<>:\"/\\|?*"); const QChar c : refused)
        name.replace(c, QLatin1Char('_'));
    // What Windows also refuses in a folder name: control characters, a name
    // ending in a dot or a space, and its device names (COM3, NUL, ...).
    for (QChar& c : name)
        if (c.unicode() < 0x20) c = QLatin1Char('_');
    while (name.endsWith(QLatin1Char('.')) || name.endsWith(QLatin1Char(' ')))
        name.chop(1);
    {
        static const QRegularExpression deviceName(QStringLiteral("^(CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9])(\\..*)?$"),
                                                   QRegularExpression::CaseInsensitiveOption);
        if (deviceName.match(name).hasMatch()) name.prepend(QLatin1Char('_'));
    }
    if (projectRoot.isEmpty() || name.isEmpty())
        return tr("no project or no device name");
    if (name.startsWith(QLatin1Char('.')))
        return tr("a device named %1 can't have a folder of that name").arg(name);
    const auto folder = QDir(modelsFolder(projectRoot)).filePath(name);
    const auto state = connection_->modbusMapState();
    auto map = state == State::Known ? connection_->modbusMap() : QByteArray();
    if (state != State::Known) {
        // The map is still being read, or cannot be, or the device has none:
        // there is nothing to put in the place of an earlier copy. One that
        // cannot be read is left where it is, with its descriptor.
        QFile previous(QDir(folder).filePath(QStringLiteral("telemetry/modbus.bin")));
        if (previous.exists()) {
            const auto bytes = previous.open(QIODevice::ReadOnly) ? previous.readAll() : QByteArray();
            if (!previous.isOpen() || previous.error() != QFileDevice::NoError || bytes.size() != previous.size())
                return tr("the earlier copy can't be read and is left as it is: %1: %2")
                    .arg(QDir::toNativeSeparators(previous.fileName()), previous.errorString());
            // One the device no longer has a map for goes (keep).
            if (state != State::Absent)
                map = bytes;
        }
    }
    QString error;
    if (!telemetry::ux::ModbusMapFile::keep(folder, storage->descriptor, map, error))
        return error;
    if (map_.folder() == folder)
        map_.reload();
    return {};
}

void DeviceModelCopy::findLatest(const QString& projectRoot)
{
    QString newest;
    QDateTime when;
    if (!projectRoot.isEmpty()) {
        const auto folders = QDir(modelsFolder(projectRoot)).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const auto& folder : folders) {
            const QFileInfo map(QDir(folder.absoluteFilePath()).filePath(QStringLiteral("telemetry/modbus.bin")));
            if (map.exists() && (newest.isEmpty() || map.lastModified() > when)) {
                newest = folder.absoluteFilePath();
                when = map.lastModified();
            }
        }
    }
    map_.setDeviceName(newest.isEmpty() ? QString() : QFileInfo(newest).fileName());
    if (map_.folder() == newest)
        map_.reload();
    else
        map_.setFolder(newest);
}
} // namespace telemetry_client
