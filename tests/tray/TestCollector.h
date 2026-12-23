#pragma once

#include "platform/channel/StopProgram.h"
#include "platform/core/AppPaths.h"
#include "support/TestLimits.h"
#include "tray/CollectorStarter.h"

#include <QObject>
#include <QProcess>

#include <memory>
#include <utility>

// The real collectors that the app's own code starts in a test. They are made to outlive the app,
// so nothing ends them when the test runs out of time and exits without its destructors.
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

// A CollectorStarter for a test.
class TestStarter : public CollectorStarter
{
public:
    TestStarter(const AppPaths &paths, Options options)
        : CollectorStarter(paths, std::move(options))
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
