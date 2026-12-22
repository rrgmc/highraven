#include "discovery/OwnAddresses.h"

#include "secure/PairingLink.h"

#include <QDir>
#include <QFile>
#include <QNetworkInterface>
#include <QNetworkProxy>
#include <QUdpSocket>

#include <algorithm>
#include <array>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr qsizetype kMost = 4;

// The address that the system would leave by to reach `far`. Connecting a UDP socket only asks its
// routes: nothing is sent.
QHostAddress leavesBy(const QString &far)
{
    QUdpSocket socket;
    socket.setProxy(QNetworkProxy::NoProxy);
    socket.connectToHost(QHostAddress(far), 9);
    return socket.state() == QAbstractSocket::ConnectedState ? socket.localAddress()
                                                             : QHostAddress();
}

// Lower is likelier.
int rankOf(const OwnAddress &one)
{
    if (one.isPreferred)
        return 0;
    if (one.address.isPrivateUse())
        return 1;
    // The range that Tailscale uses, and providers behind their own router.
    if (one.address.isInSubnet(QHostAddress(u"100.64.0.0"_s), 10))
        return 2;
    return 3;
}

} // namespace

QList<OwnAddress> ownAddresses()
{
    // Addresses for documentation, which nobody has: any that is far away would do.
    const std::array preferred{leavesBy(u"192.0.2.1"_s), leavesBy(u"2001:db8::1"_s)};
    QList<OwnAddress> own;
    const QList<QNetworkInterface> interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &one : interfaces) {
        const QNetworkInterface::InterfaceFlags flags = one.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) ||
            !flags.testFlag(QNetworkInterface::IsRunning) ||
            flags.testFlag(QNetworkInterface::IsLoopBack))
            continue;
        const bool isInner = isInnerNetwork(one.name()) || isInnerNetwork(one.humanReadableName());
        const QList<QNetworkAddressEntry> entries = one.addressEntries();
        for (const QNetworkAddressEntry &entry : entries) {
            own.append(
                {entry.ip(), std::ranges::find(preferred, entry.ip()) != preferred.end(), isInner});
        }
    }
    return own;
}

bool isInnerNetwork(const QString &name)
{
    // "br-" is Docker's: a plain "br0" is often the computer's own network. "bridge10x" is what
    // macOS shares with virtual machines, and "bridge0" its Thunderbolt ports.
    static const QStringList starts{u"docker"_s, u"br-"_s,    u"veth"_s,    u"virbr"_s,
                                    u"vmnet"_s,  u"vmenet"_s, u"vboxnet"_s, u"bridge10"_s,
                                    u"podman"_s, u"cni"_s,    u"lxcbr"_s,   u"lxdbr"_s};
    static const QStringList parts{u"vethernet"_s, u"virtualbox"_s, u"vmware"_s, u"hyper-v"_s};
    const QString lower = name.toLower();
    return std::ranges::any_of(starts, [&](const QString &s) { return lower.startsWith(s); }) ||
           std::ranges::any_of(parts, [&](const QString &s) { return lower.contains(s); });
}

bool isInAContainersNetwork(const QString &root)
{
    const QDir top(root);
    if (!QFile::exists(top.filePath(u".dockerenv"_s)) &&
        !QFile::exists(top.filePath(u"run/.containerenv"_s)))
        return false;
    // Only a network card has a device behind it, and only the computer's own network has one.
    const QDir cards(top.filePath(u"sys/class/net"_s));
    const QStringList names = cards.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    return std::ranges::none_of(
        names, [&](const QString &name) { return cards.exists(name + u"/device"_s); });
}

QList<QHostAddress> addressesForOthers(const QString &listen, const QList<OwnAddress> &own)
{
    const QHostAddress only(listen);
    if (!only.isNull() && only != QHostAddress(QHostAddress::AnyIPv4) &&
        only != QHostAddress(QHostAddress::AnyIPv6)) {
        return leadsToAnother(only) ? QList{only} : QList<QHostAddress>();
    }
    QList<OwnAddress> usable;
    for (const OwnAddress &one : own) {
        // 192.0.0.0/24 is what a system with IPv6 alone gives itself for old programs.
        if (leadsToAnother(one.address) && (one.isPreferred || !one.isInner) &&
            !one.address.isInSubnet(QHostAddress(u"192.0.0.0"_s), 24))
            usable.append(one);
    }
    const auto isIpv4 = [](const OwnAddress &one) {
        return one.address.protocol() == QAbstractSocket::IPv4Protocol;
    };
    if (std::ranges::any_of(usable, isIpv4))
        usable.removeIf([&](const OwnAddress &one) { return !isIpv4(one); });
    std::ranges::stable_sort(usable, {}, rankOf);
    QList<QHostAddress> addresses;
    for (const OwnAddress &one : usable) {
        QHostAddress plain = one.address;
        plain.setScopeId({});
        if (addresses.size() < kMost && !addresses.contains(plain))
            addresses.append(plain);
    }
    return addresses;
}

} // namespace highraven
