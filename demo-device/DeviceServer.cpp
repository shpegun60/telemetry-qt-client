// The emulated device as the SDK serves it from a computer: its profile, files,
// pushes and slow Service around a tcp::Server, its port a qt::DeviceListener. MIT.
#include "DeviceServer.hpp"
#include "Device.hpp"
#include <integration/encoded/Subscription.hpp>
#include <integration/qt/DeviceListener.hpp>
#include <integration/tcp/Server.hpp>
#include <integration/tcp/ReadManyProfile.hpp>
#include <integration/tcp/EncodedProfile.hpp>
#include <integration/telemetry/v3/IdentityFile.hpp>
#include <resource/FileSystem.hpp>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTextStream>
#include <QtCore/QTimer>
#include "DeviceStats.hpp"
#include <array>
#include <chrono>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace {
// Device-pushed values (doc/DevicePushedValues.md in the SDK): up to this
// many Fields a subscription, and a push buffer for all of them at 8 bytes.
constexpr std::size_t maxPushedFields = 256;
using PushEndpoint = telemetry::integration::encoded::BasicSubscriptionEndpoint<maxPushedFields>;
constexpr std::size_t pushBytes = telemetry::protocol::encoded::headerBytes + 2 + maxPushedFields * 16;

// A device's files. The Modbus map is the last one, and only a model that
// declares a map lists it: a map not declared has no file (the SDK's
// ModbusMap.md), so the table has one entry less. Exactly one of the two is
// held, by the model in use.
template<std::size_t K>
struct Files {
	std::unique_ptr<resource::FileSystem<K + 1>> mapped;
	std::unique_ptr<resource::FileSystem<K>> unmapped;

	resource::FileSystemView view() const { return mapped ? mapped->view() : unmapped->view(); }
	void reset()
	{
		mapped.reset();
		unmapped.reset();
	}
};

// The profile's files first, where its sessions expect them, then the SDK's
// subscribe.bin, then the device's identity, its values and its demo files,
// and last its Modbus map, when the model has one.
template<std::size_t N, class Identity>
void withDemoFiles(Files<N + 7>& files, const std::array<resource::FileEntry, N>& system, PushEndpoint& push,
                   Identity& identity)
{
	const auto demo = emulator::demoFiles();
	if (const auto map = emulator::modbusFile())
		files.mapped = std::make_unique<resource::FileSystem<N + 8>>(
		    resource::filesystem(system, push.file(), resource::file(telemetry::protocol::identity::path, identity),
		                         emulator::valuesFile(), demo[0], demo[1], demo[2], demo[3], *map));
	else
		files.unmapped = std::make_unique<resource::FileSystem<N + 7>>(
		    resource::filesystem(system, push.file(), resource::file(telemetry::protocol::identity::path, identity),
		                         emulator::valuesFile(), demo[0], demo[1], demo[2], demo[3]));
}
} // namespace

