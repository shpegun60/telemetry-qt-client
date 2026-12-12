// Single-client localhost socket adapter around the SDK TCP server. MIT.
#include "DeviceServer.hpp"
#include "Device.hpp"
#include <integration/encoded/Subscription.hpp>
#include <integration/tcp/Server.hpp>
#include <integration/tcp/ReadManyProfile.hpp>
#include <integration/tcp/EncodedProfile.hpp>
#include <integration/telemetry/v3/IdentityFile.hpp>
#include <resource/FileSystem.hpp>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>
#include <QtNetwork/QHostAddress>
#include <QtCore/QElapsedTimer>
#include <QtCore/QPointer>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTextStream>
#include <QtCore/QTimer>
#include <array>
#include <limits>
#include <optional>
#include <vector>

namespace {
// Device-pushed values (doc/DevicePushedValues.md in the SDK): up to this
// many Fields a subscription, and a push buffer for all of them at 8 bytes.
constexpr std::size_t maxPushedFields = 256;
using PushEndpoint = telemetry::integration::encoded::BasicSubscriptionEndpoint<maxPushedFields>;
constexpr std::size_t pushBytes = telemetry::protocol::encoded::headerBytes + 2 + maxPushedFields * 16;

// The profile's files first, where its sessions expect them, then the SDK's
// subscribe.bin, then the device's identity, its values and its demo files,
// and last its Modbus map.
template<std::size_t N, class Identity>
resource::FileSystem<N + 8> withDemoFiles(const std::array<resource::FileEntry, N>& system, PushEndpoint& push,
                                          Identity& identity)
{
	const auto demo = emulator::demoFiles();
	return resource::filesystem(system, push.file(), resource::file(telemetry::protocol::identity::path, identity),
	                            emulator::valuesFile(), demo[0], demo[1], demo[2], demo[3], emulator::modbusFile());
}
} // namespace

struct DeviceServer::Impl {
	DeviceServer& owner;
	QTcpServer listener;
	QPointer<QTcpSocket> socket;
	std::array<std::byte, 8192> rx{}, tx{};
	std::unique_ptr<telemetry::integration::tcp::ReadManyProfile> profile;
	std::unique_ptr<telemetry::integration::tcp::EncodedProfile> encodedProfile;
	// The device's identity, which a client may rename: write() takes a whole
	// identity file that only changes the name (check()), save() keeps it at
	// once and the emulator's window is told (identityRenamed). Savable, but
	// the emulator keeps the name only while it runs: closing it forgets it.
	struct Identity : resource::telemetry::v3::IdentityFile {
		DeviceServer* owner = nullptr;

		resource::WriteResult write(resource::Cursor cursor, resource::Input bytes, bool final) noexcept
		{
			std::string_view name;
			if (cursor != 0 || !final || check(bytes, name) != resource::Status::Ok || !rename(name))
				return {resource::Status::InvalidData, cursor};
			if (owner)
				QMetaObject::invokeMethod(
				    owner, [target = owner] { Q_EMIT target->identityRenamed(); }, Qt::QueuedConnection);
			const auto size = static_cast<std::uint32_t>(bytes.size());
			return {resource::Status::Ok, size, size, true};
		}

		resource::SaveResult save(resource::Cursor cursor) noexcept
		{
			return {resource::Status::Ok, cursor, true};
		}
	};

	// The profile's own files, then the device's identity and demo files; the
	// server reads them. The identity outlives connections.
	Identity identity;
	// Pushes: one endpoint per connection, on the Model the emulator serves,
	// with a Workspace of its own; pumped between replies.
	std::array<std::byte, pushBytes> pushBuffer{};
	std::vector<std::byte> pushScratch;
	std::optional<telemetry::Workspace> pushWorkspace;
	std::unique_ptr<PushEndpoint> push;
	QTimer pushTimer;
	QElapsedTimer clock;
	quint64 pushes = 0;
	std::unique_ptr<resource::FileSystem<11>> profileFiles;
	std::unique_ptr<resource::FileSystem<12>> encodedFiles;
	// Without ReadMany (setReadManyEnabled(false)): no profile, the device's
	// own files with the Descriptor first. A connection's TEQ1 session is
	// the one its first request names; there is no session file to write.
	std::unique_ptr<resource::BytesFile> plainDescriptor;
	std::unique_ptr<resource::FileSystem<9>> plainFiles;
	std::unique_ptr<telemetry::integration::tcp::Server> server;
	QByteArray pending, reply;
	qsizetype replyAt = 0;
	quint64 count = 0;
	bool pumping = false;
	// The slow Service's reply waits this long before it is sent, as a device
	// busy with a long operation would answer; nothing else is served
	// meanwhile. A generation tells a timer that outlived its reply.
	static constexpr int slowReplyMs = 2500;
	bool holding = false;
	quint64 holdGeneration = 0;
	bool traceEnabled = false;
	bool batchEnabled = true;
	bool readManyEnabled = true;
	std::size_t pushFrameBytes = 0;

