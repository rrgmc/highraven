#include "ui/data/SessionTurns.h"

#include <algorithm>
#include <utility>

namespace highraven
{

namespace
{

bool changesState(ActivityKind kind)
{
    return kind == ActivityKind::State || kind == ActivityKind::Start || kind == ActivityKind::End;
}

// The turn goes on, or waits for me.
bool isInTurn(SessionState state)
{
    switch (state) {
    case SessionState::Working:
    case SessionState::Background:
    case SessionState::NeedsInput:
    case SessionState::Error:
        return true;
    case SessionState::Finished:
    case SessionState::Idle:
    case SessionState::Ended:
    case SessionState::Unknown:
        break;
    }
    return false;
}

// As the collector counts it (docs/collector.md, "Working time").
Spent spentAfter(const Activity &entry)
{
    if (entry.kind == ActivityKind::Stuck)
        return Spent::Idle;
    if (entry.kind == ActivityKind::End)
        return Spent::Away;
    switch (entry.state) {
    case SessionState::Working:
        return Spent::Working;
    case SessionState::Background:
        return entry.subagents > 0 || entry.background ? Spent::Working : Spent::Idle;
    case SessionState::NeedsInput:
    case SessionState::Error:
        return Spent::Waiting;
    case SessionState::Ended:
        return Spent::Away;
    case SessionState::Finished:
    case SessionState::Idle:
    case SessionState::Unknown:
        break;
    }
    return Spent::Idle;
}

class Reader
{
public:
    void read(const Activity &entry)
    {
        if (changesState(entry.kind) || (entry.kind == ActivityKind::Stuck && m_isOpen))
            change(entry);
        // What is told after the end of a turn is of that turn too.
        m_read.turnOf.push_back(int(m_read.turns.size()) - 1);
    }

    SessionTurns take() &&
    {
        std::ranges::reverse(m_read.turnOf);
        return std::move(m_read);
    }

private:
    void change(const Activity &entry)
    {
        const Spent spent = spentAfter(entry);
        const bool goesOn = entry.kind != ActivityKind::End && isInTurn(entry.state);
        const bool isNew = goesOn && (!m_isOpen || entry.isMyPrompt);
        if (isNew)
            m_read.turns.push_back({entry.time, 0});
        m_isOpen = goesOn;
        if (goesOn && spent == Spent::Waiting && (isNew || m_spent != Spent::Waiting))
            ++m_read.turns.back().waits;
        m_spent = spent;
        spend(entry.time, spent);
    }

    void spend(Time time, Spent spent)
    {
        std::vector<Spell> &spells = m_read.spells;
        if (!spells.empty()) {
            if (spells.back().spent == spent)
                return;
            spells.back().to = time;
        }
        spells.push_back({time, kNoTime, spent});
    }

    SessionTurns m_read;
    bool m_isOpen = false; // the last turn goes on
    Spent m_spent = Spent::Idle;
};

} // namespace

SessionTurns turnsOf(const QList<Activity> &entries)
{
    Reader reader;
    for (auto entry = entries.crbegin(); entry != entries.crend(); ++entry)
        reader.read(*entry);
    return std::move(reader).take();
}

std::vector<Spell> spellsBetween(const std::vector<Spell> &spells, Time from, Time to)
{
    const auto isRest = [](const Spell &spell) {
        return spell.spent == Spent::Idle || spell.spent == Spent::Away;
    };
    std::vector<Spell> inside;
    for (Spell spell : spells) {
        if (spell.from >= to)
            break;
        if (isSet(spell.to) && spell.to <= from)
            continue;
        spell.from = std::max(spell.from, from);
        if (isSet(spell.to))
            spell.to = std::min(spell.to, to);
        if (inside.empty() && isRest(spell))
            continue;
        inside.push_back(spell);
    }
    while (!inside.empty() && isRest(inside.back()))
        inside.pop_back();
    return inside;
}

} // namespace highraven
