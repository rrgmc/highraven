#pragma once

#include "reporter/CollectorSender.h"
#include "reporter/EventSink.h"
#include "reporter/ReporterConfig.h"

#include <QList>

#include <memory>
#include <vector>

namespace highraven
{

class AppPaths;

// Every finished event, to every collector. Each has a queue of its own, so one that is away holds
// up no other.
class Outbox : public EventSink
{
public:
    Outbox(const AppPaths &paths, const QList<ReporterConfig::Collector> &collectors,
           const CollectorSender::Options &options);

    bool start(QString *error);
    void stop();

    bool send(const Event &event) override;

    const std::vector<std::unique_ptr<CollectorSender>> &senders() const { return m_senders; }

private:
    std::vector<std::unique_ptr<CollectorSender>> m_senders;
};

} // namespace highraven
