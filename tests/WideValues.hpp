// A device's folder with a values file whose Field is an array longer than a
// step of the Values tree, and its descriptor beside it: what the files check
// opens to see "Show 256 more of 600" in the real window. MIT.
#pragma once

#include <QtCore/QString>

namespace checks {
// Writes <folder>/telemetry/descriptor.bin and values.bin; returns the values
// file's path, or an empty string when they could not be written.
QString writeWideValues(const QString& folder);
} // namespace checks
