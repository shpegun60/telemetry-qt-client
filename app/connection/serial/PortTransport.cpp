// The serial profile over PortLink. MIT.
#include "PortTransport.hpp"
#include "LineFramer.hpp"
#include "PortWords.hpp"

#include <integration/qt/SerialTransport.hpp>
#include <telemetry/type/WireTypes.hpp>
#include <wire/EncodedWire.hpp>

#include <algorithm>
#include <limits>

namespace telemetry_client::serial {
namespace {
namespace qt = telemetry::integration::qt;
namespace profile = telemetry::integration::serial;
namespace encoded = telemetry::protocol::encoded;

// The transport's deadline behind answer_, for the case the timer is late.
constexpr int backstopMs = 1000;

qt::LinkTransport::Options options(const QString& port, qint32 baud)
{
    qt::LinkTransport::Options options;
    options.discoveryTimeoutMs = PortTransport::discoveryMs(baud);
    options.deviceListsProfiles = true;
    // What the device still sends to the connection before is dropped.
    options.sharedLine = true;
    // The transport's text for a lost exchange is this and " exchange timed out".
    options.medium = PortWords::stoppedAnswering(port);
    const auto wrong = PortWords::notTelemetry(port, baud);
    options.texts.discoveryTimeout = PortWords::noAnswer(port, baud);
    options.texts.unsolicitedResource = wrong;
    options.texts.resourceNotAtBoundary = wrong;
    options.texts.invalidDiscoveryReply = wrong;
    // Sent once the device was found out: it was one until then.
    options.texts.invalidEncodedReply = PortWords::wrongAnswer(port);
    const auto unsent = PortWords::notSent(port);
    options.texts.resourceWriteRefused = unsent;
    options.texts.frameWriteRefused = unsent;
    return options;
}
} // namespace

PortTransport::PortTransport(const PortSystem& system, const QString& port, qint32 baud, QObject* parent)
    : LinkTransport(std::make_unique<PortLink>(system.make, port, baud), std::make_unique<LineFramer>(),
                    options(port, baud), parent),
      port_(port), baud_(baud)
{
    answer_.setSingleShot(true);
    // A coarse timer may be 5 % late: 1.5 s at 30 s, past the request's limit.
    answer_.setTimerType(Qt::PreciseTimer);
    connect(&answer_, &QTimer::timeout, this, [this] {
        if (ready() || filesOnly()) {
            if (!heard_)
                reportLater(PortWords::fellSilent(port_));
        } else if (!discoveredPaths().isEmpty()) {
            // It listed its files, so it is one: whatever came since, or did
            // not, the port and the baud rate are right.
            reportLater(PortWords::fellSilent(port_));
        } else {
            reportLater(heard_ ? PortWords::notTelemetry(port_, baud_) : PortWords::noAnswer(port_, baud_));
        }
    });
    auto& device = link().device();
    connect(&device, &QIODevice::readyRead, this, [this] {
        heard_ = true;
        // The transport has read this before us, and closes itself at an answer
        // it cannot take. Its words for that are of a stranger's; a device
        // whose files are listed is none.
        if (discovering_ && locallyQuiescent() && !discoveredPaths().isEmpty())
            reportLater(PortWords::wrongAnswer(port_));
    });
    // A request of the discovery went out: its answer is due.
    connect(&device, &QIODevice::bytesWritten, this, [this, &device] {
        if (device.bytesToWrite() == 0 && !ready() && !filesOnly())
            answer_.start(lineMs(1, profile::maxBodyBytes));
    });
    // The descriptor is in, or there is none to have: the discovery is over.
    const auto found = [this] {
        discovering_ = false;
        answer_.stop();
    };
    connect(this, &LinkTransport::descriptorReceived, this, found);
    connect(this, &LinkTransport::filesOnlyReached, this, found);
    connect(this, &LinkTransport::transportError, &answer_, &QTimer::stop);
    connect(this, &LinkTransport::packetReceived, &answer_, &QTimer::stop);
}

void PortTransport::open(qt::Opening opening)
{
    heard_ = false;
    discovering_ = true;
    discover(opening);
}

void PortTransport::close()
{
    answer_.stop();
    discovering_ = false;
    LinkTransport::close();
}

void PortTransport::setTimeout(int milliseconds) noexcept
{
    timeoutMs_ = std::clamp(milliseconds, 0, 60000);
    LinkTransport::setTimeout(milliseconds);
}

bool PortTransport::stage(telemetry::client::Packet packet)
{
    limitMs_ = packet.timeoutMs;
    return LinkTransport::stage(std::move(packet));
}

bool PortTransport::sendStaged()
{
    if (!LinkTransport::sendStaged())
        return false;
    heard_ = false;
    if (limitMs_ > 2 * quint32(earlierMs))
        answer_.start(int(std::min(limitMs_, quint32(std::numeric_limits<int>::max()))) - earlierMs);
    return true;
}

QString PortTransport::refusal(const telemetry::client::Packet& packet) const
{
    return packetTimeoutMs(packet) == 0 ? PortWords::tooLarge(profile::maxBodyBytes) : QString{};
}

int PortTransport::discoveryMs(qint32 baud) noexcept
{
    constexpr qint64 replies = telemetry::Limits::maxDescriptorBytes / profile::maxBodyBytes + 1;
    const qint64 each = qt::SerialTransport::exchangeTimeoutMs(profile::maxBodyBytes, profile::maxBodyBytes, quint32(baud), answerMs);
    return int(std::clamp<qint64>(replies * each, 1, std::numeric_limits<int>::max()));
}

int PortTransport::lineMs(std::size_t requestBytes, std::size_t replyBytes) const noexcept
{
    if (timeoutMs_ != 0)
        return timeoutMs_;
    return std::max(1, int(qt::SerialTransport::exchangeTimeoutMs(requestBytes, replyBytes, quint32(baud_), answerMs)));
}

int PortTransport::discoveryExchangeTimeoutMs(std::size_t requestBytes) const noexcept
{
    return lineMs(requestBytes, profile::maxBodyBytes) + backstopMs;
}

int PortTransport::packetTimeoutMs(const telemetry::client::Packet& packet) const noexcept
{
    auto reply = profile::maxBodyBytes;
    // An Encoded request says how large its reply is; a Resource one may fill the frame.
    if (packet.reply == telemetry::client::ReplyFrame::Encoded) {
        const auto parsed = encoded::parse(packet.bytes);
        if (!parsed || parsed.header.reply ||
            parsed.header.expectedResponseBytes > profile::maxBodyBytes - encoded::headerBytes)
            return 0;
        reply = encoded::headerBytes + parsed.header.expectedResponseBytes;
    }
    return packet.bytes.size() > profile::maxBodyBytes ? 0 : lineMs(packet.bytes.size(), reply);
}
} // namespace telemetry_client::serial
