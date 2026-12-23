#pragma once

#include "platform/channel/StopProgram.h"
#include "platform/core/AppPaths.h"
#include "support/TestGuard.h"
#include "support/TestLimits.h"
#include "tray/CollectorStarter.h"

#include <QObject>
#include <QProcess>

#include <memory>
#include <utility>

// The real collectors that the app's own code starts in a test. They are made to outlive the app,
// so nothing else ends them when the test ends without its destructors: when it runs out of time
// (support/TestLimits.h), is killed or crashes (support/TestGuard.h).
namespace highraven::testing
{

// The collector that `starter` has started and that has not ended, or 0. CollectorStarter gives its
// id only once it answers, and on a busy machine a test can run out of time before that.
inline qint64 startedCollector(const CollectorStarter &starter)
{
    for (const QProcess *process : starter.findChildren<QProcess *>(Qt::FindDirectChildrenOnly)) {
        if (process->state() != QProcess::NotRunning)
            return process->processId();
    }
    return 0;
}

// Whatever `starter` starts, now and later, is ended with the test (support/TestLimits.h).
inline void endCollectorsWithTheTest(const CollectorStarter &starter)
{
    const auto known = std::make_shared<qint64>(0);
    const auto look = [&starter, known] {
        const qint64 id = startedCollector(starter);
        if (id == *known)
            return;
        forgetProgram(*known);
        endWithTheTest(id);
        *known = id;
    };
    look();
    QObject::connect(&starter, &CollectorStarter::changed, &starter, look);
    // Its destructor has stopped the last one.
    QObject::connect(&starter, &QObject::destroyed, [known] { forgetProgram(*known); });
}

// `paths`, once what is started from now on ends with the test, however that ends. For the first
// argument of a base class, as OwnCollector starts its collector in its constructor.
inline const AppPaths &guarded(const AppPaths &paths)
{
    guardPrograms();
    return paths;
}

// A CollectorStarter for a test.
class TestStarter : public CollectorStarter
{
public:
    TestStarter(const AppPaths &paths, Options options)
        : CollectorStarter(guarded(paths), std::move(options))
    {
        endCollectorsWithTheTest(*this);
    }
};

// Stops whatever collector is left in the folder, as a failed test can leave one that is nobody's
// child, and the folder cannot go while it runs on Windows.
struct LeftOver {
    AppPaths paths;
    ~LeftOver()
    {
        QString error;
        stopProgram(paths, App::Collector, &error);
    }
};

} // namespace highraven::testing
