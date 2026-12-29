// Copied from src/ui/FrameColour.h of Mirante Pages, the author's own, and adapted.
// Copyright (c) 2026 rrgmc, MIT license: licenses/mirante-pages.txt
#pragma once

#include <QColor>
#include <QIcon>
#include <QLatin1StringView>
#include <QPalette>
#include <QSize>
#include <QStringList>

class QWidget;

// The color that the user gives the frame of the windows: the title bar, the menu bar, the
// toolbars and the gaps between the panels (docs/design.md, "Window color").
namespace highraven::framecolor
{

// What the settings offer, as "#rrggbb": soft colors, then muted dark ones. They fill a large part
// of the window, where the colors made for dots are too strong.
const QStringList &presets();

// How well two colors can be told apart, from 1 to 21, as WCAG 2 has it.
double contrast(const QColor &one, const QColor &other);
// Black or white, whichever reads better on `color`.
QColor textOn(const QColor &color);
// The fill of a field on the frame: a step from its color towards that of its text.
QColor fieldColor(const QColor &color);

// For a part of the frame: `app` with `color` as the window's, and with text that reads on it. The
// selection takes the text's color where the highlight would not stand out. `app` itself for a
// color that is not valid.
QPalette palette(const QPalette &app, const QColor &color);

// Stands in for a panel's own color, as "#rrggbb", and means the one of the window around it.
inline constexpr QLatin1StringView kOfWindow("window");

// Gives a widget and what is in it that palette, and has AppStyle draw them for it. Without a valid
// color they are as before.
void setColor(QWidget *widget, const QColor &color);
// The same for the content of a panel, whose lists and cards then lie on the color too.
void setGround(QWidget *widget, const QColor &color);
bool isFramed(const QWidget *widget);

// The icon's shape in one color.
QIcon tinted(const QIcon &icon, const QSize &size, qreal dpr, const QColor &color);
// The icon as it is, or in the text's color when it has a single one that does not stand out from
// the window's. A color dot stays as it is.
QIcon readableIcon(const QIcon &icon, const QSize &size, qreal dpr, const QPalette &palette);

} // namespace highraven::framecolor
