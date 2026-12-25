// What a serial connection says when it does not work: each kind of failure in
// one sentence or two, what happened first and what to do next. MIT.
#ifndef TELEMETRY_CLIENT_SERIAL_PORT_WORDS_HPP
#define TELEMETRY_CLIENT_SERIAL_PORT_WORDS_HPP
#pragma once

#include "Port.hpp"

#include <QtCore/QCoreApplication>

namespace telemetry_client::serial {
class PortWords {
    Q_DECLARE_TR_FUNCTIONS(telemetry_client::serial::PortWords)
public:
    // "115,200": grouped the same on every computer, since it is in the
    // connection's label, which is how Recent knows a target again.
    static QString rate(qint32 baud);
    static QString failure(const PortProblem& problem, const QString& port, qint32 baud);
    // The port is open and nothing came back.
    static QString noAnswer(const QString& port, qint32 baud);
    // Something came back that is no Telemetry reply.
    static QString notTelemetry(const QString& port, qint32 baud);
    // A connected device stopped answering. The transport's own text for it is
    // this and "exchange timed out".
    static QString stoppedAnswering(const QString& port);
    // The same, found by a request that was not answered in its time.
    static QString fellSilent(const QString& port);
    // It answered as a Telemetry device before, and now with something else.
    static QString wrongAnswer(const QString& port);
    // The port took only a part of a request.
    static QString notSent(const QString& port);
    static QString tooLarge(std::size_t frameBytes);
};
} // namespace telemetry_client::serial
#endif
