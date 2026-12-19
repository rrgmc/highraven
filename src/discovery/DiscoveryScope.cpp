#include "discovery/DiscoveryScope.h"

#include <algorithm>

namespace highraven
{

DiscoveryScope::DiscoveryScope(const QString &host)
{
    const bool isLocalhost = host.compare(QLatin1StringView("localhost"), Qt::CaseInsensitive) == 0;
    const QHostAddress address =
        isLocalhost ? QHostAddress(QHostAddress::LocalHost) : QHostAddress(host);
    if (host.isEmpty() || address == QHostAddress::AnyIPv4 || address == QHostAddress::AnyIPv6 ||
        address == QHostAddress::Any)
        return;
    if (address.isNull()) {
        m_note = QStringLiteral("\"%1\" is a name and not an address, so discovery answers on "
                                "every address, also where the collector does not listen")
                     .arg(host);
    } else if (address.protocol() != QAbstractSocket::IPv4Protocol) {
        m_bind.clear();
        m_answersItself = false;
        m_answersNetwork = false;
        m_note = QStringLiteral("the collector listens on the IPv6 address %1 only, where "
                                "discovery does not work")
                     .arg(host);
    } else if (address.isLoopback()) {
        m_bind = QHostAddress(QHostAddress::LocalHost);
        m_answersNetwork = false;
        m_note = QStringLiteral("the collector listens on this machine only, so discovery answers "
                                "no other");
    } else {
        m_answersItself = false;
        m_only = address;
        m_note = QStringLiteral("the collector listens on %1 only, so discovery answers only the "
                                "network of that address")
                     .arg(host);
    }
}

bool DiscoveryScope::allows(const QHostAddress &source,
                            const QList<InterfaceAddress> &addresses) const
{
    if (source.protocol() != QAbstractSocket::IPv4Protocol)
        return false;
    if (source.isLoopback())
        return m_answersItself;
    if (!m_answersNetwork || !isOfALocalNetwork(source))
        return false;
    return std::ranges::any_of(addresses, [&](const InterfaceAddress &one) {
        return isOfALocalNetwork(one.address) && one.contains(source) &&
               (m_only.isNull() || one.address == m_only);
    });
}

} // namespace highraven
