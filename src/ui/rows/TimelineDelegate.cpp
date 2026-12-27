#include "ui/rows/TimelineDelegate.h"

#include "ui/data/Texts.h"
#include "ui/rows/ActivityDelegate.h"

#include <QDateTime>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace highraven
{

using namespace std::chrono_literals;

namespace
{

constexpr int kPadding = 5;
constexpr int kLeft = 14;
constexpr int kDot = 10;
constexpr int kRail = 2;
constexpr int kAroundDot = 12;
constexpr int kArrow = 10;
constexpr int kStrip = 14; // its height
constexpr int kAroundStrip = 3;
constexpr int kLeastSpell = 2; // of a spell in the strip
constexpr int kSpellGap = 1;
constexpr int kBreakPadding = 6; // on both sides of a long rest's time

int stripHeight(const RowStyle &style)
{
    return std::max(kStrip, style.smallLineHeight()) + 2 * kAroundStrip;
}

// Where the marks of the turns are, and where their texts begin.
int dotLeft(const RowStyle &style)
{
    return kLeft + style.clockWidth() + kAroundDot;
}
int textLeft(const RowStyle &style)
{
    return dotLeft(style) + kDot + kAroundDot;
}

qint64 secondsOf(const Spell &spell)
{
    return std::chrono::duration_cast<std::chrono::seconds>(spell.to - spell.from).count();
}

// A rest that is cut out of the strip, so that the work around it can be seen.
bool isBreak(const Spell &spell)
{
    return (spell.spent == Spent::Idle || spell.spent == Spent::Away) &&
           spell.to - spell.from >= TimelineModel::kLongRest;
}

QString toolTipOf(const Spell &spell)
{
    const auto what = [&spell] {
        switch (spell.spent) {
        case Spent::Working:
            return TimelineDelegate::tr("Working");
        case Spent::Waiting:
            return TimelineDelegate::tr("Waiting for you");
        case Spent::Idle:
            return TimelineDelegate::tr("Idle");
        case Spent::Away:
            break;
        }
        return TimelineDelegate::tr("Not open");
    };
    return TimelineDelegate::tr("%1 for %2, from %3 to %4")
        .arg(what(), texts::silence(secondsOf(spell)), texts::clock(spell.from),
             texts::clock(spell.to));
}

RowPart spellPart(const Spell &spell, const QRect &rect)
{
    RowPart part;
    part.kind = RowPart::Kind::Segments;
    part.rect = rect;
    part.segments = {{TimelineDelegate::colorOf(spell.spent), 1}};
    part.toolTip = toolTipOf(spell);
    return part;
}

// Spells that go on from one another, in [left, right). Each has its share of the width, but shows
// at least. Where there are too many for that, each place shows what took the most of its time.
void addSpells(std::vector<RowPart> &parts, std::vector<Spell> spells, int left, int right, int top)
{
    const int least = kLeastSpell + kSpellGap;
    const auto room = size_t(std::max(1, (right - left) / least));
    if (spells.size() > room) {
        const Time from = spells.front().from;
        const std::chrono::milliseconds step = (spells.back().to - from) / qint64(room);
        std::vector<Spell> places;
        auto spell = spells.cbegin();
        for (size_t i = 0; i < room; ++i) {
            const Time begin = from + step * qint64(i);
            const Time end = i + 1 == room ? spells.back().to : begin + step;
            std::array<std::chrono::milliseconds, 4> spent{};
            while (spell != spells.cend()) {
                const auto inside = std::min(spell->to, end) - std::max(spell->from, begin);
                spent.at(size_t(spell->spent)) += std::max(inside, 0ms);
                if (spell->to > end)
                    break;
                ++spell;
            }
            const auto most = std::ranges::max_element(spent);
            const auto what = Spent(std::distance(spent.begin(), most));
            if (!places.empty() && places.back().spent == what)
                places.back().to = end;
            else
                places.push_back({begin, end, what});
        }
        spells = std::move(places);
    }
    std::chrono::milliseconds whole{0};
    for (const Spell &spell : spells)
        whole += spell.to - spell.from;
    const double free = std::max(0, right - left - int(spells.size()) * least);
    double at = left;
    for (const Spell &spell : spells) {
        const double share =
            whole > 0ms ? double((spell.to - spell.from).count()) / double(whole.count()) : 0;
        const double end = at + least + free * share;
        const int x = int(std::lround(at));
        const int width = std::max(1, int(std::lround(end)) - x - kSpellGap);
        if (x + width <= right)
            parts.push_back(spellPart(spell, QRect(x, top, width, kStrip)));
        at = end;
    }
}

// The time that is spent, from left to right. A long rest is only its duration.
void addStrip(std::vector<RowPart> &parts, const std::vector<Spell> &spells, int left, int right,
              int top, const RowStyle &style)
{
    const auto widthOf = [&style](const Spell &spell) {
        return style.width(texts::duration(secondsOf(spell)), Look::SmallDim) + 2 * kBreakPadding;
    };
    int breaks = 0;
    std::chrono::milliseconds shown{0};
    for (const Spell &spell : spells) {
        if (isBreak(spell))
            breaks += widthOf(spell);
        else
            shown += spell.to - spell.from;
    }
    // With many rests, or in a narrow window, they are only gaps.
    const bool hasTimes = breaks <= (right - left) / 2;
    if (!hasTimes) {
        const auto count = int(std::ranges::count_if(spells, isBreak));
        breaks = std::min(count * kBreakPadding, (right - left) / 2);
    }
    const int room = right - left - breaks;
    const auto count = std::ranges::count_if(spells, isBreak);
    double at = left;
    for (auto first = spells.begin(); first != spells.end();) {
        if (isBreak(*first)) {
            const double width =
                hasTimes ? widthOf(*first) : double(breaks) / double(std::max<qint64>(1, count));
            if (hasTimes) {
                RowPart time;
                time.look = Look::SmallDim;
                time.text = texts::duration(secondsOf(*first));
                time.toolTip = toolTipOf(*first);
                const int height = style.smallLineHeight();
                time.rect = QRect(int(std::lround(at)) + kBreakPadding, top + (kStrip - height) / 2,
                                  widthOf(*first) - 2 * kBreakPadding, height);
                parts.push_back(time);
            }
            at += width;
            ++first;
            continue;
        }
        const auto last = std::find_if(first, spells.end(), isBreak);
        std::chrono::milliseconds its{0};
        for (auto spell = first; spell != last; ++spell)
            its += spell->to - spell->from;
        const double end =
            at + (shown > 0ms ? room * double(its.count()) / double(shown.count()) : room);
        addSpells(parts, {first, last}, int(std::lround(at)), int(std::lround(end)), top);
        at = end;
        first = last;
    }
}

// What an entry says besides its head. The questions are in the heads of their own entries.
QString moreOf(const Activity &entry)
{
    const bool isAsked = !entry.question.isEmpty() || !entry.reason.isEmpty() || entry.failure;
    return isDetail(entry.kind) || isAsked ? QString() : ActivityDelegate::longTextOf(entry);
}

// The mark before what happened.
RowPart *addMark(RowLine &line, TimelineLine::Kind kind)
{
    const auto shape = [&line](RowPart::Kind mark, const QColor &color) {
        RowPart *part = line.shape(mark, line.iconSize(), line.iconSize());
        if (part)
            part->color = color;
        return part;
    };
    switch (kind) {
    case TimelineLine::Kind::Summary:
        return line.icon(icons::Icon::Summary, Look::SmallDim);
    case TimelineLine::Kind::Failure:
        return shape(RowPart::Kind::Failure, rowcolors::bad);
    case TimelineLine::Kind::Steps:
        return shape(RowPart::Kind::Done, rowcolors::good);
    case TimelineLine::Kind::Pull:
        return line.icon(icons::Icon::Branch, Look::SmallDim);
    case TimelineLine::Kind::Tag:
        return line.icon(icons::Icon::Pin, Look::SmallDim);
    case TimelineLine::Kind::Need:
        return shape(RowPart::Kind::Question, rowcolors::attention);
    case TimelineLine::Kind::Notice:
        return line.icon(icons::Icon::Notifications, Look::SmallDim);
    case TimelineLine::Kind::Compact:
        return line.icon(icons::Icon::Note, Look::SmallDim);
    case TimelineLine::Kind::More:
        break;
    }
    line.skip(line.iconSize() + RowLine::kGap);
    return nullptr;
}

} // namespace

TimelineDelegate::TimelineDelegate(const TimelineModel &model, QObject *parent)
    : RowDelegate(parent), m_model(model)
{
}

QColor TimelineDelegate::colorOf(Spent spent)
{
    switch (spent) {
    case Spent::Working:
        return rowcolors::busy;
    case Spent::Waiting:
        return rowcolors::attention;
    case Spent::Idle:
    case Spent::Away:
        break;
    }
    QColor pale = rowcolors::neutral;
    pale.setAlphaF(0.4F);
    return pale;
}

int TimelineDelegate::heightOf(const QModelIndex &index, int /*viewWidth*/,
                               const RowStyle &style) const
{
    const TimelineRow *row = m_model.at(index);
    if (!row)
        return 0;
    switch (row->kind) {
    case TimelineRow::Kind::Day:
        if (row->spells.empty())
            return 2 * kPadding + style.lineHeight();
        return 2 * kPadding + style.lineHeight() + stripHeight(style) +
               style.smallLineHeight() * (row->isFirst ? 2 : 1);
    case TimelineRow::Kind::Turn:
        return 2 * kPadding + style.lineHeight() + int(row->lines.size()) * style.smallLineHeight();
    case TimelineRow::Kind::Idle:
    case TimelineRow::Kind::Look:
        return 2 * (kPadding - 2) + style.smallLineHeight();
    case TimelineRow::Kind::Entry:
        return style.smallLineHeight() * (moreOf(row->entry).isEmpty() ? 1 : 2) +
               (row->isLast ? kPadding : 0);
    case TimelineRow::Kind::Moment:
        break;
    }
    return 2 * kPadding + style.lineHeight();
}

RowDrawing TimelineDelegate::arrange(const QModelIndex &index, int width, int viewWidth,
                                     const RowStyle &style) const
{
    RowDrawing drawing;
    const TimelineRow *row = m_model.at(index);
    if (!row)
        return drawing;
    drawing.height = heightOf(index, viewWidth, style);
    const int right = width - kLeft;
    switch (row->kind) {
    case TimelineRow::Kind::Day:
        arrangeDay(drawing, *row, right, style);
        break;
    case TimelineRow::Kind::Turn:
        arrangeTurn(drawing, *row, right, style);
        break;
    case TimelineRow::Kind::Entry:
        arrangeEntry(drawing, *row, right, style);
        break;
    case TimelineRow::Kind::Idle: {
        RowLine line(drawing, style, textLeft(style), right, kPadding - 2, style.smallLineHeight());
        line.text(texts::idleFor(row->seconds), Look::SmallDim);
        break;
    }
    case TimelineRow::Kind::Look:
        arrangeLook(drawing, right, style);
        break;
    case TimelineRow::Kind::Moment: {
        RowLine line(drawing, style, kLeft, right, kPadding, style.lineHeight());
        if (RowPart *clock =
                line.text(texts::clock(row->entry.time), Look::SmallDim, style.clockWidth()))
            clock->toolTip = texts::fullMoment(row->entry.time);
        RowLine what(drawing, style, dotLeft(style), right, kPadding, style.lineHeight());
        if (RowPart *dot = what.dot(rowcolors::neutral, Symbol::Circle, kDot))
            dot->isGuess = true; // a ring: it is no work
        RowLine text(drawing, style, textLeft(style), right, kPadding, style.lineHeight());
        text.text(texts::activity(row->entry), Look::Dim);
        break;
    }
    }
    return drawing;
}

// The words in the middle of a line over the whole width.
void TimelineDelegate::arrangeLook(RowDrawing &drawing, int right, const RowStyle &style) const
{
    drawing.hasLine = false;
    const QString text = texts::lookedHere();
    const int width = std::min(style.width(text, Look::Small), right - kLeft);
    const int left = kLeft + (right - kLeft - width) / 2;
    const auto addRule = [&drawing](int from, int to) {
        if (to <= from)
            return;
        RowPart rule;
        rule.kind = RowPart::Kind::Rail;
        rule.rect = QRect(from, (drawing.height - kRail) / 2, to - from, kRail);
        drawing.parts.push_back(rule);
    };
    addRule(kLeft, left - RowLine::kGap);
    RowLine line(drawing, style, left, right, kPadding - 2, style.smallLineHeight());
    line.text(text, Look::Small);
    addRule(left + width + RowLine::kGap, right);
}

void TimelineDelegate::arrangeDay(RowDrawing &drawing, const TimelineRow &row, int right,
                                  const RowStyle &style) const
{
    const Time now = currentTime();
    int top = kPadding;
    RowLine head(drawing, style, kLeft, right, top, style.lineHeight());
    const QString day = texts::day(row.day, texts::dayOf(now));
    // The rest of the day is not loaded yet.
    const QString said = row.isPartial ? QString() : texts::turnsOfDay(row.turns, row.waits);
    const int needed = style.width(said, Look::SmallDim);
    if (!said.isEmpty() && head.room() > style.width(day, Look::Strong) + needed + RowLine::kGap)
        head.column(said, Look::SmallDim, needed);
    head.text(day, Look::Strong);
    if (row.spells.empty())
        return;

    std::vector<Spell> spells = row.spells;
    const bool goesOn = !isSet(spells.back().to);
    if (goesOn) {
        const Time dayEnd{
            std::chrono::milliseconds(row.day.addDays(1).startOfDay().toMSecsSinceEpoch())};
        // The clock of the session's computer can be ahead.
        spells.back().to = std::max(spells.back().from, std::min(now, dayEnd));
        drawing.lasts = 30s;
    }
    top += style.lineHeight() + kAroundStrip;
    if (right - kLeft > 2 * (kLeastSpell + kSpellGap))
        addStrip(drawing.parts, spells, kLeft, right, top, style);
    top += stripHeight(style) - kAroundStrip;

    RowLine ends(drawing, style, kLeft, right, top, style.smallLineHeight());
    const Time end = spells.back().to;
    const QString last = goesOn && texts::dayOf(now) == row.day ? tr("now") : texts::clock(end);
    if (RowPart *clock = ends.text(texts::clock(spells.front().from), Look::SmallDim))
        clock->toolTip = texts::fullMoment(spells.front().from);
    ends.column(last, Look::SmallDim, style.width(last, Look::SmallDim));
    if (!row.isFirst)
        return;
    top += style.smallLineHeight();
    RowLine legend(drawing, style, kLeft, right, top, style.smallLineHeight());
    for (const auto &[spent, name] :
         {std::pair(Spent::Working, tr("Working")),
          std::pair(Spent::Waiting, tr("Waiting for you")), std::pair(Spent::Idle, tr("Idle"))}) {
        if (legend.room() < RowLine::kDot + RowLine::kGap + style.width(name, Look::SmallDim))
            break;
        legend.dot(colorOf(spent), Symbol::Square);
        legend.text(name, Look::SmallDim);
        legend.skip(RowLine::kGap);
    }
}

void TimelineDelegate::arrangeTurn(RowDrawing &drawing, const TimelineRow &row, int right,
                                   const RowStyle &style) const
{
    const SessionTurn &turn = row.turn;
    drawing.hasLine = !row.isOpen;
    RowLine line(drawing, style, kLeft, right, kPadding, style.lineHeight());
    if (RowPart *clock = line.text(texts::clock(turn.start), Look::SmallDim, style.clockWidth())) {
        clock->toolTip =
            turn.goesOn()
                ? texts::fullMoment(turn.start)
                : tr("%1, until %2").arg(texts::fullMoment(turn.start), texts::clock(turn.end));
    }

    RowLine mark(drawing, style, dotLeft(style), right, kPadding, style.lineHeight());
    const bool isStuck = turn.last.kind == ActivityKind::Stuck;
    if (turn.goesOn() && turn.spent == Spent::Working) {
        mark.busy(highraven::colorOf(turn.last.state), kDot);
    } else if (RowPart *dot = mark.dot(!turn.goesOn() ? rowcolors::neutral
                                       : isStuck      ? rowcolors::attention
                                                      : highraven::colorOf(turn.last.state),
                                       Symbol::Circle, kDot)) {
        dot->isGuess = turn.goesOn() && turn.last.isInferred;
    }

    if (turn.goesOn())
        drawing.lasts = 10s; // it says for how long
    RowLine what(drawing, style, textLeft(style), right, kPadding, style.lineHeight());
    const QString head = texts::turn(turn, currentTime());
    const QString waited = texts::waited(turn);
    const int needed = style.width(waited, Look::SmallDim);
    if (!waited.isEmpty() &&
        what.room() > style.width(head, Look::Strong) + needed + kArrow + 2 * RowLine::kGap) {
        if (RowPart *text = what.column(waited, Look::SmallDim, needed)) {
            text->toolTip = turn.waits == 1 ? tr("It waited for you once")
                                            : tr("It waited for you %1 times").arg(turn.waits);
        }
    }
    const int arrow = row.canOpen() ? kArrow + RowLine::kGap : 0;
    if (RowPart *text = what.text(head, Look::Strong, std::max(0, what.room() - arrow)))
        text->toolTip = turn.isCut ? tr("The log does not have its beginning") : QString();
    if (turn.goesOn())
        what.text(texts::reason(turn.last), Look::SmallDim, std::max(0, what.room() - arrow));
    if (row.canOpen()) {
        if (RowPart *part = what.shape(RowPart::Kind::Arrow, kArrow, kArrow)) {
            part->share = row.isOpen ? 1 : 0;
            part->toolTip =
                row.isOpen ? tr("Hide the times") : tr("Show each change with its time");
        }
    }

    int top = kPadding + style.lineHeight();
    for (const TimelineLine &one : row.lines) {
        RowLine its(drawing, style, textLeft(style), right, top, style.smallLineHeight());
        addMark(its, one.kind);
        const Look look = one.kind == TimelineLine::Kind::Summary ? Look::Small : Look::SmallDim;
        if (RowPart *text = its.text(one.text, look)) {
            text->toolTip = one.toolTip;
            text->link = one.link;
        }
        top += style.smallLineHeight();
    }
}

void TimelineDelegate::arrangeEntry(RowDrawing &drawing, const TimelineRow &row, int right,
                                    const RowStyle &style) const
{
    const Activity &entry = row.entry;
    const bool isState = entry.kind == ActivityKind::State;
    drawing.hasLine = row.isLast;
    const int height = style.smallLineHeight();
    RowLine line(drawing, style, textLeft(style), right, 0, height);
    if (RowPart *clock = line.text(texts::clock(entry.time), Look::SmallDim, style.clockWidth()))
        clock->toolTip = texts::fullMoment(entry.time);

    // The line goes from the first dot of the turn to the last.
    const int mark = textLeft(style) + style.clockWidth() + kAroundDot;
    const int small = RowLine::kDot;
    if (mark + small < right) {
        const int from = row.isFirst ? height / 2 : 0;
        const int to = row.isLast ? height / 2 : drawing.height;
        if (to > from) {
            RowPart rail;
            rail.kind = RowPart::Kind::Rail;
            rail.rect = QRect(mark + (small - kRail) / 2, from, kRail, to - from);
            drawing.parts.push_back(rail);
        }
        RowPart dot;
        dot.kind = RowPart::Kind::Dot;
        dot.rect = QRect(mark, (height - small) / 2, small, small);
        dot.color = ActivityDelegate::markOf(entry);
        // Only an outline for a guess, and for what changed nothing, such as a summary.
        dot.isGuess = entry.isInferred || !(isState || entry.kind == ActivityKind::Stuck);
        drawing.parts.push_back(dot);
    }

    const int inner = mark + small + kAroundDot;
    RowLine what(drawing, style, inner, right, 0, height);
    const QString head = isState ? texts::state(entry) : texts::activity(entry);
    if (row.seconds >= 0) {
        const QString lasted = texts::silence(row.seconds);
        // What happened comes first when there is no room for both.
        const int needed = style.width(lasted, Look::SmallDim);
        if (what.room() > style.width(head, Look::Small) + needed + RowLine::kGap)
            what.column(lasted, Look::SmallDim, needed);
    }
    if (RowPart *text = what.text(head, isState ? Look::Small : Look::SmallDim)) {
        text->toolTip = isState ? texts::activity(entry) : head;
        if (entry.kind == ActivityKind::Pull)
            text->link = QUrl(entry.pull);
    }
    if (isState)
        what.text(texts::reason(entry), Look::SmallDim);
    if (const QString longText = moreOf(entry); !longText.isEmpty()) {
        RowLine last(drawing, style, inner, right, height, height);
        if (RowPart *text = last.text(longText.simplified(), Look::SmallDim))
            text->toolTip = longText;
    }
}

} // namespace highraven
