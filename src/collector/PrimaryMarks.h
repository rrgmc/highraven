#pragma once

#include "platform/core/Pace.h"
#include "protocol/SessionMark.h"
#include "protocol/Time.h"

#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>

#include <chrono>
#include <functional>
#include <optional>

namespace highraven
{

class Board;
class PinnedReply;
class PrimaryConnection;
struct PinnedAnswer;

// A secondary's marks of sessions, such as archives and levels given by hand, between it and its
// primary (docs/one-app.md, "Sessions' marks"; docs/protocol.md, "Marks"), over the connection that
// the settings are copied on. Each round sends the marks made here that the primary has not taken
// yet with POST /marks, in batches, keeps those of the sessions that it does not know yet, and then
// takes the primary's with GET /marks?since. The answer to that says which kinds the primary takes,
// so the first round of each connection begins with it, and the marks of other kinds wait until the
// primary is updated.
//
// A round begins when the settings were asked for at the start of a stream, so that the categories
// are the primary's first; a little after each mark made here, so that a few clicks go together;
// and now and then while the stream is open, for the marks made on the primary, which its stream
// does not tell. Only while the categories are those of this primary: before its first copy a
// category's ID would name another one there. Every request has a limit, and a round that fails
// leaves the marks as they were, for the next one.
class PrimaryMarks : public QObject
{
    Q_OBJECT

public:
    struct Timing {
        // After a mark made here, for the next ones of the same few clicks.
        std::chrono::milliseconds afterMark = paced(std::chrono::seconds(2));
        // While the stream is open, for the marks made on the primary.
        std::chrono::milliseconds every = std::chrono::minutes(5);
        // Of each request, connecting included.
        std::chrono::milliseconds limit = std::chrono::seconds(30);
        // The most marks in one POST /marks.
        qsizetype batch = 500;
    };

    // All of them must outlive this. `primary` is the primary's fingerprint as Board's
    // categoriesFrom() has it, `name` what it is called, `machine` this computer's name as the
    // primary has it, and `clock` the collector's.
    PrimaryMarks(PrimaryConnection &connection, Board &board, const QString &primary,
                 const QString &name, const QString &machine, const Timing &timing,
                 std::function<Time()> clock, QObject *parent = nullptr);
    ~PrimaryMarks() override;

    // Begins a round now, or once the one that runs has ended.
    void syncNow();
    // For the collector's status: when a round ended well last, and why the last one did not.
    QJsonObject status() const;

signals:
    // A round ended, well or not: see status().
    void roundEnded();

private:
    void connectionChanged();
    void send(); // what the primary has not taken yet, of the kinds that it takes
    void sendNext();
    void sent(const PinnedAnswer &answer);
    void fetch();
    void fetched(const PinnedAnswer &answer);
    // Whether it is an answer to go on with; else it ends the round with why not.
    bool isGood(const PinnedAnswer &answer);
    void finishWell();
    void finish(const QString &error);
    void stop();

    PrimaryConnection &m_connection;
    Board &m_board;
    const QString m_primary;
    const QString m_name;
    const QString m_machine;
    const Timing m_timing;
    const std::function<Time()> m_clock;
    QTimer m_soon;
    QTimer m_every;
    QPointer<PinnedReply> m_reply;
    bool m_isRunning = false;
    bool m_again = false;     // something asked for a round while one ran
    bool m_isFetched = false; // the primary's marks, after all that this round sent
    std::optional<SessionMark::Kinds> m_kinds; // that the primary takes, once it said so
    QList<SessionMark> m_toSend;               // of this round, after the batch that is on its way
    QList<SessionMark> m_sending;              // that batch
    qsizetype m_sent = 0;                      // in this round
    qsizetype m_unknown = 0;                   // sessions that the primary does not know yet
    qsizetype m_taken = 0;                     // of the primary's, in this round
    QString m_error;                           // of the last round
    Time m_syncedAt = kNoTime;
};

} // namespace highraven
