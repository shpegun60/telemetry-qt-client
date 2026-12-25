// A serial port as the link needs it, the ports of this computer, and the seam
// between them: PortSystem, so a check can offer ports of its own. MIT.
#ifndef TELEMETRY_CLIENT_SERIAL_PORT_HPP
#define TELEMETRY_CLIENT_SERIAL_PORT_HPP
#pragma once

#include <QtCore/QIODevice>
#include <QtCore/QList>
#include <QtCore/QObject>
#include <QtCore/QString>

#include <functional>
#include <memory>

namespace telemetry_client::serial {
// Why a port did not open, or stopped. PortWords.cpp says each in words.
enum class PortFault {
    None,
    Absent,       // no such port on this computer
    Taken,        // another program has it
    NotPermitted, // this user may not open it (Linux); detail: the group that may
    BadRate,      // the port refuses this baud rate
    Slow,         // it did not open in time
    Failed,       // it did not open; detail: the system's reason
    Gone,         // it was open, and its device went away
    Stopped       // it was open, and failed; detail: the system's reason
};

struct PortProblem {
    PortFault fault = PortFault::None;
    QString detail;
};

// One port, 8 data bits, no parity, 1 stop bit, no flow control. It lives on
// the link's own thread, where open() may take seconds.
class Port : public QObject {
    Q_OBJECT
public:
    ~Port() override;
    virtual PortProblem open(const QString& name, qint32 baud) = 0;
    virtual void close() = 0;
    // What is read and written while it is open.
    virtual QIODevice& device() = 0;
    // Which port and adapter this is, for a reconnect to know it again.
    virtual QString identity() const = 0;

Q_SIGNALS:
    // It was open and is not usable any more.
    void failed(telemetry_client::serial::PortProblem problem);
};

struct PortEntry {
    QString name;        // "COM6", "/dev/ttyACM0"
    QString description; // "STMicroelectronics STLink Virtual COM Port"
    bool usb = false;    // on a USB adapter or board, as a device usually is
    bool operator==(const PortEntry&) const = default;
};

struct PortSystem {
    // The ports present. Called on a thread of its own, more than one at a time
    // when a driver holds the first: a slow driver delays the list, never the
    // window or the program's end.
    std::function<QList<PortEntry>()> list;
    // A closed port. Called on the link's thread.
    std::function<std::unique_ptr<Port>()> make;

    static PortSystem computer();
};

// How a system names its ports: Windows ignores their case, the others do not.
enum class PortNames { Windows, Unix };
#ifdef Q_OS_WIN
inline constexpr PortNames ownNames = PortNames::Windows;
#else
inline constexpr PortNames ownNames = PortNames::Unix;
#endif
// The one spelling of a port, whatever was typed: "com6", " COM6 " and
// "\\.\COM6" are COM6 on Windows; "ttyACM0" is /dev/ttyACM0 elsewhere, its case kept.
QString portName(const QString& typed, PortNames names = ownNames);
// The ports as the list shows them: those on USB first, then by name, COM10
// after COM9.
void sortPorts(QList<PortEntry>& ports);
} // namespace telemetry_client::serial
#endif
