#pragma once

#include <QString>

namespace highraven
{

// What the user gives a panel to tell it from the others. The title and the colors may be empty:
// the header then shows only the type, and the panel looks as every other.
struct PanelLook {
    QString title;
    QString color;            // "#4a7bd0"
    bool hidesHeader = false; // the title bar shows only when it is asked for
    QString background{};     // "#d0e2f7", or framecolor::kOfWindow

    bool operator==(const PanelLook &) const = default;
};

} // namespace highraven