	void traceReply(std::span<const std::byte> bytes)
	{
		if (!traceEnabled || bytes.empty() || bytes[0] != std::byte{0x54})
			return;
		const auto encoded = telemetry::protocol::encoded::parse(bytes);
		if (!encoded)
			return;
		QJsonObject trace{{QStringLiteral("encoded"), true},
		                  {QStringLiteral("operation"), int(encoded.header.operation)},
		                  {QStringLiteral("session"), qint64(encoded.header.session)},
		                  {QStringLiteral("requestId"), qint64(encoded.header.requestId)},
		                  {QStringLiteral("endpoint"), qint64(encoded.header.endpoint)},
		                  {QStringLiteral("dispatch"), int(encoded.header.dispatch)}};
		trace.insert(QStringLiteral("replyHex"),
		             QString::fromLatin1(QByteArray(reinterpret_cast<const char*>(bytes.data()),
		                                            static_cast<qsizetype>(bytes.size()))
		                                     .toHex()));
		QTextStream(stdout) << QJsonDocument(trace).toJson(QJsonDocument::Compact) << Qt::endl;
	}

	quint32 webSession = 0, lastWebSession = 0;
	bool releaseWebPending = false;

	void createNative()
	{
		pushScratch.assign(emulator::workspace().storage().size() + 64, std::byte{0});
		pushWorkspace.emplace(std::span<std::byte>(pushScratch));
		const auto frame = pushFrameBytes >= 34 && pushFrameBytes < pushBuffer.size()
		                       ? std::span<std::byte>(pushBuffer).first(pushFrameBytes)
		                       : std::span<std::byte>(pushBuffer);
		push = std::make_unique<PushEndpoint>(emulator::model(), frame, *pushWorkspace);
		if (!readManyEnabled) {
			plainDescriptor = std::make_unique<resource::BytesFile>(emulator::descriptor());
			const auto demo = emulator::demoFiles();
			plainFiles = std::make_unique<resource::FileSystem<9>>(resource::filesystem(
			    resource::file("/telemetry/descriptor.bin", *plainDescriptor), push->file(),
			    resource::file(telemetry::protocol::identity::path, identity), emulator::valuesFile(), demo[0],
			    demo[1], demo[2], demo[3], emulator::modbusFile()));
			server = std::make_unique<telemetry::integration::tcp::Server>(
			    emulator::model(), emulator::workspace(), plainFiles->view(), rx, tx);
		} else if (batchEnabled) {
			encodedProfile = std::make_unique<telemetry::integration::tcp::EncodedProfile>(
			    emulator::descriptor(), emulator::fingerprint(), 32, 4096, 4096);
			encodedFiles = std::make_unique<resource::FileSystem<12>>(
			    withDemoFiles(encodedProfile->systemFiles(), *push, identity));
			server = std::make_unique<telemetry::integration::tcp::Server>(
			    emulator::model(), emulator::workspace(), *encodedProfile, encodedFiles->view(), rx, tx);
		} else {
			profile = std::make_unique<telemetry::integration::tcp::ReadManyProfile>(
			    emulator::descriptor(), emulator::fingerprint());
			profileFiles = std::make_unique<resource::FileSystem<11>>(
			    withDemoFiles(profile->systemFiles(), *push, identity));
			server = std::make_unique<telemetry::integration::tcp::Server>(
			    emulator::model(), emulator::workspace(), *profile, profileFiles->view(), rx, tx);
		}
	}

