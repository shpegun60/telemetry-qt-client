// The serial port's thread and the window's side of it. MIT.
#include "PortLink.hpp"
#include "PortWords.hpp"

#include <integration/qt/DeviceTransport.hpp>
#include <QtCore/QMutex>
#include <QtCore/QSet>
#include <QtCore/QThread>
#include <QtCore/QWaitCondition>

#include <algorithm>
#include <atomic>

namespace telemetry_client::serial {
namespace {
// The ports open now, or opening, or being let go. It outlives every thread
// that uses it, a stuck driver's too, so it is never destroyed.
class HeldPorts {
public:
    // False when the caller stopped wanting the port before it was free.
    template<class Wanted>
    bool take(const QString& port, const Wanted& wanted)
    {
        const QMutexLocker locker(&mutex_);
        while (held_.contains(port)) {
            if (!wanted())
                return false;
            (void)freed_.wait(&mutex_, 20);
        }
        if (!wanted())
            return false;
        held_.insert(port);
        return true;
    }

    void letGo(const QString& port)
    {
        const QMutexLocker locker(&mutex_);
        held_.remove(port);
        freed_.wakeAll();
    }

    bool waitUntilNone(int milliseconds)
    {
        const QDeadlineTimer limit(milliseconds);
        const QMutexLocker locker(&mutex_);
        while (!held_.isEmpty())
            if (!freed_.wait(&mutex_, limit))
                return held_.isEmpty();
        return true;
    }

private:
    QMutex mutex_;
    QWaitCondition freed_;
    QSet<QString> held_;
};

HeldPorts& heldPorts()
{
    static auto& ports = *new HeldPorts;
    return ports;
}
} // namespace

// Where the port's thread leaves its news. The link empties its name out of it
// when it goes, so a thread still in a driver has nobody left to tell.
class PortMailbox {
public:
    explicit PortMailbox(PortLink* link) : link_(link) {}

    void retire()
    {
        const QMutexLocker locker(&mutex_);
        link_ = nullptr;
    }

    template<class What>
    void post(quint64 generation, What&& what)
    {
        const QMutexLocker locker(&mutex_);
        if (link_)
            QMetaObject::invokeMethod(
                link_,
                [link = link_, generation, what = std::forward<What>(what)] {
                    if (link->generation_ == generation)
                        what(*link);
                },
                Qt::QueuedConnection);
    }

private:
    QMutex mutex_;
    PortLink* link_;
};

// Lives on the port's thread; only `wanted` is read and written from outside.
class PortWorker final : public QObject {
public:
    PortWorker(std::function<std::unique_ptr<Port>()> make, std::shared_ptr<PortMailbox> mailbox)
        : make_(std::move(make)), mailbox_(std::move(mailbox))
    {}

    ~PortWorker() override { close(); }

    void open(const QString& name, qint32 baud, quint64 generation)
    {
        close();
        generation_ = generation;
        const auto stillWanted = [this, generation] { return wanted == generation; };
        if (!heldPorts().take(name, stillWanted))
            return;
        held_ = name;
        port_ = make_();
        const auto problem = port_->open(name, baud);
        if (!stillWanted()) {
            close();
            return;
        }
        if (problem.fault != PortFault::None) {
            report(problem);
            close();
            return;
        }
        // Its connections go with the port, which close() ends.
        auto* device = &port_->device();
        QObject::connect(port_.get(), &Port::failed, this, [this](const PortProblem& lost) { report(lost); });
        QObject::connect(device, &QIODevice::bytesWritten, this, [this](qint64 bytes) {
            const auto ownBytes = std::min(own_, bytes);
            own_ -= ownBytes;
            if (bytes > ownBytes)
                mailbox_->post(generation_, [count = bytes - ownBytes](PortLink& link) { link.device_.written(count); });
        });
        QObject::connect(device, &QIODevice::readyRead, this, [this, device] {
            const auto bytes = device->readAll();
            const auto arrived = telemetry::integration::qt::steadyNowNs();
            if (!bytes.isEmpty())
                mailbox_->post(generation_, [bytes, arrived](PortLink& link) { link.device_.receive(bytes, arrived); });
        });
        // A delimiter ends whatever half a frame an earlier connection left in
        // the device's receiver.
        own_ = 1;
        if (device->write("\0", 1) != 1) {
            report({PortFault::Stopped, device->errorString()});
            return;
        }
        mailbox_->post(generation_, [identity = port_->identity()](PortLink& link) {
            link.identity_ = identity;
            link.openLimit_.stop();
            link.opening_ = false;
            link.open_ = true;
            Q_EMIT link.opened();
        });
    }

    void write(const QByteArray& bytes, quint64 generation)
    {
        if (generation != generation_ || !port_)
            return;
        if (port_->device().write(bytes) != bytes.size())
            report({PortFault::Stopped, port_->device().errorString()});
    }

