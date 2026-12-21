#pragma once

#include "platform/core/AppPaths.h"
#include "tray/TrayView.h"

#include <QIcon>

class QPainter;

namespace highraven
{

// The icons, drawn in code: a raven's head for Reporter, the same over a server where this computer
// has a collector too, and a raven on a summit for the UI. Each state differs in shape, not only in
// colour: with nothing to say it is plain, waiting adds a dot, trouble an exclamation mark, and
// starting is pale.
QIcon trayPicture(App app, TrayView::Health health, bool oneColour);

// The same, `size` units wide, on something transparent: it has holes.
void paintTrayPicture(QPainter &painter, qreal size, App app, TrayView::Health health,
                      bool oneColour);

} // namespace highraven
