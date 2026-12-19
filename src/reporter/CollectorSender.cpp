#include "reporter/CollectorSender.h"

#include "protocol/ProtocolVersion.h"
#include "reporter/Log.h"
#include "reporter/Text.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkProxy>
#include <QNetworkReply>

#include <algorithm>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

int statusOf(const QNetworkReply &reply)
{
    return reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
}

QJsonObject bodyOf(QNetworkReply &reply)
{
    if (!reply.isOpen()) // such as after the limit
        return {};
    return QJsonDocument::fromJson(reply.read(1024 * 1024)).object();
}

} // namespace

CollectorSender::CollectorSender(const ReporterConfig::Collector &collector, const QString &folder,
                                 const Options &options, QObject *parent)
    : QObject(parent),
      m_collector(collector),
      m_options(options),
      m_queue(folder, options.limits),
      m_pause(options.firstPause),
      m_batchEvents(options.batchEvents)
{
    m_network.setProxy(QNetworkProxy::NoProxy);
    // It would send the token on to wherever an answer points.
    m_network.setRedirectPolicy(QNetworkRequest::ManualRedirectPolicy);
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &CollectorSender::ask);
    connect(&m_tidy, &QTimer::timeout, this, &CollectorSender::keepTidy);
}

CollectorSender::~CollectorSender()
{
    stop();
}

bool CollectorSender::start(QString *error)
{
    if (!m_queue.open(error))
        return false;
    m_started = true;
    keepTidy();
    m_tidy.start(1h);
    ask();
    return true;
}

bool CollectorSender::send(const QJsonObject &event)
{
    QString error;
    if (!m_queue.append(event, &error)) {
        qCWarning(reporterLog).noquote() << "cannot queue an event:" << error;
        m_lastError = error;
        return false;
    }
    if (m_reached)
        sendNext();
    return true;
}

void CollectorSender::stop()
{
    m_started = false;
    m_reached = false;
    m_retry.stop();
    m_tidy.stop();
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        delete m_reply;
    }
}

QNetworkRequest CollectorSender::request(const QString &path, std::chrono::milliseconds limit) const
{
    QUrl address = m_collector.address;
    QString base = address.path();
    while (base.endsWith(u'/'))
        base.chop(1);
    address.setPath(base + path);
    QNetworkRequest request(address);
    request.setTransferTimeout(limit);
    request.setRawHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    return request;
}

// Who is there, before the token is shown to anyone.
void CollectorSender::ask()
{
    if (!m_started || m_reply)
        return;
    m_reply = m_network.get(request(u"/healthz"_s, m_options.askLimit));
    connect(m_reply, &QNetworkReply::finished, this, [this, reply = m_reply.data()] {
        m_reply = nullptr;
        reply->deleteLater();
        asked(reply);
    });
}

void CollectorSender::asked(QNetworkReply *reply)
{
    if (statusOf(*reply) == 0) {
        tryLater(reply->errorString());
        return;
    }
    const QJsonObject answer = bodyOf(*reply);
    if (answer.value("app"_L1) != "highraven-collector"_L1) {
        tryLater(
            u"what answers at %1 is no collector"_s.arg(m_collector.address.toDisplayString()));
        return;
    }
    if (!m_reached)
        qCInfo(reporterLog).noquote() << "collector" << m_collector.name << "is there,"
                                      << m_queue.count() << "events to send";
    m_reached = true;
    if (m_queue.count() == 0) { // nothing that could still go wrong
        m_pause = m_options.firstPause;
        m_lastError.clear();
    }
    sendNext();
}

