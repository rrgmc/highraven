#pragma once

#include "collector/Access.h"
#include "collector/HttpServer.h"

#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QTimer>

#include <chrono>
#include <memory>
#include <optional>
#include <vector>

namespace highraven
{

class Board;

// Tells every connected client what changes (docs/protocol.md, "The live stream"). The changes wait
// with each client, folded together, until it has taken what it was sent before: so a slow one
// never holds up the others, and never grows in memory.
class LiveStream : public QObject
{
    Q_OBJECT

public:
    struct Timing {
        // A burst of changes goes out as one write.
        std::chrono::milliseconds gather = std::chrono::milliseconds(250);
        // A comment keeps a quiet stream open through proxies.
        std::chrono::milliseconds comment = std::chrono::seconds(25);
        // A client that takes nothing for this long is dropped. It connects again.
        std::chrono::milliseconds patience = std::chrono::seconds(10);
    };

    LiveStream(Board &board, const Timing &timing, QObject *parent = nullptr);

    // Starts with a `reset`, after which the client loads everything. `lastNotice` is the newest
    // notice that it has, when it said so: it gets the later ones of the last hour. The collector
    // of a secondary gets `settings` in its place, and nothing but `settings` and `successors`
    // after it.
    void add(HttpStream *stream, const Access &access, std::optional<qint64> lastNotice);
    // The machine was removed: tells each of its streams, and ends them.
    void dismiss(qint64 machine);
    // The token of the machine's collector was taken back: tells each of the streams that it
    // opened, and ends them. Those of its other tokens go on.
    void revoke(qint64 machine);
    // This collector stepped down (collector/StepDown.h): every stream of a machine gets `moved`,
    // with `data`, which names the new primary, and ends. Those of a secondary's collector and of
    // the owner go on.
    void moveAway(const QJsonObject &data);
    // The shared settings have changed (collector/SettingsDesk.h).
    void tellSettings();
    // The lists of successors and of machines have a new revision (collector/Machines.h): for the
    // collectors of secondaries alone, which ask for the machines again.
    void tellSuccessors();
    // Ends every stream properly and takes no more.
    void end();
    bool hasEnded() const { return m_ended; }
    int clientCount() const { return static_cast<int>(m_clients.size()); }

    // Who follows this collector (docs/protocol.md, "Following"): a program that reads all of its
    // stream says so, and counts while a stream of its token is open. False, and nothing changes,
    // when it has none open, or reads only notices.
    bool follow(const Access &access, bool following);
    // How many tokens follow it.
    int followerCount() const { return static_cast<int>(m_followers.size()); }

signals:
    // A client left, or was dropped.
    void clientLeft();
    void followersChanged();

private:
    using Clock = std::chrono::steady_clock;

    // What a client is told.
    enum class Kind { Everything, Notices, Settings };

    struct Client {
        HttpStream *stream = nullptr; // null once it is closed
        qint64 machine = 0;
        Kind kind = Kind::Everything;
        qint64 lastNotice = 0;
        // What it has not been told yet.
        bool reset = true;
        bool notices = true;
        bool categories = false;
        bool activity = false;
        bool forges = false;
        bool settings = false;
        bool successors = false;
        QSet<QString> sessions;

        Clock::time_point written;
        Clock::time_point progressed;

        bool hasNews() const
        {
            return reset || notices || categories || activity || forges || settings || successors ||
                   !sessions.isEmpty();
        }
    };
    using Clients = std::vector<std::shared_ptr<Client>>;

    // Notes a change with every client that gets everything.
    template <typename Change>
    void note(Change change);
    // Ends the streams of the machine whose access `matches`, after `event`.
    void endFor(qint64 machine, const QByteArray &event, bool (*matches)(const Client &client),
                const QJsonObject &data = QJsonObject());
    void gather();
    void flush();
    void flushTo(Client &client, QHash<QString, QByteArray> &sessions);
    void look(); // at the clock
    void remove(const Client *client);
    bool hasStream(qint64 machine) const;

    Board &m_board;
    const Timing m_timing;
    Clients m_clients;
    QSet<qint64> m_followers; // by Access::machine, 0 for the owner
    QTimer m_gather;
    QTimer m_look;
    bool m_ended = false;
};

} // namespace highraven
