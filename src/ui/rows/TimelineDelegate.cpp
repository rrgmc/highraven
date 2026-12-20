#include "ui/rows/TimelineDelegate.h"

#include "protocol/NoticeText.h"
#include "ui/data/Texts.h"
#include "ui/rows/ActivityDelegate.h"

namespace highraven
{

namespace
{

constexpr int kPadding = 5;
constexpr int kLeft = 14;
constexpr int kDot = 10;
constexpr int kRail = 2;
constexpr int kAroundDot = 12;

bool changesState(const Activity &entry)
{
    return entry.kind == ActivityKind::State || entry.kind == ActivityKind::Start ||
           entry.kind == ActivityKind::End;
}

} // namespace

TimelineDelegate::TimelineDelegate(const ActivityModel &model, QObject *parent)
    : RowDelegate(parent), m_model(model)
{
}

const ActivityRow *TimelineDelegate::rowAt(int row) const
{
    return row >= 0 && row < m_model.rowCount() ? m_model.at(m_model.index(row, 0)) : nullptr;
}

// The newest is first, so what came after it is above.
Time TimelineDelegate::endOf(int row) const
{
    while (const ActivityRow *later = rowAt(--row)) {
        if (!later->isDay() && changesState(later->entry))
            return later->entry.time;
    }
    return kNoTime;
}

int TimelineDelegate::heightOf(const QModelIndex &index, int /*viewWidth*/,
                               const RowStyle &style) const
{
    const ActivityRow *row = m_model.at(index);
    if (!row)
        return 0;
    return 2 * kPadding + style.lineHeight() +
           (ActivityDelegate::longTextOf(row->entry).isEmpty() ? 0 : style.smallLineHeight());
}

RowDrawing TimelineDelegate::arrange(const QModelIndex &index, int width, int viewWidth,
                                     const RowStyle &style) const
{
    RowDrawing drawing;
    const ActivityRow *row = m_model.at(index);
    if (!row)
        return drawing;
    drawing.height = heightOf(index, viewWidth, style);
    drawing.hasLine = false;
    const int right = width - kLeft;
    RowLine line(drawing, style, kLeft, right, kPadding, style.lineHeight());
    if (row->isDay()) {
        line.text(texts::day(row->day, texts::dayOf(currentTime())), Look::Strong);
        return drawing;
    }

    const Activity &entry = row->entry;
    const bool isState = entry.kind == ActivityKind::State;
    if (RowPart *clock = line.text(texts::clock(entry.time), Look::SmallDim, style.clockWidth()))
        clock->toolTip = texts::fullMoment(entry.time);

    // The line goes from the first dot of the day to the last.
    const int dotLeft = kLeft + style.clockWidth() + kAroundDot;
    const int middle = kPadding + style.lineHeight() / 2;
    const ActivityRow *above = rowAt(index.row() - 1);
    const ActivityRow *below = rowAt(index.row() + 1);
    const int from = above && !above->isDay() ? 0 : middle;
    const int to = below && !below->isDay() ? drawing.height : middle;
    if (dotLeft + kDot < right) {
        if (to > from) {
            RowPart rail;
            rail.kind = RowPart::Kind::Rail;
            rail.rect = QRect(dotLeft + (kDot - kRail) / 2, from, kRail, to - from);
            drawing.parts.push_back(rail);
        }
        RowPart dot;
        dot.kind = RowPart::Kind::Dot;
        dot.rect = QRect(dotLeft, middle - kDot / 2, kDot, kDot);
        dot.colour = ActivityDelegate::markOf(entry);
        // Only an outline for a guess, and for what changed nothing, such as a notice.
        dot.isGuess =
            entry.isInferred || !(changesState(entry) || entry.kind == ActivityKind::Stuck);
        drawing.parts.push_back(dot);
    }

    const int inner = dotLeft + kDot + kAroundDot;
    RowLine what(drawing, style, inner, right, kPadding, style.lineHeight());
    const QString head = isState ? texts::state(entry) : texts::activity(entry);
    if (const Time end = isState ? endOf(index.row()) : kNoTime; isSet(end)) {
        const QString lasted = texts::silence(
            std::chrono::duration_cast<std::chrono::seconds>(end - entry.time).count());
        // What happened comes first when there is no room for both.
        const int needed = style.width(lasted, Look::SmallDim);
        if (what.room() > style.width(head, Look::Strong) + needed + RowLine::kGap) {
            if (RowPart *text = what.column(lasted, Look::SmallDim, needed))
                text->toolTip = tr("%1 for %2").arg(head, lasted);
        }
    }
    if (RowPart *text = what.text(head, changesState(entry) ? Look::Strong : Look::Dim))
        text->toolTip = isState ? texts::activity(entry) : QString();
    if (isState)
        what.text(texts::reason(entry), Look::SmallDim);
    else
        what.text(statusReason(entry.status), Look::SmallDim);
    if (const QString &longText = ActivityDelegate::longTextOf(entry); !longText.isEmpty()) {
        RowLine last(drawing, style, inner, right, kPadding + style.lineHeight(),
                     style.smallLineHeight());
        if (RowPart *text = last.text(longText.simplified(), Look::SmallDim))
            text->toolTip = longText;
    }
    return drawing;
}

} // namespace highraven
