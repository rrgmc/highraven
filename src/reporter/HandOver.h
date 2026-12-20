#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

namespace highraven
{

// One event as the hook hands it over (docs/reporter.md, "The hand-over"): the agent's own input,
// and what only the hook's process knew.
struct HandOver {
    QString id;   // the hook's, 32 hexadecimal digits: the event is known by it everywhere
    QDateTime at; // when the hook started
    QString agent;
    QString configDir; // CLAUDE_CONFIG_DIR, or empty
    bool remoteControl = false;
    QString remoteSession; // the ID of Remote Control, when the hook sees one
    QString appSession;    // the ID in the agent's desktop app, when it runs there
    // Who is signed in to that app. Private: only a hash of it leaves the machine (AccountIds.h).
    QString appEmail;
    QString appOrganization;
    // What ran the hook, its parent first; empty when an older hook did not say, or could not.
    struct Process {
        qint64 id = 0;
        QString started;
        QString program; // its path, or only a name
        friend bool operator==(const Process &, const Process &) = default;
    };
    QList<Process> processes;
    QString processPlace; // where these IDs mean something (platform/core/ProcessIdentity.h)
    QString version;      // the hook's
    QJsonObject input;

    // Not sent: when Reporter got it, and whether it came through the spool.
    QDateTime arrived;
    bool spooled = false;

    // Nothing when `json` is not one. What a newer hook adds is ignored.
    static std::optional<HandOver> fromJson(const QByteArray &json);
    QByteArray toJson() const;
};

// Whether `id` is one that a hook makes. Nothing else becomes a file name.
bool isEventId(const QString &id);

// Who handles the events. Part of Reporter's own thread: take() is called there, one event at a
// time, in the order in which they are to be handled, and returns soon.
class HandOverSink
{
public:
    virtual ~HandOverSink() = default;

    // An event that was not handled yet. When its work is safe, such as in the queue of every
    // collector, tell the Intake with handled(). Until then the Intake keeps it, and an event that
    // was never finished comes again after a restart, if it was spooled or Reporter stopped
    // cleanly.
    virtual void take(const HandOver &event) = 0;
};

} // namespace highraven
