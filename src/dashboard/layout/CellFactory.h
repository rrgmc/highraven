// Copied from src/layout/CellFactory.h of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#pragma once

#include "dashboard/layout/LayoutTree.h"

#include <optional>

class QWidget;

namespace highraven
{

// Makes the widgets that LayoutView places in cells. The app's factory makes panels from the
// registry, and tests use a fake one.
class CellFactory
{
public:
    virtual ~CellFactory() = default;

    // panel is nullopt for an empty cell.
    virtual QWidget *createCell(const std::optional<Panel> &panel, QWidget *parent) = 0;

    // The title or the settings of the panel in a cell that createCell() made changed in the tree.
    // Also called when the cell itself made the change, so it must not report it again.
    virtual void updateCell(QWidget * /*cell*/, const Panel & /*panel*/) {}
};

} // namespace highraven
