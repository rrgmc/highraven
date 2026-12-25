#pragma once

#include <QString>

namespace highraven
{

// What the user gives a panel to tell it from the others. Both may be empty: the header then shows
// only the type, and the panel looks as every other.
struct PanelLook {
    QString title;
    QString color; // "#4a7bd0"

    bool operator==(const PanelLook &) const = default;
};

} // namespace highraven
