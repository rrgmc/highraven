#include "reporter/NoticeClaim.h"

#include "paired/CollectorLink.h"
#include "reporter/Log.h"

#include <QJsonObject>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// However soon the collector wants to be asked again.
constexpr auto kShortestPause = 10ms;
constexpr qint64 kMaxAnswer = 64 * 1024;

QByteArray pathOf(const Notice &notice)
{
    return "/notices/" + QByteArray::number(notice.id) + "/claim";
}

} // namespace

NoticeClaim::NoticeClaim(CollectorLink &link, const Notice &notice, const QString &wait, Idle idle,
                         QObject *parent)
    : QObject(parent),
      m_link(&link),
      m_collector(link.id()),
      m_notice(notice),
      m_wait(wait),
      m_idle(std::move(idle))
{
    m_again.setSingleShot(true);
    connect(&m_again, &QTimer::timeout, this, &NoticeClaim::ask);
    m_limit.setSingleShot(true);
    connect(&m_limit, &QTimer::timeout, this, [this] {
        qCInfo(reporterLog) << "nobody said in time which computer shows a notice: this one does";
        decide(true);
    });
}

NoticeClaim::~NoticeClaim()
{
    drop();
}

void NoticeClaim::start(std::chrono::milliseconds limit)
{
    m_limit.start(limit);
    ask();
}

void NoticeClaim::ask()
{
    if (!m_link) {
        decide(true);
        return;
    }
    // Asked anew each time: a collector that has started again knows nothing of the last time.
    QJsonObject body{{"shown"_L1, false}};
    if (const auto idle = m_idle())
        body.insert("idle_ms"_L1, static_cast<qint64>(idle->count()));
    m_reply = m_link->client().send("POST", pathOf(m_notice), body, m_limit.intervalAsDuration(),
                                    kMaxAnswer);
    connect(m_reply, &PinnedReply::finished, this, &NoticeClaim::take);
}

void NoticeClaim::take(const PinnedAnswer &answer)
{
    m_reply = nullptr;
    const QJsonObject said =
        answer.status == 200 ? answer.json().value_or(QJsonObject()) : QJsonObject();
    if (const QJsonValue show = said.value("show"_L1); show.isBool()) {
        decide(show.toBool());
    } else if (const qint64 wait = said.value("wait_ms"_L1).toInteger(-1); wait >= 0) {
        // The limit ends it, however long this is.
        const std::chrono::milliseconds pause(wait);
        m_again.start(std::clamp<std::chrono::milliseconds>(pause, kShortestPause,
                                                            m_limit.intervalAsDuration()));
    } else {
        qCInfo(reporterLog).noquote()
            << "the collector did not say which computer shows a notice, so this one does:"
            << (answer.status == 0 ? answer.error : u"status %1"_s.arg(answer.status));
        decide(true);
    }
}

void NoticeClaim::decide(bool show)
{
    drop();
    emit decided(show);
}

void NoticeClaim::drop()
{
    m_again.stop();
    m_limit.stop();
    if (PinnedReply *reply = std::exchange(m_reply, nullptr)) {
        reply->disconnect(this);
        reply->abort();
    }
}

void NoticeClaim::tellShown(CollectorLink &link, const Notice &notice)
{
    link.client().send("POST", pathOf(notice), {{"shown"_L1, true}}, 5s, kMaxAnswer);
}

} // namespace highraven
