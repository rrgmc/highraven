#pragma once

#include "platform/core/ProcessIdentity.h"
#include "watcher/AgentEvent.h"
#include "watcher/Aside.h"
#include "watcher/FormatWatch.h"
#include "watcher/HandOver.h"
#include "watcher/Projects.h"
#include "watcher/Throttle.h"

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QTimer>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>

namespace highraven
{

class AccountIds;
class EventSink;
class SessionCache;
class Summaries;
struct CachedSession;
struct GitHead;
enum class ListedSession;
struct WatcherConfig;

// The work on every event (docs/watcher.md, "Handling an event"). The events of one session are
// handled one at a time, in the order they came; sessions go on beside each other. All of it is in
// one thread, driven by its event loop: what can block runs aside, and every wait has a limit, so
// nothing that hangs holds up more than its own session, and that only for a while.
class SessionQueues : public QObject, public HandOverSink
{
    Q_OBJECT

public:
    struct Options {
        // How long a turn's end waits for a tool's end that its hook overtook.
        std::chrono::milliseconds hold{300};
        // How long a tool's start waits for what comes next, which makes it superfluous.
        std::chrono::milliseconds startHold{1000};
        // How long it waits for its last reply to be in the transcript, and how often it looks.
        std::chrono::milliseconds transcriptWait{3000};
        std::chrono::milliseconds transcriptPause{20};
        // Finding and reading repositories, and one reading of a transcript. Git has 2 s of its
        // own.
        std::chrono::milliseconds filesLimit{2000};
        std::chrono::milliseconds gitLimit{2500};
        std::chrono::milliseconds transcriptLimit{5000};
        Projects::AskForRemote askForRemote = highraven::askForRemote;
    };

    // All of these must outlive it. `summaries` and `accounts` may be null.
    SessionQueues(const AppPaths &paths, const WatcherConfig &config, SessionCache &cache,
                  EventSink &sink, Summaries *summaries, AccountIds *accounts,
                  const Options &options, QObject *parent = nullptr);
    ~SessionQueues() override;

    // The config that this was made with says something else now.
    void followConfig();

    // Called with the ID of an event whose work is safe.
    void setHandled(std::function<void(const QString &id)> handled);
    void take(const HandOver &event) override;

    // `process`, which ran the session, has ended at `at`; or, when that is not `known`, some time
    // before that. Ends the session after the events that wait, unless one of them shows that it
    // goes on in another process, or has ended by itself.
    void endSession(const QString &key, const ProcessIdentity &process, const QDateTime &at,
                    bool known);

    // I archived the session at `at` in its agent, which has no event for that. Ends the session,
    // unless it has gone on since. What still comes of its work then is dropped: only a new turn
    // brings it back.
    void endArchived(const QString &key, const QDateTime &at);

    // The turn that was open after the event `lastEventId` was broken off at `at`, which the agent
    // did not say. Nothing happens when the session has gone on since.
    void breakOffTurn(const QString &key, const QString &lastEventId, const QDateTime &at);

    // I approved the tool that the session waited for after the event `lastEventId`, seen at `at`,
    // so it works again, or its subagent does. Nothing happens when the session has gone on since.
    void approvalGiven(const QString &key, const QString &lastEventId, const QString &subagentId,
                       const QDateTime &at);

    // I looked at the session in its agent's app, when its last event was that of `until`. It goes
    // out `at` once, behind what it is about, and changes nothing here: it is no sign of life.
    // False when it could not be queued.
    bool sendSeen(const QString &key, Time until, Time at);

    // What could not be read of what the agents write.
    const FormatWatch &formats() const { return m_formats; }
    // The same of what was asked beside the events.
    void noteFormats(const QString &agent, const FormatCheck &check);

