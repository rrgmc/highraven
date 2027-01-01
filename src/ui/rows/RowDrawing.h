#pragma once

#include "protocol/SessionState.h"
#include "protocol/SessionStatus.h"
#include "ui/style/Icons.h"

#include <QColor>
#include <QFont>
#include <QFontMetrics>
#include <QIcon>
#include <QPalette>
#include <QPointF>
#include <QRect>
#include <QString>
#include <QUrl>

#include <chrono>
#include <utility>
#include <vector>

class QPainter;

namespace highraven
{

// How the lists draw their rows. A row is first arranged into parts, each with its place, and then
// painted from them, so that its tooltips and links are where it was painted.

// How a text looks.
enum class Look {
    Plain,
    Strong,
    Bold, // the title of a session
    Dim,
    Small,
    SmallStrong, // a number to find at a glance
    SmallDim,
    SmallFaint // said, but no longer true
};

// The fonts and colors of a view.
class RowStyle
{
public:
    RowStyle(const QFont &font, const QPalette &palette);

    bool isFor(const QFont &font, const QPalette &palette) const;

    const QPalette &palette() const { return m_palette; }
    const QFont &font(Look look) const;
    const QFontMetrics &metrics(Look look) const;
    QColor color(Look look) const;
    int width(const QString &text, Look look) const;

    int lineHeight() const { return m_lineHeight; }           // of Plain, Strong and Bold
    int smallLineHeight() const { return m_smallLineHeight; } // of the small ones
    int clockWidth() const { return m_clockWidth; }           // of any "00:00" in a small look

    // A color that stands out from the base as text, and the pale fill for a badge of it.
    QColor inked(const QColor &color) const;
    QColor fill(const QColor &color) const;
    // Half as strong as a badge's fill, and see-through, so that a selected row shows under it.
    QColor tint(const QColor &color) const;

private:
    QFont m_asked;
    QPalette m_palette;
    QFont m_font;
    QFont m_strong;
    QFont m_bold;
    QFont m_small;
    QFont m_smallStrong;
    QFontMetrics m_metrics;
    QFontMetrics m_strongMetrics;
    QFontMetrics m_boldMetrics;
    QFontMetrics m_smallMetrics;
    QFontMetrics m_smallStrongMetrics;
    int m_lineHeight = 0;
    int m_smallLineHeight = 0;
    int m_clockWidth = 0;
};

// The shape of a small mark in a color: a status is round, one that is set aside is square, and one
// that waits for an approval is a padlock.
enum class Symbol { Circle, Square, Lock };
// With the painter's pen and brush.
void paintSymbol(QPainter &painter, const QRectF &rect, Symbol symbol);

struct RowPart {
    enum class Kind {
        Text,
        Badge,    // a text on a pale fill of its color
        Icon,     // alone, in the look's color
        Pill,     // an icon and a text, in an outline and a pale tint of its color
        Picture,  // `picture`, in its own colors
        Project,  // the picture of the project `text`, as its notifications have it
        Dot,      // filled with the color, or only an outline for a guess
        Rail,     // the line that joins the dots of a timeline
        Arrow,    // of a group: `share` is 1 when it is open, and -1 points up
        Meter,    // filled up to `share`
        Chart,    // the lines of `runs`, filled below, on a pale ground
        Done,     // a tick in a circle of the color
        Failed,   // a cross in one
        Segments, // a bar made of `segments`, by their sizes
        Steps,    // the same with the round ends and the light band of a meter, and with a
                  // `stepsHeight` under a meter that is filled up to `share`
        Pie,      // filled up to `share`, clockwise from the top
        Ring,     // the same as a ring: a bar where there is no room for one
        Question, // the mark before one
        Failure,  // the mark before why a turn failed
        Busy      // a dot that fades down and up: it is at work (BusyMotion.h)
    };

