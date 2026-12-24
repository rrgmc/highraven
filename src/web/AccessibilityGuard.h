// Copied from src/platform/AccessibilityGuard.h of Mirante Pages, the author's own, and adapted.
// Copyright (c) 2026 rrgmc, MIT license: licenses/mirante-pages.txt
#pragma once

namespace highraven
{

// macOS: stops a crash in Qt's accessibility (Qt 6.10.3). When a program that reads the windows of
// others, such as a window manager or a password tool, asks for a part of a web page, Qt takes the
// table of a table's cell without looking whether there is one, and Qt WebEngine can give a cell
// without. The guard makes Qt give no element for such a cell. Elsewhere it does nothing.
//
// Call it once the QApplication exists, as Qt's plugin for macOS is loaded then. Gives whether the
// guard is there: not without that plugin, as in a test that shows no window, nor when Qt has no
// longer the method that it wraps. Then look whether Qt checks this by itself.
bool installAccessibilityGuard();

} // namespace highraven
