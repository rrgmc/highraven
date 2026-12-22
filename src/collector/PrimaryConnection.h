#pragma once

#include "paired/CollectorLink.h"
#include "paired/CollectorSearch.h"
#include "paired/PairedList.h"
#include "platform/core/Pace.h"
#include "protocol/EventStreamParser.h"

#include <QDateTime>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <utility>

namespace highraven
{

// The connection of a secondary's collector to its primary (docs/one-app.md, "Copying"). The token
// is the third one of this computer (docs/protocol.md, "A secondary's token"), which the machine
// keeps in its list of collectors beside the other two, with the addresses where the primary was
// last and those given by hand. So this reads that list, and finds the primary as Watcher and the
// UI do, with a CollectorLink: its last address, those given by hand, and discovery by its key,
// with growing pauses while it is away. Then it follows the primary's stream, and tells what comes
// on it. What is done with that is for others: copying the settings (PrimaryCopy), and later the
// marks of sessions, which take the same connection.
class PrimaryConnection : public QObject
{
    Q_OBJECT

public:
    struct Timing {
        CollectorLink::Timing link = {};
        // Between two tries at the stream while the primary answers: from the first to the
        // longest, doubling.
        std::chrono::milliseconds firstPause = paced(std::chrono::seconds(2));
        std::chrono::milliseconds longestPause = paced(std::chrono::seconds(30));
        // A collector begins its answer at once, and then writes every 25 s at least.
        std::chrono::milliseconds firstAnswer = std::chrono::seconds(5);
        std::chrono::milliseconds silence = std::chrono::seconds(60);
        // How often the list of collectors is looked at for a change.
        std::chrono::milliseconds lookAtList = paced(std::chrono::seconds(5));
        // How long a token that the primary took back waits for a newer one in the list: the
        // machine writes that only after the primary has given it, and has ended the streams of the
        // one before.
        std::chrono::milliseconds newerToken = std::max<std::chrono::milliseconds>(
            std::chrono::seconds(5), paced(std::chrono::seconds(15)));
    };

    enum class State {
        NoToken,   // the list of collectors has no token of the primary for this collector
        Away,      // looking for the primary, or its stream is not open
        Open,      // its stream is open
        Refused,   // it answers, and does not know the token
        TakenBack, // it took the token back, or removed this computer, and there is no newer one
    };

    // `primary` is the collector to copy from, by its key, and `name` what it is called.
    PrimaryConnection(const AppPaths &paths, const Fingerprint &primary, const QString &name,
                      const Timing &timing, QObject *parent = nullptr);
    ~PrimaryConnection() override;

    void start();
    // Looks whether the primary answers now, as after a request that it refused.
    void lookNow();

    State state() const { return m_state; }
    // Why it is not open, for the log and the settings window; empty while it is.
    QString error() const { return m_error; }
    // Away because the primary is a secondary itself: one that takes no other computers now, or
    // one that answers its stream 409 read_only (docs/protocol.md, "A secondary's token").
    bool isAtASecondary() const;
    // TakenBack because this computer was removed from the primary.
    bool isRemoved() const { return m_isRemoved; }
    // Where the primary answers, or answered last.
    std::optional<HostPort> place() const;
    // For requests with this collector's token, while it is Open. Its key is checked.
    PinnedClient *client() const { return m_link ? &m_link->client() : nullptr; }

signals:
    // The first message of each stream: whatever changed meanwhile is to be asked for now.
    void opened();
    // Each message on it after the first, such as "settings".
    void received(const QByteArray &event);
    void stateChanged();
    // This computer moved from the primary to the collector that took its place, and has a token
    // of that one for this collector (docs/protocol.md, "The secondaries move"). This connection
    // stops, and the collector copies from that one now.
    void moved(const KnownCollector &to);

private:
    void readList(bool always);
    void take(const KnownCollector &known);
    void linkChanged();
    void listen();
    void read(const QByteArray &data);
    void takeMessage(const EventStreamParser::Message &message);
    void ended(const PinnedAnswer &answer);
    void breakOff(const QString &why);
    void drop();
    void takenBack(bool removed);
    void giveUp();
    void setState(State state, const QString &error = {});

    const AppPaths m_paths;
    const Fingerprint m_primary;
    const QString m_name;
    const Timing m_timing;
    PairedList m_list;
    CollectorSearch m_search;
    std::unique_ptr<CollectorLink> m_link;
    QByteArray m_token; // that the link uses
    QPointer<PinnedReply> m_reply;
    int m_status = 0;          // of the reply, once it has one
    bool m_isFirst = true;     // no message has come on it yet
    QByteArray m_refusal;      // what a reply that is no stream says, such as its error
    bool m_isReadOnly = false; // the last one said read_only
    EventStreamParser m_parser;
    QTimer m_firstAnswer;
    QTimer m_retry;
    QTimer m_lookAtList;
    QTimer m_newer;
    std::chrono::milliseconds m_pause;
    std::pair<QDateTime, qint64> m_seen; // the list's time and size
    // The token that was taken back, while a newer one is waited for, or given up.
    std::optional<QByteArray> m_takenBack;
    bool m_isRemoved = false;
    bool m_hasMoved = false; // moved() was told, and this does nothing more
    State m_state = State::Away;
    QString m_error;
};

} // namespace highraven
