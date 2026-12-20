#pragma once

#include "platform/core/AppPaths.h"
#include "platform/core/ProcessIdentity.h"

#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QTimer>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

class QProcess;

namespace highraven
{

class ProcessWatch;

// Keeps this computer's collector running for the app (docs/one-app.md, "The app and the
// collector"). It starts the headless one, highraven-collector, and starts it again when it ends by
// itself, after growing pauses, as the Windows service is. One that runs already is used as it is,
// such as one started in a terminal, or by this app before it crashed: the lock says so. A
// collector that is a Windows service is left alone, and none is started.
//
// It links nothing of the collector, and speaks to it only over its local socket
// (ProgramChannel.h). The collector goes on when the app crashes, and the next start finds it.
class CollectorStarter : public QObject
{
    Q_OBJECT

public:
    enum class State {
        Off,      // none is wanted: before start(), and after stop()
        Starting, // started here, and it does not answer yet
        Running,  // started here, and it answers
        Found,    // somebody else started it: in a terminal, or this app before it crashed
        Waiting,  // it ended by itself, or could not start, and starts again: see reason()
        Service   // the collector is a Windows service, which belongs to administrators
    };
    Q_ENUM(State)

    struct Options {
        // The headless collector; empty for the one beside this program.
        QString program;
        // Between an end and the next start: the first after the first end, and so on, and the last
        // one again and again.
        std::vector<std::chrono::milliseconds> pauses{
            std::chrono::seconds(5), std::chrono::minutes(1), std::chrono::minutes(5)};
        // An end this long after the one before begins the pauses anew.
        std::chrono::milliseconds calm = std::chrono::hours(24);
        // A start that does not answer in this time is ended, and counts as a failure. The service
        // has the same limit: a start reads the whole log of events.
        std::chrono::milliseconds startLimit = std::chrono::minutes(10);
        // stop() ends one started here the hard way after this, and leaves another one running.
        std::chrono::milliseconds stopLimit = std::chrono::seconds(30);
        // How often it asks a collector that starts or stops whether it has.
        std::chrono::milliseconds lookEvery = std::chrono::milliseconds(250);
        // Whether the collector is a Windows service; empty for the system's answer.
        std::function<bool()> hasService;
    };

    CollectorStarter(const AppPaths &paths, Options options, QObject *parent = nullptr);
    // Stops a collector that it started and that still runs, as stopNow() does, within the stop
    // limit. One that it found goes on.
    ~CollectorStarter() override;

    // From Off: the role is not Off. Uses the collector that runs, or starts one.
    void start();
    // Stops the collector, whether it was started here or found, and ends in Off. stopped()
    // follows, never from inside this. A service is left alone.
    void stop();
    // At a sign-out, or as the app ends, where events may not be handled any more: stops the
    // collector, whether it was started here or found, and waits for it, `limit` at most. One
    // started here is then ended the hard way, which loses nothing: its database has a log of its
    // own. On Windows nothing else tells a collector without a console of a sign-out. Gives false
    // when a collector still runs. Ends in Off, without stopped(). A service is left alone.
    bool stopNow(std::chrono::milliseconds limit);
    // Asks the collector for its status again, when one answers; changed() follows.
    void refresh();

    State state() const { return m_state; }
    bool isStopping() const { return m_stopping; }
    // Why it is Waiting, in a line, such as the collector's own message about its config.json.
    QString reason() const { return m_reason; }
    // How long it is Waiting, as chosen when it ended.
    std::chrono::milliseconds pause() const { return m_pause; }
    // Of the collector that is Running or Found, once it has answered; 0 before.
    qint64 processId() const { return m_processId; }
    // Its last answer to {"do": "status"}: its version, place, machines and sessions.
    QJsonObject status() const { return m_status; }
    // The computers that report to it, besides this one, once it has said.
    std::optional<int> otherMachines() const;

signals:
    // The state or anything above changed.
    void changed();
    // The end of stop(). `error` is empty when the collector has stopped.
    void stopped(const QString &error);

private:
    void begin();
    void launch();
    void find();
    void look();
    void askStatus();
    void answered(const QJsonObject &status);
    void watch(qint64 processId);
    void launchedEnded(const QString &how);
    void foundEnded();
    void failed(const QString &reason);
    void finishStop(const QString &error);
    void dropProcess();
    bool endLaunched(std::chrono::milliseconds limit); // blocks
    void next();                                       // drops what was asked before
    void set(State state);
    void ask(const QJsonObject &request,
             std::function<void(const std::optional<QJsonObject> &)> answer);
    bool hasService() const;

    const AppPaths m_paths;
    const Options m_options;
    State m_state = State::Off;
    QString m_reason;
    std::chrono::milliseconds m_pause{0};
    QJsonObject m_status;
    qint64 m_processId = 0;

    QProcess *m_process = nullptr; // started here
    QByteArray m_errorOutput;      // its last lines
    bool m_answered = false;       // it has, once
    QString m_endedBecause;        // set when it was ended from here
    std::unique_ptr<ProcessWatch> m_watch;
    std::optional<ProcessIdentity> m_watched; // found, while its end can be waited for

    int m_failures = 0;
    QElapsedTimer m_lastFailure;
    // Grows with every change, so that an answer to an earlier one is dropped.
    quint64 m_generation = 0;
    bool m_asking = false;
    bool m_stopping = false;
    bool m_stopTaken = false; // the collector said yes to {"do": "stop"}

    QTimer m_look;  // while it starts or stops, or until a found one has answered
    QTimer m_retry; // Waiting
    QTimer m_startLimit;
    QTimer m_stopLimit;
};

} // namespace highraven
