#pragma once

#include "protocol/Usage.h"
#include "watcher/NewestSender.h"

namespace highraven
{

// Sends the newest reading of each account to every paired collector (docs/watcher.md, "Account
// usage").
class UsageSender : public QObject
{
    Q_OBJECT

public:
    struct Options {
        // After an answer that is none.
        std::chrono::milliseconds pause = std::chrono::seconds(30);
    };

    // The collectors must outlive it.
    UsageSender(const CollectorWatch &collectors, const Options &options,
                QObject *parent = nullptr);

    void send(const UsageReading &reading);
    // Sends nothing more.
    void stop() { m_sender.stop(); }

private:
    NewestSender m_sender;
};

} // namespace highraven
