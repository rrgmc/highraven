#pragma once

#include <QString>

namespace highraven
{

// An address of our own that opens a session in the UI: "highraven:session/claude%3A…". A clicked
// notification on Windows opens one, and Windows then starts the UI with it. Without a session it
// only shows the UI.
QString sessionLink(const QString &sessionId);
bool isSessionLink(const QString &text);

// The session of such an address. Empty for anything else. Any program or web page can open one,
// so it only ever says which window to show.
QString sessionOfLink(const QString &link);

} // namespace highraven
