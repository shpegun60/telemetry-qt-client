// The questions a write to the device ends with, one at a time. MIT.
#ifndef TELEMETRY_CLIENT_WRITE_QUESTIONS_HPP
#define TELEMETRY_CLIENT_WRITE_QUESTIONS_HPP
#pragma once
class QString;
class QQuickWindow;
namespace telemetry_client { class App; }
// First over stand-ins, every order of ends, then with the emulated device in
// this process and a project made in `folder`.
bool runWriteQuestionsCheck(telemetry_client::App& app, QQuickWindow& window, const QString& folder);
#endif