    // Whether nothing waits, nothing is being handled, and no transcript is being read for a
    // milestone, which no event waits for.
    bool isIdle() const;
    // The events that wait or are being handled.
    int count() const;

signals:
    void becameIdle();
    // The processes of the sessions in the cache are others now.
    void processesChanged();
    // An event of a session was handled, or could not be.
    void turnMoved(const QString &key);
    // What a session said that it does, from inside it (AgentEvent::sessionState).
    void stateTold(const QString &key, highraven::ListedSession state, const QDateTime &at);
    // An event of a session that is known went out.
    void sent(const highraven::Event &event);

private:
    struct Waiting {
        QString id;
        AgentEvent read;
        qint64 arrived = 0;                                 // m_clock's time
        std::optional<ProcessIdentity> gone = std::nullopt; // from endSession()
        QString brokenOffAfter = {};                        // from breakOffTurn()
        QString approvedAfter = {};                         // from approvalGiven()
        bool isArchived = false;                            // from endArchived()
    };
    // How a session ended, for what still comes from it.
    struct End {
        Time time{};
        std::optional<ProcessIdentity> gone; // ended by endSession()
        bool isArchived = false;             // ended by endArchived()
    };
    // What an agent said of approvals beside its events (AgentEvent::isApprovalState).
    struct Approvals {
        Time heard{}; // when it last said so
        Time turn{};  // the start of the last turn
        Time moved{}; // the last event that ends a wait
        bool isOpen = false;
        bool asks = false; // a question is open, which can look like an approval
        QString tool;      // the last one that began, and its step
        qint64 step = -1;
    };
    struct Queue {
        QList<Waiting> waiting;
        bool busy = false;
        std::shared_ptr<QTimer> hold; // shared only because a QHash copies
        Time lastTool{};              // of the session's own
        Approvals approvals;
        qint64 lastUsed = 0;
    };
    struct Work;
    struct Found;
    using WorkPointer = std::shared_ptr<Work>;

    void advance(const QString &key);
    bool isHeld(const Queue &queue, qint64 *remaining) const;
    static bool isSuperfluous(const Queue &queue);
    static void follow(Approvals &approvals, const AgentEvent &read);
    bool isNews(const QString &key, AgentEvent &read);
    bool saysApprovals(const QString &key) const;
    void takeToolsFirst(Queue &queue);

    // The steps of one event, each of which calls the next.
    void lookBeside(const WorkPointer &work);
    void findRepositories(const WorkPointer &work);
    void record(const WorkPointer &work, const std::optional<Found> &found);
    void addTurnEnd(Event &event, const CachedSession &session, const QList<CiWait> &watches) const;
    void addReplyQuestion(Event &event, const CachedSession &session, const QString &reply) const;
    void addAccount(AgentEvent &read, bool isOfHook) const;
    bool isAlreadyEnded(const AgentEvent &read) const;
    bool isLeftOfArchived(const Event &event) const;
    void noteProcess(CachedSession &session, const AgentEvent &read);
    static void addTerminal(Event &event, const CachedSession &session, bool isInTerminal,
                            bool wasInTerminal);
    bool fillInEnd(Event &event, const ProcessIdentity &gone) const;
    bool fillInArchive(Event &event) const;
    static void fillInPlaces(Event &event, const CachedSession &session);
    bool fillInBreak(AgentEvent &read, const QString &after) const;
    bool fillInApproval(AgentEvent &read, const QString &after) const;
    void forget(const QString &key);
    static bool saysNothingOfAWait(const AgentEvent &read, CachedSession &session, bool hasGoneOn);
    bool goesOut(AgentEvent &read, CachedSession &session, bool hasGoneOn);
    void askForNames(const WorkPointer &work);
    void lookForMilestone(const Work &work);
    void addNames(const WorkPointer &work);
    void readTokens(const WorkPointer &work);
    void readTokensAgain(const WorkPointer &work, const QElapsedTimer &since, bool anyReply);
    void addCapabilities(Event &event, CachedSession *session);
    void noteFormats(CachedSession &session, const FormatCheck &check);
    bool send(Event &event, CachedSession *session);
    void finish(const WorkPointer &work);
    void end(const WorkPointer &work, bool safe);

    void prune();

    const WatcherConfig &m_config;
    SessionCache &m_cache;
    EventSink &m_sink;
    Summaries *m_summaries;
    AccountIds *m_accounts;
    Options m_options;
    Projects m_projects;
    Throttle m_throttle;
    FormatWatch m_formats;
    std::function<void(const QString &)> m_handled;
    QHash<QString, Queue> m_queues;
    QHash<QString, End> m_ends; // of the last day
    QElapsedTimer m_clock;
    QTimer m_prune;
    int m_milestoneReads = 0; // the ones that go on
    Aside m_aside; // ends first, so nothing comes back to a half-gone object
};

} // namespace highraven
