#pragma once

#include "discovery/LocalNetworks.h"

#include <QHostAddress>
#include <QList>
#include <QString>

namespace highraven
{

// Who a collector answers. The one who asks takes the source of the answer for the collector's
// address, so only those who can reach its HTTPS server there get one. And never a public address
// or one behind a router, so that nobody can make a collector send traffic to a victim elsewhere.
class DiscoveryScope
{
public:
    // For a collector that listens on `host`, as its configuration says it: an address, a name, or
    // nothing for every address.
    explicit DiscoveryScope(const QString &host);

    // Where the responder listens. Null when it can answer nobody.
    QHostAddress bindAddress() const { return m_bind; }
    // For the log, when fewer are answered than the whole local network. Empty otherwise.
    QString note() const { return m_note; }

    // `addresses` are this machine's own, now.
    bool allows(const QHostAddress &source, const QList<InterfaceAddress> &addresses) const;

private:
    QHostAddress m_bind{QHostAddress::AnyIPv4};
    bool m_answersItself = true;
    bool m_answersNetwork = true;
    QHostAddress m_only; // null for every address of this machine
    QString m_note;
};

} // namespace highraven
