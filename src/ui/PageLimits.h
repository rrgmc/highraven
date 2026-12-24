#pragma once

#include <chrono>

namespace highraven
{

// How much memory the pages in the tabs may hold (docs/design.md, "The page in a tab").
struct PageLimits {
    int loaded = 5;                                                  // at least 1
    std::chrono::milliseconds unloadAfter = std::chrono::minutes(5); // out of sight; 0 is never

    bool operator==(const PageLimits &) const = default;
};

} // namespace highraven