    void close()
    {
        if (port_) {
            // What the port says from here on is of the last connection.
            generation_ = 0;
            port_->close();
            port_.reset();
        }
        if (!held_.isEmpty())
            heldPorts().letGo(held_);
        held_.clear();
        own_ = 0;
    }

    // The connection the link is in; another one ends a wait for the port.
    std::atomic<quint64> wanted{0};

private:
    void report(const PortProblem& problem)
    {
        mailbox_->post(generation_, [problem](PortLink& link) { link.lose(problem); });
    }

    std::function<std::unique_ptr<Port>()> make_;
    std::shared_ptr<PortMailbox> mailbox_;
    std::unique_ptr<Port> port_;
    QString held_;
    quint64 generation_ = 0;
    qint64 own_ = 0; // of the bytes being written, the link's own delimiter
};

PortDevice::PortDevice()
{
    QIODevice::open(QIODevice::ReadWrite | QIODevice::Unbuffered);
}

qint64 PortDevice::readData(char* data, qint64 size)
{
    qint64 done = 0;
    while (done < size && !pieces_.empty()) {
        auto& piece = pieces_.front();
        const auto count = std::min<qint64>(size - done, piece.bytes.size() - piece.offset);
        std::copy_n(piece.bytes.constData() + piece.offset, count, data + done);
        piece.offset += count;
        done += count;
        lastArrival_ = piece.arrivalNs;
        if (piece.offset == piece.bytes.size())
            pieces_.pop_front();
    }
    available_ -= done;
    return done;
}

qint64 PortDevice::writeData(const char* data, qint64 size)
{
    if (size <= 0)
        return 0;
    asked_ = true;
    toWrite_ += size;
    write_(QByteArray(data, size));
    return size;
}

void PortDevice::receive(const QByteArray& bytes, qint64 arrivalNs)
{
    if (!asked_)
        return;
    pieces_.push_back({bytes, arrivalNs, 0});
    available_ += bytes.size();
    Q_EMIT readyRead();
}

void PortDevice::written(qint64 bytes)
{
    toWrite_ = std::max<qint64>(0, toWrite_ - bytes);
    Q_EMIT bytesWritten(bytes);
}

void PortDevice::clear()
{
    pieces_.clear();
    available_ = toWrite_ = lastArrival_ = 0;
    asked_ = false;
}

PortLink::PortLink(std::function<std::unique_ptr<Port>()> make, QString port, qint32 baud, int openLimit)
    : port_(std::move(port)), baud_(baud), mailbox_(std::make_shared<PortMailbox>(this)),
      worker_(new PortWorker(std::move(make), mailbox_))
{
    openLimit_.setSingleShot(true);
    openLimit_.setInterval(openLimit);
    connect(&openLimit_, &QTimer::timeout, this, [this] { lose({PortFault::Slow, {}}); });
    // The thread and the worker end by themselves, whenever the driver lets
    // them: this object never waits for either.
    auto* thread = new QThread;
    thread->setObjectName(QStringLiteral("Serial port"));
    worker_->moveToThread(thread);
    connect(thread, &QThread::finished, worker_, &QObject::deleteLater);
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
    device_.write_ = [this](QByteArray bytes) {
        QMetaObject::invokeMethod(
            worker_,
            [worker = worker_, bytes = std::move(bytes), from = generation_] { worker->write(bytes, from); },
            Qt::QueuedConnection);
    };
}

PortLink::~PortLink()
{
    mailbox_->retire();
    worker_->wanted = 0;
    QMetaObject::invokeMethod(
        worker_,
        [worker = worker_] {
            worker->close();
            worker->thread()->quit();
        },
        Qt::QueuedConnection);
}

void PortLink::open()
{
    const auto to = ++generation_;
    device_.clear();
    open_ = false;
    opening_ = true;
    identity_.clear();
    worker_->wanted = to;
    openLimit_.start();
    QMetaObject::invokeMethod(
        worker_, [worker = worker_, port = port_, baud = baud_, to] { worker->open(port, baud, to); },
        Qt::QueuedConnection);
}

void PortLink::close()
{
    // The last connection's identity stays: the session compares it.
    worker_->wanted = ++generation_;
    openLimit_.stop();
    device_.clear();
    open_ = opening_ = false;
    QMetaObject::invokeMethod(worker_, [worker = worker_] { worker->close(); }, Qt::QueuedConnection);
}

void PortLink::lose(const PortProblem& problem)
{
    openLimit_.stop();
    open_ = opening_ = false;
    Q_EMIT lost(PortWords::failure(problem, port_, baud_));
}

bool PortLink::waitUntilClosed(int milliseconds)
{
    return heldPorts().waitUntilNone(milliseconds);
}
} // namespace telemetry_client::serial
