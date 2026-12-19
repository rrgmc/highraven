#include "discovery/LocalNetworks.h"

#include <QNetworkInterface>

namespace highraven
{

QHostAddress InterfaceAddress::broadcast() const
{
    bool isIpv4 = false;
    const quint32 number = address.toIPv4Address(&isIpv4);
    if (!isIpv4 || prefix < 1 || prefix > 30)
        return {};
    return QHostAddress(number | (0xffffffffU >> prefix));
}

QList<InterfaceAddress> localAddresses()
{
    QList<InterfaceAddress> addresses;
    const QList<QNetworkInterface> interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &one : interfaces) {
        if (!one.flags().testFlag(QNetworkInterface::IsUp) ||
            one.flags().testFlag(QNetworkInterface::IsLoopBack))
            continue;
        const QList<QNetworkAddressEntry> entries = one.addressEntries();
        for (const QNetworkAddressEntry &entry : entries) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol)
                addresses.append({entry.ip(), entry.prefixLength()});
        }
    }
    return addresses;
}

bool isOfALocalNetwork(const QHostAddress &address)
{
    return address.protocol() == QAbstractSocket::IPv4Protocol &&
           (address.isPrivateUse() || address.isLinkLocal());
}

QList<QHostAddress> discoveryTargets(const QList<InterfaceAddress> &addresses)
{
    // A collector that listens on loopback only answers at the first one.
    QList<QHostAddress> targets{QHostAddress(QHostAddress::LocalHost),
                                QHostAddress(QHostAddress::Broadcast)};
    for (const InterfaceAddress &one : addresses) {
        const QHostAddress broadcast = one.broadcast();
        if (isOfALocalNetwork(one.address) && !broadcast.isNull() && !targets.contains(broadcast))
            targets.append(broadcast);
    }
    return targets;
}

} // namespace highraven
