#pragma once

#include "reporter/HandOver.h"

#include <QObject>
#include <QThread>

#include <chrono>
#include <functional>

namespace highraven
{

class AppPaths;
class IntakeWorker;

// Reporter's receiving side. It listens for the hooks, empties the spool, and gives each event to
// the sink once:
//
// - the spool is read at the start, before each event that arrives, and every 30 s;
// - a spooled event goes before an arriving one that began later, so the events of a session keep
//   their order;
// - an event whose ID was already given is dropped.
//
// It works in a thread of its own, so a hook gets its answer whatever the rest of Reporter is
// doing. The functions here, and the sink, belong to the thread that made it.
class Intake : public QObject
{
    Q_OBJECT

public:
    struct Options {
        // The port to try first; 0 takes any.
        quint16 port = 0;
        std::chrono::milliseconds spoolInterval = std::chrono::seconds(30);
    };

    // `sink` must outlive this.
    Intake(const AppPaths &paths, HandOverSink &sink, const Options &options,
           QObject *parent = nullptr);
    // Stops as at a sign-out, if it was not stopped before.
    ~Intake() override;

    // Listens, and says where in endpoint.json. Reporter's folder must exist, and its lock be held.
    // Once only.
    bool start(QString *error);
    quint16 port() const { return m_port; }

    // Calls `then`, in the sink's thread, once the sink has been given all that is in the spool now
    // and all that has arrived. Not after stopTaking().
    void afterEvents(std::function<void()> then);

    // An event's work is safe: it is never given again, and its spool file goes. From any thread.
    void handled(const QString &id);

    enum class Stop {
        OnPurpose, // hooks do not start Reporter again
        Ending     // a sign-out, or an end that the system asked for
    };
    // To stop, first take no more events: from now on the hooks spool them. The sink can still
    // finish what it has.
    void stopTaking(Stop why);
    // Then write to the spool what the sink did not finish, and give it nothing more.
    void stop();

private:
    void deliver(const HandOver &event);

    HandOverSink &m_sink;
    QThread m_thread;
    IntakeWorker *m_worker; // lives in m_thread
    quint16 m_port = 0;
    bool m_taking = false;
    bool m_stopped = true;

    friend class IntakeWorker;
};

} // namespace highraven
