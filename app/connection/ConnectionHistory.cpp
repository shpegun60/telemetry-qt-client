// The recent connections and the last one, in a settings file or in memory. MIT.
#include "ConnectionHistory.hpp"

#include <QtCore/QDateTime>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <algorithm>

namespace telemetry_client {
namespace {
constexpr QLatin1StringView recentKey{"connections/recent"};
constexpr QLatin1StringView lastKey{"connections/last"};

// The same target again: the method and its label (each method folds the case
// its targets ignore).
QString identity(const QString& method, const QString& label)
{
    return method + QLatin1Char(' ') + label.trimmed();
}

QString methodOf(const QVariant& entry)
{
    return entry.toMap().value(QStringLiteral("method")).toString();
}

QByteArray compact(const QJsonDocument& document)
{
    return document.toJson(QJsonDocument::Compact);
}
} // namespace

ConnectionHistory::ConnectionHistory(const QString& settingsFile, QObject* parent)
    : QObject(parent)
{
    setStorage(settingsFile);
}

void ConnectionHistory::setStorage(const QString& settingsFile)
{
    // Detaching keeps what this session knows: a project stops the
    // connections being written, it does not take them away.
    if (settingsFile.isEmpty()) {
        store_.reset();
        return;
    }
    recent_.clear();
    last_.clear();
    store_.reset();
    store_ = std::make_unique<QSettings>(settingsFile, QSettings::IniFormat);
    const auto recent = QJsonDocument::fromJson(store_->value(recentKey).toByteArray());
    if (recent.isArray()) {
        for (const auto entries = recent.array(); const auto& entry : entries)
            if (entry.isObject() && entry[QStringLiteral("method")].isString() &&
                entry[QStringLiteral("settings")].isObject())
                recent_.append(entry.toObject().toVariantMap());
    } else {
        // Before connection methods the list held "host:port" texts: TCP
        // entries, the newest also the last connection.
        for (const auto addresses = store_->value(QStringLiteral("recentConnections")).toStringList(); const auto& address : addresses) {
            const auto colon = address.lastIndexOf(QLatin1Char(':'));
            const auto port = colon < 0 ? 0u : address.mid(colon + 1).toUInt();
            if (colon > 0 && port > 0 && port <= 65535)
                recent_.append(QVariantMap{
                    {QStringLiteral("method"), QStringLiteral("tcp")},
                    {QStringLiteral("settings"), QVariantMap{{QStringLiteral("host"), address.left(colon)},
                                                             {QStringLiteral("port"), int(port)}}},
                    {QStringLiteral("label"), address.left(colon).toLower() + address.mid(colon)},
                    {QStringLiteral("time"), QString()}});
        }
    }
    trim();
    const auto last = QJsonDocument::fromJson(store_->value(lastKey).toByteArray());
    if (last.isObject() && last[QStringLiteral("method")].isString())
        last_ = last.object().toVariantMap();
    else if (!recent.isArray() && !recent_.isEmpty()) {
        const auto newest = recent_.first().toMap();
        last_ = {{QStringLiteral("method"), newest.value(QStringLiteral("method"))},
                 {QStringLiteral("settings"), newest.value(QStringLiteral("settings"))}};
    }
    Q_EMIT changed();
}

ConnectionHistory::~ConnectionHistory() = default;

void ConnectionHistory::setKnownMethods(const QStringList& methods)
{
    known_ = methods;
    trim();
    Q_EMIT changed();
}

// At most `limit` entries this build can use; entries of other methods are kept
// and do not take their places.
void ConnectionHistory::trim()
{
    int usable = 0;
    for (auto it = recent_.begin(); it != recent_.end();) {
        const bool counts = known_.isEmpty() || known_.contains(methodOf(*it));
        if (counts && ++usable > limit)
            it = recent_.erase(it);
        else
            ++it;
    }
}

void ConnectionHistory::remember(const QString& method, const QVariantMap& settings, const QString& label, bool listed)
{
    if (method.isEmpty())
        return;
    last_ = {{QStringLiteral("method"), method}, {QStringLiteral("settings"), settings}};
    if (store_) store_->setValue(lastKey, compact(QJsonDocument(QJsonObject::fromVariantMap(last_))));
    if (listed) {
        const auto key = identity(method, label);
        for (auto it = recent_.begin(); it != recent_.end();) {
            const auto entry = it->toMap();
            if (identity(entry.value(QStringLiteral("method")).toString(),
                         entry.value(QStringLiteral("label")).toString()) == key)
                it = recent_.erase(it);
            else
                ++it;
        }
        recent_.prepend(QVariantMap{{QStringLiteral("method"), method},
                                    {QStringLiteral("settings"), settings},
                                    {QStringLiteral("label"), label},
                                    {QStringLiteral("time"), QDateTime::currentDateTime().toString(Qt::ISODate)}});
        trim();
        store();
    }
    if (store_) store_->sync();
    Q_EMIT changed();
}

void ConnectionHistory::store()
{
    if (!store_)
        return;
    QJsonArray stored;
    for (const auto& entry : std::as_const(recent_))
        stored.append(QJsonObject::fromVariantMap(entry.toMap()));
    store_->setValue(recentKey, compact(QJsonDocument(stored)));
}

void ConnectionHistory::left(const QString& method, const QString& label)
{
    const auto key = identity(method, label);
    for (auto& each : recent_) {
        auto entry = each.toMap();
        if (identity(methodOf(each), entry.value(QStringLiteral("label")).toString()) != key)
            continue;
        entry.insert(QStringLiteral("time"), QDateTime::currentDateTime().toString(Qt::ISODate));
        each = entry;
        store();
        if (store_) store_->sync();
        Q_EMIT changed();
        return;
    }
}

void ConnectionHistory::setDevice(const QString& method, const QString& label, const QString& id, const QString& name, const QVariant& keeps)
{
    const auto key = identity(method, label);
    auto recent = recent_;
    const auto place = std::find_if(recent.begin(), recent.end(), [&](const QVariant& each) {
        return identity(methodOf(each), each.toMap().value(QStringLiteral("label")).toString()) == key;
    });
    if (place == recent.end())
        return;
    auto entry = place->toMap();
    entry.insert(QStringLiteral("device"), id);
    entry.insert(QStringLiteral("name"), name);
    if (keeps.isValid())
        entry.insert(QStringLiteral("keeps"), keeps.toBool());
    *place = entry;
    recent.removeIf([&](const QVariant& each) {
        return !id.isEmpty() && methodOf(each) == method && each.toMap().value(QStringLiteral("device")).toString() == id &&
               each.toMap() != entry;
    });
    if (recent == recent_)
        return;
    recent_ = recent;
    store();
    Q_EMIT changed();
}
} // namespace telemetry_client
