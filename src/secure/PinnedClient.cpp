#include "secure/PinnedClient.h"

#include <QHostInfo>
#include <QJsonDocument>
#include <QNetworkProxy>
#include <QSslConfiguration>

#include <algorithm>
#include <utility>

namespace highraven
{

namespace
{

// Qt asks the other kind of address too when the first has not answered after 0.3 s. A refusal that
// took longer than this, as on Windows, where one takes seconds, has been tried at both already.
constexpr std::chrono::milliseconds kAtOnce{1000};

} // namespace

using Result = PinnedAnswer::Result;

std::optional<QJsonObject> PinnedAnswer::json() const
{
    const QJsonDocument document = QJsonDocument::fromJson(body);
    if (!document.isObject())
        return std::nullopt;
    return document.object();
}

PinnedReply::PinnedReply(Kind kind, std::chrono::milliseconds limit, qint64 maxBody,
                         QObject *parent)
    : QObject(parent), m_kind(kind), m_maxBody(maxBody)
{
    m_limit.setSingleShot(true);
    m_limit.setInterval(limit);
    connect(&m_limit, &QTimer::timeout, this,
            [this] { end(Result::TimedOut, QStringLiteral("no answer in time")); });
}

void PinnedReply::start(const QString &host, Ask ask)
{
    m_host = host;
    m_ask = std::move(ask);
    m_started.start();
    m_limit.start();
    askAt(host);
}

void PinnedReply::askAt(const QString &host)
{
    m_reply = m_ask(host);
    m_reply->setParent(this);
    connect(m_reply, &QNetworkReply::encrypted, this, [this] { m_encrypted = true; });
    connect(m_reply, &QNetworkReply::readyRead, this, &PinnedReply::read);
    connect(m_reply, &QNetworkReply::finished, this, &PinnedReply::finish);
}

// Qt gives up when the first address of a name refuses at once, as "localhost" does on macOS where
// the server listens on IPv4 only: ::1 comes first. So the others are asked from here. False when
// there is none left, or when the request may have been sent already.
bool PinnedReply::askAtNextAddress()
{
    const QNetworkReply::NetworkError error = m_reply->error();
    if (m_encrypted || (error != QNetworkReply::ConnectionRefusedError &&
                        error != QNetworkReply::UnknownNetworkError))
        return false;
    if (!m_lookedUp) {
        m_lookedUp = true;
        if (!QHostAddress(m_host).isNull() || m_started.durationElapsed() > kAtOnce)
            return false;
        QHostInfo::lookupHost(m_host, this, [this](const QHostInfo &info) {
            m_addresses = info.addresses();
            finish();
        });
        return true;
    }
    if (m_addresses.isEmpty())
        return false;
    m_reply->disconnect(this);
    m_reply->deleteLater();
    askAt(m_addresses.takeFirst().toString());
    return true;
}

void PinnedReply::abort()
{
    end(Result::Aborted, QStringLiteral("aborted"));
}

void PinnedReply::read()
{
    if (m_decided)
        return;
    const QByteArray data = m_reply->readAll();
    if (m_kind == Kind::Whole) {
        m_answer.body += data;
        if (m_answer.body.size() > m_maxBody)
            end(Result::TooLarge, QStringLiteral("the answer is too large"));
        return;
    }
    m_limit.start(); // again: the stream is alive
    m_heard = SteadyClock::now();
    if (!m_opened) {
        m_opened = true;
        emit opened(m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(),
                    m_reply->headers());
    }
    if (!m_decided && !data.isEmpty()) // a slot above may have ended it
        emit received(data);
}

void PinnedReply::end(Result reason, const QString &error)
{
    if (m_decided || m_finished)
        return;
    m_decided = true;
    m_answer.result = reason;
    m_answer.error = error;
    m_answer.body.clear(); // half an answer is none
    // finish() runs before either returns. This may be gone then, if a slot deleted the client.
    if (m_reply->isFinished()) // also while the next address is being looked up
        finish();
    else
        m_reply->abort();
}

void PinnedReply::finish()
{
    if (m_finished || (!m_decided && askAtNextAddress()))
        return;
    m_limit.stop();
    if (!m_decided) {
        read();
        if (m_finished) // the last part was one too many
            return;
    }
    m_finished = true;
    if (!m_decided) {
        const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError error = m_reply->error();
        // The codes below 200 are the network's, and this one means an answer that makes no sense.
        // The others only repeat the HTTP status.
        const bool broken =
            error != QNetworkReply::NoError &&
            (error < QNetworkReply::ContentAccessDenied || error == QNetworkReply::ProtocolFailure);
        if (status > 0 && !broken) {
            m_answer.result = Result::Answered;
        } else {
            m_answer.result = error == QNetworkReply::SslHandshakeFailedError ? Result::WrongServer
                                                                              : Result::Unreachable;
            m_answer.error = m_reply->errorString();
            m_answer.body.clear();
        }
        m_answer.status = status;
        m_answer.headers = m_reply->headers();
    }
    emit finished(m_answer);
    deleteLater();
}

PinnedClient::PinnedClient(const Fingerprint &expected, QObject *parent)
    : PinnedClient(expected, false, parent)
{
}

PinnedClient::PinnedClient(TrustFirst, QObject *parent) : PinnedClient({}, true, parent) {}

PinnedClient::PinnedClient(const Fingerprint &expected, bool trustFirst, QObject *parent)
    : QObject(parent), m_trustFirst(trustFirst), m_expected(expected)
{
    m_network.setProxy(QNetworkProxy::NoProxy);
    m_network.setRedirectPolicy(QNetworkRequest::ManualRedirectPolicy);
}

PinnedClient::~PinnedClient()
{
    const QList<PinnedReply *> replies = findChildren<PinnedReply *>(Qt::FindDirectChildrenOnly);
    for (PinnedReply *reply : replies)
        reply->abort();
    qDeleteAll(findChildren<PinnedReply *>(Qt::FindDirectChildrenOnly));
}

void PinnedClient::stopTelling(const QObject *receiver)
{
    for (PinnedReply *reply : findChildren<PinnedReply *>(Qt::FindDirectChildrenOnly))
        disconnect(reply, nullptr, receiver, nullptr);
}

void PinnedClient::setAddress(const QString &host, quint16 port)
{
    m_host = host;
    m_port = port;
}

void PinnedClient::setToken(const QByteArray &token)
{
    Q_ASSERT(!m_trustFirst);
    m_token = token;
}

void PinnedClient::setHeader(const QByteArray &name, const QByteArray &value)
{
    m_headers.replaceOrAppend(name, value);
}

QNetworkRequest PinnedClient::request(const QByteArray &path) const
{
    QUrl url = QUrl::fromEncoded(path, QUrl::StrictMode);
    url.setScheme(QStringLiteral("https"));
    url.setHost(m_host);
    url.setPort(m_port);
    QNetworkRequest request(url);

    QSslConfiguration tls = QSslConfiguration::defaultConfiguration();
    tls.setProtocol(QSsl::TlsV1_2OrLater);
    tls.setPeerVerifyMode(QSslSocket::VerifyPeer);
    // Qt waits for an answer about a server's key only where the system finds something wrong with
    // its certificate: with none wrong it tells, but goes on sending. So make sure that something
    // always is: no authority is trusted, and the name is one that nobody can have (RFC 2606).
    tls.setCaCertificates({});
    request.setPeerVerifyName(QStringLiteral("collector.invalid"));
    request.setSslConfiguration(tls);

    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::AlwaysNetwork);
    QHttpHeaders headers = m_headers;
    if (!m_token.isEmpty() && !m_trustFirst) {
        headers.replaceOrAppend(QHttpHeaders::WellKnownHeader::Authorization, "Bearer " + m_token);
    }
    request.setHeaders(headers);
    return request;
}

