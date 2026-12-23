// The SDK's serial profile on a line that keeps no connections apart. TCP gives
// every connection its own stream; a serial line only goes on. MIT.
#ifndef TELEMETRY_CLIENT_SERIAL_LINE_FRAMER_HPP
#define TELEMETRY_CLIENT_SERIAL_LINE_FRAMER_HPP
#pragma once

// The SDK builds its CobsFramer into its own SerialTransport and does not
// install the header; the client builds the SDK from its sources and takes it.
#include <integration/serial/CobsFramer.hpp>

#include <QtCore/QByteArray>

namespace telemetry_client::serial {
// Two things follow from that, and both are put right here.
//
// When a connection breaks, the device may still be sending values it was asked
// to push, or a late reply, and the first request of the next connection would
// find them where its own answer belongs. Until the first reply of a connection
// is read, frames of the Encoded protocol - which the client has not spoken yet
// - are the old connection's: dropped.
//
// And the device tells a new connection by its first request, the list of files
// from the start: hearing it, the SDK's DeviceServer drops the session it has.
// The Files panel asks for the same list whenever it refreshes. So the first
// file is kept from the connection's own list, a later list is asked for from
// the second file on, and the first is put back before the reply.
class LineFramer final : public telemetry::integration::link::Framer {
public:
    using Input = telemetry::integration::link::Input;
    using Output = telemetry::integration::link::Output;

    std::size_t maxFrameBytes() const noexcept override { return framer_.maxFrameBytes(); }
    std::size_t maxEncodedBytes(std::size_t bytes) const noexcept override { return framer_.maxEncodedBytes(bytes); }
    std::size_t encode(Input packet, Output out) noexcept override;
    telemetry::integration::link::Feed feed(Input bytes) noexcept override;
    Input frame() const noexcept override;
    void release() noexcept override;
    bool expect(telemetry::integration::link::Expect reply, resource::protocol::Op operation) noexcept override
    {
        return framer_.expect(reply, operation);
    }
    void close() noexcept override;
    void reset() noexcept override;

private:
    enum class List { None, First, Again };
    void readList();

    telemetry::integration::serial::CobsFramer framer_;
    bool fresh_ = true;
    List list_ = List::None; // the request the next reply answers
    QByteArray first_;       // the first file as a list carries it
    QByteArray whole_;       // a reply with the first file put back
};
} // namespace telemetry_client::serial
#endif
