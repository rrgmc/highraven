#pragma once

#include "reporter/CollectorSender.h"
#include "reporter/EventSink.h"

#include <QObject>
#include <QString>

#include <memory>
#include <vector>

namespace highraven
{

class AppPaths;
class CollectorWatch;

// Every finished event, to every paired collector. Each has a queue of its own, so one that is away
// holds up no other, and one that this computer pairs with later begins with the next event. The
// queue of one that was taken off the list goes with it; one that has removed this computer keeps
// its queue, for when it is paired again.
class Outbox : public QObject, public EventSink
{
    Q_OBJECT

public:
    Outbox(const AppPaths &paths, const CollectorWatch &collectors,
           const CollectorSender::Options &options);

    // After the collectors were read.
    bool start(QString *error);
    void stop();

    bool send(const Event &event) override;

    const std::vector<std::unique_ptr<CollectorSender>> &senders() const { return m_senders; }

private:
    bool follow(QString *error);
    void removeOldQueues() const;

    const QString m_folder;
    const CollectorWatch &m_collectors;
    const CollectorSender::Options m_options;
    std::vector<std::unique_ptr<CollectorSender>> m_senders;
    bool m_started = false;
};

} // namespace highraven
