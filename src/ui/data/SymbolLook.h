#pragma once

namespace highraven
{

// What the session lists show as a coloured symbol alone, with its text in the tooltip: the state
// as a circle, and the status as a square.
struct SymbolLook {
    bool state = false;
    bool status = false;

    bool operator==(const SymbolLook &) const = default;
};

} // namespace highraven
