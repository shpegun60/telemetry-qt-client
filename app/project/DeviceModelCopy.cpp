// Writes the copy under the project's .telemetry/models and finds the newest one there. MIT.
#include "DeviceModelCopy.hpp"
#include "device/DeviceNaming.hpp"

#include <Telemetry/UX/DeviceHere.hpp>
#include <Telemetry/UX/SameDevice.hpp>

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QLocale>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>

namespace telemetry_client {
namespace {
QString mapOf(const QString& folder) { return QDir(folder).filePath(QStringLiteral("telemetry/modbus.bin")); }
QString noteOf(const QString& folder) { return QDir(folder).filePath(QStringLiteral("kept.json")); }

// Why it was not written; "" when it was.
QString write(const KeptMapNote& note, const QString& path)
{
    const QJsonObject said{{QStringLiteral("format"), 1}, {QStringLiteral("id"), note.id}, {QStringLiteral("name"), note.name},
                           {QStringLiteral("keepsName"), note.keeps}, {QStringLiteral("place"), note.place},
                           {QStringLiteral("when"), note.when.toUTC().toString(Qt::ISODate)}};
    const auto bytes = QJsonDocument(said).toJson();
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit())
        return {};
    return DeviceModelCopy::tr("%1 cannot be written: %2").arg(QDir::toNativeSeparators(path), file.errorString());
}
} // namespace

KeptMapNote KeptMapNote::of(const QString& folder)
{
    KeptMapNote note;
    if (QFile file(noteOf(folder)); file.size() < 64 * 1024 && file.open(QIODevice::ReadOnly)) {
        const auto said = QJsonDocument::fromJson(file.readAll()).object();
        note = {said.value(QStringLiteral("id")).toString(), said.value(QStringLiteral("name")).toString(),
                said.value(QStringLiteral("place")).toString(),
                QDateTime::fromString(said.value(QStringLiteral("when")).toString(), Qt::ISODate).toLocalTime(),
                said.value(QStringLiteral("keepsName")).toBool()};
        if (note.when.isValid() && !(note.id.isEmpty() && note.place.isEmpty()))
            return note;
    }
    // "Pump 3 [1D003F00]", "Serial COM6", "TCP 192.168.1.10 port 5577"; anything else is a name.
    static const QRegularExpression known(QStringLiteral("^(.+) \\[([^\\]]+)\\]$")), serial(QStringLiteral("^Serial (.+)$")),
        tcp(QStringLiteral("^TCP (.+) port (\\d+)$"));
    const auto called = QFileInfo(folder).fileName();
    note = {};
    note.when = QFileInfo(mapOf(folder)).lastModified();
    if (const auto one = known.match(called); one.hasMatch()) {
        note.name = one.captured(1);
        note.id = one.captured(2);
    } else if (const auto port = serial.match(called); port.hasMatch()) {
        note.place = port.captured(1);
    } else if (const auto address = tcp.match(called); address.hasMatch()) {
        note.place = address.captured(1) + QLatin1Char(':') + address.captured(2);
    } else {
        note.name = called;
    }
    return note;
}

QString KeptMapNote::called() const
{
    return telemetry::ux::DeviceSaid{.id = id, .name = name, .keeps = keeps}.words();
}

QString KeptMapNote::words(const QString& sign, const QDateTime& now) const
{
    const auto day = when.date();
    const auto at = day == now.date() ? DeviceModelCopy::tr("at %1").arg(when.toString(QStringLiteral("HH:mm")))
                                      : DeviceModelCopy::tr("on %1").arg(QLocale::c().toString(day, day.year() == now.date().year()
                                            ? QStringLiteral("d MMMM") : QStringLiteral("d MMMM yyyy")));
    const auto whose = sign.isEmpty() ? called() : called() + QLatin1Char(' ') + sign;
    return place.isEmpty() || !id.isEmpty() ? DeviceModelCopy::tr("%1, as it was %2").arg(whose, at)
                                            : DeviceModelCopy::tr("what was on %1 %2").arg(place, at);
}

