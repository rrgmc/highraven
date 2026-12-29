#pragma once

namespace highraven
{

// Whether a session shows its state and its status as a label, or as a colored symbol alone with
// its text in the tooltip (a circle, or a square for a session that I set aside). One choice of the
// layout says both (SessionLook::symbols()).
struct SymbolLook {
    enum class Mark { Label, Symbol };

    Mark state = Mark::Label;
    Mark status = Mark::Label;

    bool operator==(const SymbolLook &) const = default;
};

} // namespace highraven