	explicit Impl(DeviceServer& target) : owner(target)
	{
		clock.start();
		pushTimer.setInterval(5);
		QObject::connect(&pushTimer, &QTimer::timeout, &owner, [this] {
			pumpPush();
		});
		QObject::connect(&listener, &QTcpServer::newConnection, &owner, [this] {
			while (listener.hasPendingConnections()) {
				auto* candidate = listener.nextPendingConnection();
				if (socket || webSession || pumping) {
					candidate->abort();
					candidate->deleteLater();
					Q_EMIT owner.activity(
					    QStringLiteral("Additional client rejected; one owner at a time"));
					continue;
				}
				socket = candidate;
				candidate->setReadBufferSize(16384);
				candidate->setSocketOption(QAbstractSocket::LowDelayOption, 1);
				createNative();
				pushTimer.start();
				QObject::connect(candidate, &QTcpSocket::readyRead, &owner, [this] {
					read();
				});
				QObject::connect(candidate, &QTcpSocket::bytesWritten, &owner, [this](qint64) {
					pump();
				});
				QObject::connect(candidate, &QTcpSocket::disconnected, &owner, [this] {
					retire();
				});
				Q_EMIT owner.activity(
				    QStringLiteral("Client connected; Resource discovery available"));
				Q_EMIT owner.stateChanged();
				if (candidate->bytesAvailable())
					read();
			}
		});
	}

	void retire()
	{
		const bool wasWeb = webSession != 0;
		webSession = 0;
		releaseWebPending = false;
		if (socket) {
			auto* old = socket.data();
			socket.clear();
			QObject::disconnect(old, nullptr, &owner, nullptr);
			old->abort(); // Qt owns copied socket TX bytes; no borrowed DMA storage remains.
			old->deleteLater();
		}
		pushTimer.stop();
		if (push)
			push->end();
		if (server)
			server->close();
		server.reset();
		encodedFiles.reset();
		profileFiles.reset();
		plainFiles.reset();
		plainDescriptor.reset();
		encodedProfile.reset();
		profile.reset();
		push.reset();
		pushWorkspace.reset();
		pending.clear();
		reply.clear();
		replyAt = 0;
		holding = false;
		++holdGeneration;
		Q_EMIT owner.activity(QStringLiteral("Client disconnected; device state retained"));
		Q_EMIT owner.stateChanged();
		if (wasWeb)
			Q_EMIT owner.webLeaseClosed();
	}

	void read()
	{
		if (!socket)
			return;
		if (pending.size() + socket->bytesAvailable() > 16384) {
			Q_EMIT owner.activity(QStringLiteral("Input budget exceeded; connection closed"));
			retire();
			return;
		}
		pending += socket->readAll();
		pump();
	}

	void pump()
	{
		if (pumping || !socket || !server)
			return;
		pumping = true;
		while (socket && server) {
			if (!reply.isEmpty()) {
				if (holding)
					break;
				if (replyAt < reply.size()) {
					const auto accepted =
					    socket->write(reply.constData() + replyAt, reply.size() - replyAt);
					if (accepted < 0) {
						retire();
						break;
					}
					replyAt += accepted;
					// bytesWritten drives a retry when the socket accepts a prefix.
					if (replyAt != reply.size())
						break;
				}
				if (socket->bytesToWrite() != 0)
					break;
				reply.clear();
				replyAt = 0;
			}
			if (pending.isEmpty())
				break;
			// A subscription belongs to the session it is written on: the
			// profile's, as soon as session.bin binds it, or the first TEQ1
			// request's without a profile.
			if (push)
				push->bind(server->session());
			const auto result =
			    server->receive({reinterpret_cast<const std::byte*>(pending.constData()),
			                     static_cast<std::size_t>(pending.size())});
			if (result.consumed > static_cast<std::size_t>(pending.size())) {
				retire();
				break;
			}
			pending.remove(0, static_cast<qsizetype>(result.consumed));
			if (result.status == telemetry::integration::tcp::Status::Ready) {
				const auto bytes = server->reply();
				traceReply(bytes);
				reply = QByteArray(reinterpret_cast<const char*>(bytes.data()),
				                   static_cast<qsizetype>(bytes.size()));
				// QByteArray owns a copy before the SDK buffer is released.
				server->releaseReply();
				++count;
				holdIfSlow();
				Q_EMIT owner.stateChanged();
			} else if (result.status != telemetry::integration::tcp::Status::NeedMore ||
			           result.consumed == 0) {
				Q_EMIT owner.activity(
				    QStringLiteral("Malformed request or session mismatch; connection closed"));
				retire();
				break;
			}
		}
		pumping = false;
	}

