#pragma once

#include "platform/core/InstanceLock.h"
#include "reporter/Intake.h"
#include "reporter/ReporterConfig.h"

#include <QDateTime>
#include <QJsonObject>
#include <QObject>

#include <memory>

namespace highraven
{

class CollectorWatch;
class Outbox;
class ReporterChannel;
class SessionCache;
class SessionQueues;
class Summaries;

// The resident app of every machine, with or without an icon: the events come in (Intake), are
// worked on (SessionQueues, Summaries) and go out (Outbox).
class Reporter : public QObject
{
    Q_OBJECT

public:
    explicit Reporter(const AppPaths &paths, QObject *parent = nullptr);
    // Stops, if it was not stopped before.
    ~Reporter() override;

    // Takes the lock of the data folder, then starts the work. Without the lock it does nothing.
    InstanceLock::Result start();
    QString errorString() const { return m_error; }

    // Takes no more events, gives those in hand a moment, and spools the rest. It runs the event
    // loop meanwhile. The lock goes with the object.
    void stop();
    // The user wants it stopped, so hooks are not to start it again. The application quits.
    void quitOnPurpose();

    // The paired collectors, and which of them to follow. Only while it runs.
    CollectorWatch &collectors() const { return *m_collectors; }

    // For the `status` command.
    QJsonObject status() const;

private:
    void answer(const QJsonObject &request, const std::function<void(const QJsonObject &)> &done);
    bool startWork();

    AppPaths m_paths;
    QString m_error;
    InstanceLock m_lock; // goes last
    QDateTime m_since;
    ReporterConfig m_config;
    std::unique_ptr<SessionCache> m_cache;
    std::unique_ptr<CollectorWatch> m_collectors;
    std::unique_ptr<Outbox> m_outbox;
    std::unique_ptr<Summaries> m_summaries;
    std::unique_ptr<SessionQueues> m_queues;
    std::unique_ptr<Intake> m_intake;
    std::unique_ptr<ReporterChannel> m_channel;
    bool m_running = false;
    bool m_onPurpose = false;
};

} // namespace highraven
