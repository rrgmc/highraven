#include "ui/rows/ActivityDelegate.h"

#include "ui/data/Texts.h"

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kPadding = 3;
constexpr int kLeft = 10;
constexpr int kNarrow = 560;

// The colour that marks an entry: the state after it, but for what is not about the state.
QColor markOf(const Activity &entry)
{
    switch (entry.kind) {
    case ActivityKind::Stuck:
        return rowcolours::attention;
    case ActivityKind::Summary:
    case ActivityKind::Notice:
    case ActivityKind::End:
        return rowcolours::neutral;
    case ActivityKind::Start:
    case ActivityKind::State:
        break;
    }
    return colourOf(entry.state);
}

// "Working", or what happened when that is not a change of state.
QString headOf(const Activity &entry)
{
    return entry.kind == ActivityKind::State ? texts::state(entry.state) : texts::activity(entry);
}

} // namespace

ActivityDelegate::ActivityDelegate(const ActivityModel &model, Names names, QObject *parent)
    : RowDelegate(parent), m_model(model), m_showsNames(names == Names::Shown)
{
}

bool ActivityDelegate::hasSecondLine(int viewWidth) const
{
    return m_showsNames && viewWidth < kNarrow;
}

int ActivityDelegate::heightOf(const QModelIndex &index, int viewWidth, const RowStyle &style) const
{
    const ActivityRow *row = m_model.at(index);
    if (!row)
        return 0;
    if (row->isDay())
        return style.lineHeight() + 2 * kPadding;
    const int small = (hasSecondLine(viewWidth) ? 1 : 0) + (row->entry.summary.isEmpty() ? 0 : 1);
    return 2 * kPadding + style.lineHeight() + small * style.smallLineHeight();
}

RowDrawing ActivityDelegate::arrange(const QModelIndex &index, int width, int viewWidth,
                                     const RowStyle &style) const
{
    RowDrawing drawing;
    const ActivityRow *row = m_model.at(index);
    if (!row)
        return drawing;
    drawing.height = heightOf(index, viewWidth, style);
    const int right = width - kLeft;
    RowLine start(drawing, style, kLeft, right, kPadding, style.lineHeight());
    if (row->isDay()) {
        drawing.isHeading = true;
        start.text(texts::day(row->day, texts::dayOf(currentTime())), Look::Strong);
        return drawing;
    }

    const Activity &entry = row->entry;
    const int inner = kLeft + style.clockWidth() + RowLine::kGap;
    if (RowPart *clock = start.text(texts::clock(entry.time), Look::SmallDim))
        clock->toolTip = texts::fullMoment(entry.time);
    RowLine line(drawing, style, inner, right, kPadding, style.lineHeight());
    QStringList places;
    for (const QString &place : {entry.project, entry.machine}) {
        if (!place.isEmpty())
            places << place;
    }
    const QString head = headOf(entry);
    const QString more = entry.kind == ActivityKind::State ? texts::activity(entry) : QString();
    const QString title = entry.title.isEmpty() ? tr("(no title)") : entry.title;
    const auto addPlace = [&](RowLine &into) {
        const QString place = places.join(u" · "_s);
        if (RowPart *text = into.text(place, Look::SmallDim))
            text->toolTip = place;
    };

    int top = kPadding + style.lineHeight();
    const auto nextLine = [&] {
        RowLine next(drawing, style, inner, right, top, style.smallLineHeight());
        top += style.smallLineHeight();
        return next;
    };
    if (hasSecondLine(viewWidth)) {
        if (RowPart *dot = line.dot(markOf(entry)))
            dot->toolTip = head;
        if (RowPart *text = line.text(title, Look::Strong))
            text->toolTip = title;
        RowLine second = nextLine();
        if (RowPart *text = second.text(head, Look::Small))
            text->colour = markOf(entry);
        second.text(more, Look::SmallDim);
        addPlace(second);
    } else {
        line.badge(head, markOf(entry));
        if (m_showsNames) {
            const int needed = more.isEmpty() ? 0 : style.width(more, Look::SmallDim) + 8;
            const int room = line.room();
            if (RowPart *text =
                    line.text(title, Look::Strong, std::max(room / 2, room * 3 / 4 - needed)))
                text->toolTip = title;
        }
        line.text(more, Look::SmallDim);
        if (m_showsNames)
            addPlace(line);
    }
    if (!entry.summary.isEmpty()) {
        RowLine summary = nextLine();
        if (RowPart *text = summary.text(entry.summary.simplified(), Look::SmallDim))
            text->toolTip = entry.summary;
    }
    return drawing;
}

} // namespace highraven
