#pragma once

#include "TestCollector.h"
#include "tray/OwnCollector.h"

#include <utility>

namespace highraven::testing
{

// An OwnCollector for a test: its collector is ended with the test too.
class TestOwnCollector : public OwnCollector
{
public:
    TestOwnCollector(const AppPaths &paths, Options options)
        : OwnCollector(guarded(paths), std::move(options))
    {
        endCollectorsWithTheTest(starter());
    }
};

} // namespace highraven::testing
