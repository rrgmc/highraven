#include "protocol/NtfyAddress.h"

#include <QJsonObject>
#include <QRegularExpression>

namespace highraven
{

using namespace Qt::StringLiterals;

std::optional<NtfyAddress> NtfyAddress::fromJson(const QJsonValue &json, QString &error)
{
    if (json.isUndefined())
        return NtfyAddress();
    const auto fail = [&error](const QString &why) {
        error = u"\"ntfy\" "_s + why;
        return std::nullopt;
    };
    if (!json.isObject())
        return fail(u"is not an object such as {\"address\": \"http://ntfy.example/topic\"}"_s);
    for (const QString &key : json.toObject().keys()) {
        if (key != "address"_L1 && key != "token"_L1)
            return fail(u"has an unknown \"%1\""_s.arg(key));
    }
    const QString text = json["address"_L1].toString().trimmed();
    const QString token = json["token"_L1].toString().trimmed();
    if (text.isEmpty()) // off, with the token kept for later
        return NtfyAddress{.server = {}, .topic = {}, .token = token};
    QUrl url(text, QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() ||
        (url.scheme() != "http"_L1 && url.scheme() != "https"_L1))
        return fail(u"needs an \"address\" such as http://ntfy.example/topic"_s);
    if (url.hasQuery() || url.hasFragment() || !url.userInfo().isEmpty())
        return fail(u"has more in its \"address\" than a server and a topic"_s);
    // A server can be below a path of its own; the topic is the last part.
    static const QRegularExpression parts(u"\\A(.*/)([-_A-Za-z0-9]{1,64})/?\\z"_s);
    const auto found = parts.match(url.path());
    if (!found.hasMatch())
        return fail(u"has no topic at the end of its \"address\""_s);
    NtfyAddress address;
    address.topic = found.captured(2);
    url.setPath(found.captured(1));
    address.server = url;
    address.token = token;
    return address;
}

} // namespace highraven
