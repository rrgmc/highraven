#pragma once

#include "paired/PairedList.h"
#include "platform/core/Pace.h"
#include "secure/PinnedClient.h"

#include <QObject>
#include <QSet>
#include <QTimer>

#include <chrono>
#include <vector>

namespace highraven
{

class CollectorSearch;

// The connection of one program to one paired collector: keeps looking whether it answers, finds it
// again by its key when its address has changed, and lets the rest send requests there.
//
// All known addresses are tried side by side, and discovery after them, as a refused one can take
// seconds. Nothing here ever holds up another collector.
class CollectorLink : public QObject
{
    Q_OBJECT

public:
    struct Timing {
        // While it answers.
        std::chrono::milliseconds lookEvery = paced(std::chrono::seconds(15));
        // While it does not: from the first to the last, doubling.
        std::chrono::milliseconds firstPause = paced(std::chrono::seconds(5));
        std::chrono::milliseconds lastPause = paced(std::chrono::seconds(30));
        std::chrono::milliseconds answerLimit = std::chrono::seconds(5);
        // Of CollectorWatch: how long a search waits for answers, and how often it looks at the
        // list, in case the system said nothing of a change, as on a network drive. Also how soon
        // the collector of this computer is noticed.
        std::chrono::milliseconds searchFor = std::chrono::seconds(1);
        // Between two searches: from the first to the last, doubling (CollectorSearch).
        std::chrono::milliseconds firstSearchPause = paced(std::chrono::seconds(5));
        std::chrono::milliseconds lastSearchPause = paced(std::chrono::minutes(1));
        std::chrono::milliseconds lookAtFiles = paced(std::chrono::seconds(5));
    };

    enum class State {
        Looking,   // for the first time, or paused
        Answering, // and lets us in
        Silent,
        Removed, // it answers, and says that this computer was removed from its list
        Refused  // it answers, and does not know the token
    };

    CollectorLink(const KnownCollector &collector, TokenKind kind, CollectorSearch &search,
                  const Timing &timing, QObject *parent = nullptr);
    ~CollectorLink() override;

    void start();
    // Looks now: after a request failed, or because the user asks.
    void lookNow();
    // While paused it sends nothing by itself. Then it looks at once.
    void setPaused(bool paused);
    // What the file says now: another name, another token or address. The key stays.
    void update(const KnownCollector &collector);

    const Fingerprint &id() const { return m_collector.id; }
    QString name() const { return m_collector.name; }
    const KnownCollector &collector() const { return m_collector; }
    State state() const { return m_state; }
    bool isAnswering() const { return m_state == State::Answering; }
    // Where it answers, or answered last.
    std::optional<HostPort> place() const { return m_collector.last; }
    // What went wrong, for a log and `status`; empty while it answers.
    QString error() const { return m_error; }
    // While it is Removed or Refused: the code of its answer, such as "revoked" for a secondary's
    // token that was taken back (docs/protocol.md, "Errors").
    QString refusal() const { return m_refusal; }
    // It answered, but takes no other computers now: a secondary whose switch for them is off
    // (docs/one-app.md, "A secondary for other computers"). Its machines stay paired.
    bool isOthersOff() const { return m_isOthersOff; }
    // It stepped down, and says which collector took its place (docs/protocol.md, "Stepping
    // down"): 401 "moved", while it is Refused. This computer moves there after its user's yes.
    const std::optional<Successor> &movedTo() const { return m_movedTo; }

    // For requests with the token, to place(). Its key is checked, whatever is there.
    PinnedClient &client() { return m_client; }

    // The revision of its secondaries that /healthz said last; 0 for none (docs/protocol.md,
    // "Moving to a new primary"). With Watcher's token, a greater one than the file has is asked
    // for, and learnedSuccessors() tells it.
    qint64 announcedSuccessors() const { return m_announced; }

signals:
    void stateChanged();
    // It answers at another place, or has another name, than the file says.
    void learned(const highraven::KnownCollector &collector);
    // Its secondaries, of a greater revision than the file has.
    void learnedSuccessors(const highraven::Fingerprint &id,
                           const highraven::Successors &successors);

private:
    struct Probe {
        std::unique_ptr<PinnedClient> client;
        HostPort place;
    };

    void look();
    void tryAt(const QList<HostPort> &places);
    void tryNext();
    void heard(const HostPort &place, const PinnedAnswer &answer);
    void takeFound(const QList<HostPort> &places);
    void found(const HostPort &place, const PinnedAnswer &answer);
    void notFound();
    void askSuccessors();
    void dropProbes();
    void setState(State state, const QString &error = {});

    KnownCollector m_collector;
    const TokenKind m_kind;
    CollectorSearch &m_search;
    const Timing m_timing;
    PinnedClient m_client;
    std::vector<Probe> m_probes; // of the look that is going on
    QList<HostPort> m_tried;     // in it
    QList<HostPort> m_left;      // of these, where no probe looked yet
    int m_waiting = 0;           // probes without an answer
    bool m_isSearching = false;
    bool m_isPaused = false;
    QTimer m_next;
    std::chrono::milliseconds m_pause;
    State m_state = State::Looking;
    QString m_error;
    QString m_refusal;
    std::optional<Successor> m_movedTo;
    QString m_lookError;
    qint64 m_announced = 0;
    bool m_isAskingSuccessors = false;
    bool m_isOthersOff = false;                                         // of the last look
    PinnedAnswer::Result m_lookResult = PinnedAnswer::Result::Answered; // of its last probe
};

} // namespace highraven
