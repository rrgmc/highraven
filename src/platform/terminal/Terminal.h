#pragma once

#include "platform/core/ProcessIdentity.h"

#include <QString>

namespace highraven
{

// What came to the front.
struct ShownTerminal {
    enum class What {
        Tab,    // the terminal, with the tab that has the process
        Window, // the terminal, but not for sure that tab: see why
        Nothing // see why
    };
    What what = What::Nothing;
    QString why = {}; // in words, without a period
};

// What the command "terminal" of highraven-collector gives for What::Window. Its stderr says why.
inline constexpr int kExitOnlyWindow = 3;

// Brings the terminal window that `process` runs in to the front, and in it the process's tab
// (docs/platforms.md, "The terminal of a process"). It only moves windows and selects tabs, and
// never writes to the terminal. A tab that cannot be told for sure is not selected.
//
// `tabsFile` keeps which tabs the consoles were in, so that one is found again when its title no
// longer tells it (TabMemory).
//
// Only for a program that ends right after: on Windows it leaves its own console and joins that of
// the process, and ends with it when it closes. Whoever starts that program must let it take the
// foreground (allowForeground() in platform/channel/Foreground.h).
ShownTerminal showTerminal(const ProcessIdentity &process, const QString &tabsFile);

} // namespace highraven
