// Old connections' frames, and lists that must not start a new one. MIT.
#include "LineFramer.hpp"

#include <resource/protocol/Packets.hpp>
#include <wire/EncodedWire.hpp>
#include <wire/SubscribeWire.hpp>

#include <algorithm>
#include <array>

namespace telemetry_client::serial {
namespace {
namespace link = telemetry::integration::link;
namespace encoded = telemetry::protocol::encoded;
namespace files = resource::protocol::client;
namespace wire = resource::protocol::wire;

bool listsFromStart(link::Input packet)
{
    std::array<std::byte, wire::listRequestSize> start{};
    return files::makeList(start, 0).written == packet.size() && std::ranges::equal(packet, start);
}
} // namespace

std::size_t LineFramer::encode(Input packet, Output out) noexcept
{
    list_ = List::None;
    if (!listsFromStart(packet))
        return framer_.encode(packet, out);
    if (first_.isEmpty()) {
        list_ = List::First;
        return framer_.encode(packet, out);
    }
    std::array<std::byte, wire::listRequestSize> rest{};
    (void)files::makeList(rest, 1);
    list_ = List::Again;
    return framer_.encode(rest, out);
}

link::Feed LineFramer::feed(Input bytes) noexcept
{
    const auto fed = framer_.feed(bytes);
    if (fed.status != link::Status::Ready)
        return fed;
    const auto frame = framer_.frame();
    const bool pushed = encoded::subscribe::isPush(frame);
    if (fresh_ && (pushed || encoded::parse(frame))) {
        framer_.release();
        return {link::Status::NeedMore, fed.consumed};
    }
    fresh_ = false;
    if (!pushed)
        readList();
    return fed;
}

void LineFramer::readList()
{
    const auto asked = std::exchange(list_, List::None);
    if (asked == List::None)
        return;
    const auto frame = framer_.frame();
    const auto list = files::parseList(frame);
    if (!list || list.response.status != resource::Status::Ok)
        return;
    const auto entries = frame.subspan(frame.size() == 1 ? 1 : wire::chunkReplyHeaderSize);
    if (asked == List::First) {
        if (!list.response.paths.empty())
            first_ = QByteArray(reinterpret_cast<const char*>(entries.data()),
                                qsizetype(sizeof(std::uint16_t) + (*list.response.paths.begin()).size()));
        return;
    }
    // The header's last field counts the bytes of the entries.
    whole_ = QByteArray(reinterpret_cast<const char*>(frame.data()), qsizetype(wire::chunkReplyHeaderSize)) + first_ +
             QByteArray(reinterpret_cast<const char*>(entries.data()), qsizetype(entries.size()));
    const auto count = whole_.size() - qsizetype(wire::chunkReplyHeaderSize);
    whole_[qsizetype(wire::chunkReplyHeaderSize) - 2] = char(count & 0xff);
    whole_[qsizetype(wire::chunkReplyHeaderSize) - 1] = char(count >> 8);
}

link::Input LineFramer::frame() const noexcept
{
    return whole_.isEmpty() ? framer_.frame()
                            : Input{reinterpret_cast<const std::byte*>(whole_.constData()), std::size_t(whole_.size())};
}

void LineFramer::release() noexcept
{
    whole_.clear();
    framer_.release();
}

void LineFramer::close() noexcept
{
    whole_.clear();
    framer_.close();
}

void LineFramer::reset() noexcept
{
    framer_.reset();
    fresh_ = true;
    list_ = List::None;
    first_.clear();
    whole_.clear();
}
} // namespace telemetry_client::serial
