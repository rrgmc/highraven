#pragma once

#include "collector/Access.h"
#include "collector/Board.h"
#include "collector/HttpServer.h"
#include "platform/core/SteadyClock.h"

#include <QHash>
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

    // How many one machine may have open, or the owner. Its programs have one or two each.
    static constexpr int kMaxOfOne = 64;

    LiveStream(Board &board, const Timing &timing, QObject *parent = nullptr);

    // Starts with a `reset`, after which the client loads everything. `lastNotice` is the newest
    // notice that it has, when it said so: it gets the later ones of the last hour. The collector
    // of a secondary gets `settings` in its place, and nothing but `settings` and `successors`
    // after it. With `onlyNotices`, one that may read more gets `reset` and the notices alone, and
    // a viewer also `waiting`, for the number on its app's icon. A viewer gets a notice once it is
    // decided that phones get it (collector/PhoneDesk.h), and the later ones after that. Whoever
    // gets notices also hears which ones the user has handled: at first all of late.
    void add(HttpStream *stream, const Access &access, std::optional<qint64> lastNotice,
             bool onlyNotices = false);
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
    // The tokens for GitHub and GitLab have changed (collector/ForgeSettings.h): for the viewers
    // alone, which may ask for them but read no settings. The others hear it as `settings`.
    void tellForgeAccess();
    // The lists of successors and of machines have a new revision (collector/Machines.h): for the
    // collectors of secondaries alone, which ask for the machines again.
    void tellSuccessors();
    // Ends every stream properly and takes no more.
    void end();
    bool hasEnded() const { return m_ended; }
    int clientCount() const { return static_cast<int>(m_clients.size()); }
    // Whether the machine, or 0 for the owner, may open one more.
    bool hasRoomFor(qint64 machine) const;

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
    using Clock = SteadyClock;

    // What a client is told. Of a viewer, only what it may read (docs/protocol.md, "A viewer's
    // token"): the board, as the UI, but not that the settings changed.
    enum class Kind { Everything, Viewer, Notices, Settings };

    struct Client {
        HttpStream *stream = nullptr; // null once it is closed
        qint64 machine = 0;
        Kind kind = Kind::Everything;
        bool isViewer = false; // of the board, or of the notices alone
        qint64 lastNotice = 0;
        // What it has not been told yet.
        bool reset = true;
        bool notices = true;
        bool categories = false;
        bool looks = false;
        bool accounts = false;
        bool usage = false;
        bool load = false;
        bool activity = false;
        bool forges = false;
        bool settings = false;
        bool forgeAccess = false;
        bool successors = false;
        bool waiting = false;
        QSet<QString> sessions;
        // The notices that the user has dealt with, or all of late, for one that was away.
        QSet<qint64> handled;
        bool allHandled = false;
        // The last `waiting`, which goes out only when it is another one.
        std::optional<Board::WaitingSessions> toldWaiting;

        Clock::time_point written;
        Clock::time_point progressed;

        // Whether it is told what changes on the board.
        bool showsBoard() const { return kind == Kind::Everything || kind == Kind::Viewer; }
        // Whether it is told which sessions wait, as it does not see them.
        bool hearsWaiting() const { return kind == Kind::Notices && isViewer; }
        bool hearsNotices() const { return kind != Kind::Settings; }
        bool hasNews() const
        {
            return reset || notices || categories || looks || accounts || usage || load ||
                   activity || forges || settings || forgeAccess || successors || waiting ||
                   allHandled || !sessions.isEmpty() || !handled.isEmpty();
        }
    };
    using Clients = std::vector<std::shared_ptr<Client>>;

    // Notes a change of the board with every client that shows it.
    template <typename Change>
    void note(Change change);
    // Ends the streams of the machine whose access `matches`, after `event`.
    void endFor(qint64 machine, const QByteArray &event, bool (*matches)(const Client &client),
                const QJsonObject &data = QJsonObject());
    void gather();
    void flush();
    // Notes it when an account came, went or got another name since the last look.
    void lookAtAccounts();
    void flushTo(Client &client, QHash<QString, QByteArray> &sessions);
    void look(); // at the clock
    void remove(const Client *client);
    bool hasStream(qint64 machine) const;

    Board &m_board;
    const Timing m_timing;
    Clients m_clients;
    QSet<qint64> m_followers;           // by Access::machine, 0 for the owner
    QHash<QString, QString> m_accounts; // the names by the IDs, as the clients know them
    bool m_accountsMayDiffer = false;
    QTimer m_gather;
    QTimer m_look;
    bool m_ended = false;
};

} // namespace highraven
