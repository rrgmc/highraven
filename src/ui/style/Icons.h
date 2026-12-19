#pragma once

#include <QColor>
#include <QIcon>

class QPainter;

// Line icons drawn in code, in the text colour of the palette at the time they are painted, so they
// follow a change between light and dark.
namespace highraven::icons
{

enum class Icon {
    Plus,
    Undo,
    Redo,
    LockClosed,
    LockOpen,
    Dashboards,
    AddPanel,
    Maximise,
    Restore,
    More,
    Detach,
    PutBack,
    Close,
    Filter,
    FilterOn,
    Back,
    Forward,
    // Panel types
    Sessions,
    Activity,
    Hours,
    Unknown,
    // What a session belongs to
    Project,
    Machine,
    Account,
};

QIcon icon(Icon which);

// The same drawing in a colour of the caller's, as part of something that paints itself.
void paint(QPainter &painter, const QRectF &rect, Icon which, const QColor &colour);

// A filled dot, for a dashboard's tab. An invalid colour gives a null icon. Its Selected mode has a
// ring in the highlighted text colour, which sets it off from a highlighted background.
QIcon colourDot(const QColor &colour);
bool isColourDot(const QIcon &icon);

} // namespace highraven::icons
