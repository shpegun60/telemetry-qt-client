// The emulated device at the far end of a serial line, as the board's firmware
// serves it: whole COBS frames of at most 2048 bytes, the SDK's profile files,
// the device's own files, and pushed values when asked. MIT.
#ifndef TELEMETRY_CLIENT_TESTS_SERIAL_PEER_HPP
#define TELEMETRY_CLIENT_TESTS_SERIAL_PEER_HPP
#pragma once

#include "Device.hpp"

#include <QtCore/QIODevice>
#include <QtCore/QObject>
#include <QtCore/QString>
#include <memory>

namespace telemetry_client::checks {
// What comes of a reply once the device goes wrong.
enum class Fault { Missing, Damaged, Wrong }; // Wrong: a whole frame, and no reply

struct PeerOptions {
    bool pushes = false; // lists subscribe.bin
    // How long each request waits for its reply, as a slow setter would do.
    int replyAfterMs = 0;
    // The device goes wrong after this many replies, never by default.
    int goodReplies = -1;
    Fault fault = Fault::Missing;
    emulator::Profile profile = emulator::Profile::Basic;
};

// Lives on the thread of the line given to it, and serves until destroyed. The
// values are emulator::device()'s; its Counter goes on ten times a second.
class SerialPeer final : public QObject {
    Q_OBJECT
public:
    SerialPeer(QIODevice& line, PeerOptions options, QObject* parent = nullptr);
    ~SerialPeer() override;
    quint64 requests() const;
    quint64 pushes() const;
    void setReplyAfter(int milliseconds);
    // A whole frame that nobody asked for and that is no message.
    void sendStray();

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};
} // namespace telemetry_client::checks
#endif
