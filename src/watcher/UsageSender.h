#pragma once

#include "protocol/Usage.h"

#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTimer>

#include <chrono>
#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace highraven
{

class CollectorLink;
class CollectorWatch;
class PinnedReply;
struct PinnedAnswer;

// Sends the newest reading of each account to every paired collector (docs/watcher.md, "Account
// usage"). They are kept in memory alone: an old reading is worth nothing, so none waits on disk. A
// collector gets all of them again whenever it is back.
class UsageSender : public QObject
{
    Q_OBJECT

public:
    struct Options {
        // After an answer that is none.
        std::chrono::milliseconds pause = std::chrono::seconds(30);
        std::chrono::milliseconds answerLimit = std::chrono::seconds(30);
    };

    // The collectors must outlive it.
    UsageSender(const CollectorWatch &collectors, const Options &options,
                QObject *parent = nullptr);
    ~UsageSender() override;

    void send(const UsageReading &reading);
    // Sends nothing more.
    void stop();

private:
    using Account = std::pair<QString, QString>; // agent and ID
    struct Target {
        QPointer<CollectorLink> link;
        QSet<Account> waiting;
        QPointer<PinnedReply> reply;
        QTimer retry;
        bool wasAnswering = false;
        bool isTooOld = false; // it knows no readings
    };

    void follow();
    void linkChanged(Target &target);
    void sendNext(Target &target);
    void sent(Target &target, const PinnedAnswer &answer, const QSet<Account> &accounts);

    const CollectorWatch &m_collectors;
    const Options m_options;
    std::map<Account, UsageReading> m_readings;
    std::vector<std::unique_ptr<Target>> m_targets;
    bool m_isStopped = false;
};

} // namespace highraven