    Kind kind = Kind::Text;
    QRect rect;
    QString text;
    Look look = Look::Plain;
    QColor color;                            // in place of the look's
    icons::Icon icon = icons::Icon::Unknown; // of an icon or a pill
    QString chosenIcon;                      // of the icon set, in place of `icon` or initials
    QIcon picture;                           // of a picture
    Symbol symbol = Symbol::Circle;          // of a dot. A badge has only a lock, before its text
    bool isItalic = false;
    bool isGuess = false;   // a badge that is only a broken outline, or a dot that is a ring
    bool isOutline = false; // a dot that is only an outline
                            // (a dot that is a guess too has a broken one)
    bool isSolid = false;   // a badge in its full color, with white text
    bool isPlain = false;   // a pill without its outline and tint
    bool isRight = false;   // the text ends at the right edge
    bool isBusy = false;    // a badge with such a dot before its text, or a meter, steps or
                            // segments that a light band glides along
    qreal share = 0;
    int stepsHeight = 0; // of steps under a meter; 0 for steps alone
    int stepsGap = 0;    // between the two
    std::vector<std::pair<QColor, int>> segments;
    // Of steps: how much of each is filled with `fill` from its left, from 0 to 1. Empty for none.
    std::vector<qreal> fills;
    QColor fill;
    // Of a chart: each a line without a gap. x goes from 0 at the left to 1, and y from 0 at the
    // bottom to 1.
    std::vector<std::vector<QPointF>> runs;
    QString toolTip;
    QUrl link;
};

struct RowDrawing {
    std::vector<RowPart> parts;
    int height = 0;
    QColor edge;            // a mark along the left side: look here
    QColor fill;            // under all of it, pale
    bool isFaded = false;   // it is over
    bool isHeading = false; // of a group, a day or an hour
    bool hasLine = true;    // under it
    // How long it looks like this, when it changes with time alone; 0 for until something happens.
    std::chrono::milliseconds lasts{0};

    const RowPart *partAt(const QPoint &position) const; // relative to the row
};

// The state's color, of medium lightness: for both themes, through RowStyle::inked() and fill().
QColor colorOf(SessionState state);
QColor colorOf(SessionStatus::Kind kind);
namespace rowcolors
{
inline const QColor attention{0xd9, 0x77, 0x06}; // waits on me
// The same in a solid badge: darker, so that its white text is easy to read.
inline const QColor urgent{0xb4, 0x53, 0x09};
inline const QColor guess{0xd9, 0x77, 0x06, 0x70}; // may wait on me: only for an edge
inline const QColor bad{0xdc, 0x26, 0x26};
inline const QColor good{0x16, 0xa3, 0x4a};
inline const QColor busy{0x25, 0x63, 0xeb};
inline const QColor merged{0x93, 0x33, 0xea};
inline const QColor waiting{0x93, 0x33, 0xea};  // on CI
inline const QColor unlanded{0xa1, 0x62, 0x07}; // work without a pull request
inline const QColor notified{0xea, 0xb3, 0x08}; // yellow, so that it is not the amber of a wait
inline const QColor news{0x25, 0x63, 0xeb};     // I have not seen it: only in a solid badge
// A time left that is over. Not amber or red, as it neither waits on me nor failed.
inline const QColor late{0xdb, 0x27, 0x77};
inline const QColor neutral{0x78, 0x78, 0x80};
// Of what a session belongs to: only in outlines and pale tints, since the
// states have colors like these.
inline const QColor agent{0x64, 0x74, 0x8b}; // slate: a pink one looked like an error
inline const QColor project{0x3b, 0x82, 0xf6};
inline const QColor machine{0x14, 0xa0, 0x92};
inline const QColor account{0xa8, 0x55, 0xf7};
// How much of the text's color the background of a row has. A group's is well above that of every
// other row, or a shaded session looks like the heading of a group.
inline qreal headingShade(bool isDark)
{
    return isDark ? 0.14 : 0.09;
}
inline qreal stripeShade(bool isDark)
{
    return isDark ? 0.035 : 0.025;
}
// How much of `attention` the background of a session that needs me has.
inline qreal attentionShade(bool isDark)
{
    return isDark ? 0.2 : 0.14;
}
} // namespace rowcolors

// What a pill shows. With no text it is its icon alone.
struct PillFace {
    QString text;
    icons::Icon icon = icons::Icon::Unknown;
    QString chosenIcon; // of the icon set (docs/pills.md), in place of `icon` where it is known
    QColor color;
};

// Places parts in a line, from both ends. A part that has no room is left out, or cut.
class RowLine
{
public:
    RowLine(RowDrawing &drawing, const RowStyle &style, int left, int right, int top, int height);

