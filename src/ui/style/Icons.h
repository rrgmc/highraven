#pragma once

#include "dialogs/ColorDot.h"

#include <QColor>
#include <QIcon>
#include <QString>

class QPainter;

// Line icons drawn in code, in the text color of the palette at the time they are painted, so they
// follow a change between light and dark.
namespace highraven::icons
{

enum class Icon {
    Plus,
    Undo,
    Redo,
    Edit, // a pencil
    Duplicate,
    Delete,
    Default, // the one that is used when no other is chosen
    Dashboards,
    AddPanel,
    Maximize,
    Restore,
    More,
    Detach,
    PutBack,
    Close,
    Filter,
    FilterOn,
    FilterClear, // a funnel with a cross
    Back,
    Forward,
    Reload,
    // The commands of the toolbar
    Search,
    Pause,
    Resume,
    Settings,
    SessionLayout,
    Pills,    // how they look
    Pin,      // a group kept at the top
    TitleBar, // of the panels
    // Panel types
    Sessions,
    SessionCounts,
    SessionDetails,
    Activity,
    Notifications,
    Hours,
    Usage, // of an account's plan
    Unknown,
    // What a session belongs to
    Project,
    Branch, // of a repository
    Pulls,  // all pull requests of a session
    Machine,
    Account,
    Category,
    Status,
    ActiveNow, // something happens in it: a bolt
    // What a line of a session says, with Branch
    Tasks,   // the step that it works on
    Summary, // what it had done
    Note,    // what I wrote of it
    Marks,   // the switches that I turned on
    Level,   // of attention: a plain one, for an icon that this version does not know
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
// One of the icon set (docs/pills.md, "The icon set"), or `plain` when this version does not have
// it.
QIcon chosenIcon(const QString &id, Icon plain);

// The same drawing in a color of the caller's, as part of something that paints itself.
void paint(QPainter &painter, const QRectF &rect, Icon which, const QColor &color);

} // namespace highraven::icons
