#include "forge/ForgeHttp.h"

#include "forge/HostGuard.h"

#include <QEventLoop>
#include <QHostInfo>
#include <QNetworkProxyFactory>
#include <QNetworkReply>
#include <QThread>
#include <QTimer>

#include <memory>
#include <optional>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;
using namespace std::chrono;

void ForgeHttp::lookUp(const QString &host, const QObject *receiver,
                       const std::function<void(const QHostInfo &)> &found)
{
    QHostInfo::lookupHost(host, receiver, found);
}

ForgeHttp::ForgeHttp(const ForgeLimits &limits, bool isGuarded, Lookup lookup)
    : m_limits(limits),
      m_isGuarded(isGuarded),
      m_lookup(std::move(lookup)),
      m_end(steady_clock::now() + limits.call)
{
    // Following one to another server would give the token away. On the same one GitLab sends a
    // question about a project that was renamed on to where it is now.
    m_network.setRedirectPolicy(QNetworkRequest::SameOriginRedirectPolicy);
}

ForgeHttp::Answer ForgeHttp::get(QNetworkRequest request)
{
    return send(request, "GET", {});
}

ForgeHttp::Answer ForgeHttp::post(QNetworkRequest request, const QByteArray &body)
{
    return send(request, "POST", body);
}

bool ForgeHttp::isOver() const
{
    return steady_clock::now() >= m_end || QThread::currentThread()->isInterruptionRequested();
}

milliseconds ForgeHttp::limit() const
{
    const auto left = ceil<milliseconds>(m_end - steady_clock::now());
    return std::clamp<milliseconds>(left, 1ms, m_limits.request);
}

// Looks the name up at each request, as its addresses can change after the entry was added. The
// connection that follows takes the same ones: Qt keeps them for a minute.
QString ForgeHttp::refusalOf(const QUrl &url) const
{
    const QString offLimits =
        u"its address is one that only the collector's own computer may add a token for"_s;
    if (isOffLimits(url))
        return offLimits;
    const QString host = url.host(QUrl::FullyEncoded);
    if (!QHostAddress(host).isNull())
        return {};

    std::optional<QHostInfo> found;
    QObject receiver; // when it is gone, an answer that is late goes nowhere
    QEventLoop loop;
    m_lookup(host, &receiver, [&](const QHostInfo &info) {
        found = info;
        loop.quit();
    });
    QTimer::singleShot(limit(), &loop, &QEventLoop::quit);
    if (!found)
        loop.exec();
    if (!found) {
        return QThread::currentThread()->isInterruptionRequested() ? u"stopped"_s
                                                                   : u"no answer in time"_s;
    }
    if (found->error() == QHostInfo::NoError && !found->addresses().isEmpty())
        return isOffLimits(found->addresses()) ? offLimits : QString();
    // Behind a proxy the names outside can be the proxy's alone to look up. Without one, the
    // connection must not find what this did not.
    const auto proxies = QNetworkProxyFactory::proxyForQuery(QNetworkProxyQuery(url));
    const bool hasProxy = !proxies.isEmpty() && proxies.first().type() != QNetworkProxy::NoProxy;
    return hasProxy ? QString() : found->errorString();
}

ForgeHttp::Answer ForgeHttp::send(QNetworkRequest &request, const QByteArray &method,
                                  const QByteArray &body)
{
    Answer answer;
    if (isOver()) {
        answer.error = u"the time for this call is over"_s;
        return answer;
    }
    if (m_isGuarded) {
        answer.error = refusalOf(request.url());
        if (!answer.error.isEmpty())
            return answer;
    }
    request.setHeader(QNetworkRequest::UserAgentHeader, u"highraven-collector"_s);
    request.setRawHeader("Accept", "application/json");
    request.setMaximumRedirectsAllowed(3);
    const std::unique_ptr<QNetworkReply> reply(method == "POST" ? m_network.post(request, body)
                                                                : m_network.get(request));

    QString ended;
    const auto end = [&reply, &ended](const QString &why) {
        if (ended.isEmpty()) {
            ended = why;
            reply->abort();
        }
    };
    // A limit of its own: Qt's is for the time without a byte, and a server can send one now and
    // then for ever.
    QTimer limit;
    limit.setSingleShot(true);
    QObject::connect(&limit, &QTimer::timeout, reply.get(),
                     [&end] { end(u"no answer in time"_s); });
    limit.start(this->limit());
    QObject::connect(reply.get(), &QNetworkReply::readyRead, reply.get(), [&] {
        if (reply->bytesAvailable() > m_limits.bytes)
            end(u"the answer is too large"_s);
    });

    QEventLoop loop;
    QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
    if (!reply->isFinished())
        loop.exec();
    if (!reply->isFinished()) // the thread is to stop: ForgeCalls ends every loop in it
        end(u"stopped"_s);

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (!ended.isEmpty()) {
        answer.error = ended;
        return answer;
    }
    // A status of 400 or more is an error of Qt's too, and a whole answer for us.
    if (status == 0 || (status < 400 && reply->error() != QNetworkReply::NoError)) {
        answer.error = reply->errorString();
        return answer;
    }
    if (reply->bytesAvailable() > m_limits.bytes) {
        answer.error = u"the answer is too large"_s;
        return answer;
    }
    answer.status = status;
    answer.headers = reply->headers();
    answer.body = reply->readAll();
    return answer;
}

std::optional<qint64> numberIn(const QHttpHeaders &headers, QAnyStringView name)
{
    bool isNumber = false;
    const qint64 number = headers.value(name).trimmed().toByteArray().toLongLong(&isNumber);
    if (!isNumber || number < 0)
        return std::nullopt;
    return number;
}

} // namespace highraven
