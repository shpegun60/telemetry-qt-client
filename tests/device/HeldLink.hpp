// A link to a device on this computer that can be held: what the device answers stays here until the
// link is let go, so a request is not answered for as long as a check needs. MIT.
#ifndef TELEMETRY_CLIENT_TESTS_HELD_LINK_HPP
#define TELEMETRY_CLIENT_TESTS_HELD_LINK_HPP
#pragma once
#include <QtCore/QByteArray>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>

class HeldLink {
public:
    HeldLink() = default;
    HeldLink(const HeldLink&) = delete;
    HeldLink& operator=(const HeldLink&) = delete;
    ~HeldLink() { end(); }
    // The program connects to port() instead of the device's own; one client at a time.
    bool listen(quint16 device)
    {
        leadTo(device);
        QObject::connect(&listener_, &QTcpServer::newConnection, &listener_, [this] {
            end();
            client_ = listener_.nextPendingConnection();
            device_ = new QTcpSocket(&listener_);
            QObject::connect(client_, &QTcpSocket::readyRead, &listener_, [this] { ask(); });
            QObject::connect(device_, &QTcpSocket::connected, &listener_, [this] { ask(); });
            QObject::connect(device_, &QTcpSocket::readyRead, &listener_, [this] { answer(); });
            QObject::connect(client_, &QTcpSocket::disconnected, &listener_, [this] { end(); });
            QObject::connect(device_, &QTcpSocket::disconnected, &listener_, [this] { end(); });
            // No device there: nobody answers here either. Windows says so after two seconds and the others at once, and a check
            // that looks at a try while it is under way needs that time.
            QObject::connect(device_, &QTcpSocket::errorOccurred, &listener_, [this, client = client_] {
#ifdef Q_OS_WIN
                end();
#else
                QTimer::singleShot(2000, &listener_, [this, client] { if (client && client == client_) end(); });
#endif
            });
            device_->connectToHost(QHostAddress(QHostAddress::LocalHost), leadsTo_);
        });
        return listener_.listen(QHostAddress::LocalHost, 0);
    }
    quint16 port() const { return listener_.serverPort(); }
    // The next connection is to this device: another one in the same place.
    void leadTo(quint16 device) { leadsTo_ = device; }
    void hold() { held_ = true; }
    void letGo() { held_ = false; answer(); }

private:
    void ask()
    {
        if (client_ && device_ && device_->state() == QAbstractSocket::ConnectedState) device_->write(client_->readAll());
    }
    void answer()
    {
        if (!held_ && client_ && device_) client_->write(device_->readAll());
    }
    void end()
    {
        for (auto* socket : {client_.data(), device_.data()}) {
            if (!socket) continue;
            QObject::disconnect(socket, nullptr, &listener_, nullptr);
            socket->disconnectFromHost();
            socket->deleteLater();
        }
        client_.clear();
        device_.clear();
        held_ = false;
    }
    QTcpServer listener_;
    QPointer<QTcpSocket> client_, device_;
    quint16 leadsTo_ = 0;
    bool held_ = false;
};
#endif
