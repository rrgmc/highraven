#include "reporter/Throttle.h"

#include <QStringList>

namespace highraven
{

using namespace std::chrono_literals;

namespace
{

// Which repositories, with what checked out. When each was touched, and so their order, says
// nothing new.
QString fingerprint(const QList<Repo> &repos)
{
    QStringList lines;
    for (const Repo &repo : repos)
        lines.append(repo.dir + u'\t' + repo.branch + u'\t' + repo.headSha);
    lines.sort();
    return lines.join(u'\n');
}

} // namespace

bool Throttle::passes(const Event &event)
{
    const QString key = event.sessionKey();
    if (event.type == EventType::SessionEnd) {
        m_beats.remove(key);
        return true;
    }
    const auto known = m_beats.constFind(key);
    const bool seen = known != m_beats.constEnd();
    Beat beat = seen ? *known : Beat();
    const bool sameRepositories = !event.repos || fingerprint(*event.repos) == beat.repositories;
    // Someone else's tool says nothing of the question that a subagent asked.
    const bool asked = !beat.waitingSubagent.isEmpty() && event.type == EventType::ToolEnd &&
                       event.subagentId != beat.waitingSubagent;
    if (event.type == EventType::ToolEnd && m_interval > 0ms && seen && (beat.working || asked) &&
        sameRepositories && event.prUrls.isEmpty() && event.time >= beat.at &&
        event.time - beat.at < m_interval)
        return false;

    beat.at = event.time;
    if (event.repos)
        beat.repositories = fingerprint(*event.repos);
    switch (event.type) {
    case EventType::ToolEnd:
        if (!asked) {
            beat.working = true;
            beat.waitingSubagent.clear();
        }
        break;
    case EventType::TurnStart:
        beat.working = true;
        beat.waitingSubagent.clear();
        break;
    case EventType::InputRequired:
        beat.working = false;
        beat.waitingSubagent = event.subagentId;
        break;
    case EventType::SessionStart:
        if (event.source == QLatin1StringView(kSourceCompact))
            break;
        [[fallthrough]];
    case EventType::TurnEnd:
    case EventType::TurnIdle:
    case EventType::TurnError:
        beat.working = false;
        beat.waitingSubagent.clear();
        break;
    default:
        break;
    }
    m_beats.insert(key, beat);
    return true;
}

void Throttle::prune(Time now)
{
    m_beats.removeIf([now](const auto &beat) { return beat->at + 24h < now; });
}

} // namespace highraven
