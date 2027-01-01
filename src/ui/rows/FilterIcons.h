#pragma once

#include "protocol/Attention.h"
#include "protocol/PillLook.h"
#include "protocol/SessionFilter.h"
#include "ui/rows/RowDrawing.h"

// The icons of the values in a filter: those that the same values have in the rows and the menus
// (docs/pills.md, "In filters").
namespace highraven::filtericons
{

// Without an icon (icons::Icon::Unknown) for a value that has none, such as "No project". A
// category and a status have their color in place of one.
PillFace faceOf(SessionFilter::Field SessionFilter::*field, const QString &value,
                const PillLooks &looks, const AttentionChoices &choices);

inline bool hasIcon(const PillFace &face)
{
    return face.icon != icons::Icon::Unknown;
}

void paint(QPainter &painter, const QRectF &rect, const PillFace &face, const QColor &ink,
           const RowStyle &style);

} // namespace highraven::filtericons
