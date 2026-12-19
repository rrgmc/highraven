#pragma once

#include <QHostAddress>
#include <QList>

namespace highraven
{

// An IPv4 address of this machine, and the subnet it is in.
struct InterfaceAddress {
    QHostAddress address;
    int prefix = 0; // of the subnet, such as 24

    bool contains(const QHostAddress &other) const { return other.isInSubnet(address, prefix); }
    // Reaches every machine of the subnet. Null for one of one or two addresses, which has none.
    QHostAddress broadcast() const;
};

// Of the interfaces that are up, without loopback.
QList<InterfaceAddress> localAddresses();

// Whether an address can be one of a home or office network: private (RFC 1918) or link-local, and
// IPv4. Neither a public one, nor one of the range that Tailscale uses.
bool isOfALocalNetwork(const QHostAddress &address);

// Where a machine with these addresses asks for collectors: itself, the network that the system
// prefers, and each of the others.
QList<QHostAddress> discoveryTargets(const QList<InterfaceAddress> &addresses);

} // namespace highraven
