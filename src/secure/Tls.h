#pragma once

#include <QSslConfiguration>

namespace highraven
{

class CollectorIdentity;

// Makes Qt use the system's own TLS: Schannel on Windows and Secure Transport on macOS. Without it
// Qt on Windows loads whatever OpenSSL it finds on the PATH. Every program calls it first, before
// anything else uses TLS. False when there is no TLS at all.
bool useSystemTls();

// The collector's side, for QSslServer::setSslConfiguration(): its own key, TLS 1.2 or later, and
// no certificate asked of the client, which shows who it is with a token.
QSslConfiguration serverTls(const CollectorIdentity &identity);

} // namespace highraven
