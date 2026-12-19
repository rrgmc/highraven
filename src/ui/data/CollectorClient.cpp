#include "ui/data/CollectorClient.h"

#include "protocol/ProtocolVersion.h"
#include "ui/data/CollectorChoice.h"

#include <QJsonDocument>
#include <QNetworkProxy>
#include <QNetworkReply>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

int statusOf(const QNetworkReply &reply)
{
    return reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
}

QString noAnswer(const QNetworkReply &reply)
{
    return CollectorClient::tr("No collector answers at %1.")
        .arg(reply.url().toString(QUrl::RemovePath | QUrl::RemoveQuery));
}

// What went wrong, in the user's words when it is something they can act on.
QString wordsFor(const QNetworkReply &reply, const QJsonObject &json)
{
    switch (statusOf(reply)) {
    case 0:
        return reply.error() == QNetworkReply::ConnectionRefusedError ? noAnswer(reply)
                                                                      : reply.errorString();
    case 401:
    case 403:
        return CollectorClient::tr("The collector does not accept this computer's token.");
    case 426:
        return CollectorClient::tr("The collector is older than this app. Update the collector.");
    default:
        break;
    }
    const QString message = json.value("message"_L1).toString();
    return message.isEmpty() ? reply.errorString() : message;
}

} // namespace

CollectorClient::CollectorClient(CollectorChoice &choice, const Timing &timing, QObject *parent)
    : QObject(parent), m_choice(choice), m_timing(timing), m_wait(timing.firstRetry)
{
    // A collector is on this machine or on a private network.
    m_network.setProxy(QNetworkProxy::NoProxy);
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &CollectorClient::connectStream);
    m_silence.setSingleShot(true);
    connect(&m_silence, &QTimer::timeout, this, [this] {
        const QString problem = m_stream && statusOf(*m_stream) == 0
                                    ? noAnswer(*m_stream)
                                    : tr("The collector has stopped answering.");
        closeStream();
        setState(State::Offline, problem);
        m_choice.failed();
        retryLater();
    });
    connect(&choice, &CollectorChoice::currentChanged, this, [this] {
        if (!m_started)
            return;
        closeStream();
        setState(State::Connecting);
        reconnect();
    });
}

CollectorClient::~CollectorClient()
{
    closeStream();
}

void CollectorClient::start()
{
    m_started = true;
    reconnect();
}

void CollectorClient::reconnect()
{
    m_wait = m_timing.firstRetry;
    m_retry.start(0);
}

QNetworkRequest CollectorClient::request(const QString &path, const QUrlQuery &query) const
{
    QUrl url = m_choice.current() ? m_choice.current()->address : QUrl();
    url.setPath(path, QUrl::DecodedMode); // what has a meaning in an address is encoded
    if (!query.isEmpty())
        url.setQuery(query);
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy); // the token goes nowhere else
    request.setRawHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    m_choice.authorise(request);
    return request;
}

void CollectorClient::connectStream()
{
    closeStream();
    m_choice.refresh();
    m_retry.stop(); // when that found another one, this is already the attempt for it
    if (!m_choice.current()) {
        setState(State::NoCollector, m_choice.problem());
        retryLater();
        return;
    }
    if (m_state == State::NoCollector)
        setState(State::Connecting);
    QNetworkRequest stream = request(u"/stream"_s);
    stream.setRawHeader("Accept", "text/event-stream");
    stream.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    m_stream = m_network.get(stream);
    m_choice.watch(m_stream);
    connect(m_stream, &QNetworkReply::readyRead, this, &CollectorClient::read);
    connect(m_stream, &QNetworkReply::finished, this, &CollectorClient::streamEnded);
    m_silence.start(m_timing.firstAnswer);
}

void CollectorClient::closeStream()
{
    m_silence.stop();
    m_parser.clear();
    if (QNetworkReply *stream = m_stream) {
        m_stream = nullptr;
        stream->disconnect(this);
        stream->abort();
        stream->deleteLater();
    }
}

