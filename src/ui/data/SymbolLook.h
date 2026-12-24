#pragma once

#include "ui/data/SessionLook.h"

namespace highraven
{

// How a session shows its state and its status: as a label, as a coloured symbol alone with its
// text in the tooltip (a circle for the state, a square for the status), or not at all.
struct SymbolLook {
    using Mark = SessionLook::Mark;

    Mark state = Mark::Label;
    Mark status = Mark::Label;

    bool operator==(const SymbolLook &) const = default;
};

} // namespace highraven
