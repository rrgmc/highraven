#pragma once

#include "look/PaintedIconEngine.h"

#include <QColor>
#include <QIcon>
#include <QPolygonF>

#include <functional>
#include <initializer_list>

// Line icons drawn in code, in the text color of the palette at the time they are painted, so they
// follow a change between light and dark. Here are those of a dashboard, and what an app needs to
// draw more of them.
namespace highraven::icons
{

enum class LineIcon {
    AddPanel,
    Menu,
    Maximize,
    Restore,
    Unknown,
};

QIcon icon(LineIcon which);

// Every icon is drawn on a 16 by 16 grid.
inline constexpr qreal grid = 16;

// These draw on the grid, with the pen that paintLines() sets.
void draw(QPainter *p, LineIcon which);
void dot(QPainter *p, QPointF center, qreal radius);
QPolygonF line(std::initializer_list<QPointF> points);

// Calls `draw` with the grid in the middle of `rect`, and a pen in this color.
void paintLines(QPainter &painter, const QRectF &rect, const QColor &color,
                const std::function<void(QPainter *)> &draw);

// The base of the icons in that color of the palette.
class LineIconEngine : public PaintedIconEngine
{
public:
    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) final;

protected:
    virtual void paintIn(QPainter &painter, const QRect &rect, const QColor &color,
                         const QColor &background) = 0;
};

} // namespace highraven::icons
