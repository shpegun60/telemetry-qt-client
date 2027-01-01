// One way of reaching a device. The window knows only this base class: a new way
// of connecting is a subclass with its own settings form and one line in
// Methods.cpp. Design: doc/CONNECTION_METHODS.md. MIT.
#ifndef TELEMETRY_CLIENT_CONNECTION_METHOD_HPP
#define TELEMETRY_CLIENT_CONNECTION_METHOD_HPP
#pragma once

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QUrl>
#include <QtCore/QVariantMap>

namespace telemetry::integration::qt { class ConnectionSession; }

namespace telemetry_client {
// A method's settings are a plain map (JSON-compatible values only), so the
// window can keep, remember and restore them without knowing what they mean.
//
// The settings form (`settingsForm`) is a QML item that the window creates with
// `settings` and `method` set, and that provides:
//   property var settings          the settings it starts from
//   property QtObject method       this object, for what the form offers beside
//                                  the settings (the serial ports present)
//   signal edited(var settings)    the complete settings after each change
//   signal submitted()             Enter: connect with the current settings
//   function focusFirst()          put the focus in its first field
//   property var recent            the connections of this method that succeeded, newest
//                                  first, as Recent has them, each with what its device
//                                  is called now, `called`; optional
//   property Component below       what stands under the form, after the words of
//                                  what is wrong with it; optional
//
// The method window (`deviceWindow`) is a QML Window created with `method` set
// to this object, offered in the Device menu while connected with this method.
//
// reopenRequested(): what the method serves changed while connected (the
// emulated device's model): the window disconnects, the method closes, and
// it opens again with the same settings, its window kept open.
class ConnectionMethod : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString id READ id CONSTANT)
    Q_PROPERTY(QString title READ title CONSTANT)
    Q_PROPERTY(QString description READ description CONSTANT)
    Q_PROPERTY(QUrl settingsForm READ settingsForm CONSTANT)
    Q_PROPERTY(QUrl deviceWindow READ deviceWindow CONSTANT)
    Q_PROPERTY(QString deviceWindowTitle READ deviceWindowTitle CONSTANT)
public:
    using Session = telemetry::integration::qt::ConnectionSession;
    explicit ConnectionMethod(Session& session, QObject* parent = nullptr);
    ~ConnectionMethod() override;

    // Stored with a recent connection: never renamed once released.
    virtual QString id() const = 0;
    // The method's row in the device list ("TCP") and what it needs, in a few
    // words, on the start card ("Network address and port").
    virtual QString title() const = 0;
    virtual QString description() const = 0;
    // Empty when the method has no settings.
    virtual QUrl settingsForm() const { return {}; }
    // Empty when the method has no window of its own.
    virtual QUrl deviceWindow() const { return {}; }
    virtual QString deviceWindowTitle() const { return {}; }

    // The settings a new connection starts from. Stored settings are laid over
    // them, so a setting added in a later version gets its default.
    Q_INVOKABLE virtual QVariantMap defaults() const { return {}; }
    // problem() and label() depend on the settings alone: the window calls them
    // again only when the settings change. Anything outside them (a port that
    // vanished, a device that is off) is reported by open().
    //
    // Empty when the settings can connect; else what is missing, in words
    // ("Enter a host"), shown on the disabled Connect button.
    Q_INVOKABLE virtual QString problem(const QVariantMap& settings) const = 0;
    // The target in the header and in Recent ("192.168.1.10:5577"). Two
    // connections with the same method and label are the same target, so a
    // method whose names ignore case returns them in one case (TCP lowercases
    // the host; a serial path keeps its case). Empty when the title alone names
    // it: such a method is not repeated in Recent.
    Q_INVOKABLE virtual QString label(const QVariantMap& settings) const = 0;
    // The folder a device without an identity file keeps its files in: plain
    // text that is easy to type in a terminal ("TCP 192.168.1.10 port 5577").
    // By default the title and the label.
    Q_INVOKABLE virtual QString folderName(const QVariantMap& settings) const
    {
        const auto target = label(settings);
        return target.isEmpty() ? title() : title() + QLatin1Char(' ') + target;
    }
    // Starts connecting the session. Empty when accepted; else the reason, in
    // words. Called only while the session is idle and not waiting to recover
    // a request with another device.
    Q_INVOKABLE virtual QString open(const QVariantMap& settings) = 0;
    // The connection open() started has ended (Disconnect, Cancel or a
    // failure): release whatever open() took. Nothing to do by default.
    Q_INVOKABLE virtual void close() {}

Q_SIGNALS:
    void reopenRequested();

protected:
    Session& session() const { return session_; }

private:
    Session& session_;
};
} // namespace telemetry_client
#endif
