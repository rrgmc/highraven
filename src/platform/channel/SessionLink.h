#pragma once

#include <QString>

namespace highraven
{

// An address of our own that opens a session in the UI: "highraven:session/claude%3A…". A clicked
// notification on Windows opens one, and Windows then starts the UI with it.
QString sessionLink(const QString &sessionId);

// The session of such an address. Empty for anything else. Any program or web page can open one,
// so it only ever says which window to show.
QString sessionOfLink(const QString &link);

} // namespace highraven
