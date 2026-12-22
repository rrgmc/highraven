#pragma once

#include <QHostAddress>
#include <QList>
#include <QString>
#include <QUrl>

namespace highraven
{

// What only this computer itself can reach, or what it alone is told by its network: loopback, "no
// address", the link-local ones, and where a cloud keeps a server's secrets. Another computer must
// not have a token sent there, nor learn from the answer what listens (docs/collector.md, "Tokens
// and forges"). The rest of the local network is allowed: a GitLab can be there.
bool isOffLimits(const QHostAddress &address);

// The same for the host of `url` as it is written, in every form that a system takes for such an
// address: "localhost", "2130706433", "0x7f.1", "[::ffff:127.0.0.1]". False for a name that has to
// be looked up.
bool isOffLimits(const QUrl &url);

// Whether a name with these addresses may be asked. A link-local IPv6 one beside others is no
// reason against it: computers of the local network announce theirs along with the rest.
bool isOffLimits(const QList<QHostAddress> &addresses);

} // namespace highraven
