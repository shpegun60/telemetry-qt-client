// The emulated device's inputs, typed as people write numbers. MIT.
#ifndef TELEMETRY_CLIENT_EMULATED_INPUTS_HPP
#define TELEMETRY_CLIENT_EMULATED_INPUTS_HPP
#pragma once
class QObject;
class QQmlEngine;
// Opens the window of `method` (EmulatedDeviceMethod) under several system
// locales and types into its inputs; the locale and the inputs are put back.
bool checkEmulatedInputs(QQmlEngine& engine, QObject* method);
#endif
