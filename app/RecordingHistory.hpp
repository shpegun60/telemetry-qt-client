// Client-owned bounded exact history reader. MIT.
#ifndef TELEMETRY_CLIENT_RECORDING_HISTORY_HPP
#define TELEMETRY_CLIENT_RECORDING_HISTORY_HPP
#pragma once
#include "RecordingStore.hpp"
#include <QtCore/QObject>
#include <QtCore/QMetaType>
#include <QtCore/QVector>
#include <memory>
#include <optional>

namespace telemetry_client {
struct HistoryKey {
    qint64 monotonicNs = 0, sequence = 0;
    int ordinal = 0;
    bool valid = false;
};
struct HistoryRequest {
    enum class Mode { RawRange, Nearest, PlotRange, LatestPlot, Catalog, AtOrBefore };
    QString projectRoot, relativeDatabase, runId;
    qint64 session = 0;
    qint64 field = 0; // the series: a Field's id, or a value's key above 2^32
    Mode mode = Mode::PlotRange;
    qint64 fromNs = 0, throughNs = 0, cursorNs = 0, latestWindowNs = 10000000000LL;
    HistoryKey after;
    quint64 generation = 0; // host view/project generation, returned unchanged
    int maximumPoints = 4096, buckets = 512, maximumSeries = 1024;
    qint64 maximumScannedRows = 1000000;
};
struct HistorySeries {
    QString runId, sourceId, sourceConfidence, nativeSession, admission, group, name;
    QByteArray fingerprint;
    qint64 session = 0, runMonotonicOriginNs = 0, firstSampleNs = 0, lastSampleNs = 0;
    bool hasSamples = false;
    qint64 field = 0;
    quint32 endpoint = 0;
    QString member; // empty for a whole Field
    RecordedScalar scalar = RecordedScalar::U8;
    bool enumeration = false;
    QVector<RecordedEnumLabel> labels{};
    bool labelsComplete = false;
    int width = 0;
};
struct HistoryPoint {
    enum class Gap { None, Status, Drained, NonPlottable, Event };
    HistoryKey key;
    qint64 utcMs = 0, startedNs = 0;
    qint32 itemStatus = 0, itemValueStatus = 0, status = 0, dispatch = 0, endpointStatus = 0, codec = 0, valueStatus = 0;
    RecordedOperation operation = RecordedOperation::ReadMany;
    FrameDisposition disposition = FrameDisposition::Applied;
    QByteArray raw; // exact little-endian bytes; never reconstructed from plot
    std::optional<double> plot;
    Gap gap = Gap::None;
    bool breakBefore = true;
    // Actual neighbouring observation outside a categorical plot viewport.
    // It anchors held geometry; it is never a generated sample/timestamp.
    bool boundary = false;
};
struct HistoryResult {
    quint64 token = 0, generation = 0;
    HistorySeries series;
    QVector<HistoryPoint> points;
    QVector<HistorySeries> seriesList; // Catalog only, bounded by maximumSeries (<=4096)
    HistoryKey next;
    qint64 fromNs = 0, throughNs = 0, scannedRows = 0;
    bool truncated = false, cancelled = false;
    QString error, sqlErrorCode;
};
// Owner-thread API. One outstanding query. No pending query queue: query() returns 0 while busy.
// The worker owns its read-only SQL connection. Results have bounded owned data;
// the host rejects obsolete generation/token values before changing a view.
class RecordingHistory final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
public:
    explicit RecordingHistory(QObject* parent = nullptr);
    ~RecordingHistory() override;
    bool busy() const { return busy_; }
    quint64 query(HistoryRequest request);
    void cancel();
    QString error() const { return error_; } // synchronous admission refusal
Q_SIGNALS:
    void changed();
    void finished(telemetry_client::HistoryResult result);
private:
    struct Work;
    void execute(const std::shared_ptr<Work>& work, HistoryRequest request);
    void complete(const std::shared_ptr<Work>& work);
    std::shared_ptr<Work> work_;
    QThread* thread_ = nullptr;
    quint64 nextToken_ = 0;
    bool busy_ = false;
    QString error_;
};
} // namespace telemetry_client
Q_DECLARE_METATYPE(telemetry_client::HistoryResult)
#endif
