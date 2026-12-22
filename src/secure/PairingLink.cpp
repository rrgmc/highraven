#include "secure/PairingLink.h"

#include "secure/ShownName.h"

#include <QHash>
#include <QStringDecoder>
#include <QUrl>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kVersion = 1;
constexpr qsizetype kLongest = 2048;
constexpr qsizetype kMostHosts = 8;
constexpr auto kScheme = "highraven:"_L1;
constexpr auto kStart = "pair?"_L1;

// What may stand in the query of a link (RFC 3986), with "%" for the rest.
bool isOfALink(QChar c)
{
    const char16_t u = c.unicode();
    return (u >= u'a' && u <= u'z') || (u >= u'A' && u <= u'Z') || (u >= u'0' && u <= u'9') ||
           (u != 0 && u < 128 && "-._~!$&'()*+,;=:@/?%"_L1.contains(c));
}

// Digits alone, with no zero before them.
std::optional<int> numberOf(const QString &text, int largest)
{
    const bool isDigits = std::ranges::all_of(text, [](QChar c) { return c >= u'0' && c <= u'9'; });
    if (text.isEmpty() || text.size() > 5 || !isDigits || text.startsWith(u'0'))
        return std::nullopt;
    const int number = text.toInt();
    return number <= largest ? std::optional(number) : std::nullopt;
}

int hexOf(QChar c)
{
    const char16_t u = c.toLower().unicode();
    return u >= u'0' && u <= u'9' ? u - u'0' : u >= u'a' && u <= u'f' ? u - u'a' + 10 : -1;
}

// Nothing when a "%" has no two digits after it, or when the bytes are no UTF-8.
std::optional<QString> decoded(const QString &text)
{
    QByteArray bytes;
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text.at(i) != u'%') {
            bytes.append(text.at(i).toLatin1());
            continue;
        }
        const int high = i + 2 < text.size() ? hexOf(text.at(i + 1)) : -1;
        const int low = i + 2 < text.size() ? hexOf(text.at(i + 2)) : -1;
        if (high < 0 || low < 0)
            return std::nullopt;
        bytes.append(static_cast<char>(high * 16 + low));
        i += 2;
    }
    QStringDecoder decoder(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
    const QString result = decoder.decode(bytes);
    return decoder.hasError() ? std::nullopt : std::optional(result);
}

// An address as a link has it: four numbers, or IPv6 with no brackets and no zone.
std::optional<QHostAddress> addressOf(const QString &text)
{
    const QHostAddress address(text);
    // Qt also reads other ways to write IPv4, such as "192.0.522".
    const bool isPlain = address.protocol() == QAbstractSocket::IPv4Protocol
                             ? address.toString() == text
                             : address.scopeId().isEmpty() && !text.contains(u'%');
    return isPlain && leadsToAnother(address) ? std::optional(address) : std::nullopt;
}

} // namespace

bool leadsToAnother(const QHostAddress &address)
{
    if (address.isNull() || address.isLoopback() || address.isLinkLocal() ||
        address.isMulticast() || address.isBroadcast())
        return false;
    if (address.protocol() == QAbstractSocket::IPv4Protocol)
        return !address.isInSubnet(QHostAddress(u"0.0.0.0"_s), 8);
    bool isIpv4 = false; // written as IPv6, which is no address to connect to
    address.toIPv4Address(&isIpv4);
    return address.protocol() == QAbstractSocket::IPv6Protocol && !isIpv4 &&
           address != QHostAddress(QHostAddress::AnyIPv6);
}

QString PairingLink::toString() const
{
    QStringList places;
    for (const QHostAddress &host : hosts) {
        QHostAddress plain = host;
        plain.setScopeId({}); // means something on this computer only
        if (leadsToAnother(plain) && places.size() < kMostHosts)
            places.append(plain.toString());
    }
    if (places.isEmpty() || port == 0 || fingerprint.isNull())
        return {};
    return kScheme + kStart +
           u"v=%1&host=%2&port=%3&name=%4&key=%5"_s.arg(
               QString::number(kVersion), places.join(u','), QString::number(port),
               QString::fromLatin1(QUrl::toPercentEncoding(toShownName(name))),
               fingerprint.toString());
}

std::optional<PairingLink> PairingLink::fromString(const QString &text, Problem *problem)
{
    const auto refused = [problem](Problem why) {
        if (problem)
            *problem = why;
        return std::nullopt;
    };
    if (text.size() > kLongest || !text.startsWith(kScheme, Qt::CaseInsensitive) ||
        !text.sliced(kScheme.size()).startsWith(kStart) || !std::ranges::all_of(text, isOfALink))
        return refused(Problem::NotALink);

    QHash<QString, QString> values;
    const QStringList parts = text.sliced(kScheme.size() + kStart.size()).split(u'&');
    for (const QString &part : parts) {
        const qsizetype equals = part.indexOf(u'=');
        const QString key = equals < 0 ? part : part.first(equals);
        if (!QStringList{u"v"_s, u"host"_s, u"port"_s, u"name"_s, u"key"_s}.contains(key))
            continue; // of a later version, or nothing at all
        if (equals < 0 || values.contains(key))
            return refused(Problem::NotALink);
        values.insert(key, part.sliced(equals + 1));
    }
    // First, as another version may write the rest in another way.
    const auto version = numberOf(values.value(u"v"_s), 99999);
    if (!version)
        return refused(Problem::NotALink);
    if (*version != kVersion)
        return refused(Problem::OtherVersion);

    PairingLink link;
    const auto places = decoded(values.value(u"host"_s));
    const auto port = numberOf(values.value(u"port"_s), 65535);
    const auto name = decoded(values.value(u"name"_s));
    const auto key = Fingerprint::fromString(values.value(u"key"_s));
    if (!places || !port || !name || !isShownName(*name) || !key)
        return refused(Problem::NotALink);
    const QStringList hosts = places->split(u',');
    if (hosts.size() > kMostHosts)
        return refused(Problem::NotALink);
    for (const QString &host : hosts) {
        const auto address = addressOf(host);
        if (!address)
            return refused(Problem::NotALink);
        link.hosts.append(*address);
    }
    link.port = static_cast<quint16>(*port);
    link.name = *name;
    link.fingerprint = *key;
    return link;
}

} // namespace highraven