struct DeviceServer::Impl {
	DeviceServer& owner;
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
	quint64 pushes = 0;
	demo::DeviceStats* stats = nullptr;
	Files<10> profileFiles;
	Files<11> encodedFiles;
	// Without ReadMany (setReadManyEnabled(false)): no profile, the device's
	// own files with the Descriptor first. A connection's TEQ1 session is
	// the one its first request names; there is no session file to write.
	std::unique_ptr<resource::BytesFile> plainDescriptor;
	Files<8> plainFiles;
	std::unique_ptr<telemetry::integration::tcp::Server> server;
	// What outgoing() last gave, until sent(); whether it is a push.
	std::span<const std::byte> out;
	bool pushing = false;
	quint64 count = 0;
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
	// Last: it lets its client go before what serves it.
	telemetry::integration::qt::DeviceListener listener{*this};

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
			if (const auto map = emulator::modbusFile())
				plainFiles.mapped = std::make_unique<resource::FileSystem<9>>(resource::filesystem(
				    resource::file("/telemetry/descriptor.bin", *plainDescriptor), push->file(),
				    resource::file(telemetry::protocol::identity::path, identity), emulator::valuesFile(), demo[0],
				    demo[1], demo[2], demo[3], *map));
			else
				plainFiles.unmapped = std::make_unique<resource::FileSystem<8>>(resource::filesystem(
				    resource::file("/telemetry/descriptor.bin", *plainDescriptor), push->file(),
				    resource::file(telemetry::protocol::identity::path, identity), emulator::valuesFile(), demo[0],
				    demo[1], demo[2], demo[3]));
			server = std::make_unique<telemetry::integration::tcp::Server>(
			    emulator::model(), emulator::workspace(), plainFiles.view(), rx, tx);
		} else if (batchEnabled) {
			encodedProfile = std::make_unique<telemetry::integration::tcp::EncodedProfile>(
			    emulator::descriptor(), emulator::fingerprint(), 32, 4096, 4096);
			withDemoFiles(encodedFiles, encodedProfile->systemFiles(), *push, identity);
			server = std::make_unique<telemetry::integration::tcp::Server>(
			    emulator::model(), emulator::workspace(), *encodedProfile, encodedFiles.view(), rx, tx);
		} else {
			profile = std::make_unique<telemetry::integration::tcp::ReadManyProfile>(
			    emulator::descriptor(), emulator::fingerprint());
			withDemoFiles(profileFiles, profile->systemFiles(), *push, identity);
			server = std::make_unique<telemetry::integration::tcp::Server>(
			    emulator::model(), emulator::workspace(), *profile, profileFiles.view(), rx, tx);
		}
	}

	explicit Impl(DeviceServer& target) : owner(target)
	{
		using Listener = telemetry::integration::qt::DeviceListener;
		QObject::connect(&listener, &Listener::clientConnected, &owner, [this] {
			Q_EMIT owner.activity(QStringLiteral("Client connected; Resource discovery available"));
			Q_EMIT owner.stateChanged();
		});
		QObject::connect(&listener, &Listener::clientRefused, &owner, [this] {
			Q_EMIT owner.activity(QStringLiteral("Additional client rejected; one owner at a time"));
		});
		QObject::connect(&listener, &Listener::clientDisconnected, &owner, [this](const QString& reason) {
			Q_EMIT owner.activity(QStringLiteral("%1 Device state retained").arg(reason));
			Q_EMIT owner.stateChanged();
		});
	}

	// What DeviceListener asks of a device (qt::ServesDevice): a new client,
	// its bytes, what to send it, that it was sent, its end.
	void accept()
	{
		createNative();
	}

	telemetry::integration::tcp::FeedResult receive(std::span<const std::byte> bytes)
	{
		// A subscription belongs to the session it is written on: the
		// profile's, as soon as session.bin binds it, or the first TEQ1
		// request's without a profile.
		push->bind(server->session());
		const auto fed = server->receive(bytes);
		if (fed.status == telemetry::integration::tcp::Status::Ready) {
			traceReply(server->reply());
			++count;
			holdIfSlow();
			Q_EMIT owner.stateChanged();
		}
		return fed;
	}

	// The reply first, then a push that is due; nothing while the slow
	// Service's reply is held back.
	std::span<const std::byte> outgoing(std::uint32_t nowMs, bool writable)
	{
		if (holding)
			return {};
		if (!out.empty())
			return writable ? out : std::span<const std::byte>{};
		if (const auto reply = server->reply(); !reply.empty()) {
			if (writable)
				out = reply;
			return out;
		}
		push->bind(server->session());
		out = push->pump(nowMs, writable);
		pushing = !out.empty();
		return out;
	}

	void sent()
	{
		if (std::exchange(pushing, false)) {
			++pushes;
			if (stats)
				stats->pushed(static_cast<std::uint64_t>(
				    std::chrono::duration_cast<std::chrono::nanoseconds>(
				        std::chrono::steady_clock::now().time_since_epoch()).count()));
		}
		else
			server->releaseReply();
		out = {};
	}

	void close()
	{
		push->end();
		server->close();
		out = {};
		pushing = false;
		holding = false;
		++holdGeneration;
		server.reset();
		encodedFiles.reset();
		profileFiles.reset();
		plainFiles.reset();
		plainDescriptor.reset();
		encodedProfile.reset();
		profile.reset();
		push.reset();
		pushWorkspace.reset();
	}

	bool closed() const
	{
		return !server || server->closed();
	}

	bool idle() const
	{
		return !listener.listening() && !listener.connected();
	}

	// A successful reply of the model's slow Service is held back; a refusal
	// answers at once, as a device that checks its arguments first would.
	void holdIfSlow()
	{
		const auto slow = emulator::slowServiceId();
		const auto reply = server->reply();
		if (!slow || reply.empty())
			return;
		namespace encoded = telemetry::protocol::encoded;
		const auto parsed = encoded::parse(reply);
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
			listener.poll();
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
	if (!d->listener.listen(port))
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
	if (d->idle())
		d->batchEnabled = enabled;
}

void DeviceServer::setReadManyEnabled(bool enabled)
{
	if (d->idle())
		d->readManyEnabled = enabled;
}

void DeviceServer::setPushFrameBytes(std::size_t bytes)
{
	if (d->idle())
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
}

void DeviceServer::disconnectClient()
{
	d->listener.disconnectClient();
}

quint16 DeviceServer::port() const
{
	return d->listener.port();
}

bool DeviceServer::connected() const
{
	return d->listener.connected();
}

QString DeviceServer::errorString() const
{
	return d->listener.errorString();
}

quint64 DeviceServer::requests() const
{
	return d->count;
}

void DeviceServer::setStats(demo::DeviceStats* stats)
{
	d->stats = stats;
}

quint64 DeviceServer::pushes() const
{
	return d->pushes;
}