void CollectorClient::read()
{
    if (!m_stream || statusOf(*m_stream) != 200)
        return; // the body is an error, read at the end
    m_silence.start(m_timing.silence);
    const QPointer<QNetworkReply> stream = m_stream;
    const bool makesSense = m_parser.add(stream->readAll(), [this, &stream](const auto &message) {
        if (m_stream == stream) // what it led to may have closed it
            take(message);
    });
    if (!makesSense && m_stream == stream) {
        closeStream();
        setState(State::Offline, tr("The collector's answer makes no sense."));
        retryLater();
    }
}

void CollectorClient::take(const EventStreamParser::Message &message)
{
    const QJsonObject data = QJsonDocument::fromJson(message.data).object();
    if (message.event == "reset") {
        m_wait = m_timing.firstRetry;
        setState(State::Connected);
        m_choice.reached();
        emit reset();
    } else if (message.event == "session") {
        emit sessionChanged(Session::fromJson(data));
    } else if (message.event == "categories") {
        emit categoriesChanged(Categories::fromJson(data));
    } else if (message.event == "activity") {
        emit activityChanged();
    }
    // "notice" is for Reporter: the UI shows no notifications.
}

void CollectorClient::streamEnded()
{
    const int status = statusOf(*m_stream);
    const QString problem =
        status == 200 ? tr("The collector has stopped.")
                      : wordsFor(*m_stream, QJsonDocument::fromJson(m_stream->readAll()).object());
    closeStream();
    // One that is stopping, or whose database failed, is there again soon.
    const bool isRefusal = status >= 400 && status < 500;
    if (isRefusal)
        m_wait = m_timing.lastRetry;
    setState(isRefusal ? State::Refused : State::Offline, problem);
    m_choice.failed();
    retryLater();
}

void CollectorClient::retryLater()
{
    if (m_retry.isActive())
        return; // another collector was chosen meanwhile
    m_retry.start(m_wait);
    m_wait = std::min(m_wait * 2, m_timing.lastRetry);
}

void CollectorClient::setState(State state, const QString &problem)
{
    if (m_state == state && m_problem == problem)
        return;
    m_state = state;
    m_problem = problem;
    emit stateChanged();
}

QNetworkReply *CollectorClient::get(const QString &path, const QUrlQuery &query, QObject *context,
                                    const Done &done)
{
    QNetworkRequest get = request(path, query);
    get.setTransferTimeout(m_timing.request);
    return track(m_network.get(get), context, done);
}

QNetworkReply *CollectorClient::send(const QByteArray &method, const QString &path,
                                     const QJsonObject &body, QObject *context, const Done &done)
{
    QNetworkRequest send = request(path);
    send.setTransferTimeout(m_timing.request);
    send.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_s);
    return track(m_network.sendCustomRequest(send, method,
                                             QJsonDocument(body).toJson(QJsonDocument::Compact)),
                 context, done);
}

QNetworkReply *CollectorClient::track(QNetworkReply *reply, QObject *context, const Done &done)
{
    m_choice.watch(reply);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, context, [reply, done] {
        Answer answer;
        answer.status = statusOf(*reply);
        const QByteArray body = reply->readAll();
        QJsonParseError error{};
        if (!body.isEmpty())
            answer.json = QJsonDocument::fromJson(body, &error).object();
        if (reply->error() != QNetworkReply::NoError || answer.status < 200 || answer.status > 299)
            answer.error = wordsFor(*reply, answer.json);
        else if (error.error != QJsonParseError::NoError)
            answer.error = tr("The collector's answer makes no sense.");
        done(answer);
    });
    return reply;
}

void CollectorClient::cancel(QNetworkReply *reply)
{
    if (!reply)
        return;
    reply->disconnect();
    reply->abort();
    reply->deleteLater();
}

} // namespace highraven
