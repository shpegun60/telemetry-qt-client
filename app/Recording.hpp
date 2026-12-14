// The library's recordings (TelemetryUX::recording) as the program keeps them: in
// a project, one place for each device. MIT.
#ifndef TELEMETRY_CLIENT_RECORDING_HPP
#define TELEMETRY_CLIENT_RECORDING_HPP
#pragma once

#include <Telemetry/Recording/LocalPath.hpp>
#include <Telemetry/Recording/RecordingHistory.hpp>
#include <Telemetry/Recording/RecordingStore.hpp>

namespace telemetry_client {
using namespace telemetry::recording;

// devices/<source>/recordings/<name>.sqlite inside a project, nothing else: what
// the program writes, lists, opens and clears.
inline bool projectRecording(const QString& relative)
{
    const auto token = [](QStringView text) {
        if (text.isEmpty() || text.size() > 80) return false;
        for (const auto c : text)
            if (!(c >= u'a' && c <= u'z') && !(c >= u'A' && c <= u'Z') && !(c >= u'0' && c <= u'9') && c != u'_' && c != u'-')
                return false;
        return true;
    };
    const auto parts = QStringView(relative).split(u'/', Qt::KeepEmptyParts);
    return parts.size() == 4 && parts[0] == u"devices" && token(parts[1]) && parts[2] == u"recordings" &&
        parts[3].endsWith(u".sqlite") && token(parts[3].chopped(7));
}
} // namespace telemetry_client
#endif
