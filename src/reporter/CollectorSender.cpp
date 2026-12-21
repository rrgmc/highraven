#include "reporter/CollectorSender.h"

#include "paired/CollectorLink.h"
#include "reporter/Log.h"
#include "reporter/Text.h"

#include <QDir>
#include <QJsonArray>

#include <algorithm>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

CollectorSender::CollectorSender(CollectorLink &link, const QString &folder, const Options &options,
                                 QObject *parent)
    : QObject(parent),
      m_link(link),
      m_options(options),
      m_queue(folder, options.limits),
      m_pause(options.firstPause),
      m_batchEvents(options.batchEvents)
{
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &CollectorSender::sendNext);
    connect(&m_tidy, &QTimer::timeout, this, &CollectorSender::keepTidy);
    connect(&link, &CollectorLink::stateChanged, this, &CollectorSender::linkChanged);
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
    linkChanged();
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
    if (!m_retry.isActive())
        sendNext();
    return true;
}

void CollectorSender::stop()
{
    m_started = false;
    m_retry.stop();
    m_tidy.stop();
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply = nullptr;
    }
}

bool CollectorSender::adopt(const QString &folder, QString *error)
{
    qint64 taken = 0;
    {
        SendQueue other(folder, m_options.limits);
        if (!other.open(error))
            return false;
        while (true) {
            const SendQueue::Batch batch = other.next(m_options.batchEvents, m_options.batchBytes);
            if (batch.lines == 0)
                break;
            for (const QJsonObject &event : batch.events) {
                if (!m_queue.append(event, error))
                    return false;
            }
            other.remove(batch);
            taken += batch.events.size();
        }
    } // closes its files
    if (!QDir(folder).removeRecursively()) {
        if (error)
            *error = u"cannot delete %1"_s.arg(folder);
        return false;
    }
    qCInfo(reporterLog) << "took" << taken << "events that waited for another collector";
    if (!m_retry.isActive())
        sendNext();
    return true;
}

QString CollectorSender::lastError() const
{
    return m_link.error().isEmpty() ? m_lastError : m_link.error();
}

void CollectorSender::linkChanged()
{
    const bool isAnswering = m_link.isAnswering();
    if (isAnswering && !m_wasAnswering) {
        qCInfo(reporterLog).noquote()
            << "collector" << m_link.name() << "is there," << m_queue.count() << "events to send";
        m_retry.stop(); // what went wrong before it was away is over
        m_pause = m_options.firstPause;
        if (m_queue.count() == 0)
            m_lastError.clear();
    } else if (!isAnswering && !m_link.error().isEmpty()) {
        qCWarning(reporterLog).noquote()
            << "collector" << m_link.name() << "cannot be sent to:" << m_link.error();
    }
    m_wasAnswering = isAnswering;
    if (!m_retry.isActive())
        sendNext();
}

void CollectorSender::sendNext()
{
    if (!m_started || !m_link.isAnswering() || m_reply || m_queue.count() == 0)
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
    m_reply = m_link.client().send("POST", "/events", {{"events"_L1, events}},
                                   m_options.answerLimit, 1024 * 1024);
    connect(m_reply, &PinnedReply::finished, this, [this, batch](const PinnedAnswer &answer) {
        m_reply = nullptr;
        sent(answer, batch);
    });
}

void CollectorSender::sent(const PinnedAnswer &reply, const SendQueue::Batch &batch)
{
    if (reply.result != PinnedAnswer::Result::Answered) {
        m_link.lookNow();
        tryLater(reply.error);
        return;
    }
    const int status = reply.status;
    const QJsonObject answer = reply.json().value_or(QJsonObject());
    if (status == 200 && answer.contains("refused"_L1)) {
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
            qCWarning(reporterLog).noquote()
                << "dropping an event that" << m_link.name() << "answered with" << status << said;
            m_queue.remove(batch);
        }
        QMetaObject::invokeMethod(this, &CollectorSender::sendNext, Qt::QueuedConnection);
        return;
    }
    switch (status) {
    case 401:
    case 403:
        m_link.lookNow(); // which says whether this machine was removed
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
            << "collector" << m_link.name() << "refused event" << value["id"_L1].toString() << type
            << cleanLine(value["error"_L1].toString());
    }
}

void CollectorSender::tryLater(const QString &error)
{
    if (error != m_lastError)
        qCWarning(reporterLog).noquote()
            << "collector" << m_link.name() << "did not take events:" << error;
    m_lastError = error;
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
