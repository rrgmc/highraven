#include "platform/channel/TakeOver.h"

#include "platform/channel/ProgramChannel.h"

#include <QDeadlineTimer>
#include <QThread>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

constexpr auto kAnswerTime = 2s;
constexpr unsigned long kPauseMs = 50;

} // namespace

InstanceLock::Result startOrTakeOver(const AppPaths &paths, App app,
                                     const std::function<InstanceLock::Result()> &start,
                                     std::chrono::milliseconds limit)
{
    const QDeadlineTimer deadline(limit);
    while (true) {
        const InstanceLock::Result result = start();
        if (result != InstanceLock::Result::AlreadyRunning)
            return result;
        // No answer is fine: it may be starting, or ending.
        if (const auto status = askProgram(paths, app, {{"do"_L1, "status"_L1}}, kAnswerTime)) {
            if (status->value("tray"_L1).toBool())
                return result;
            askProgram(paths, app, {{"do"_L1, "giveWay"_L1}}, kAnswerTime);
        }
        if (deadline.hasExpired())
            return result;
        QThread::msleep(kPauseMs);
    }
}

} // namespace highraven
