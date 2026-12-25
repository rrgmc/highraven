#include "ui/rows/ActivityDelegate.h"

#include "protocol/NoticeText.h"
#include "ui/data/Texts.h"
#include "ui/rows/FieldColumns.h"

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kPadding = 3;
constexpr int kLeft = 10;
constexpr int kDot = 8;
constexpr int kLettersLeft = 44; // for the title and the state, before there is a column
constexpr int kLeastStatus = 5;  // in letters: less of it says nothing

// What asks for the user. Only this is in a badge, so that it stands out.
bool isForMe(const Activity &entry)
{
    return entry.kind == ActivityKind::Stuck ||
           (entry.kind == ActivityKind::State &&
            (entry.state == SessionState::NeedsInput || entry.state == SessionState::Error));
}

// "Idle after 2 min", or what happened when that is not a change of state.
QString statusOf(const ActivityRow &row)
{
    const Activity &entry = row.entry;
    if (entry.kind != ActivityKind::State)
        return texts::activity(entry);
    const QString state = texts::state(entry);
    if (isForMe(entry))
        return state;
    if (const QString reason = texts::reason(entry); !reason.isEmpty())
        return state + ": "_L1 + reason;
    return row.workedSeconds < 0
               ? state
               : ActivityDelegate::tr("%1 after %2").arg(state, texts::silence(row.workedSeconds));
}

QString statusToolTip(const ActivityRow &row)
{
    const Activity &entry = row.entry;
    if (entry.kind != ActivityKind::State)
        return texts::activity(entry);
    QString text = texts::state(entry);
    if (const QString more = texts::activity(entry); !more.isEmpty())
        text += ": "_L1 + more;
    if (row.workedSeconds >= 0) {
        text += u'\n' + ActivityDelegate::tr("It worked for %1 before that")
                            .arg(texts::silence(row.workedSeconds));
    }
    return text;
}

// The same among notices, where each would be one.
bool isNoticeForMe(const QString &kind)
{
    return kind == "needs_input"_L1 || kind == "may_need_input"_L1 || kind == "stuck"_L1 ||
           kind == "error"_L1 || kind == "ci_failed"_L1 || kind == "pr_blocked"_L1 ||
           kind == "ready_to_merge"_L1;
}

// The color of a notice among notices: how the session was that it told about.
QColor markOfNotice(const QString &kind)
{
    if (kind == "needs_input"_L1 || kind == "may_need_input"_L1 || kind == "stuck"_L1)
        return rowcolors::attention;
    if (kind == "error"_L1 || kind == "ci_failed"_L1 || kind == "pr_blocked"_L1)
        return rowcolors::bad;
    if (kind == "pr_merged"_L1 || kind == "all_merged"_L1)
        return rowcolors::merged;
    if (kind == "ready_to_merge"_L1)
        return rowcolors::good;
    return rowcolors::neutral;
}

} // namespace

ActivityDelegate::ActivityDelegate(const ActivityModel &model, QObject *parent)
    : RowDelegate(parent), m_model(model)
{
}

QColor ActivityDelegate::markOf(const Activity &entry)
{
    switch (entry.kind) {
    case ActivityKind::Stuck:
        return rowcolors::attention;
    case ActivityKind::Need:
        return entry.failure ? rowcolors::bad : rowcolors::attention;
    case ActivityKind::Summary:
    case ActivityKind::Notice:
    case ActivityKind::End:
    case ActivityKind::Steps:
    case ActivityKind::Pull:
    case ActivityKind::Tag:
    case ActivityKind::Compact:
        return rowcolors::neutral;
    case ActivityKind::Start:
    case ActivityKind::State:
        break;
    }
    return colorOf(entry.state);
}

QString ActivityDelegate::longTextOf(const Activity &entry)
{
    if (!entry.summary.isEmpty())
        return entry.summary;
    const QString asked = askedText(entry.reason, entry.question);
    if (!asked.isEmpty())
        return asked;
    return entry.failure ? failureText(*entry.failure, entry.time) : statusReason(entry.status);
}

int ActivityDelegate::heightOf(const QModelIndex &index, int /*viewWidth*/,
                               const RowStyle &style) const
{
    const ActivityRow *row = m_model.at(index);
    if (!row)
        return 0;
    return 2 * kPadding + style.lineHeight() +
           (longTextOf(row->entry).isEmpty() ? 0 : style.smallLineHeight());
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
    const QString title = entry.title.isEmpty() ? tr("(no title)") : entry.title;
    const bool isNotice = showsNotices();
    QString status = isNotice ? texts::notice(entry) : statusOf(*row);
    const QString toolTip = isNotice ? status : statusToolTip(*row);
    const QColor mark = isNotice ? markOfNotice(entry.detail) : markOf(entry);
    const bool isGuess = (isNotice || entry.kind == ActivityKind::State) && entry.isInferred;
    if (RowPart *dot = line.dot(mark)) {
        dot->isGuess = isGuess;
        dot->toolTip = toolTip;
    }
    const std::vector<SessionField> fields{{GroupLevel::Project, entry.project},
                                           {GroupLevel::Machine, entry.machine},
                                           {GroupLevel::Account, entry.account}};
    fieldcolumns::add(line, style, fieldcolumns::pick(fields, m_columns), kLettersLeft);

    // The title keeps at least half of what is left. Then the color of the dot says the rest.
    const int most = line.room() / 2;
    // How long it took can be left to the tooltip, where the title needs the room.
    if (row->workedSeconds >= 0 && entry.kind == ActivityKind::State &&
        style.width(title, Look::Strong) + RowLine::kGap + style.width(status, Look::SmallDim) >
            line.room())
        status = texts::state(entry);
    if (!(isNotice ? isNoticeForMe(entry.detail) : isForMe(entry))) {
        const int needed = std::min(style.width(status, Look::SmallDim), most);
        if (needed >= kLeastStatus * style.metrics(Look::Small).averageCharWidth()) {
            if (RowPart *text = line.column(status, Look::SmallDim, needed))
                text->toolTip = toolTip;
        }
    } else if (line.badgeWidth(status) <= most) {
        if (RowPart *badge = line.badgeAtEnd(status, mark)) {
            badge->isGuess = isGuess;
            badge->toolTip = toolTip;
        }
    }
    if (RowPart *text = line.text(title, Look::Strong))
        text->toolTip = fieldcolumns::toolTip(title, fields);

    if (const QString &longText = longTextOf(entry); !longText.isEmpty()) {
        RowLine last(drawing, style, inner, right, kPadding + style.lineHeight(),
                     style.smallLineHeight());
        last.skip(kDot + RowLine::kGap); // under the title
        if (RowPart *text = last.text(longText.simplified(), Look::SmallDim))
            text->toolTip = longText;
    }
    return drawing;
}

} // namespace highraven
