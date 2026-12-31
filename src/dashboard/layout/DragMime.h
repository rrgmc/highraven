// Copied from src/layout/DragMime.h of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted: a drag names a cell of a dashboard, or a panel type to add.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#pragma once

#include "dashboard/layout/LayoutTree.h"

#include <memory>
#include <optional>

class QMimeData;

namespace highraven
{

inline constexpr char dragMimeType[] = "application/x-highraven-panel";

// The node that is being moved.
struct DragSource {
    QString dashboard;
    NodePath path;
    // The ID of the panel in that cell, to see that it is still there. Empty for an empty cell, a
    // tab group or a split.
    QString panel;

    friend bool operator==(const DragSource &a, const DragSource &b) = default;
};

// What a drag carries: a node of a dashboard, or else the type of a panel to add. A panel's
// settings are not in it, since any program can read a drag over its window.
struct DragPayload {
    QString newType;
    std::optional<DragSource> source;

    friend bool operator==(const DragPayload &a, const DragPayload &b) = default;
};

std::unique_ptr<QMimeData> dragMimeData(const DragPayload &payload);

// Returns nullopt if the data does not hold a valid payload.
std::optional<DragPayload> dragPayload(const QMimeData *mime);

} // namespace highraven