KeptModbusMap::KeptModbusMap()
{
    connect(&file_, &telemetry::ux::ModbusMapFile::changed, this, &KeptModbusMap::changed);
}

void KeptModbusMap::setNaming(DeviceNaming* naming)
{
    naming_ = naming;
    connect(naming, &DeviceNaming::changed, this, [this] {
        name();
        Q_EMIT changed();
    });
    name();
}

QString KeptModbusMap::sign() const
{
    return naming_ ? naming_->signOf({.id = note_.id, .name = note_.name, .keeps = note_.keeps}) : QString();
}

void KeptModbusMap::name()
{
    file_.setDeviceName(folder().isEmpty() ? QString() : note_.words(sign()));
}

void KeptModbusMap::note()
{
    note_ = folder().isEmpty() ? KeptMapNote{} : KeptMapNote::of(folder());
    name();
}

void KeptModbusMap::setFolder(const QString& folder)
{
    if (folder == file_.folder()) {
        reload();
        return;
    }
    file_.setFolder(folder);
    note();
    Q_EMIT changed();
}

void KeptModbusMap::reload()
{
    note();
    file_.reload();
}

QString KeptModbusMap::words() const
{
    return folder().isEmpty() ? QString() : note_.words(sign(), QDateTime::currentDateTime());
}

QString KeptModbusMap::exportName(const QString& format) const
{
    return modbusFileName(note_.id.isEmpty() && !note_.place.isEmpty() ? note_.place : note_.called(), sign(), note_.when.date(), format);
}

QString modbusFileName(const QString& whose, const QString& sign, const QDate& day, const QString& format)
{
    static const QRegularExpression refused(QStringLiteral("[^\\p{L}\\p{M}\\p{N}._-]+")), edges(QStringLiteral("^[-.]+|[-.]+$"));
    auto name = (sign.isEmpty() ? whose : whose + QLatin1Char('-') + sign).toLower();
    name.replace(refused, QStringLiteral("-")).remove(edges);
    return QStringLiteral("%1-modbus-%2.%3").arg(name.isEmpty() ? QStringLiteral("device") : name.left(100), day.toString(Qt::ISODate),
                                                 format == QLatin1String("csv") ? QStringLiteral("csv") : QStringLiteral("xlsx"));
}

ConnectedModbusMap::ConnectedModbusMap(telemetry::ux::ModbusMap* map, telemetry::integration::qt::ConnectionSession* connection, DeviceNaming* naming)
    : map_(map), connection_(connection), naming_(naming)
{
    connect(map, &telemetry::ux::ModbusMap::changed, this, &ConnectedModbusMap::changed);
    connect(naming, &DeviceNaming::changed, this, &ConnectedModbusMap::changed);
}

QString ConnectedModbusMap::exportName(const QString& format) const
{
    return modbusFileName(telemetry::ux::deviceHere(*connection_).words(), naming_->sign(), QDate::currentDate(), format);
}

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
        QFile previous(mapOf(folder));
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
    // An earlier copy that stays keeps its note, and its day.
    if (map.isEmpty()) {
        QFile::remove(noteOf(folder));
    } else if (state == State::Known) {
        const auto target = connection_->target();
        error = write({connection_->deviceId(), connection_->deviceName(), target.mid(target.indexOf(QLatin1Char(':')) + 1),
                       QDateTime::currentDateTime(), connection_->keepsName()}, noteOf(folder));
    }
    if (map_.folder() == folder)
        map_.reload();
    return error;
}

void DeviceModelCopy::findLatest(const QString& projectRoot)
{
    QString newest;
    QDateTime when;
    if (!projectRoot.isEmpty()) {
        const auto folders = QDir(modelsFolder(projectRoot)).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const auto& folder : folders) {
            if (!QFileInfo::exists(mapOf(folder.absoluteFilePath())))
                continue;
            if (const auto kept = KeptMapNote::of(folder.absoluteFilePath()).when; newest.isEmpty() || kept > when) {
                newest = folder.absoluteFilePath();
                when = kept;
            }
        }
    }
    map_.setFolder(newest);
}
} // namespace telemetry_client
