#pragma once

#include <QStringList>

namespace highraven
{

class CollectorIdentity;

// Where the user's own certificate and key stores hold this identity's certificate or its key.
// Only looks. Knows Windows' stores only, and finds nothing elsewhere.
QStringList placesInKeyStores(const CollectorIdentity &identity);

} // namespace highraven
