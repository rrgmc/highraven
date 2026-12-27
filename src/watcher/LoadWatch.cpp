#include "watcher/LoadWatch.h"

#include "protocol/MachineLoad.h"
#include "watcher/Log.h"
#include "watcher/TrackingPause.h"
#include "watcher/WatcherConfig.h"

#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

LoadWatch::LoadWatch(const AppPaths &paths, const WatcherConfig &config,
                     const CollectorWatch &collectors, Options options, QObject *parent)
    : QObject(parent),
      m_paths(paths),
      m_config(config),
      m_options(std::move(options)),
      m_sender(collectors,
               {.path = "/load",
                .what = u"how busy this computer is"_s,
                .body = [](const QJsonArray &readings) { return readings.first().toObject(); },
                // The collector counts its age from when it comes in. So one from before the
                // computer slept, or before the connection was lost for long, is not sent.
                .goodFor = m_options.interval,
                .pause = m_options.interval})
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &LoadWatch::look);
    followConfig();
}

void LoadWatch::followConfig()
{
    if (m_isStopped || m_config.sendLoad == m_timer.isActive())
        return;
    if (m_config.sendLoad) {
        begin();
        return;
    }
    m_timer.stop();
    m_before.reset();
    m_sender.forget();
}

void LoadWatch::stop()
{
    m_isStopped = true;
    m_timer.stop();
    m_sender.stop();
}

void LoadWatch::begin()
{
    m_before = m_options.cpu();
    m_timer.start(m_options.first);
}

void LoadWatch::look()
{
    // Nothing goes out meanwhile, as of the sessions.
    if (isTrackingPaused(m_paths)) {
        m_before.reset();
        m_sender.forget();
        m_timer.start(m_options.interval);
        return;
    }
    m_timer.start(m_options.interval);
    const auto before = std::exchange(m_before, m_options.cpu());
    const auto memory = m_options.memory();
    if ((!m_before || !memory) && !std::exchange(m_toldFailure, true)) {
        qCWarning(watcherLog) << "the system does not say how much of"
                              << (m_before ? "the memory" : "the processor") << "is used";
    }
    MachineLoad load;
    if (before && m_before)
        load.cpu = cpuShare(*before, *m_before);
    if (memory)
        load.memory = memoryShare(*memory);
    if (load.cpu || load.memory)
        m_sender.send(QString(), load.toJson());
}

} // namespace highraven
