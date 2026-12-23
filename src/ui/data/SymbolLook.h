#pragma once

#include <optional>

namespace highraven
{

// What the session lists show as a coloured symbol alone, with its text in the tooltip: the state
// as a circle, and the status as a square.
struct SymbolLook {
    bool state = false;
    bool status = false;

    bool operator==(const SymbolLook &) const = default;
};

// What one list has in place of that. What it does not say is as in every list.
struct SymbolChoice {
    std::optional<bool> state;
    std::optional<bool> status;

    SymbolLook over(const SymbolLook &all) const
    {
        return {state.value_or(all.state), status.value_or(all.status)};
    }

    bool operator==(const SymbolChoice &) const = default;
};

} // namespace highraven
