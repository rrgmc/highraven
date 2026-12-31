// Copied from src/layout/DropOverlayTarget.h of mirante-core
// (https://github.com/rrgmc/mirante-core), and adapted. Copyright (c) 2026 Rangel Reale, MIT
// license: licenses/mirante-core.txt
#pragma once

#include "dashboard/layout/DropOverlay.h"

#include <QRect>

#include <optional>

class QPoint;

namespace highraven
{

class LayoutView;

// What DropOverlay shows for a position: the target, and the rectangle to
// highlight in view coordinates. For a tab bar the rectangle is a thin insert
// marker. Private to DropOverlay; declared here so tests can check the zones.
struct DropHit {
    DropTarget target;
    QRect highlight;
};

// Finds the cell or tab bar of the view under pos, which is in view
// coordinates. Each edge of a cell is its outer 25%; the rest is the center.
// With replace, the whole cell under pos is a Replace zone, and tab bars do
// not count. Implemented in DropOverlay.cpp.
std::optional<DropHit> dropHitAt(const LayoutView *view, const QPoint &pos, bool replace = false);

} // namespace highraven