void CollectorSender::sendNext()
{
    if (!m_started || !m_reached || m_reply || m_queue.count() == 0)
        return;
    const SendQueue::Batch batch = m_queue.next(m_batchEvents, m_options.batchBytes);
    if (batch.events.isEmpty()) {
        if (batch.lines > 0) { // only broken ones
            m_queue.remove(batch);
            QMetaObject::invokeMethod(this, &CollectorSender::sendNext, Qt::QueuedConnection);
        }
        return;
    }
    QJsonArray events;
    for (const QJsonObject &event : batch.events)
        events.append(event);
    QNetworkRequest post = request(u"/events"_s, m_options.answerLimit);
    post.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_s);
    post.setRawHeader("Authorization", "Bearer " + m_collector.token.toUtf8());
    m_reply = m_network.post(
        post, QJsonDocument(QJsonObject{{"events"_L1, events}}).toJson(QJsonDocument::Compact));
    connect(m_reply, &QNetworkReply::finished, this, [this, batch, reply = m_reply.data()] {
        m_reply = nullptr;
        reply->deleteLater();
        sent(reply, batch);
    });
}

void CollectorSender::sent(QNetworkReply *reply, const SendQueue::Batch &batch)
{
    const int status = statusOf(*reply);
    const QJsonObject answer = bodyOf(*reply);
    // Cut off in the middle, it says nothing of the events.
    const bool whole = reply->error() == QNetworkReply::NoError && answer.contains("refused"_L1);
    if (status == 200 && whole) {
        logRefused(answer, batch);
        m_queue.remove(batch);
        m_batchEvents = m_options.batchEvents;
        m_pause = m_options.firstPause;
        m_lastError.clear();
        m_lastSent = QDateTime::currentDateTimeUtc();
        sendNext();
        return;
    }
    const QString said = cleanLine(answer.value("message"_L1).toString());
    if (status == 400 || status == 413) {
        // Never to be taken as it is, and one bad event must not hold up the others for good.
        if (batch.events.size() > 1) {
            m_batchEvents = 1;
        } else {
            ++m_refused;
            m_lastError = u"an event was refused: %1"_s.arg(said);
            qCWarning(reporterLog).noquote() << "dropping an event that" << m_collector.name
                                             << "answered with" << status << said;
            m_queue.remove(batch);
        }
        QMetaObject::invokeMethod(this, &CollectorSender::sendNext, Qt::QueuedConnection);
        return;
    }
    switch (status) {
    case 0:
        tryLater(reply->errorString());
        break;
    case 401:
    case 403:
        tryLater(u"it refuses the token"_s);
        break;
    case 426:
        tryLater(u"it speaks another version of the protocol: upgrade it"_s);
        break;
    default:
        tryLater(u"it answered %1 %2"_s.arg(status).arg(said).trimmed());
    }
}

void CollectorSender::logRefused(const QJsonObject &answer, const SendQueue::Batch &batch)
{
    const QJsonArray refused = answer.value("refused"_L1).toArray();
    for (const QJsonValue &value : refused) {
        ++m_refused;
        const qsizetype index = value["index"_L1].toInteger(-1);
        const QString type = index >= 0 && index < batch.events.size()
                                 ? batch.events[index].value("type"_L1).toString()
                                 : QString();
        qCWarning(reporterLog).noquote()
            << "collector" << m_collector.name << "refused event" << value["id"_L1].toString()
            << type << cleanLine(value["error"_L1].toString());
    }
}

void CollectorSender::tryLater(const QString &error)
{
    if (error != m_lastError)
        qCWarning(reporterLog).noquote()
            << "collector" << m_collector.name << "cannot be sent to:" << error;
    m_lastError = error;
    m_reached = false;
    if (!m_started)
        return;
    m_retry.start(m_pause);
    m_pause = std::min(m_pause * 2, m_options.longestPause);
}

void CollectorSender::keepTidy()
{
    const qint64 before = m_queue.dropped();
    // Not under a batch that is on its way.
    if (!m_reply)
        m_queue.dropOld(QDateTime::currentDateTimeUtc());
    if (const qint64 dropped = m_queue.dropped() - before; dropped > 0)
        qCWarning(reporterLog) << "dropped" << dropped << "events that waited too long";
}

} // namespace highraven
