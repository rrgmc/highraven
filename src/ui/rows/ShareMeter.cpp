#include "ui/rows/ShareMeter.h"

namespace highraven::sharemeter
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kHeight = 6;

} // namespace

QColor colorOf(int share)
{
    return share >= kFull         ? rowcolors::bad
           : share >= kNearlyFull ? rowcolors::attention
                                  : rowcolors::busy;
}

RowPart *placeBar(RowLine &line, int share, int width)
{
    RowPart *bar = line.shape(RowPart::Kind::Meter, width, kHeight);
    if (bar) {
        bar->share = share / 100.0;
        bar->color = colorOf(share);
    }
    return bar;
}

int numberWidth(const RowStyle &style)
{
    return style.width(u"100%"_s, Look::Strong);
}

RowPart *placeNumber(RowLine &line, int share, const RowStyle &style)
{
    const bool isNearlyFull = share >= kNearlyFull;
    RowPart *number = line.column(u"%1%"_s.arg(share), isNearlyFull ? Look::Strong : Look::Plain,
                                  numberWidth(style));
    if (number && isNearlyFull)
        number->color = colorOf(share);
    return number;
}

} // namespace highraven::sharemeter
