#pragma once

#include <QColor>
#include <QIcon>
#include <QString>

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
    // The commands of the toolbar
    Search,
    Pause,
    Resume,
    Categories,
    Settings,
    Pin, // a group kept at the top
    // Panel types
    Sessions,
    Activity,
    Notifications,
    Hours,
    Unknown,
    // What a session belongs to
    Project,
    Machine,
    Account,
    // The agents. Drawn by us, and none is its maker's logo.
    Agent, // one without an icon of its own
    AgentClaude,
    AgentCodex,
    AgentGemini,
    AgentAntigravity,
    AgentCursor,
    AgentGrok,
};

// Of the agent with this name in the protocol, such as "claude".
Icon forAgent(const QString &agent);

QIcon icon(Icon which);

// The same drawing in a colour of the caller's, as part of something that paints itself.
void paint(QPainter &painter, const QRectF &rect, Icon which, const QColor &colour);

// A filled dot, for a dashboard's tab. An invalid colour gives a null icon. Its Selected mode has a
// ring in the highlighted text colour, which sets it off from a highlighted background.
QIcon colourDot(const QColor &colour);
bool isColourDot(const QIcon &icon);

} // namespace highraven::icons
