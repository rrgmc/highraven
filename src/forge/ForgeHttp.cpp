#include "forge/ForgeHttp.h"

#include <QEventLoop>
#include <QNetworkReply>
#include <QThread>
#include <QTimer>

#include <memory>

namespace highraven
{

using namespace Qt::StringLiterals;
using namespace std::chrono;

ForgeHttp::ForgeHttp(const ForgeLimits &limits)
    : m_limits(limits), m_end(steady_clock::now() + limits.call)
{
    // Following one to another server would give the token away.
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

ForgeHttp::Answer ForgeHttp::send(QNetworkRequest &request, const QByteArray &method,
                                  const QByteArray &body)
{
    Answer answer;
    if (isOver()) {
        answer.error = u"the time for this call is over"_s;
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
    const auto left = ceil<milliseconds>(m_end - steady_clock::now());
    limit.start(std::clamp<milliseconds>(left, 1ms, m_limits.request));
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
