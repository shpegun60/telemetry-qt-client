// The SDK's serial profile, with a list of the files that no device takes for a
// new connection. MIT.
#ifndef TELEMETRY_CLIENT_SERIAL_LINE_FRAMER_HPP
#define TELEMETRY_CLIENT_SERIAL_LINE_FRAMER_HPP
#pragma once

// The SDK builds its CobsFramer into its own SerialTransport and does not
// install the header; the client builds the SDK from its sources and takes it.
#include <integration/serial/CobsFramer.hpp>

#include <QtCore/QByteArray>

namespace telemetry_client::serial {
// A serial line keeps no connections apart, and a firmware built with an SDK
// before 1.1.0 tells a new one by its first request, the list of files from the
// start: hearing it, the device drops the session it has. The Files panel asks
// for the same list whenever it refreshes. So the first file is kept from the
// connection's own list, a later list is asked for from the second file on, and
// the first is put back before the reply.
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
    List list_ = List::None; // the request the next reply answers
    QByteArray first_;       // the first file as a list carries it
    QByteArray whole_;       // a reply with the first file put back
};
} // namespace telemetry_client::serial
#endif
