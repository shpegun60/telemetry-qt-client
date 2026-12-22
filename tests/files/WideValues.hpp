// A device's folder with a values file whose Field is an array of 600
// elements, and its descriptor beside it: what the files check opens to see
// a long array as ranges of 256, as Eclipse shows one, in the real window. MIT.
#pragma once

#include <QtCore/QString>

namespace checks {
// Writes <folder>/telemetry/descriptor.bin and values.bin; returns the values
// file's path, or an empty string when they could not be written.
QString writeWideValues(const QString& folder);
} // namespace checks