	// A push goes out between replies: never while one waits to be written or
	// is held back, and one due while the socket still has bytes to send is
	// skipped (the next one carries newer values; its sequence shows the gap).
	void pumpPush()
	{
		if (!push || !socket || !server || pumping || holding || !reply.isEmpty() || webSession)
			return;
		if (server->closed()) {
			push->end();
			return;
		}
		push->bind(server->session());
		const auto frame =
		    push->pump(static_cast<std::uint32_t>(clock.elapsed()), socket->bytesToWrite() == 0);
		if (frame.empty())
			return;
		socket->write(reinterpret_cast<const char*>(frame.data()), static_cast<qint64>(frame.size()));
		++pushes;
	}

	// A successful reply of the model's slow Service is held back; a refusal
	// answers at once, as a device that checks its arguments first would.
	void holdIfSlow()
	{
		const auto slow = emulator::slowServiceId();
		if (!slow || reply.isEmpty())
			return;
		namespace encoded = telemetry::protocol::encoded;
		const auto parsed = encoded::parse(std::span<const std::byte>(
		    reinterpret_cast<const std::byte*>(reply.constData()), static_cast<std::size_t>(reply.size())));
		if (!parsed || parsed.header.operation != encoded::Operation::Service || parsed.header.endpoint != *slow ||
		    parsed.header.dispatch != 0 || parsed.header.endpointStatus != 0)
			return;
		holding = true;
		const auto generation = ++holdGeneration;
		Q_EMIT owner.activity(QStringLiteral("Slow Service: answering in %1 s").arg(slowReplyMs / 1000.0));
		QTimer::singleShot(slowReplyMs, &owner, [this, generation] {
			if (generation != holdGeneration || !holding)
				return;
			holding = false;
			pump();
		});
	}
};

DeviceServer::DeviceServer(QObject* parent) : QObject(parent), d(std::make_unique<Impl>(*this))
{
	d->identity.owner = this;
}

DeviceServer::~DeviceServer()
{
	close();
}

bool DeviceServer::listen(quint16 port)
{
	if (!d->listener.listen(QHostAddress::LocalHost, port))
		return false;
	Q_EMIT stateChanged();
	return true;
}

void DeviceServer::setTraceEnabled(bool enabled)
{
	d->traceEnabled = enabled;
}

void DeviceServer::setBatchEnabled(bool enabled)
{
	if (!d->listener.isListening() && !d->socket && !d->server)
		d->batchEnabled = enabled;
}

void DeviceServer::setReadManyEnabled(bool enabled)
{
	if (!d->listener.isListening() && !d->socket && !d->server)
		d->readManyEnabled = enabled;
}

void DeviceServer::setPushFrameBytes(std::size_t bytes)
{
	if (!d->listener.isListening() && !d->socket && !d->server)
		d->pushFrameBytes = bytes;
}

bool DeviceServer::setIdentity(const QString& id, const QString& name, const QString& model,
                               const QString& firmware)
{
	const auto view = [](const QByteArray& bytes) {
		return std::string_view(bytes.constData(), static_cast<std::size_t>(bytes.size()));
	};
	const auto i = id.toUtf8(), n = name.toUtf8(), m = model.toUtf8(), f = firmware.toUtf8();
	return d->identity.set(view(i), view(n), view(m), view(f));
}

bool DeviceServer::renameIdentity(const QString& name)
{
	const auto bytes = name.toUtf8();
	return d->identity.rename(std::string_view(bytes.constData(), static_cast<std::size_t>(bytes.size())));
}

QString DeviceServer::identityName() const
{
	const auto name = d->identity.name();
	return QString::fromUtf8(name.data(), static_cast<qsizetype>(name.size()));
}

void DeviceServer::close()
{
	d->listener.close();
	if (d->socket || d->server)
		d->retire();
}

