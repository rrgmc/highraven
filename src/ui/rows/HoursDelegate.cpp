#include "ui/rows/HoursDelegate.h"

#include "ui/data/Texts.h"

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kPadding = 4;
constexpr int kLeft = 10;
constexpr int kIndent = 8;
constexpr int kNarrow = 480;

} // namespace

HoursDelegate::HoursDelegate(const HoursModel &model, QObject *parent)
    : RowDelegate(parent), m_model(model)
{
}

int HoursDelegate::heightOf(const QModelIndex &index, int viewWidth, const RowStyle &style) const
{
    const HourRow *row = m_model.at(index);
    if (!row)
        return 0;
    const int small =
        row->isHeading ? 0 : (viewWidth < kNarrow ? 1 : 0) + (row->summary.isEmpty() ? 0 : 1);
    return 2 * kPadding + style.lineHeight() + small * style.smallLineHeight();
}

RowDrawing HoursDelegate::arrange(const QModelIndex &index, int width, int viewWidth,
                                  const RowStyle &style) const
{
    RowDrawing drawing;
    const HourRow *row = m_model.at(index);
    if (!row)
        return drawing;
    drawing.height = heightOf(index, viewWidth, style);
    const int right = width - kLeft;
    const int workedWidth = style.width(u"23 h 59 min"_s, Look::Plain);
    if (row->isHeading) {
        drawing.isHeading = true;
        RowLine line(drawing, style, kLeft, right, kPadding, style.lineHeight());
        if (RowPart *worked =
                line.column(texts::duration(row->workedSeconds), Look::Strong, workedWidth))
            worked->toolTip = tr("Working time of all its sessions together");
        line.text(u"%1–%2"_s.arg(texts::clock(row->start), texts::clock(row->end)), Look::Strong);
        if (row->isCurrent)
            line.text(tr("now"), Look::SmallDim);
        if (row->needsInput > 0)
            line.badge(texts::needInput(row->needsInput), rowcolours::attention);
        if (row->stuck > 0)
            line.badge(tr("%1 possibly stuck").arg(row->stuck), rowcolours::neutral);
        if (row->ended > 0)
            line.text(tr("%1 ended").arg(row->ended), Look::SmallDim);
        return drawing;
    }

    const int left = kLeft + kIndent;
    int top = kPadding;
    RowLine line(drawing, style, left, right, top, style.lineHeight());
    top += style.lineHeight();
    const auto nextLine = [&] {
        RowLine next(drawing, style, left, right, top, style.smallLineHeight());
        top += style.smallLineHeight();
        return next;
    };
    const bool isNarrow = viewWidth < kNarrow;
    line.column(row->workedSeconds > 0 ? texts::duration(row->workedSeconds) : QString(),
                Look::SmallDim, isNarrow ? style.width(u"59 min"_s, Look::SmallDim) : workedWidth);
    if (row->state) {
        if (RowPart *dot = line.dot(row->isStuck ? rowcolours::attention : colourOf(*row->state)))
            dot->toolTip = row->isStuck
                               ? tr("Possibly stuck at the end of the hour")
                               : tr("%1 at the end of the hour").arg(texts::state(*row->state));
    } else {
        line.skip(8 + RowLine::kGap); // the titles line up
    }
    QStringList places;
    for (const QString &place : {row->project, row->machine}) {
        if (!place.isEmpty())
            places << place;
    }
    const auto addPlace = [&](RowLine &into) {
        const QString place = places.join(u" · "_s);
        if (RowPart *text = into.text(place, Look::SmallDim))
            text->toolTip = place;
    };
    const QString title = row->title.isEmpty() ? tr("(no title)") : row->title;
    if (RowPart *text = line.text(title, Look::Plain, isNarrow ? -1 : line.room() * 2 / 3))
        text->toolTip = title;
    if (isNarrow) {
        RowLine second = nextLine();
        second.skip(8 + RowLine::kGap);
        addPlace(second);
    } else {
        addPlace(line);
    }
    if (!row->summary.isEmpty()) {
        RowLine summary = nextLine();
        summary.skip(8 + RowLine::kGap);
        if (RowPart *text = summary.text(row->summary.simplified(), Look::SmallDim))
            text->toolTip = row->summary;
    }
    return drawing;
}

} // namespace highraven
