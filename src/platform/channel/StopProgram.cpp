#include "platform/channel/StopProgram.h"

#include "platform/channel/ProgramChannel.h"
#include "platform/channel/UiChannel.h"
#include "platform/core/InstanceLock.h"

#include <QDeadlineTimer>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

constexpr auto kAnswerTime = 3s;
// Reporter takes some seconds for the events in hand.
constexpr auto kStopTime = 15s;

bool waitUntilStopped(const AppPaths &paths, App app, QString *error)
{
    const QDeadlineTimer deadline(kStopTime);
    while (isProgramRunning(paths, app)) { // which waits a little itself
        if (deadline.hasExpired()) {
            *error = u"it has not stopped yet"_s;
            return false;
        }
    }
    return true;
}

} // namespace

bool isProgramRunning(const AppPaths &paths, App app)
{
    InstanceLock lock(paths, app);
    return lock.take() == InstanceLock::Result::AlreadyRunning;
}

bool stopProgram(const AppPaths &paths, App app, QString *error)
{
    if (!isProgramRunning(paths, app))
        return true;
    if (!askProgram(paths, app, {{"do"_L1, "stop"_L1}}, kAnswerTime) &&
        isProgramRunning(paths, app)) {
        *error = u"it runs, but does not answer"_s;
        return false;
    }
    return waitUntilStopped(paths, app, error);
}

bool stopUi(const AppPaths &paths, QString *error)
{
    if (!isProgramRunning(paths, App::Ui))
        return true;
    const auto limit = std::chrono::milliseconds(kAnswerTime).count();
    if (uichannel::send(paths, uichannel::request(uichannel::quit), int(limit)) !=
            uichannel::Answer::Done &&
        isProgramRunning(paths, App::Ui)) {
        *error = u"it runs, but does not answer"_s;
        return false;
    }
    return waitUntilStopped(paths, App::Ui, error);
}

} // namespace highraven
