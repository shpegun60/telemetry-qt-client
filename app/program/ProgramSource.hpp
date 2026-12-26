// The device above both tabs of "Your own Qt program": what a new program is made from, and
// what the old ones are compared with. MIT.
#ifndef TELEMETRY_CLIENT_PROGRAM_SOURCE_HPP
#define TELEMETRY_CLIENT_PROGRAM_SOURCE_HPP
#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QDateTime>
#include <QtCore/QObject>
#include <QtCore/QSet>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QUrl>
#include <QtCore/QVariantMap>
#include <optional>

namespace telemetry::integration::qt { class ConnectionSession; }

namespace telemetry_client {
// A device's description, with what the device calls itself beside it.
struct DescribedDevice {
    QByteArray descriptor; // as /telemetry/descriptor.bin; empty: it does not describe itself
    QString name, firmware;
    bool operator==(const DescribedDevice&) const = default;
};

// The connected device, or a file descriptor.bin the person chose. Without either a program is
// made for the training thermostat, and nothing is compared. A file stays until the person takes
// the connected device again. Its disk is asked in a thread of its own. GUI-thread owned.
class ProgramSource final : public QObject {
    Q_OBJECT
    // One of states():
    //   device              the device connected describes itself
    //   undescribed         something is connected that has no description a client can read
    //   file                a descriptor.bin from the disk
    //   not-a-description   the file chosen is none: no program can be made until another choice
    //   none                no device and no file: the training thermostat
    Q_PROPERTY(QString state READ state NOTIFY changed)
    // Why the file is none: not-one, damaged, newer, older (than this program reads), unread.
    Q_PROPERTY(QString why READ why NOTIFY changed)
    // What the device calls itself, empty when it gives no name; and its firmware, empty when
    // nobody knows: a file says it only with an identity.bin beside it.
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString firmware READ firmware NOTIFY changed)
    Q_PROPERTY(int fieldCount READ fieldCount NOTIFY changed)
    Q_PROPERTY(int commandCount READ commandCount NOTIFY changed)
    Q_PROPERTY(int serviceCount READ serviceCount NOTIFY changed)
    // The file as the system writes its path, and when it was last written.
    Q_PROPERTY(QString file READ file NOTIFY changed)
    Q_PROPERTY(QDateTime fileDate READ fileDate NOTIFY changed)
    // A file is shown, or being read, while a device that describes itself is connected.
    Q_PROPERTY(bool canUseDevice READ canUseDevice NOTIFY changed)
    // Anything is connected: it has to be let go before the new program can reach it.
    Q_PROPERTY(bool linked READ linked NOTIFY changed)
    // A file is being read: a drive that does not answer takes long.
    Q_PROPERTY(bool reading READ reading NOTIFY changed)
    // Set by the window, from its ConnectionController: how the connected device is reached,
    // {method: "tcp", host, port} or {method: "serial", port, baud}; another method, {method} alone.
    Q_PROPERTY(QVariantMap link READ link WRITE setLink NOTIFY changed)
    // Where it is reached, for a person: "COM6", "192.168.1.5:5577"; empty for a file and for a
    // method that has no address (the emulated device).
    Q_PROPERTY(QString place READ place NOTIFY changed)
    Q_PROPERTY(bool overSerial READ overSerial NOTIFY changed)
public:
    explicit ProgramSource(QObject* parent = nullptr);
    // Follows the connection: its description, name and firmware, and that it ends.
    void follow(telemetry::integration::qt::ConnectionSession* connection);
    // The same by hand, for a check: something is connected, and what it says of itself.
    void setConnected(bool linked, const DescribedDevice& device);

    QString state() const;
    QString why() const { return file_ ? file_->why : QString(); }
    QString name() const { return shown().name; }
    QString firmware() const { return shown().firmware; }
    int fieldCount() const { return counts().fields; }
    int commandCount() const { return counts().commands; }
    int serviceCount() const { return counts().services; }
    QString file() const;
    QDateTime fileDate() const { return file_ ? file_->saved : QDateTime(); }
    bool canUseDevice() const { return (file_ || reading_) && linked_ && !connected_.descriptor.isEmpty(); }
    bool linked() const { return linked_; }
    bool reading() const { return reading_; }
    QVariantMap link() const { return link_; }
    void setLink(const QVariantMap& link);
    QString place() const;
    bool overSerial() const;
    Q_INVOKABLE static QStringList states();

    // A file descriptor.bin, as a dialog gives it.
    Q_INVOKABLE void useFile(const QUrl& file);
    Q_INVOKABLE void useDevice();

    // The device with its description; nothing in the states undescribed, not-a-description, none.
    std::optional<DescribedDevice> device() const;
    // Whether the device lets the value at this path be written: "pid/Config.kp" goes by its Field.
    bool writable(const QString& path) const;
Q_SIGNALS:
    void changed();
private:
    struct Counts {
        int fields = 0, commands = 0, services = 0;
        QSet<QString> writable; // Fields
    };
    struct File {
        QString path, why;
        QDateTime saved;
        DescribedDevice device;
        Counts counts;
    };
    static File read(const QString& path);
    static Counts count(const QByteArray& descriptor);
    const DescribedDevice& shown() const { return file_ ? file_->device : connected_; }
    const Counts& counts() const { return file_ ? file_->counts : connectedCounts_; }
    bool linked_ = false, reading_ = false;
    DescribedDevice connected_;
    Counts connectedCounts_;
    std::optional<File> file_;
    int asked_ = 0; // the last file asked for
    QVariantMap link_;
};
} // namespace telemetry_client
#endif
