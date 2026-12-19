#pragma once

#include <QColor>
#include <QIcon>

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
};

QIcon icon(Icon which);

// A filled dot, for a dashboard's tab. An invalid colour gives a null icon. Its Selected mode has a
// ring in the highlighted text colour, which sets it off from a highlighted background.
QIcon colourDot(const QColor &colour);
bool isColourDot(const QIcon &icon);

} // namespace highraven::icons
