#include "forge/HostGuard.h"

#include <QStringList>

#include <algorithm>
#include <optional>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// An IPv4 address as inet_aton() reads it, which most systems do for a host: one to four numbers,
// each decimal, hexadecimal or octal, of which the last fills what is left.
std::optional<quint32> looseIpv4(const QString &host)
{
    const QStringList parts = host.split(u'.');
    if (parts.size() > 4)
        return std::nullopt;
    quint64 address = 0;
    for (qsizetype i = 0; i < parts.size(); ++i) {
        const QString &part = parts.at(i);
        // Not what toULongLong() takes besides: a sign or a space.
        if (part.isEmpty() || !part.at(0).isDigit())
            return std::nullopt;
        bool isNumber = false;
        quint64 number = 0;
        if (part.startsWith("0x"_L1))
            number = part.size() == 2 ? 0 : part.sliced(2).toULongLong(&isNumber, 16);
        else
            number = part.toULongLong(&isNumber, part.startsWith(u'0') ? 8 : 10);
        isNumber = isNumber || part == "0x"_L1;
        const bool isLast = i + 1 == parts.size();
        const quint64 end = isLast ? quint64(1) << (8 * (4 - i)) : 256;
        if (!isNumber || number >= end)
            return std::nullopt;
        address = isLast ? address + number : address + (number << (8 * (3 - i)));
    }
    return static_cast<quint32>(address);
}

bool isOffLimitsIpv4(quint32 address)
{
    const quint32 first = address >> 24;
    return first == 127 || first == 0 || (address >> 16) == 0xa9fe; // 169.254
}

bool isLinkLocalIpv6(const QHostAddress &address)
{
    return address.protocol() == QAbstractSocket::IPv6Protocol && address.isLinkLocal();
}

} // namespace

bool isOffLimits(const QHostAddress &address)
{
    bool isIpv4 = false;
    const quint32 ipv4 = address.toIPv4Address(&isIpv4); // also of a mapped one
    if (isIpv4)
        return isOffLimitsIpv4(ipv4);
    if (address.protocol() != QAbstractSocket::IPv6Protocol)
        return false;
    if (isLinkLocalIpv6(address))
        return true;
    const Q_IPV6ADDR bytes = address.toIPv6Address();
    // "::", "::1", and the old way to write an IPv4 one in it, such as "::127.0.0.1".
    if (std::all_of(bytes.c, bytes.c + 12, [](quint8 byte) { return byte == 0; })) {
        return isOffLimitsIpv4(quint32(bytes[12]) << 24 | quint32(bytes[13]) << 16 |
                               quint32(bytes[14]) << 8 | quint32(bytes[15]));
    }
    // Amazon's address for a server's own secrets over IPv6; the one over IPv4 is link-local.
    static const QHostAddress metadata(u"fd00:ec2::254"_s);
    return address.isEqual(metadata);
}

bool isOffLimits(const QUrl &url)
{
    // Encoded, so that odd digits and dots of Unicode are the plain ones.
    QString host = url.host(QUrl::FullyEncoded).toLower();
    while (host.endsWith(u'.'))
        host.chop(1);
    if (host == "localhost"_L1 || host.endsWith(".localhost"_L1))
        return true;
    if (const auto address = looseIpv4(host))
        return isOffLimitsIpv4(*address);
    // Without the zone, as in "fe80::1%25eth0".
    const QHostAddress address(host.section(u'%', 0, 0));
    return !address.isNull() && isOffLimits(address);
}

bool isOffLimits(const QList<QHostAddress> &addresses)
{
    if (std::ranges::all_of(addresses, isLinkLocalIpv6))
        return true;
    return std::ranges::any_of(addresses, [](const QHostAddress &address) {
        return !isLinkLocalIpv6(address) && isOffLimits(address);
    });
}

} // namespace highraven
