#pragma once

#include <QColor>
#include <QIcon>

namespace highraven::icons
{

// A filled dot, for a category or a dashboard's tab. An invalid colour gives a null icon. Its
// Selected mode has a ring in the highlighted text colour, which sets it off from a highlighted
// background.
QIcon colourDot(const QColor &colour);
bool isColourDot(const QIcon &icon);

} // namespace highraven::icons
