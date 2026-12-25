// The bench's ports and what stands at their far ends. MIT.
#include "SerialBench.hpp"
#include "SerialLine.hpp"

#include <QtCore/QThread>
#include <QtCore/QWaitCondition>
#include <atomic>
#include <map>

namespace telemetry_client::checks {
namespace {
// What stands at the far end of a line, on the thread that made it.
struct FarSide final : QObject {
    SerialEnd end;
    std::unique_ptr<SerialPeer> peer;
    QTimer talk;

    FarSide(std::shared_ptr<SerialLine> line, const BenchPort& port) : end(std::move(line), SerialLine::Device)
    {
        if (port.farEnd == FarEnd::Telemetry)
            peer = std::make_unique<SerialPeer>(end, port.peer);
        QObject::connect(&talk, &QTimer::timeout, &end, [this] { end.write("adc: 3 channels, 1000 Hz\r\n"); });
        if (port.farEnd == FarEnd::Talker)
            talk.start(50);
    }
};

// One port plugged in once: pulled out it is over, and another is made.
struct Plugged {
    serial::PortEntry entry;
    BenchPort port;
    std::shared_ptr<SerialLine> line;
    std::atomic_bool present{true}, taken{false};
    QThread thread;
    SerialPeer* peer = nullptr; // lives on the thread

    Plugged(const serial::PortEntry& plugged, const BenchPort& options)
        : entry(plugged), port(options), line(std::make_shared<SerialLine>(options.baud)), taken(options.taken)
    {
        QObject maker;
        maker.moveToThread(&thread);
        thread.start();
        QMetaObject::invokeMethod(&maker, [this, &maker] {
            auto* side = new FarSide(line, port);
            QObject::connect(&thread, &QThread::finished, side, &QObject::deleteLater);
            peer = side->peer.get();
            maker.moveToThread(nullptr);
        }, Qt::BlockingQueuedConnection);
    }

    ~Plugged()
    {
        thread.quit();
        thread.wait();
    }
};
} // namespace

struct SerialBench::State {
    mutable QMutex mutex;
    std::map<QString, std::shared_ptr<Plugged>> ports;
    std::atomic_int open{0}, lists{0}, listMs{0};
    QWaitCondition looksGo;
    int looksToHold = 0;
    quint64 letGo = 0; // how often those held were let go

    std::shared_ptr<Plugged> find(const QString& name) const
    {
        const QMutexLocker locker(&mutex);
        const auto at = ports.find(name);
        return at == ports.end() ? nullptr : at->second;
    }
};

namespace {
class ClientPort final : public serial::Port {
public:
    explicit ClientPort(std::shared_ptr<SerialBench::State> state) : state_(std::move(state)) { ++state_->open; }
    ~ClientPort() override
    {
        close();
        --state_->open;
    }

    serial::PortProblem open(const QString& name, qint32 baud) override
    {
        using serial::PortFault;
        const auto port = state_->find(name);
        if (!port)
            return {PortFault::Absent, {}};
        // As a driver does: the caller waits.
        QThread::msleep(static_cast<unsigned long>(port->port.openMs));
        if (!port->present)
            return {PortFault::Absent, {}};
        if (port->port.forbidden)
            return {PortFault::NotPermitted, QStringLiteral("dialout")};
        if (port->taken.exchange(true))
            return {PortFault::Taken, {}};
        plugged_ = port;
        port->line->clear();
        port->line->setNoise(baud != port->port.baud);
        end_ = std::make_unique<SerialEnd>(port->line, SerialLine::Client);
        watch_ = std::make_unique<QTimer>();
        QObject::connect(watch_.get(), &QTimer::timeout, this, [this] {
            if (plugged_ && !plugged_->present) {
                watch_->stop();
                Q_EMIT failed({serial::PortFault::Gone, {}});
            }
        });
        watch_->start(5);
        return {};
    }

    void close() override
    {
        watch_.reset();
        end_.reset();
        if (plugged_)
            plugged_->taken = false;
        plugged_.reset();
    }

    QIODevice& device() override { return *end_; }
    QString identity() const override { return plugged_ ? plugged_->entry.name : QString(); }

private:
    std::shared_ptr<SerialBench::State> state_;
    std::shared_ptr<Plugged> plugged_;
    std::unique_ptr<SerialEnd> end_;
    std::unique_ptr<QTimer> watch_;
};
} // namespace

SerialBench::SerialBench() : state_(std::make_shared<State>()) {}
SerialBench::~SerialBench() = default;

void SerialBench::plug(const serial::PortEntry& entry, const BenchPort& port)
{
    unplug(entry.name);
    auto plugged = std::make_shared<Plugged>(entry, port);
    const QMutexLocker locker(&state_->mutex);
    state_->ports[entry.name] = std::move(plugged);
}

void SerialBench::unplug(const QString& name)
{
    std::shared_ptr<Plugged> gone;
    {
        const QMutexLocker locker(&state_->mutex);
        const auto at = state_->ports.find(name);
        if (at == state_->ports.end())
            return;
        gone = at->second;
        state_->ports.erase(at);
    }
    gone->present = false;
    gone->line->clear();
}

void SerialBench::setTaken(const QString& name, bool taken)
{
    if (const auto port = state_->find(name))
        port->taken = taken;
}

void SerialBench::setReplyAfter(const QString& name, int milliseconds)
{
    if (const auto port = state_->find(name); port && port->peer)
        port->peer->setReplyAfter(milliseconds);
}

void SerialBench::sendStray(const QString& name)
{
    if (const auto port = state_->find(name); port && port->peer)
        port->peer->sendStray();
}

void SerialBench::setListMs(int milliseconds) { state_->listMs = milliseconds; }

void SerialBench::holdLooks(int looks)
{
    const QMutexLocker locker(&state_->mutex);
    state_->looksToHold = looks;
}

void SerialBench::letLooksGo()
{
    const QMutexLocker locker(&state_->mutex);
    ++state_->letGo;
    state_->looksGo.wakeAll();
}

serial::PortSystem SerialBench::system() const
{
    return {[state = state_] {
                QThread::msleep(static_cast<unsigned long>(state->listMs.load()));
                QList<serial::PortEntry> ports;
                const QMutexLocker locker(&state->mutex);
                ++state->lists;
                for (const auto& [name, port] : state->ports)
                    ports.append(port->entry);
                if (state->looksToHold > 0) {
                    --state->looksToHold;
                    for (const auto before = state->letGo; state->letGo == before;)
                        (void)state->looksGo.wait(&state->mutex);
                }
                return ports;
            },
            [state = state_]() -> std::unique_ptr<serial::Port> { return std::make_unique<ClientPort>(state); }};
}

quint64 SerialBench::requests(const QString& name) const
{
    const auto port = state_->find(name);
    return port && port->peer ? port->peer->requests() : 0;
}

quint64 SerialBench::pushes(const QString& name) const
{
    const auto port = state_->find(name);
    return port && port->peer ? port->peer->pushes() : 0;
}

quint64 SerialBench::bytesToClient(const QString& name) const
{
    const auto port = state_->find(name);
    return port ? port->line->carried(SerialLine::Device) : 0;
}

quint64 SerialBench::bytesToDevice(const QString& name) const
{
    const auto port = state_->find(name);
    return port ? port->line->carried(SerialLine::Client) : 0;
}

int SerialBench::openCount() const { return state_->open; }
int SerialBench::listCount() const { return state_->lists; }
} // namespace telemetry_client::checks
