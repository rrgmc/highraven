#include "reporter/Outbox.h"

#include "platform/core/AppPaths.h"
#include "protocol/Event.h"
#include "reporter/Log.h"

namespace highraven
{

using namespace Qt::StringLiterals;

Outbox::Outbox(const AppPaths &paths, const QList<ReporterConfig::Collector> &collectors,
               const CollectorSender::Options &options)
{
    const QString folder = paths.dataFolder(App::Reporter) + u"/queues/"_s;
    for (const ReporterConfig::Collector &collector : collectors) {
        m_senders.push_back(
            std::make_unique<CollectorSender>(collector, folder + collector.name, options));
    }
}

bool Outbox::start(QString *error)
{
    for (const auto &sender : m_senders) {
        if (!sender->start(error))
            return false;
    }
    return true;
}

void Outbox::stop()
{
    for (const auto &sender : m_senders)
        sender->stop();
}

bool Outbox::send(const Event &event)
{
    // As the collector will read it, so that it has nothing to refuse, and nothing too long goes
    // on the way.
    QString error;
    const auto clean = Event::fromJson(event.toJson(), &error);
    if (!clean) {
        qCWarning(reporterLog).noquote()
            << "dropping event" << event.id << "which is wrong:" << error;
        return true; // it never gets better
    }
    const QJsonObject json = clean->toJson();
    bool safe = true;
    for (const auto &sender : m_senders)
        safe = sender->send(json) && safe;
    return safe;
}

} // namespace highraven
