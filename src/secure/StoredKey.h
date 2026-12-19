#pragma once

#include <QString>

namespace highraven
{

class CollectorIdentity;

// Schannel only serves with a key that is in the user's key store, so on Windows Qt puts a copy
// there for each connection, named after the certificate's common name, and leaves it there
// (docs/platforms.md, "TLS"). This deletes that one key, after checking that it is this identity's.
// The collector calls it when it has started, which removes what a crash left behind, and when its
// last connection is closed. Does nothing on the other systems.
//
// True when no copy is left. On failure says why in `error`.
bool removeStoredKey(const CollectorIdentity &identity, QString *error);

} // namespace highraven
