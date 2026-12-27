#pragma once

#include "platform/core/SystemLoad.h"
#include "watcher/NewestSender.h"

#include <QObject>
#include <QTimer>

#include <chrono>
#include <functional>
#include <optional>

namespace highraven
{

class AppPaths;
class CollectorWatch;
struct WatcherConfig;

// Tells the paired collectors how busy this computer is (docs/watcher.md, "Computer load"). A
// reading is a few calls of the system, and nothing waits for it.
class LoadWatch : public QObject
{
    Q_OBJECT

public:
    struct Options {
        std::chrono::milliseconds interval = std::chrono::seconds(30);
        // The first reading needs two looks, and nobody wants to wait a whole interval for it.
        std::chrono::milliseconds first = std::chrono::seconds(5);
        // For tests: in place of the system's.
        std::function<std::optional<CpuTimes>()> cpu = readCpuTimes;
        std::function<std::optional<MemoryUse>()> memory = readMemoryUse;
    };

    // All of these must outlive it.
    LoadWatch(const AppPaths &paths, const WatcherConfig &config, const CollectorWatch &collectors,
              Options options, QObject *parent = nullptr);

    // The config says something else now.
    void followConfig();
    // Reads and sends nothing more.
    void stop();

    bool isSending() const { return m_sender.isSending(); }

private:
    void begin();
    void look();

    const AppPaths &m_paths;
    const WatcherConfig &m_config;
    const Options m_options;
    NewestSender m_sender;
    QTimer m_timer;
    std::optional<CpuTimes> m_before; // at the last look
    bool m_toldFailure = false;
    bool m_isStopped = false;
};

} // namespace highraven
