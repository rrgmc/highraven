#include "ui/rows/HoursDelegate.h"

#include "ui/data/Texts.h"
#include "ui/rows/FieldColumns.h"

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kPadding = 4;
constexpr int kLeft = 10;
constexpr int kIndent = 8;
constexpr int kDot = 8;
constexpr int kLettersLeft = 26; // for the title, before there is a column

} // namespace

HoursDelegate::HoursDelegate(const HoursModel &model, QObject *parent)
    : RowDelegate(parent), m_model(model)
{
}

int HoursDelegate::heightOf(const QModelIndex &index, int /*viewWidth*/,
                            const RowStyle &style) const
{
    const HourRow *row = m_model.at(index);
    if (!row)
        return 0;
    const bool hasSummary = !row->isHeading && !row->summary.isEmpty();
    return 2 * kPadding + style.lineHeight() + (hasSummary ? style.smallLineHeight() : 0);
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
    RowLine line(drawing, style, left, right, kPadding, style.lineHeight());
    line.column(row->workedSeconds > 0 ? texts::duration(row->workedSeconds) : QString(),
                Look::SmallDim, style.width(u"59 min"_s, Look::SmallDim));
    const std::vector<SessionField> fields{{GroupLevel::Project, row->project},
                                           {GroupLevel::Machine, row->machine}};
    fieldcolumns::add(line, style, fieldcolumns::pick(fields, m_columns), kLettersLeft);
    if (row->state) {
        if (RowPart *dot = line.dot(row->isStuck ? rowcolours::attention : colourOf(*row->state)))
            dot->toolTip = row->isStuck
                               ? tr("Possibly stuck at the end of the hour")
                               : tr("%1 at the end of the hour").arg(texts::state(*row->state));
    } else {
        line.skip(kDot + RowLine::kGap); // the titles line up
    }
    const QString title = row->title.isEmpty() ? tr("(no title)") : row->title;
    if (RowPart *text = line.text(title, Look::Plain))
        text->toolTip = fieldcolumns::toolTip(title, fields);
    if (!row->summary.isEmpty()) {
        RowLine summary(drawing, style, left, right, kPadding + style.lineHeight(),
                        style.smallLineHeight());
        summary.skip(kDot + RowLine::kGap);
        if (RowPart *text = summary.text(row->summary.simplified(), Look::SmallDim))
            text->toolTip = row->summary;
    }
    return drawing;
}

} // namespace highraven
