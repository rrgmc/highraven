// Copied from src/model/AndroidIcon.h of favdir (https://github.com/rrgmc/favdir), and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#pragma once

#include <QByteArray>
#include <QImage>
#include <QString>

// Android launcher icons kept as XML resources: vector drawables (<vector>) and adaptive icons
// (<adaptive-icon>, a background and a foreground layer). Qt reads neither, so they are turned
// into SVG, following @color, @drawable and @mipmap references into the res folder that holds
// the file.
namespace highraven::androidicon
{

// Whether the file is an XML vector drawable or adaptive icon.
bool isIconXml(const QString &path);

// An SVG document that draws the icon. An adaptive icon shows what a launcher shows: the middle
// 72 of its 108 units, with rounded corners. Empty when the file is not such an icon or its
// layers cannot be found.
QByteArray toSvg(const QString &path);

// The icon drawn to fit a square of `pixels`, or a null image.
QImage render(const QString &path, int pixels);

} // namespace highraven::androidicon
