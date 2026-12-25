#pragma once

#include <QColor>
#include <QIcon>

namespace highraven::icons
{

// A filled dot, for a category or a dashboard's tab. An invalid color gives a null icon. Its
// Selected mode has a ring in the highlighted text color, which sets it off from a highlighted
// background.
QIcon colorDot(const QColor &color);
bool isColorDot(const QIcon &icon);

} // namespace highraven::icons
