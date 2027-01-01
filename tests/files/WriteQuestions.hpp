// The questions a write to the device ends with, one at a time. MIT.
#ifndef TELEMETRY_CLIENT_WRITE_QUESTIONS_HPP
#define TELEMETRY_CLIENT_WRITE_QUESTIONS_HPP
#pragma once
class QString;
class QQuickWindow;
namespace telemetry_client { class App; }
// With the emulated device in this process and a project made in `folder`. Every order of ends and each of the words is the library's own check.
bool runWriteQuestionsCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder);
#endif
