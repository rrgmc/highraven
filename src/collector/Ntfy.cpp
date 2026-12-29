#include "collector/Ntfy.h"

#include "protocol/NoticeText.h"

#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QUrl>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// More than this many at once help nobody, and a server that is away must not pile them up.
constexpr qsizetype kMaxWaiting = 64;

// Its answer is the message once more, and is not read. A server could send one without an end.
constexpr qint64 kMaxAnswer = 64 * 1024;

} // namespace

Ntfy::Ntfy(NtfyAddress address, std::chrono::milliseconds limit, QObject *parent)
    : QObject(parent), m_address(std::move(address)), m_limit(limit)
{
    m_network.setProxy(QNetworkProxy::NoProxy);
    if (!isToken(m_address.token)) {
        qWarning("ntfy: the token has a space or an odd character in it, so it is left out");
        m_address.token.clear();
    }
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

bool Ntfy::isToken(const QString &text)
{
    return std::ranges::all_of(text, [](QChar c) { return c > u' ' && c < u'\x7f'; });
}

QJsonObject Ntfy::message(const Notice &notice, const QString &topic, Tap tap)
{
    // The project first, as in the apps. Never the question, nor what a status is about.
    QStringList lines{projectShortName(notice.project),
                      notice.title.isEmpty() ? u"a session"_s : notice.title,
                      noticeHeading(notice.kind, notice.reason)};
    lines.removeAll(QString());
    const QString title = lines.takeFirst();
    QJsonObject message{{"topic"_L1, topic},
                        {"title"_L1, title},
                        {"message"_L1, lines.join(u'\n')},
                        {"tags"_L1, QJsonArray{notice.kind}},
                        {"priority"_L1, notice.kind == "needs_input"_L1 ? 4 : 3}};
    if (tap == Tap::OpensTheSession && !notice.sessionId.isEmpty()) {
        const QByteArray session = QUrl::toPercentEncoding(notice.sessionId, ":");
        message.insert("click"_L1, QString::fromLatin1("highraven:session/" + session));
    }
    return message;
}

void Ntfy::send(const Notice &notice, Tap tap)
{
    if (m_waiting.size() >= kMaxWaiting) {
        const Notice oldest = m_waiting.dequeue().notice;
        qWarning("ntfy: too many notices wait, so the oldest is dropped");
        emit done(oldest.id, false);
    }
    m_waiting.enqueue({notice, tap});
    next();
}

void Ntfy::next()
{
    if (m_reply || m_waiting.isEmpty())
        return;
    const auto [notice, tap] = m_waiting.dequeue();
    // To the server's root with the topic in the body, so that a title needs no encoding.
    QNetworkRequest request(m_address.server);
    request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_s);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy); // the token goes nowhere else
    if (!m_address.token.isEmpty())
        request.setRawHeader("Authorization", "Bearer " + m_address.token.toUtf8());
    request.setTransferTimeout(m_limit);
    m_reply = m_network.post(
        request,
        QJsonDocument(message(notice, m_address.topic, tap)).toJson(QJsonDocument::Compact));
    connect(m_reply, &QNetworkReply::readyRead, m_reply, [reply = m_reply.data()] {
        if (reply->bytesAvailable() > kMaxAnswer)
            reply->abort(); // it was taken or not: the status is there
    });
    connect(
        m_reply, &QNetworkReply::finished, this, [this, reply = m_reply.data(), id = notice.id] {
            m_reply = nullptr;
            reply->deleteLater();
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const bool arrived = status >= 200 && status < 300;
            if (!arrived)
                qWarning("ntfy: notice %lld did not arrive: %s", static_cast<long long>(id),
                         qPrintable(status ? u"status %1"_s.arg(status) : reply->errorString()));
            next();
            emit done(id, arrived);
        });
}

} // namespace highraven
