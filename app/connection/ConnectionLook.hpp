// The device that went, looked for again. MIT.
#ifndef TELEMETRY_CLIENT_CONNECTION_LOOK_HPP
#define TELEMETRY_CLIENT_CONNECTION_LOOK_HPP
#pragma once

#include <Telemetry/UX/LookAgain.hpp>
#include <Telemetry/UX/SessionProblems.hpp>

namespace telemetry_client {
// When it is asked for again is the UX library's, as in a program of one's own (TelemetrySession.reconnect); with what
// method and settings is ConnectionController's. Problems says of the lost connection that it is tried again.
class ConnectionLook final : public telemetry::ux::LookAgain {
    Q_OBJECT
public:
    using LookAgain::LookAgain;
    void follow(telemetry::ux::SessionProblems* problems)
    {
        problems_ = problems;
        connect(this, &LookAgain::lookingChanged, problems, [this, problems] {
            problems->setTryingEvery(looking() ? telemetry::ux::SessionProblems::tryingApart : 0);
        });
    }
    // Of a device that comes and goes the Log has one line, which counts: no other is written for each time.
    Q_INVOKABLE bool repeats() const { return problems_ && problems_->repeats(); }

private:
    QPointer<telemetry::ux::SessionProblems> problems_;
};
} // namespace telemetry_client
#endif
