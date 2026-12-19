#include "ui/rows/ActivityDelegate.h"

#include "ui/data/Texts.h"
#include "ui/rows/FieldPills.h"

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

// The colour of a notice among notices: how the session was that it told about.
QColor markOfNotice(const QString &kind)
{
    if (kind == "needs_input"_L1 || kind == "may_need_input"_L1 || kind == "stuck"_L1)
        return rowcolours::attention;
    if (kind == "error"_L1 || kind == "ci_failed"_L1)
        return rowcolours::bad;
    if (kind == "pr_merged"_L1)
        return rowcolours::merged;
    return rowcolours::neutral;
}

// The line of its own under an entry. Only a summary or a notice has one, and never both.
const QString &longTextOf(const Activity &entry)
{
    return entry.summary.isEmpty() ? entry.question : entry.summary;
}

// "Working", or what happened when that is not a change of state.
QString headOf(const Activity &entry)
{
    return entry.kind == ActivityKind::State ? texts::state(entry) : texts::activity(entry);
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
    const int small =
        (hasSecondLine(viewWidth) ? 1 : 0) + (longTextOf(row->entry).isEmpty() ? 0 : 1);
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
    const QString head = showsNotices() ? texts::notice(entry) : headOf(entry);
    const QColor mark = showsNotices() ? markOfNotice(entry.detail) : markOf(entry);
    const QString more = entry.kind == ActivityKind::State ? texts::activity(entry) : QString();
    const QString title = entry.title.isEmpty() ? tr("(no title)") : entry.title;
    const std::vector<SessionField> fields =
        FieldPills::fieldsOf(entry.project, entry.machine, entry.account);

    int top = kPadding + style.lineHeight();
    const auto nextLine = [&] {
        RowLine next(drawing, style, inner, right, top, style.smallLineHeight());
        top += style.smallLineHeight();
        return next;
    };
    if (hasSecondLine(viewWidth)) {
        if (RowPart *dot = line.dot(mark))
            dot->toolTip = head;
        if (RowPart *text = line.text(title, Look::Strong))
            text->toolTip = title;
        RowLine second = nextLine();
        if (RowPart *text = second.text(head, Look::Small))
            text->colour = mark;
        second.text(more, Look::SmallDim);
        FieldPills::add(second, fields);
    } else {
        if (RowPart *badge = line.badge(head, mark))
            badge->isGuess =
                (showsNotices() || entry.kind == ActivityKind::State) && entry.isInferred;
        if (m_showsNames) {
            const int needed = more.isEmpty() ? 0 : style.width(more, Look::SmallDim) + 8;
            const int room = line.room();
            if (RowPart *text =
                    line.text(title, Look::Strong, std::max(room / 2, room * 3 / 4 - needed)))
                text->toolTip = title;
        }
        line.text(more, Look::SmallDim);
        if (m_showsNames)
            FieldPills::add(line, fields);
    }
    if (const QString &longText = longTextOf(entry); !longText.isEmpty()) {
        RowLine last = nextLine();
        if (RowPart *text = last.text(longText.simplified(), Look::SmallDim))
            text->toolTip = longText;
    }
    return drawing;
}

} // namespace highraven
