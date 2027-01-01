// Copied from src/layout/Presets.h of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted. Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#pragma once

#include "dashboard/layout/LayoutTree.h"

#include <QString>
#include <QStringList>

#include <functional>

// The starting layouts (docs/design.md, "Panels and layout"), offered for an empty dashboard and in
// the menu while editing.

namespace highraven::presets
{

// Their names, translated.
QStringList names();

// The tree of preset index. Its cells take the panels of current in depth-first order, and the rest
// are empty. Panels beyond the cells become tabs with the last one, so applying a layout never
// loses a panel. Tabs has one tab per panel, or one empty tab. tabTitle names the tab of a panel.
LayoutNode build(int index, const LayoutNode &current = {},
                 const std::function<QString(const Panel &)> &tabTitle = {});

} // namespace highraven::presets