void DeviceServer::disconnectClient()
{
	if (d->webSession && d->pumping)
		d->releaseWebPending = true;
	else if (d->socket || d->webSession)
		d->retire();
}

quint16 DeviceServer::port() const
{
	return d->listener.serverPort();
}

bool DeviceServer::connected() const
{
	return !d->socket.isNull() || d->webSession != 0;
}

QString DeviceServer::errorString() const
{
	return d->listener.errorString();
}

quint64 DeviceServer::requests() const
{
	return d->count;
}

quint64 DeviceServer::pushes() const
{
	return d->pushes;
}

quint32 DeviceServer::claimWebLease()
{
	// The Web lease binds its session through the profile's session file,
	// which a device without ReadMany does not serve.
	if (!d->readManyEnabled || d->socket || d->webSession || d->server || d->pumping ||
	    d->lastWebSession == std::numeric_limits<quint32>::max())
		return 0;
	const auto session = ++d->lastWebSession;
	d->createNative();
	const auto files = d->encodedProfile ? d->encodedProfile->files() : d->profile->files();
	resource::FileIndex control = 0;
	bool found = false;
	for (std::size_t i = 0; i < files.size(); ++i)
		if (files.path(static_cast<resource::FileIndex>(i)) == "/telemetry/session.bin") {
			control = static_cast<resource::FileIndex>(i);
			found = true;
			break;
		}
	const std::array<std::byte, 4> value{
	    std::byte(session & 255), std::byte((session >> 8) & 255),
	    std::byte((session >> 16) & 255), std::byte(session >> 24)};
	const auto bound = found ? files.write(control, 0, value, true) : resource::WriteResult{};
	if (!found || bound.status != resource::Status::Ok || bound.consumed != 4 ||
	    !bound.complete) {
		d->retire();
		return 0;
	}
	if (d->server->closed()) {
		d->retire();
		return 0;
	}
	d->webSession = session;
	Q_EMIT stateChanged();
	return session;
}

QByteArray DeviceServer::exchangeWebLease(quint32 session, const QByteArray& bytes)
{
	if (!session || session != d->webSession || !d->server || d->socket || d->pumping ||
	    bytes.isEmpty() || bytes.size() > 8192)
		return {};
	const std::span<const std::byte> input{reinterpret_cast<const std::byte*>(bytes.constData()),
	                                       static_cast<std::size_t>(bytes.size())};
	const auto request = telemetry::protocol::encoded::parse(input);
	if (!request || request.header.reply || request.header.session != session) {
		d->retire();
		return {};
	}
	d->pumping = true;
	const auto result = d->server->receive(input);
	QByteArray owned;
	if (result.status == telemetry::integration::tcp::Status::Ready &&
	    result.consumed == input.size()) {
		const auto reply = d->server->reply();
		d->traceReply(reply);
		owned = QByteArray(reinterpret_cast<const char*>(reply.data()),
		                   static_cast<qsizetype>(reply.size()));
		d->server->releaseReply(); // Complete native result is copied before returning to Qt WS.
		++d->count;
	}
	d->pumping = false;
	if (owned.isEmpty() || d->releaseWebPending) {
		d->retire();
		return {};
	}
	Q_EMIT stateChanged();
	return owned;
}

void DeviceServer::releaseWebLease(quint32 session)
{
	if (!session || session != d->webSession)
		return;
	if (d->pumping)
		d->releaseWebPending = true;
	else
		d->retire();
}

QByteArray DeviceServer::webReadManyCapability() const
{
	if (!d->webSession || (!d->profile && !d->encodedProfile))
		return {};
	std::array<std::byte, telemetry::protocol::encoded::read_many::capabilityBytes> bytes{};
	const auto capability =
	    d->encodedProfile ? d->encodedProfile->readManyCapability() : d->profile->capability();
	if (!telemetry::protocol::encoded::read_many::writeCapability(bytes, capability))
		return {};
	return QByteArray(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

QByteArray DeviceServer::webBatchCapability() const
{
	if (!d->webSession || !d->encodedProfile)
		return {};
	std::array<std::byte, telemetry::protocol::encoded::batch::capabilityBytes> bytes{};
	if (!telemetry::protocol::encoded::batch::writeCapability(bytes,
	                                                          d->encodedProfile->batchCapability()))
		return {};
	return QByteArray(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}