PinnedReply *PinnedClient::send(const QByteArray &method, const QByteArray &path,
                                const QJsonObject &body, std::chrono::milliseconds limit,
                                qint64 maxBody)
{
    QNetworkRequest what = request(path);
    QByteArray content;
    if (!body.isEmpty()) {
        content = QJsonDocument(body).toJson(QJsonDocument::Compact);
        what.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    }
    return watch(
        what,
        [this, method, content](const QNetworkRequest &to) {
            return m_network.sendCustomRequest(to, method, content);
        },
        PinnedReply::Kind::Whole, limit, maxBody);
}

PinnedReply *PinnedClient::follow(const QByteArray &path, const QHttpHeaders &headers,
                                  std::chrono::milliseconds silence)
{
    QNetworkRequest what = request(path);
    QHttpHeaders all = what.headers();
    for (qsizetype i = 0; i < headers.size(); ++i)
        all.replaceOrAppend(headers.nameAt(i), headers.valueAt(i));
    all.replaceOrAppend(QHttpHeaders::WellKnownHeader::Accept, "text/event-stream");
    what.setHeaders(all);
    return watch(
        what, [this](const QNetworkRequest &to) { return m_network.get(to); },
        PinnedReply::Kind::Stream, silence, 0);
}

bool PinnedClient::hasLiveStream(std::chrono::milliseconds within) const
{
    const auto replies = findChildren<PinnedReply *>(Qt::FindDirectChildrenOnly);
    return std::ranges::any_of(replies, [within](const PinnedReply *reply) {
        return reply->m_kind == PinnedReply::Kind::Stream && !reply->m_decided &&
               !reply->m_finished && reply->m_heard &&
               SteadyClock::now() - *reply->m_heard <= within;
    });
}

PinnedReply *PinnedClient::watch(const QNetworkRequest &what,
                                 std::function<QNetworkReply *(const QNetworkRequest &)> send,
                                 PinnedReply::Kind kind, std::chrono::milliseconds limit,
                                 qint64 maxBody)
{
    auto *watched = new PinnedReply(kind, limit, maxBody, this);
    watched->start(m_host, [this, what, send = std::move(send), watched](const QString &host) {
        QUrl url = what.url();
        url.setHost(host);
        QNetworkRequest to = what;
        to.setUrl(url);
        QNetworkReply *reply = send(to);
        connect(reply, &QNetworkReply::sslErrors, this,
                [this, reply](const QList<QSslError> &errors) {
                    // These errors, which name this certificate. Ignoring all of them would also
                    // let another server in, should Qt connect again for the same request.
                    if (isRight(*reply))
                        reply->ignoreSslErrors(errors);
                });
        // Should the system find nothing wrong after all. The request may be on its way then, so
        // the two measures in request() are what keeps it here.
        connect(reply, &QNetworkReply::encrypted, this, [this, reply, watched] {
            if (!isRight(*reply))
                watched->end(Result::WrongServer,
                             QStringLiteral("another key than the expected one"));
        });
        return reply;
    });
    return watched;
}

bool PinnedClient::isRight(const QNetworkReply &reply)
{
    const Fingerprint found = Fingerprint::of(reply.sslConfiguration().peerCertificate());
    if (m_trustFirst && m_expected.isNull())
        m_expected = found;
    if (found.isNull() || found != m_expected) {
        m_refused = found;
        return false;
    }
    m_server = found;
    return true;
}

} // namespace highraven
