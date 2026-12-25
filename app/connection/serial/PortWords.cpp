// The words of a serial connection's failures. The header's chip shows the
// first 57 characters, so each says what is wrong before what to do. MIT.
#include "PortWords.hpp"

#include <QtCore/QLocale>

namespace telemetry_client::serial {
QString PortWords::rate(qint32 baud)
{
    return QLocale(QLocale::English, QLocale::UnitedStates).toString(baud);
}

QString PortWords::failure(const PortProblem& problem, const QString& port, qint32 baud)
{
    switch (problem.fault) {
    case PortFault::None:
        return {};
    case PortFault::Absent:
        return tr("There is no port %1 now. Is the device plugged in?").arg(port);
    case PortFault::Taken:
        return tr("%1 is in use by another program. Close it there, then connect again.").arg(port);
    case PortFault::NotPermitted: {
        const auto group = problem.detail.isEmpty() ? QStringLiteral("dialout") : problem.detail;
        return tr("You may not open %1. Add yourself to the %2 group (sudo usermod -aG %2 $USER), "
                  "then log out and in again.").arg(port, group);
    }
    case PortFault::BadRate:
        return tr("%1 does not work at %2 baud. Choose another baud rate.").arg(port, rate(baud));
    case PortFault::Slow:
        return tr("%1 is not opening: its driver does not answer. Unplug the device and plug it in "
                  "again; a Bluetooth one must be on and near.").arg(port);
    case PortFault::Failed:
        return tr("%1 did not open: %2").arg(port, problem.detail);
    case PortFault::Gone:
        return tr("%1 is gone. Was the cable pulled out, or the device switched off?").arg(port);
    case PortFault::Stopped:
        return tr("%1 stopped working: %2").arg(port, problem.detail);
    }
    return {};
}

QString PortWords::noAnswer(const QString& port, qint32 baud)
{
    return tr("No answer on %1. Is the device running, and at %2 baud?").arg(port, rate(baud));
}

QString PortWords::notTelemetry(const QString& port, qint32 baud)
{
    return tr("Not a Telemetry device on %1: something answers, but not in the Telemetry protocol. "
              "Check the port and the baud rate (%2).").arg(port, rate(baud));
}

QString PortWords::stoppedAnswering(const QString& port)
{
    return tr("The device on %1 stopped answering:").arg(port);
}

QString PortWords::fellSilent(const QString& port)
{
    return tr("The device on %1 stopped answering. Connect again when it runs.").arg(port);
}

QString PortWords::wrongAnswer(const QString& port)
{
    return tr("The device on %1 gave an answer that cannot be read. Connect again; if it stays so, restart the device.").arg(port);
}

QString PortWords::notSent(const QString& port)
{
    return tr("%1 stopped working: it did not take a whole request").arg(port);
}

QString PortWords::tooLarge(std::size_t frameBytes)
{
    return tr("The request or its reply is too large for a serial line (at most %1 bytes a frame)")
        .arg(rate(qint32(frameBytes)));
}
} // namespace telemetry_client::serial
