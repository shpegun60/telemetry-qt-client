// The connected device or a file of a description: read apart from the window, counted, named. MIT.
#include "ProgramSource.hpp"
#include "../AskApart.hpp"

#include <integration/qt/ConnectionSession.hpp>
#include <telemetry/runtime/OwnedSchema.hpp>
#include <wire/IdentityWire.hpp>

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <algorithm>
#include <span>
#include <string>

namespace telemetry_client {
namespace runtime = telemetry::runtime;
using telemetry::integration::qt::ConnectionSession;
namespace {
std::span<const std::byte> bytesOf(const QByteArray& bytes)
{
    return {reinterpret_cast<const std::byte*>(bytes.constData()), std::size_t(bytes.size())};
}

QString utf8(std::string_view text)
{
    return QString::fromUtf8(text.data(), qsizetype(text.size()));
}

// Why these bytes are no description, by the names create_project.py has; empty when they are one.
QString refusal(const QByteArray& bytes)
{
    if (const runtime::OwnedSchema schema(bytesOf(bytes)); schema)
        return {};
    // It begins with "TDS" and the format's number, and from 3 on with that number again: 3, 1.
    if (!bytes.startsWith("TDS") || bytes.size() < 8 || bytes[3] < '0' || bytes[3] > '9')
        return QStringLiteral("not-one");
    const auto number = [&](qsizetype at) { return quint8(bytes[at]) | quint8(bytes[at + 1]) << 8; };
    const int major = bytes[3] == '3' ? number(4) : bytes[3] - '0';
    const int minor = bytes[3] == '3' ? number(6) : 0;
    if (major > 99 || minor > 99)
        return QStringLiteral("damaged");
    if (major > 3 || (major == 3 && minor > 1))
        return QStringLiteral("newer");
    return major < 3 || minor < 1 ? QStringLiteral("older") : QStringLiteral("damaged");
}
} // namespace

ProgramSource::ProgramSource(QObject* parent) : QObject(parent) {}

QStringList ProgramSource::states()
{
    return {QStringLiteral("device"), QStringLiteral("undescribed"), QStringLiteral("file"),
            QStringLiteral("not-a-description"), QStringLiteral("none")};
}

QString ProgramSource::state() const
{
    if (file_)
        return file_->why.isEmpty() ? QStringLiteral("file") : QStringLiteral("not-a-description");
    if (!linked_)
        return QStringLiteral("none");
    return connected_.descriptor.isEmpty() ? QStringLiteral("undescribed") : QStringLiteral("device");
}

void ProgramSource::follow(ConnectionSession* connection)
{
    const auto look = [this, connection] {
        const auto storage = connection->ready() ? connection->storage() : nullptr;
        setConnected(connection->ready() || connection->filesOnly(),
                     {storage ? storage->descriptor : QByteArray(), connection->deviceName(), connection->deviceFirmware()});
    };
    connect(connection, &ConnectionSession::stateChanged, this, look);
    connect(connection, &ConnectionSession::identityChanged, this, look);
    look();
}

void ProgramSource::setConnected(bool linked, const DescribedDevice& device)
{
    // The session says "changed" many times in a connection's life.
    const auto now = linked ? device : DescribedDevice();
    if (linked == linked_ && now == connected_)
        return;
    if (now.descriptor != connected_.descriptor)
        connectedCounts_ = count(now.descriptor);
    linked_ = linked;
    connected_ = now;
    Q_EMIT changed();
}

ProgramSource::Counts ProgramSource::count(const QByteArray& descriptor)
{
    using telemetry::descriptor::Category;
    const runtime::OwnedSchema owned(bytesOf(descriptor));
    if (!owned)
        return {};
    const auto& schema = owned.schema();
    Counts found{int(schema.endpoints(Category::Field).size()), int(schema.endpoints(Category::Command).size()),
                 int(schema.endpoints(Category::Service).size()), {}};
    std::string path;
    for (const auto& endpoint : schema.endpoints(Category::Field))
        if (endpoint.capabilities & quint8(telemetry::descriptor::Capability::Writable)) {
            path.resize(schema.endpointPath(endpoint, {}));
            (void)schema.endpointPath(endpoint, path);
            found.writable.insert(utf8(path));
        }
    return found;
}

bool ProgramSource::writable(const QString& path) const
{
    // A member's or an element's path begins with its Field's: "pid/Config.kp", "adc/Gains[2]".
    for (auto end = path.size(); end > 0; end = std::max(path.lastIndexOf(u'.', end - 1), path.lastIndexOf(u'[', end - 1)))
        if (counts().writable.contains(path.first(end)))
            return true;
    return false;
}

ProgramSource::File ProgramSource::read(const QString& path)
{
    File found;
    found.path = path;
    found.why = QStringLiteral("unread");
    QFile file(path);
    if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly))
        return found;
    found.saved = QFileInfo(file).lastModified();
    // A description has some hundred kilobytes at most; a film is not read whole to say that it is none.
    constexpr qint64 most = 64 * 1024 * 1024;
    const auto bytes = file.size() > most ? QByteArray() : file.readAll();
    if (file.error() != QFileDevice::NoError)
        return found;
    found.why = refusal(bytes);
    if (!found.why.isEmpty())
        return found;
    found.device.descriptor = bytes;
    found.counts = count(bytes);
    namespace identity = telemetry::protocol::identity;
    QFile beside(QFileInfo(path).absoluteDir().filePath(QStringLiteral("identity.bin")));
    if (beside.open(QIODevice::ReadOnly)) {
        const auto text = beside.read(qint64(identity::maxBytes) + 1);
        identity::Identity said;
        if (identity::parse(bytesOf(text), said) == identity::Problem::None) {
            found.device.name = utf8(said.name);
            found.device.firmware = utf8(said.firmware);
        }
    }
    return found;
}

void ProgramSource::useFile(const QUrl& file)
{
    const auto path = file.isLocalFile() ? file.toLocalFile() : file.toString();
    if (path.isEmpty())
        return;
    reading_ = true;
    Q_EMIT changed();
    askApart(QStringLiteral("A device's description"), [path] { return read(path); })
        .then(this, [this, number = ++asked_](const File& found) {
            // Another was chosen since, or the device again.
            if (number != asked_)
                return;
            reading_ = false;
            file_ = found;
            Q_EMIT changed();
        });
}

void ProgramSource::useDevice()
{
    if (!file_ && !reading_)
        return;
    ++asked_;
    reading_ = false;
    file_.reset();
    Q_EMIT changed();
}

QString ProgramSource::file() const
{
    return file_ ? QDir::toNativeSeparators(file_->path) : QString();
}

std::optional<DescribedDevice> ProgramSource::device() const
{
    if (shown().descriptor.isEmpty())
        return std::nullopt;
    return shown();
}

void ProgramSource::setLink(const QVariantMap& link)
{
    if (link == link_)
        return;
    link_ = link;
    Q_EMIT changed();
}

bool ProgramSource::overSerial() const
{
    return !file_ && linked_ && link_.value(QStringLiteral("method")) == QStringLiteral("serial");
}

QString ProgramSource::place() const
{
    if (file_ || !linked_)
        return {};
    const auto port = link_.value(QStringLiteral("port")).toString();
    if (overSerial())
        return port;
    const auto host = link_.value(QStringLiteral("host")).toString();
    if (link_.value(QStringLiteral("method")) != QStringLiteral("tcp") || host.isEmpty())
        return {};
    return (host.contains(QLatin1Char(':')) ? QStringLiteral("[%1]:%2") : QStringLiteral("%1:%2")).arg(host, port);
}
} // namespace telemetry_client
