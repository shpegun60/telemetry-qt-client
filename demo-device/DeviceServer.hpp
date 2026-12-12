// Socket ownership belongs to this application. SPDX-License-Identifier: MIT
#ifndef TELEMETRY_LOCAL_EMULATOR_DEVICE_SERVER_HPP
#define TELEMETRY_LOCAL_EMULATOR_DEVICE_SERVER_HPP
#pragma once
#include <QObject>
#include <QByteArray>
#include <memory>

class DeviceServer final : public QObject {
	Q_OBJECT
public:
	explicit DeviceServer(QObject* parent = nullptr);
	~DeviceServer() override;
	bool listen(quint16 port = 5577);
	void setTraceEnabled(bool enabled);
	// Mixed Batch beside ReadMany; select before listen().
	void setBatchEnabled(bool enabled);
	// ReadMany, and with it Mixed Batch: off serves the Descriptor and the
	// device's own files with no profile, so a client reads one Field per
	// request and binds its session with its first TEQ1 request; no Web
	// lease. Select before listen().
	void setReadManyEnabled(bool enabled);
	// A push frame smaller than the device's own, for the Watchlist's checks:
	// subscribe.bin still names every Field it can push, but a push holds
	// only bytes (at least 34); 0 is the whole buffer. Before listening.
	void setPushFrameBytes(std::size_t bytes);
	// The unit's identity, served as /telemetry/identity.bin after the
	// profile's files; false, with nothing changed, when a text is invalid.
	bool setIdentity(const QString& id, const QString& name, const QString& model, const QString& firmware);
	bool renameIdentity(const QString& name);
	// The name the identity file serves now.
	QString identityName() const;
	void close();
	void disconnectClient();
	quint16 port() const;
	bool connected() const;
	QString errorString() const;
	quint64 requests() const;
	// Push frames sent since the emulator started (subscribe.bin).
	quint64 pushes() const;
	// One trusted localhost Web lease shares this exact native owner with TCP.
	quint32 claimWebLease();
	QByteArray exchangeWebLease(quint32 session, const QByteArray& completeRequest);
	void releaseWebLease(quint32 session);
	QByteArray webReadManyCapability() const;
	QByteArray webBatchCapability() const;
Q_SIGNALS:
	void stateChanged();
	void activity(QString message);
	void webLeaseClosed();
	// A client renamed the device through its identity file; identityName()
	// has the name.
	void identityRenamed();

private:
	struct Impl;
	std::unique_ptr<Impl> d;
};
#endif
