#include "notices/NoticeStream.h"

#include "notices/Log.h"
#include "paired/CollectorLink.h"

#include <QHttpHeaders>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

NoticeStream::NoticeStream(CollectorLink &link, const Timing &timing, QObject *parent)
    : QObject(parent), m_link(link), m_timing(timing), m_pause(timing.firstPause)
{
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &NoticeStream::listen);
    m_firstAnswer.setSingleShot(true);
    connect(&m_firstAnswer, &QTimer::timeout, this, [this] { breakOff(u"it does not answer"_s); });
    connect(&link, &CollectorLink::stateChanged, this, &NoticeStream::linkChanged);
}

NoticeStream::~NoticeStream()
{
    stop();
}

void NoticeStream::start(std::optional<qint64> lastId)
{
    m_lastId = lastId;
    m_started = true;
    m_wasAnswering = false;
    linkChanged();
}

void NoticeStream::stop()
{
    m_started = false;
    m_retry.stop();
    m_reached = false;
    drop();
}

void NoticeStream::drop()
{
    m_firstAnswer.stop();
    m_parser.clear();
    m_status = 0;
    if (PinnedReply *reply = m_reply) {
        m_reply = nullptr;
        reply->disconnect(this);
        reply->abort();
    }
}

void NoticeStream::linkChanged()
{
    if (!m_started)
        return;
    const bool isAnswering = m_link.isAnswering();
    // A stream that is open goes on: it notices by itself when it is over.
    if (isAnswering && !m_wasAnswering && !m_reply) {
        m_pause = m_timing.firstPause;
        m_retry.start(0);
    } else if (!isAnswering) {
        m_retry.stop();
    }
    m_wasAnswering = isAnswering;
}

void NoticeStream::listen()
{
    drop();
    QHttpHeaders headers;
    if (m_lastId)
        headers.append("Last-Event-ID", QByteArray::number(*m_lastId));
    m_reply = m_link.client().follow("/stream", headers, m_timing.silence);
    connect(m_reply, &PinnedReply::opened, this, [this](int status) {
        m_firstAnswer.stop();
        m_status = status;
    });
    connect(m_reply, &PinnedReply::received, this, &NoticeStream::read);
    connect(m_reply, &PinnedReply::finished, this, &NoticeStream::ended);
    m_firstAnswer.start(m_timing.firstAnswer);
}

void NoticeStream::read(const QByteArray &data)
{
    if (m_status != 200)
        return;
    const QPointer<PinnedReply> reply = m_reply;
    const bool makesSense = m_parser.add(data, [this, &reply](const auto &message) {
        if (m_reply && m_reply == reply) // what it led to may have stopped this
            take(message);
    });
    if (!makesSense && m_reply && m_reply == reply)
        breakOff(u"its answer makes no sense"_s);
}

void NoticeStream::take(const EventStreamParser::Message &message)
{
    bool isNumber = false;
    const qint64 id = message.id ? message.id->toLongLong(&isNumber) : 0;
    if (message.event == "reset") {
        // Where it goes on from: after another database it is not what we asked for.
        if (isNumber)
            m_lastId = id;
        m_pause = m_timing.firstPause;
        m_said.clear();
        if (!m_reached) {
            m_reached = true;
            emit reached();
        }
        return;
    }
    if (message.event == "removed") {
        breakOff(u"this computer was removed from it"_s);
        return;
    }
    if (message.event == "handled") {
        QList<qint64> ids;
        const QJsonArray sent =
            QJsonDocument::fromJson(message.data).object().value("notices"_L1).toArray();
        for (const QJsonValue &one : sent)
            ids.append(one.toInteger());
        emit handled(ids);
        return;
    }
    if (message.event != "notice")
        return;
    Notice notice = Notice::fromJson(QJsonDocument::fromJson(message.data).object());
    if (isNumber)
        m_lastId = notice.id = id;
    emit received(notice);
}

void NoticeStream::ended(const PinnedAnswer &answer)
{
    const int status = m_status > 0 ? m_status : answer.status;
    breakOff(status == 200 ? u"it ended the stream"_s
             : status == 0 ? answer.error
                           : u"it answered with status %1"_s.arg(status));
}

void NoticeStream::breakOff(const QString &why)
{
    drop();
    if (m_said != why) {
        m_said = why;
        qCInfo(noticesLog).noquote()
            << "no notices from collector" << m_link.name() << "for now:" << why;
    }
    m_reached = false;
    if (m_link.isAnswering()) {
        m_retry.start(m_pause);
        m_pause = std::min(m_pause * 2, m_timing.longestPause);
        // It may be gone. Then another one is followed as soon as that is known.
        m_link.lookNow();
    }
    emit failed(why);
}

} // namespace highraven
