// The ports of this computer, and the seam to a check that has ports of its own:
// PortSystem. The port itself is the SDK's. MIT.
#ifndef TELEMETRY_CLIENT_SERIAL_PORT_HPP
#define TELEMETRY_CLIENT_SERIAL_PORT_HPP
#pragma once

// The SDK keeps this header to itself; the client builds the SDK from its
// sources and takes it.
#include <integration/qt/SerialPort.hpp>

#include <QtCore/QList>
#include <QtCore/QString>

#include <functional>
#include <memory>

namespace telemetry_client::serial {
using Port = telemetry::integration::qt::SerialPort;
using PortFault = telemetry::integration::qt::SerialFault;
using PortProblem = telemetry::integration::qt::SerialProblem;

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
    // A closed port. Called on the port's own thread.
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
