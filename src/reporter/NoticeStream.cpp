#include "reporter/NoticeStream.h"

#include "protocol/ProtocolVersion.h"
#include "reporter/Log.h"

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

} // namespace

NoticeStream::NoticeStream(const ReporterConfig::Collector &collector, const Timing &timing,
                           QObject *parent)
    : QObject(parent), m_collector(collector), m_timing(timing), m_pause(timing.firstPause)
{
    m_network.setProxy(QNetworkProxy::NoProxy);
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &NoticeStream::ask);
    m_silence.setSingleShot(true);
    connect(&m_silence, &QTimer::timeout, this, [this] { breakOff(u"it does not answer"_s); });
}

NoticeStream::~NoticeStream()
{
    stop();
}

void NoticeStream::start(std::optional<qint64> lastId)
{
    m_lastId = lastId;
    m_pause = m_timing.firstPause;
    m_retry.start(0);
}

void NoticeStream::stop()
{
    m_retry.stop();
    m_reached = false;
    drop();
}

void NoticeStream::drop()
{
    m_silence.stop();
    m_parser.clear();
    if (QNetworkReply *reply = m_reply) {
        m_reply = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

QNetworkRequest NoticeStream::request(const QString &path) const
{
    QUrl address = m_collector.address;
    QString base = address.path();
    while (base.endsWith(u'/'))
        base.chop(1);
    address.setPath(base + path);
    QNetworkRequest request(address);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::AlwaysNetwork);
    request.setRawHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    return request;
}

void NoticeStream::ask()
{
    drop();
    QNetworkRequest health = request(u"/healthz"_s);
    health.setTransferTimeout(m_timing.firstAnswer);
    m_reply = m_network.get(health);
    connect(m_reply, &QNetworkReply::finished, this, [this] {
        const QJsonObject answer = QJsonDocument::fromJson(m_reply->readAll()).object();
        if (answer.value("app"_L1) == "highraven-collector"_L1)
            listen();
        else
            breakOff(statusOf(*m_reply) == 0 ? m_reply->errorString() : u"it is no collector"_s);
    });
}

void NoticeStream::listen()
{
    drop();
    QNetworkRequest stream = request(u"/stream"_s);
    stream.setRawHeader("Accept", "text/event-stream");
    stream.setRawHeader("Authorization", "Bearer " + m_collector.token.toUtf8());
    if (m_lastId)
        stream.setRawHeader("Last-Event-ID", QByteArray::number(*m_lastId));
    m_reply = m_network.get(stream);
    connect(m_reply, &QNetworkReply::readyRead, this, &NoticeStream::read);
    connect(m_reply, &QNetworkReply::finished, this, [this] {
        const int status = statusOf(*m_reply);
        breakOff(status == 200 || status == 0 ? u"it ended the stream"_s
                                              : u"it answered with status %1"_s.arg(status));
    });
    m_silence.start(m_timing.firstAnswer);
}

void NoticeStream::read()
{
    if (statusOf(*m_reply) != 200)
        return;
    m_silence.start(m_timing.silence);
    const QPointer<QNetworkReply> reply = m_reply;
    const bool makesSense = m_parser.add(reply->readAll(), [this, &reply](const auto &message) {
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
    if (message.event != "notice")
        return;
    Notice notice = Notice::fromJson(QJsonDocument::fromJson(message.data).object());
    if (isNumber)
        m_lastId = notice.id = id;
    emit received(notice);
}

void NoticeStream::breakOff(const QString &why)
{
    drop();
    if (m_said != why) {
        m_said = why;
        qCInfo(reporterLog).noquote()
            << "no notices from collector" << m_collector.name << "for now:" << why;
    }
    m_retry.start(m_pause);
    m_pause = std::min(m_pause * 2, m_timing.longestPause);
    if (m_reached) {
        m_reached = false;
        emit lost();
    }
    emit failed(why);
}

} // namespace highraven
