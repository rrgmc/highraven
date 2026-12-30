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
constexpr int kDot = 8;
constexpr int kLettersLeft = 26; // for the title, before there is a column

// Every time of the session, and which of them the panel counts: a setting never hides a number.
QString timesToolTip(const HourRow &row, const HoursCount &count)
{
    const WorkTimes &times = row.times;
    const auto said = [](qint64 seconds, bool isCounted) {
        return (isCounted ? HoursDelegate::tr("%1, counted") : HoursDelegate::tr("%1, not counted"))
            .arg(texts::duration(seconds));
    };
    QStringList lines{HoursDelegate::tr("Counted: %1").arg(texts::duration(row.countedSeconds))};
    if (times.background > 0 && !count.background) {
        lines << HoursDelegate::tr("Working: %1, of it %2 counted, and %3 while only subagents or "
                                   "its own tasks ran, not counted")
                     .arg(texts::duration(times.worked),
                          texts::duration(times.worked - times.background),
                          texts::duration(times.background));
    } else if (times.background > 0) {
        lines << HoursDelegate::tr(
                     "Working: %1, of it %2 while only subagents or its own tasks ran")
                     .arg(said(times.worked, true), texts::duration(times.background));
    } else {
        lines << HoursDelegate::tr("Working: %1").arg(said(times.worked, true));
    }
    // A time that is not there says nothing.
    if (times.waiting > 0) {
        QString waiting =
            HoursDelegate::tr("Waiting for my answer: %1").arg(said(times.waiting, count.waiting));
        if (count.waiting && count.longestWait.count() > 0)
            waiting += HoursDelegate::tr(", a wait for %1 at most")
                           .arg(texts::duration(count.longestWait.count()));
        lines << waiting;
    }
    if (times.idle > 0)
        lines << HoursDelegate::tr("Idle: %1").arg(said(times.idle, false));
    return lines.join(u'\n');
}

FieldColumns::Fields fieldsOf(const HourRow &row)
{
    return {{GroupLevel::Project, row.project}, {GroupLevel::Machine, row.machine}};
}

} // namespace

HoursDelegate::HoursDelegate(const HoursModel &model, const SessionContext &context,
                             QObject *parent)
    : RowDelegate(parent),
      m_model(model),
      m_columns(new FieldColumns(
          model, context,
          [&model] {
              FieldColumns::Fields all;
              for (const HourRow &row : model.rows())
                  std::ranges::move(fieldsOf(row), std::back_inserter(all));
              return all;
          },
          this))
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
        if (RowPart *counted =
                line.column(texts::duration(row->countedSeconds), Look::Strong, workedWidth))
            counted->toolTip =
                texts::counted(m_model.count()) + u' ' + tr("of the sessions it lists, together");
        line.text(u"%1–%2"_s.arg(texts::clock(row->start), texts::clock(row->end)), Look::Strong);
        if (row->isCurrent)
            line.text(tr("now"), Look::SmallDim);
        if (row->needsInput > 0)
            line.badge(texts::needInput(row->needsInput), rowcolors::attention);
        if (row->stuck > 0)
            line.badge(texts::possiblyStuck(row->stuck), rowcolors::neutral);
        if (row->ended > 0)
            line.text(tr("%1 ended").arg(row->ended), Look::SmallDim);
        return drawing;
    }

    const int left = kLeft + kIndent;
    RowLine line(drawing, style, left, right, kPadding, style.lineHeight());
    if (RowPart *counted =
            line.column(row->countedSeconds > 0 ? texts::duration(row->countedSeconds) : QString(),
                        Look::SmallDim, style.width(u"59 min"_s, Look::SmallDim));
        counted && !row->times.isEmpty())
        counted->toolTip = timesToolTip(*row, m_model.count());
    const FieldColumns::Fields fields = fieldsOf(*row);
    m_columns->add(line, style, fields, kLettersLeft);
    if (row->state) {
        if (RowPart *dot = line.dot(row->isStuck ? rowcolors::attention : colorOf(*row->state)))
            dot->toolTip = row->isStuck
                               ? tr("Possibly stuck at the end of the hour")
                               : tr("%1 at the end of the hour").arg(texts::state(*row->state));
    } else {
        line.skip(kDot + RowLine::kGap); // the titles line up
    }
    const QString title = row->title.isEmpty() ? tr("(no title)") : row->title;
    if (RowPart *text = line.text(title, Look::Plain))
        text->toolTip = FieldColumns::toolTip(title, fields);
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
