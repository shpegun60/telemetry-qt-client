// The disk stops a recording in the very moment in which an answer is on its way, so that the recorder takes it and has
// nowhere to put it. By chance that is one stop in many; here it is each one. Two values or more, a request for each. MIT.
#ifndef TELEMETRY_CLIENT_TESTS_KEPT_ANSWER_HPP
#define TELEMETRY_CLIENT_TESTS_KEPT_ANSWER_HPP
#pragma once
#include "FailingDisk.hpp"
#include "recording/WatchRecording.hpp"
#include <Telemetry/UX/DynamicConfiguratorProvider.hpp>
#include <QtCore/QElapsedTimer>
#include <QtCore/QUuid>
#include <QtSql/QSqlQuery>
#include <functional>

// FailingDisk is installed, and the recording is polled. It stays stopped until FailingDisk::code is 0 again.
inline void stopWithAnAnswer(telemetry::ux::DynamicConfiguratorProvider& provider, telemetry_client::WatchRecording& recording,
                             const std::function<bool(const std::function<bool()>&)>& await)
{
    const auto name = QUuid::createUuid().toString();
    {
        // One answer is taken and cannot be written yet, for the file is held, and the next request is on its way: in that
        // moment the disk is full, and nothing is heard of the device before the recorder knows it.
        auto other = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
        other.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=5000"));
        other.setDatabaseName(recording.databasePath());
        if (other.open()) {
            QObject turns;
            bool held = false;
            int answers = 0;
            QObject::connect(&provider, &telemetry::ux::DynamicConfiguratorProvider::watchCompleted, &turns, [&] { answers += held ? 1 : 0; });
            QObject::connect(&provider, &telemetry::ux::DynamicConfiguratorProvider::stateChanged, &turns, [&] {
                if (FailingDisk::code || !provider.watchPending()) return;
                if (!held) {
                    held = QSqlQuery(other).exec(QStringLiteral("BEGIN IMMEDIATE"));
                    return;
                }
                if (!answers) return;
                FailingDisk::code = 13;
                (void)QSqlQuery(other).exec(QStringLiteral("ROLLBACK"));
                QElapsedTimer clock;
                clock.start();
                while (recording.progress().state != telemetry_client::RecordingStore::State::Failed && clock.elapsed() < 5000) QThread::msleep(1);
            });
            (void)await([&] { return FailingDisk::code && !recording.busy(); });
        }
        other.close();
    }
    QSqlDatabase::removeDatabase(name);
}
#endif
