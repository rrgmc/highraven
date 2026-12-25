#include "watcher/ArchivedSessions.h"

#include "watcher/Agent.h"
#include "watcher/SessionCache.h"
#include "watcher/SessionQueues.h"

#include <QList>

namespace highraven
{

namespace
{

// The agent of a session, when it notes there what I archive. Else null.
const Agent *notingAgent(const CachedSession *session)
{
    const Agent *agent = session ? agentNamed(session->agent) : nullptr;
    return agent && agent->notesArchives() ? agent : nullptr;
}

} // namespace

ArchivedSessions::ArchivedSessions(SessionCache &cache, SessionQueues &queues,
                                   const Options &options, QObject *parent)
    : QObject(parent), m_cache(cache), m_queues(queues), m_options(options)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(m_options.pause);
    m_timer.callOnTimeout(this, &ArchivedSessions::look);
}

ArchivedSessions::~ArchivedSessions() = default;

void ArchivedSessions::start()
{
    connect(&m_queues, &SessionQueues::turnMoved, this, &ArchivedSessions::follow);
    const QStringList keys = m_cache.keys();
    for (const QString &key : keys)
        follow(key);
}

void ArchivedSessions::follow(const QString &key)
{
    if (!m_looking && !m_timer.isActive() && notingAgent(m_cache.find(key)))
        m_timer.start();
}

void ArchivedSessions::look()
{
    struct Place {
        QString key;
        const Agent *agent; // there for as long as the program runs
        QString id;
    };
    QList<Place> places;
    const QStringList keys = m_cache.keys();
    for (const QString &key : keys) {
        const CachedSession *session = m_cache.find(key);
        if (const Agent *agent = notingAgent(session))
            places.append({key, agent, session->id});
    }
    if (places.isEmpty())
        return; // until the next event of one
    m_looking = true;
    m_aside.run(
        m_options.limit,
        [places] {
            Found found;
            for (const Place &place : places) {
                if (const QDateTime at = place.agent->archivedAt(place.id); at.isValid())
                    found.insert(place.key, at);
            }
            return found;
        },
        [this](const std::optional<Found> &found) { looked(found); });
}

void ArchivedSessions::looked(const std::optional<Found> &found)
{
    m_looking = false;
    m_timer.start();
    if (!found)
        return;
    for (auto it = found->cbegin(); it != found->cend(); ++it)
        m_queues.endArchived(it.key(), it.value());
}

} // namespace highraven