    int room() const { return m_right - m_left; }
    void skip(int width) { m_left += width; }
    // Keeps room at the right end for what comes last, until it is given back with a negative one.
    void reserve(int width) { m_right -= width; }
    // The end of this line as one of its own, which this one then leaves alone.
    RowLine takeEnd(int width)
    {
        const RowLine end{m_drawing, m_style, m_right - width, m_right, m_top, m_height};
        m_right -= width + kGap;
        return end;
    }
    // Another line in the same style, to measure in what is not placed in this one.
    RowLine elsewhere(RowDrawing &drawing, int width) const
    {
        return {drawing, m_style, 0, width, 0, m_height};
    }

    // From the left. What they give is good until the next part is placed. It is null when nothing
    // was placed.
    RowPart *text(const QString &text, Look look, int maxWidth = -1);
    // With a lock before the text when the symbol is that one. The others are for dots.
    RowPart *badge(const QString &text, const QColor &color, Symbol symbol = Symbol::Circle);
    RowPart *busyBadge(const QString &text, const QColor &color);
    RowPart *busy(const QColor &color, int size = kDot);
    // Stronger than a badge, to find at a glance.
    RowPart *solidBadge(const QString &text, const QColor &color, Symbol symbol = Symbol::Circle);
    int solidBadgeWidth(const QString &text) const;
    // Quieter than a badge: it names something, and says nothing of how it goes.
    RowPart *pill(const PillFace &face, int maxWidth = -1);
    RowPart *dot(const QColor &color, Symbol symbol = Symbol::Circle, int size = kDot);
    RowPart *icon(icons::Icon icon, Look look);
    RowPart *shape(RowPart::Kind kind, int width, int height);
    int iconSize() const { return m_style.metrics(Look::Small).height(); }
    int badgeWidth(const QString &text) const;
    int pillWidth(const QString &text) const; // with no text, of an icon alone
    int leastPillWidth() const;               // of one that is cut: "exa…" says nothing
    int textWidth(const QString &text, Look look) const { return m_style.width(text, look); }

    // From the right.
    RowPart *badgeAtEnd(const QString &text, const QColor &color);
    // In a column of this width, so that they line up from row to row.
    RowPart *column(const QString &text, Look look, int width);
    RowPart *columnShape(RowPart::Kind kind, int width, int height);
    // A pill that starts where its column does, and is cut to it. The column can be at the left
    // too.
    RowPart *pillInColumn(const PillFace &face, int width, bool fromRight = true);

    static constexpr int kGap = 8;
    static constexpr int kDot = 8;

private:
    RowPart *place(RowPart part, int width, int height, bool fromRight = false);
    RowPart pillPart(const PillFace &face) const;
    int pillHeight() const;
    RowPart *placeBadge(const QString &text, const QColor &color, bool fromRight,
                        Symbol symbol = Symbol::Circle);

    RowDrawing &m_drawing;
    const RowStyle &m_style;
    int m_left;
    int m_right;
    int m_top;
    int m_height;
};

// The fill of a row, its mark at the left and the line under it: all that is under its parts.
void paintUnderRow(QPainter &painter, const RowDrawing &drawing, const QRect &rect,
                   const RowStyle &style);
void paintRow(QPainter &painter, const RowDrawing &drawing, const QPoint &at,
              const RowStyle &style);

} // namespace highraven
