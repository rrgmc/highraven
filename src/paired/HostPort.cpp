#include "paired/HostPort.h"

#include <QHostAddress>
#include <QUrl>

namespace highraven
{

using namespace Qt::StringLiterals;

std::optional<HostPort> HostPort::parse(const QString &text, quint16 defaultPort)
{
    QString place = text.trimmed();
    if (place.startsWith("https://"_L1))
        place = place.sliced(8);
    if (place.endsWith(u'/'))
        place.chop(1);
    // An IPv6 address holds colons of its own, and stands in brackets only before a port.
    if (QHostAddress(place).protocol() == QAbstractSocket::IPv6Protocol)
        place = u'[' + place + u']';
    if (place.isEmpty() || place.contains(u'/') || place.contains(u'@') || place.contains(u'?') ||
        place.contains(u'#') || place.contains(u' '))
        return std::nullopt;
    const QUrl url(u"https://"_s + place, QUrl::StrictMode);
    const int port = url.port(defaultPort);
    if (!url.isValid() || url.host().isEmpty() || port < 1)
        return std::nullopt;
    return HostPort{url.host(), static_cast<quint16>(port)};
}

QString HostPort::toString() const
{
    const bool hasColons = host.contains(u':');
    return (hasColons ? u'[' + host + u']' : host) + u':' + QString::number(port);
}

} // namespace highraven
