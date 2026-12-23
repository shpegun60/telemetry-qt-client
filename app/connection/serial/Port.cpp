// The ports of this computer, over Qt Serial Port. MIT.
#include "Port.hpp"

#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QStringList>
#include <QtSerialPort/QSerialPort>
#include <QtSerialPort/QSerialPortInfo>

#include <algorithm>
#include <tuple>

namespace telemetry_client::serial {
namespace {
PortProblem openProblem(const QSerialPort& port, const QString& name)
{
    switch (port.error()) {
    case QSerialPort::DeviceNotFoundError:
        return {PortFault::Absent, {}};
    case QSerialPort::PermissionError: {
        // Windows refuses a second opener so; Linux also refuses who is not in
        // the port's group, which the file's own rights tell apart.
        const QFileInfo file(name);
        if (ownNames == PortNames::Unix && file.exists() && !(file.isReadable() && file.isWritable()))
            return {PortFault::NotPermitted, file.group()};
        return {PortFault::Taken, {}};
    }
    case QSerialPort::UnsupportedOperationError:
        return {PortFault::BadRate, {}};
    default:
        return {PortFault::Failed, port.errorString()};
    }
}

class SystemPort final : public Port {
public:
    SystemPort()
    {
        connect(&port_, &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError error) {
            if (!open_)
                return;
            switch (error) {
            case QSerialPort::NoError:
            case QSerialPort::TimeoutError:
            case QSerialPort::NotOpenError:
                return;
            // A device pulled out: a resource gone, or on Windows, by some
            // drivers, an access refused.
            case QSerialPort::ResourceError:
            case QSerialPort::PermissionError:
            case QSerialPort::DeviceNotFoundError:
                fail({PortFault::Gone, {}});
                return;
            default:
                fail(listed() ? PortProblem{PortFault::Stopped, port_.errorString()}
                              : PortProblem{PortFault::Gone, {}});
            }
        });
    }

    ~SystemPort() override { close(); }

    PortProblem open(const QString& name, qint32 baud) override
    {
        port_.setPortName(name);
        if (!port_.setBaudRate(baud))
            return {PortFault::BadRate, {}};
        if (!port_.setDataBits(QSerialPort::Data8) || !port_.setParity(QSerialPort::NoParity) ||
            !port_.setStopBits(QSerialPort::OneStop) || !port_.setFlowControl(QSerialPort::NoFlowControl) ||
            !port_.open(QIODevice::ReadWrite))
            return openProblem(port_, name);
        const QSerialPortInfo found{port_};
        const QJsonObject identity{
            {QStringLiteral("port"), found.isNull() ? name : found.systemLocation()},
            {QStringLiteral("serialNumber"), found.serialNumber()},
            {QStringLiteral("vendorId"), found.hasVendorIdentifier() ? int(found.vendorIdentifier()) : -1},
            {QStringLiteral("productId"), found.hasProductIdentifier() ? int(found.productIdentifier()) : -1}};
        identity_ = QString::fromUtf8(QJsonDocument(identity).toJson(QJsonDocument::Compact));
        (void)port_.clear();
        open_ = true;
        return {};
    }

    void close() override
    {
        open_ = false;
        if (port_.isOpen())
            port_.close();
    }

    QIODevice& device() override { return port_; }
    QString identity() const override { return identity_; }

private:
    bool listed() const { return !QSerialPortInfo(port_.portName()).isNull(); }
    // Once: a driver may report one loss many times.
    void fail(const PortProblem& problem)
    {
        open_ = false;
        Q_EMIT failed(problem);
    }

    QSerialPort port_;
    QString identity_;
    bool open_ = false;
};
} // namespace

Port::~Port() = default;

PortSystem PortSystem::computer()
{
    return {[] {
                QList<PortEntry> ports;
                for (const auto infos = QSerialPortInfo::availablePorts(); const auto& info : infos) {
                    // The driver's description is often enough ("STMicroelectronics
                    // STLink Virtual COM Port"); the maker is added when it is not in it.
                    QStringList words;
                    if (const auto maker = info.manufacturer().trimmed();
                        !maker.isEmpty() && !info.description().contains(maker, Qt::CaseInsensitive))
                        words += maker;
                    if (const auto description = info.description().trimmed(); !description.isEmpty())
                        words += description;
                    ports.append({ownNames == PortNames::Windows ? portName(info.portName()) : info.systemLocation(),
                                  words.join(QLatin1Char(' ')), info.hasVendorIdentifier()});
                }
                return ports;
            },
            []() -> std::unique_ptr<Port> { return std::make_unique<SystemPort>(); }};
}

QString portName(const QString& typed, PortNames names)
{
    auto name = typed.trimmed();
    if (names == PortNames::Windows) {
        if (name.startsWith(QLatin1StringView("\\\\.\\")))
            name.remove(0, 4);
        return name.toUpper();
    }
    return name.isEmpty() || name.contains(QLatin1Char('/')) ? name : QStringLiteral("/dev/") + name;
}

void sortPorts(QList<PortEntry>& ports)
{
    // COM9 before COM10. Not QCollator: its numeric order is not in every build of Qt.
    const auto key = [](const PortEntry& port) {
        auto letters = port.name.size();
        while (letters > 0 && port.name.at(letters - 1).isDigit())
            --letters;
        return std::tuple(!port.usb, port.name.first(letters), port.name.sliced(letters).toULongLong(), port.name);
    };
    std::sort(ports.begin(), ports.end(), [&](const PortEntry& a, const PortEntry& b) { return key(a) < key(b); });
}
} // namespace telemetry_client::serial
