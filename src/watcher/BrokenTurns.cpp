#include "watcher/BrokenTurns.h"

#include "watcher/Agent.h"
#include "watcher/Log.h"
#include "watcher/SessionCache.h"
#include "watcher/SessionQueues.h"

#include <algorithm>

namespace highraven
{

BrokenTurns::BrokenTurns(SessionCache &cache, SessionQueues &queues, const Options &options,
                         QObject *parent)
    : QObject(parent), m_cache(cache), m_queues(queues), m_options(options)
{
    m_clock.start();
    m_timer.setSingleShot(true);
    m_timer.callOnTimeout(this, &BrokenTurns::lookAtAll);
}

BrokenTurns::~BrokenTurns() = default;

void BrokenTurns::start()
{
    connect(&m_queues, &SessionQueues::turnMoved, this, &BrokenTurns::follow);
    const QStringList keys = m_cache.keys();
    for (const QString &key : keys)
        follow(key);
}

bool BrokenTurns::isBrokenOff(const CachedSession &session, const TranscriptStep &last)
{
    if (!session.openTurn)
        return false;
    const CachedSession::OpenTurn &turn = *session.openTurn;
    // A tool that fails is no end, so only the one that nothing was heard of since.
    if (last.end == TranscriptStep::End::Failed)
        return turn.callStep >= 0 && last.number == turn.callStep;
    return last.end == TranscriptStep::End::BrokenOff && last.number >= turn.knownSteps &&
           last.number >= turn.callStep;
}

void BrokenTurns::follow(const QString &key)
{
    const CachedSession *session = m_cache.find(key);
    if (!session || !session->openTurn || session->openTurn->transcript.isEmpty()) {
        m_silences.remove(key);
        return; // a timer that finds nothing to do costs nothing
    }
    const qint64 now = m_clock.elapsed();
    m_silences.insert(
        key, {session->lastEventId, now, now + m_options.least.count(), false, std::nullopt});
    setTimer();
}

void BrokenTurns::setTimer()
{
    std::optional<qint64> next;
    for (const Silence &silence : std::as_const(m_silences)) {
        if (!silence.looking && (!next || silence.next < *next))
            next = silence.next;
    }
    if (next)
        m_timer.start(std::chrono::milliseconds(std::max<qint64>(*next - m_clock.elapsed(), 0)));
    else
        m_timer.stop();
}

void BrokenTurns::lookAtAll()
{
    const qint64 now = m_clock.elapsed();
    const QStringList keys = m_silences.keys();
    for (const QString &key : keys) {
        if (!m_silences[key].looking && m_silences[key].next <= now)
            look(key);
    }
    setTimer();
}

void BrokenTurns::look(const QString &key)
{
    const CachedSession *session = m_cache.find(key);
    const Agent *agent = session ? agentNamed(session->agent) : nullptr;
    if (!agent || !agent->transcript().stepOf || !session->openTurn) {
        m_silences.remove(key); // such as one that was forgotten after a day
        return;
    }
    Silence &silence = m_silences[key];
    silence.looking = true;
    m_aside.run(
        m_options.limit,
        [path = session->openTurn->transcript, &format = agent->transcript(),
         before = silence.end] { return readTranscriptEnd(path, format, before); },
        [this, key,
         event = silence.event](const std::optional<std::optional<TranscriptEnd>> &found) {
            looked(key, event, found.value_or(std::nullopt));
        });
}

void BrokenTurns::looked(const QString &key, const QString &event,
                         const std::optional<TranscriptEnd> &end)
{
    const auto silence = m_silences.find(key);
    const CachedSession *session = m_cache.find(key);
    if (silence == m_silences.end() || silence->event != event || !silence->looking)
        return; // it has gone on meanwhile
    silence->looking = false;
    const qint64 now = m_clock.elapsed();
    const qint64 pause = std::clamp<qint64>((now - silence->since) / 10, m_options.least.count(),
                                            m_options.most.count());
    silence->next = now + pause;
    if (end && session && end->step && isBrokenOff(*session, *end->step)) {
        const QDateTime written = end->step->written.isValid() ? end->step->written : end->written;
        if (written.msecsTo(QDateTime::currentDateTimeUtc()) >= m_options.settle.count()) {
            qCInfo(watcherLog).noquote()
                << session->id.first(std::min<qsizetype>(session->id.size(), 8))
                << ": its turn was broken off";
            m_silences.erase(silence);
            m_queues.breakOffTurn(key, event, written);
            setTimer();
            return;
        }
        silence->end.reset(); // the same line again, once it has settled
    } else if (end) {
        silence->end = end;
    }
    setTimer();
}

} // namespace highraven
