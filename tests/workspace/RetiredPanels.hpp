// A layout saved with a panel the program no longer has. MIT.
#pragma once
#include <QtCore/QString>
namespace telemetry_client { class App; }
// savedFile: the layout as it was saved; the program was started with copies
// of it as its Measure and its Diagnose arrangement. retired: the panel's name.
bool runRetiredPanelCheck(telemetry_client::App&, const QString& savedFile, const QString& retired);
