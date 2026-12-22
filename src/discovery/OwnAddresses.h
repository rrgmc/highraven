#pragma once

#include <QHostAddress>
#include <QList>
#include <QString>

namespace highraven
{

// An address of this computer, with what tells whether another device can use it.
struct OwnAddress {
    QHostAddress address;
    bool isPreferred = false; // the system leaves by it for everywhere else
    bool isInner = false;     // of a network inside this computer, such as one of virtual machines
};

// Of the interfaces that are up and connected, without loopback.
QList<OwnAddress> ownAddresses();

// Whether an interface with this name, as the system or as the user knows it, is of a network
// inside the computer: of virtual machines or containers.
bool isInnerNetwork(const QString &name);

// Whether this program runs in a container with a network of its own (Docker's or Podman's usual
// one), where no other device can use the addresses that it sees. With `--network host` it has
// those of the computer. `root` is for tests.
bool isInAContainersNetwork(const QString &root = QStringLiteral("/"));

// Where another device reaches a collector, for the code that a phone or tablet scans
// (docs/protocol.md, "The pairing link"): the likeliest first, and at most four, as each makes the
// code denser. `listen` is as in the collector's configuration: an address, or nothing for all.
//
// With `listen` empty: the preferred one, then those of private networks, of Tailscale and the
// like, and public ones. IPv6 only when there is no IPv4, as every home network has that, and an
// IPv6 address may be gone tomorrow. Without those of inner networks, unless preferred: then it is
// the computer's real one, behind a virtual switch.
QList<QHostAddress> addressesForOthers(const QString &listen, const QList<OwnAddress> &own);

} // namespace highraven
