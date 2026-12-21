#include "watcher/Outbox.h"

#include "paired/CollectorWatch.h"
#include "platform/core/AppPaths.h"
#include "protocol/Event.h"
#include "watcher/Log.h"

#include <QDir>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// The folder of its queue. Part of the fingerprint is enough to tell a few collectors apart, and
// keeps the path short.
QString folderOf(const Fingerprint &id)
{
    return id.toString().first(16);
}

} // namespace

Outbox::Outbox(const AppPaths &paths, const CollectorWatch &collectors,
               const CollectorSender::Options &options)
    : m_folder(paths.dataFolder(App::Watcher) + u"/queues/"_s),
      m_collectors(collectors),
      m_options(options)
{
    connect(&collectors, &CollectorWatch::listChanged, this, [this] {
        QString error;
        if (m_started && !follow(&error))
            qCWarning(watcherLog).noquote() << "cannot queue for a collector:" << error;
    });
}

bool Outbox::start(QString *error)
{
    m_started = true;
    return follow(error);
}

void Outbox::stop()
{
    m_started = false;
    for (const auto &sender : m_senders)
        sender->stop();
}

bool Outbox::follow(QString *error)
{
    std::vector<std::unique_ptr<CollectorSender>> before = std::exchange(m_senders, {});
    bool isWhole = true;
    for (const auto &link : m_collectors.links()) {
        const auto known = std::ranges::find_if(
            before, [&](const auto &sender) { return sender && &sender->link() == link.get(); });
        if (known != before.end()) {
            m_senders.push_back(std::move(*known));
            continue;
        }
        auto sender =
            std::make_unique<CollectorSender>(*link, m_folder + folderOf(link->id()), m_options);
        if (sender->start(error))
            m_senders.push_back(std::move(sender));
        else
            isWhole = false; // tried again with the next change, or start
    }
    before.clear(); // closes their files
    // What waited for a collector that this computer moved away from goes to the one that took its
    // place, after that one's own (docs/protocol.md, "A computer moving").
    for (const PairedList::Moved &moved : m_collectors.moved()) {
        const QString folder = m_folder + folderOf(moved.collector.id);
        const auto to = std::ranges::find_if(
            m_senders, [&moved](const auto &sender) { return sender->link().id() == moved.to; });
        if (to == m_senders.end() || !QDir(folder).exists())
            continue;
        QString why;
        if (!(*to)->adopt(folder, &why)) {
            qCWarning(watcherLog).noquote() << "cannot send what waited for" << moved.collector.name
                                            << "to" << (*to)->link().name() << ":" << why;
            if (error)
                *error = why;
            isWhole = false; // tried again with the next change, or start
        }
    }
    if (isWhole)
        removeOldQueues();
    return isWhole;
}

void Outbox::removeOldQueues() const
{
    QStringList names = QDir(m_folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const auto &sender : m_senders)
        names.removeAll(folderOf(sender->link().id()));
    for (const QString &name : std::as_const(names)) {
        if (!QDir(m_folder + name).removeRecursively())
            qCWarning(watcherLog) << "cannot remove the queue of a collector that was forgotten";
    }
}

bool Outbox::send(const Event &event)
{
    // As the collector will read it, so that it has nothing to refuse, and nothing too long goes
    // on the way.
    QString error;
    const auto clean = Event::fromJson(event.toJson(), &error);
    if (!clean) {
        qCWarning(watcherLog).noquote()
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
