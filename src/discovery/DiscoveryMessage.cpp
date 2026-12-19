#include "discovery/DiscoveryMessage.h"

#include "secure/ShownName.h"

#include <QJsonDocument>
#include <QJsonObject>

namespace highraven
{

using namespace Qt::StringLiterals;

std::optional<QByteArray> DiscoveryAnswer::toDatagram() const
{
    if (!isValid())
        return std::nullopt;
    const QByteArray datagram = QJsonDocument({{"port"_L1, port},
                                               {"fingerprint"_L1, fingerprint.toString()},
                                               {"version"_L1, version},
                                               {"name"_L1, name},
                                               {"pairing"_L1, isOpenForPairing}})
                                    .toJson(QJsonDocument::Compact);
    if (datagram.size() > kLargestDiscoveryAnswer)
        return std::nullopt;
    return datagram;
}

std::optional<DiscoveryAnswer> DiscoveryAnswer::parse(const QByteArray &datagram)
{
    if (datagram.size() > kLargestDiscoveryAnswer)
        return std::nullopt;
    const QJsonObject json = QJsonDocument::fromJson(datagram).object();
    const int port = json.value("port"_L1).toInt();
    const auto fingerprint = Fingerprint::fromString(json.value("fingerprint"_L1).toString());
    if (port < 1 || port > 65535 || !fingerprint)
        return std::nullopt;
    const DiscoveryAnswer answer{
        static_cast<quint16>(port), *fingerprint, json.value("version"_L1).toString(),
        json.value("name"_L1).toString(), json.value("pairing"_L1).toBool()};
    if (!answer.isValid())
        return std::nullopt;
    return answer;
}

bool DiscoveryAnswer::isValid() const
{
    // Both texts are shown to a person, who picks a collector by them.
    return port > 0 && !fingerprint.isNull() && isShownName(version) && isShownName(name);
}

} // namespace highraven
