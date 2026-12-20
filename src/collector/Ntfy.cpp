#include "collector/Ntfy.h"

#include "protocol/NoticeText.h"

#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QRegularExpression>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// More than this many at once help nobody, and a server that is away must not pile them up.
constexpr qsizetype kMaxWaiting = 64;

} // namespace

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

Ntfy::Ntfy(NtfyAddress address, std::chrono::milliseconds limit, QObject *parent)
    : QObject(parent), m_address(std::move(address)), m_limit(limit)
{
    m_network.setProxy(QNetworkProxy::NoProxy);
    if (!m_address.token.isEmpty() && m_address.server.scheme() == "http"_L1 &&
        !QHostAddress(m_address.server.host()).isLoopback())
        qWarning("ntfy: the address is plain HTTP, so anybody on the way can read its token");
}

Ntfy::~Ntfy()
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        delete m_reply;
    }
}

QJsonObject Ntfy::message(const Notice &notice, const QString &topic)
{
    return {{"topic"_L1, topic},
            {"title"_L1, noticeTitle(notice)},
            {"message"_L1, noticePlace(notice)},
            {"tags"_L1, QJsonArray{notice.kind}},
            {"priority"_L1, notice.kind == "needs_input"_L1 ? 4 : 3}};
}

void Ntfy::send(const Notice &notice)
{
    if (m_waiting.size() >= kMaxWaiting) {
        const Notice oldest = m_waiting.dequeue();
        qWarning("ntfy: too many notices wait, so the oldest is dropped");
        emit done(oldest.id, false);
    }
    m_waiting.enqueue(notice);
    next();
}

void Ntfy::next()
{
    if (m_reply || m_waiting.isEmpty())
        return;
    const Notice notice = m_waiting.dequeue();
    // To the server's root with the topic in the body, so that a title needs no encoding.
    QNetworkRequest request(m_address.server);
    request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_s);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy); // the token goes nowhere else
    if (!m_address.token.isEmpty())
        request.setRawHeader("Authorization", "Bearer " + m_address.token.toUtf8());
    request.setTransferTimeout(m_limit);
    m_reply = m_network.post(
        request, QJsonDocument(message(notice, m_address.topic)).toJson(QJsonDocument::Compact));
    connect(m_reply, &QNetworkReply::finished, this, [this, reply = m_reply.data(), notice] {
        m_reply = nullptr;
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool arrived = status >= 200 && status < 300;
        if (!arrived)
            qWarning("ntfy: notice %lld did not arrive: %s", static_cast<long long>(notice.id),
                     qPrintable(status ? u"status %1"_s.arg(status) : reply->errorString()));
        next();
        emit done(notice.id, arrived);
    });
}

} // namespace highraven
