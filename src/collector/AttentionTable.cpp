#include "collector/AttentionTable.h"

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

template <typename Row>
const Row *find(const QList<Row> &rows, const QString &id)
{
    const auto row =
        std::ranges::find_if(rows, [&id](const Row &one) { return one.choice.id == id; });
    return row == rows.end() ? nullptr : &*row;
}

template <typename Row>
QList<AttentionChoice> choicesOf(const QList<Row> &rows)
{
    QList<AttentionChoice> choices;
    for (const Row &row : rows)
        choices.append(row.choice);
    return choices;
}

} // namespace

AttentionLevel::Notify AttentionLevel::notifyOf(QStringView kind) const
{
    struct Group {
        QLatin1StringView kind;
        Notify AttentionLevel::*notify;
    };
    static constexpr Group kGroups[] = {
        {"needs_input"_L1, &AttentionLevel::questions},
        {"may_need_input"_L1, &AttentionLevel::questions},
        {"error"_L1, &AttentionLevel::errors},
        {"stuck"_L1, &AttentionLevel::stuck},
        {"pr_blocked"_L1, &AttentionLevel::trouble},
        {"ci_failed"_L1, &AttentionLevel::trouble},
        {"not_landed"_L1, &AttentionLevel::trouble},
        {"ready_to_merge"_L1, &AttentionLevel::goodNews},
        {"pr_merged"_L1, &AttentionLevel::goodNews},
        {"all_merged"_L1, &AttentionLevel::goodNews},
        {"tag_passed"_L1, &AttentionLevel::goodNews},
        {"pushed"_L1, &AttentionLevel::goodNews},
        {"turn_finished"_L1, &AttentionLevel::finished},
    };
    const auto group =
        std::ranges::find_if(kGroups, [kind](const Group &one) { return kind == one.kind; });
    return group == std::end(kGroups) ? Notify::AsSet : this->*(group->notify);
}

AttentionTable AttentionTable::builtIn()
{
    using enum AttentionLevel::Notify;
    using Counts = AttentionLevel::Counts;
    using Open = AttentionLevel::Open;
    using Ends = AttentionLevel::Ends;
    AttentionTable table;
    table.levels = {
        {.choice = {.id = u"priority"_s,
                    .name = u"Priority"_s,
                    .about = u"Always notifies, until it has told you that the turn finished."_s,
                    .icon = u"lucide:bell-ring"_s},
         .questions = Always,
         .errors = Always,
         .stuck = Always,
         .finished = Always,
         .ends = Ends::Finished},
        {.choice = {.id = u"normal"_s,
                    .name = u"Normal"_s,
                    .about = u"Notifies and counts as your settings say."_s,
                    .icon = u"lucide:bell"_s,
                    .isDefault = true}},
        // Good news comes through, as it may be what the session waits for.
        {.choice = {.id = u"on_hold"_s,
                    .name = u"On Hold"_s,
                    .about = u"Only new questions, errors and good news, until your next prompt."_s,
                    .icon = u"lucide:circle-pause"_s},
         .stuck = Silent,
         .trouble = Silent,
         .finished = Silent,
         .counts = Counts::New,
         .open = Open::SetAside,
         .isKept = true,
         .isHeld = true,
         .ends = Ends::Prompt},
        {.choice = {.id = u"muted"_s,
                    .name = u"Muted"_s,
                    .about = u"Notifies nothing and never counts, until your next prompt."_s,
                    .icon = u"lucide:bell-off"_s},
         .questions = Silent,
         .errors = Silent,
         .stuck = Silent,
         .trouble = Silent,
         .goodNews = Silent,
         .finished = Silent,
         .counts = Counts::None,
         .open = Open::LeftOut,
         .isDimmed = true,
         .isKept = true,
         .isHeld = true,
         .hidesNews = true,
         .ends = Ends::Prompt},
    };
    table.switches = {
        {.choice = {.id = u"ongoing"_s,
                    .name = u"Ongoing"_s,
                    .about = u"Stays on the board, as its work has no end."_s,
                    .icon = u"lucide:infinity"_s},
         .isKept = true},
        {.choice = {.id = u"favorite"_s,
                    .name = u"Favorite"_s,
                    .about = u"Stays on the board. A filter can show only your favorites."_s,
                    .icon = u"lucide:star"_s},
         .isKept = true},
    };
    return table;
}

const AttentionLevel &AttentionTable::defaultLevel() const
{
    const auto level = std::ranges::find_if(
        levels, [](const AttentionLevel &one) { return one.choice.isDefault; });
    Q_ASSERT(level != levels.end());
    return *level;
}

const AttentionLevel *AttentionTable::level(const QString &id) const
{
    return find(levels, id);
}

const AttentionSwitch *AttentionTable::switchOf(const QString &id) const
{
    return find(switches, id);
}

AttentionChoices AttentionTable::choices() const
{
    return {.levels = choicesOf(levels), .switches = choicesOf(switches)};
}

} // namespace highraven
