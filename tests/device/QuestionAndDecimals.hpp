// What the device says for a person: asked about before a Command, and how many digits after the point are enough. MIT.
#ifndef TELEMETRY_CLIENT_QUESTION_AND_DECIMALS_HPP
#define TELEMETRY_CLIENT_QUESTION_AND_DECIMALS_HPP
#pragma once
class QQuickWindow;
class QString;
namespace telemetry_client { class App; }
bool runQuestionAndDecimalsCheck(telemetry_client::App& app, QQuickWindow& window, const QString& screenshot);
#endif
