#include "ui/data/SessionTurns.h"

#include <algorithm>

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
        if (changesState(entry.kind) || (entry.kind == ActivityKind::Stuck && isOpen()))
            change(entry);
        else if (SessionTurn *turn = lastTurn())
            turn->entries.push_back(entry); // also what is told after its end
        else
            m_read.items.push_back({{}, entry});
    }

    SessionTurns take() && { return std::move(m_read); }

private:
    SessionTurn *lastTurn() { return m_turn < 0 ? nullptr : &*m_read.items[size_t(m_turn)].turn; }
    bool isOpen() { return lastTurn() && lastTurn()->goesOn(); }

    void change(const Activity &entry)
    {
        const bool isFirst = m_read.spells.empty();
        const Spent spent = spentAfter(entry);
        if (!isFirst && isOpen())
            count(*lastTurn(), entry.time);
        spend(entry.time, spent);

        const bool goesOn = entry.kind != ActivityKind::End && isInTurn(entry.state);
        if (isOpen() && (!goesOn || entry.isMyPrompt))
            lastTurn()->end = entry.time;
        if (goesOn && !isOpen()) {
            SessionTurn turn;
            turn.start = entry.time;
            turn.isCut = isFirst && entry.from && isInTurn(*entry.from) && !entry.isMyPrompt;
            m_turn = qsizetype(m_read.items.size());
            m_read.items.push_back({turn, {}});
        }
        if (isOpen()) {
            SessionTurn &turn = *lastTurn();
            if (spent == Spent::Waiting && (turn.entries.empty() || turn.spent != Spent::Waiting))
                ++turn.waits;
            turn.last = entry;
            turn.since = entry.time;
            turn.spent = spent;
            turn.entries.push_back(entry);
        }
        if (entry.kind == ActivityKind::Start || entry.kind == ActivityKind::End)
            m_read.items.push_back({{}, entry});
    }

    static void count(SessionTurn &turn, Time until)
    {
        const qint64 seconds =
            std::chrono::duration_cast<std::chrono::seconds>(until - turn.since).count();
        if (turn.spent == Spent::Working)
            turn.workedSeconds += seconds;
        else if (turn.spent == Spent::Waiting)
            turn.waitedSeconds += seconds;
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
    qsizetype m_turn = -1; // the last one's place
};

} // namespace

bool SessionTurn::goesOn() const
{
    return !isSet(end);
}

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
