#include "discovery/DiscoveryMessage.h"

#include "secure/ShownName.h"

#include <QJsonDocument>
#include <QJsonObject>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// `text` without its last character, a pair of surrogates being one.
QString withoutLast(QString text)
{
    text.chop(text.size() > 1 && text.back().isLowSurrogate() ? 2 : 1);
    return text;
}

} // namespace

std::optional<QByteArray> DiscoveryAnswer::toDatagram() const
{
    if (!isValid())
        return std::nullopt;
    const auto write = [this](const QString &primary) {
        QJsonObject json{{"port"_L1, port},
                         {"fingerprint"_L1, fingerprint.toString()},
                         {"version"_L1, version},
                         {"name"_L1, name},
                         {"pairing"_L1, isOpenForPairing}};
        if (!primary.isEmpty())
            json.insert("secondary_of"_L1, primary);
        return QJsonDocument(json).toJson(QJsonDocument::Compact);
    };
    QByteArray datagram = write(secondaryOf);
    // The primary's name is what gives way: the collector's own is what people pick it by.
    for (QString primary = secondaryOf;
         datagram.size() > kLargestDiscoveryAnswer && primary.size() > 1;) {
        primary = withoutLast(primary);
        datagram = write(primary.trimmed() + u'\u2026');
    }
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
    const QJsonValue primary = json.value("secondary_of"_L1);
    if (!primary.isUndefined() && !primary.isString())
        return std::nullopt;
    const DiscoveryAnswer answer{
        static_cast<quint16>(port),          *fingerprint,
        json.value("version"_L1).toString(), json.value("name"_L1).toString(),
        json.value("pairing"_L1).toBool(),   primary.toString()};
    if (!answer.isValid())
        return std::nullopt;
    return answer;
}

bool DiscoveryAnswer::isValid() const
{
    // Both texts are shown to a person, who picks a collector by them.
    return port > 0 && !fingerprint.isNull() && isShownName(version) && isShownName(name) &&
           (secondaryOf.isEmpty() || isShownName(secondaryOf));
}

} // namespace highraven
