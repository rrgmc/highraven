#pragma once

#include <QString>

#include <memory>

namespace highraven
{

class PinnedClient;

// A connection to the collector of this computer as its owner, the user who can read its
// pairing.json (secure/LocalPairing.h). For the collector's own commands, and for the UI beside it,
// which may open pairing there.
//
// Gives nothing, and says why in `error`, when there is no such file. The file is of the
// collector's last start: whether it runs, only an answer tells.
std::unique_ptr<PinnedClient> ownerClient(const QString &collectorFolder, QString *error);

} // namespace highraven
