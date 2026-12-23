#pragma once

#include <QString>

namespace highraven::dialogs
{

// For a tooltip with a name, a title or an error in it: those can come from other computers. Qt
// takes a tooltip that looks like HTML for HTML, with no way to turn that off, and would fetch the
// image of an <img>. Shows the same characters. What Qt takes as it is comes back unchanged.
QString plainToolTip(const QString &text);

} // namespace highraven::dialogs
