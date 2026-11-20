// The Watchlist's struct Fields in one Batch against the load profile (WL-6). MIT.
#include "Watchlist.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <Telemetry/UX/WatchlistModel.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QTextStream>
#include <QtCore/QThread>
#include <functional>

namespace ux = telemetry::ux;
namespace {
bool settle(const std::function<bool()>& condition)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < 10000) {
        QCoreApplication::processEvents();
        QThread::msleep(1);
    }
    return condition();
}
}

// The device runs --watch-load (with --read-many-only when batch is false).
// Five struct and array Fields, two values of the 6 KiB array and two scalars
// are watched and read once; the runner checks the device's trace for one
// ReadMany, one Batch of the five Fields' FieldReads and one FieldRead of the
// large array (or six FieldReads without Batch). Here: every value arrives,
// and each is the one its path names.
bool runWatchlistBatchCheck(telemetry::integration::qt::ConnectionSession& connection,
                            ux::DynamicConfiguratorProvider& provider, const QString& host, unsigned short port,
                            bool batch)
{
    unsigned checks = 0;
    const auto check = [&](bool ok, const char* text) {
        ++checks;
        if (!ok)
            QTextStream(stderr) << "Watchlist Batch check failed: " << text << "; " << provider.watchStatus() << "; "
                                << connection.lastError() << Qt::endl;
        return ok;
    };
#define REQUIRE(condition, text) do { if (!check(bool(condition), text)) return false; } while (false)
    REQUIRE(connection.connectTcpReference(host, port), "Connect accepted");
    REQUIRE(settle([&] { return connection.ready() && provider.connected(); }), "The load profile admits");
    REQUIRE(bool(connection.batchCapability()) == batch, "Batch advertised exactly when asked for");
    // Each path with the lowest and highest value it may read: its index, plus
    // under one for the device's step at each read. The rows read back in the
    // one path grammar (group/endpoint.member[i]); the paths added below keep
    // the older dotted form, which the Watchlist still reads.
    struct Expected {
        const char* path;
        double low;
    };
    const std::vector<Expected> expected{
        {"load00/V00", 0},          {"load00/V01", 1},          {"structs/S00.values[0]", 0},
        {"structs/S00.values[15]", 15}, {"structs/S01.values[0]", 16}, {"structs/S02.values[3]", 35},
        {"arrays/A0[0]", 0},        {"arrays/A0[63]", 63},      {"arrays/A1[5]", 69},
        {"arrays/Big[0]", 0},       {"arrays/Big[1535]", 1535}};
    const QStringList paths{QStringLiteral("load00.V00"),  QStringLiteral("load00.V01"),
                            QStringLiteral("structs.S00"), QStringLiteral("structs.S01"),
                            QStringLiteral("structs.S02.values[3]"), QStringLiteral("arrays.A0"),
                            QStringLiteral("arrays.A1[5]"), QStringLiteral("arrays.Big[0]"),
                            QStringLiteral("arrays.Big[1535]")};
    const auto added = provider.addWatchPaths(paths);
    REQUIRE(added.value(QStringLiteral("status")).toString() == QStringLiteral("ok") &&
                provider.watchCount() == 2 + 16 + 16 + 1 + 64 + 1 + 2,
            "Two scalars, two whole structs, a struct's value, a whole array, an array's value and two of the large array's");
    provider.refreshWatch();
    REQUIRE(provider.watchActive(), "One read of every row begins");
    REQUIRE(settle([&] { return !provider.watchActive(); }), "The read completes");
    auto* model = provider.watchlist();
    REQUIRE(model && model->rowCount() == provider.watchCount(), "Every row shown");
    int ok = 0;
    for (int row = 0; row < model->rowCount(); ++row) {
        const auto index = model->index(row, 0);
        ok += index.data(ux::WatchlistModel::StatusRole).toString() == QStringLiteral("Ok") ? 1 : 0;
    }
    REQUIRE(ok == model->rowCount(), "Every value read Ok");
    for (const auto& value : expected) {
        int row = -1;
        for (int r = 0; r < model->rowCount() && row < 0; ++r) {
            const auto index = model->index(r, 0);
            const auto name = index.data(ux::WatchlistModel::NameRole).toString();
            const auto member = index.data(ux::WatchlistModel::MemberRole).toString();
            const auto path = member.isEmpty() ? name
                              : member.startsWith(QLatin1Char('[')) ? name + member : name + QLatin1Char('.') + member;
            if (path == QLatin1String(value.path) || name == QLatin1String(value.path))
                row = r;
        }
        bool parsed = false;
        const auto number = row < 0 ? 0.0 : model->index(row, 0).data(ux::WatchlistModel::TextRole).toString().toDouble(&parsed);
        if (!check(row >= 0 && parsed && number >= value.low && number < value.low + 1.0, value.path))
            return false;
    }
    connection.disconnect();
    REQUIRE(settle([&] { return !connection.ready(); }), "Disconnects");
    QTextStream(stdout) << "Watchlist Batch passed: " << checks << " checks; rows=" << provider.watchCount()
                        << "; batch=" << (batch ? 1 : 0) << Qt::endl;
    return true;
#undef REQUIRE
}
