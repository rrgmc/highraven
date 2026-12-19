#pragma once

#include <QColor>
#include <QPalette>

namespace highraven::colours
{

// amount of b in a, from 0 to 1.
inline QColor mix(const QColor &a, const QColor &b, qreal amount)
{
    const auto part = [amount](float x, float y) { return float(x + (y - x) * amount); };
    return QColor::fromRgbF(part(a.redF(), b.redF()), part(a.greenF(), b.greenF()),
                            part(a.blueF(), b.blueF()));
}

inline bool isDark(const QPalette &palette)
{
    return palette.color(QPalette::Window).lightness() < 128;
}

} // namespace highraven::colours
