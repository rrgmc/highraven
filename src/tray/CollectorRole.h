#pragma once

#include "platform/core/AppPaths.h"

#include <QString>

namespace highraven
{

// What the collector of this computer is (docs/one-app.md, "One app"). Secondary comes in M15.
enum class CollectorRole {
    Off,     // the app starts none
    Primary, // the app starts it, and keeps it running
};

// The role, as `role` in the collector's own config.json, which the app reads without the
// collector, as it must know it while none runs. "off" is Off, and any other role starts it. A file
// without a role, or no file, is Off for the app until its first start of M14 writes one: so a
// computer that has a collector today keeps it as it is (the collector itself still takes a file
// without a role for a primary's). A file that cannot be read gives Off, and says why in `error`.
struct CollectorRoleFile {
    CollectorRole role = CollectorRole::Off;
    QString name; // the collector's, where the file has one
    QString error;
};
CollectorRoleFile readCollectorRole(const AppPaths &paths);

// Writes the role into the collector's config.json, and leaves the rest of the file as it is. Off
// with no file writes none. On failure gives false, says why in `error`, and has changed nothing.
bool writeCollectorRole(const AppPaths &paths, CollectorRole role, QString *error);

} // namespace highraven
