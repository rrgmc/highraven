#pragma once

#include "protocol/Activity.h"

#include <chrono>
#include <vector>

namespace highraven
{

// How a session spends its time, as its timeline shows it.
enum class Spent {
    Working,
    Waiting, // for me: a question, an approval or an error
    Idle,    // also possibly stuck, and while only CI runs
    Away     // it was not open
};

// A stretch of time that was spent in one way.
struct Spell {
    Time from{};
    Time to{}; // not set while it goes on
    Spent spent = Spent::Idle;

    bool operator==(const Spell &) const = default;
};

// The timeline of a session, read as turns: what it did for one prompt, from there until it rests,
// or until my next prompt.
struct SessionTurns {
    struct Turn {
        Time start{};
        int waits = 0; // how often it waited for me

        bool operator==(const Turn &) const = default;
    };
    std::vector<Turn> turns;   // oldest first
    std::vector<int> turnOf;   // of each entry, newest first as they came; -1 before any turn
    std::vector<Spell> spells; // oldest first, one after the other
};

// Of these entries of one session, newest first, as the collector gives them.
SessionTurns turnsOf(const QList<Activity> &entries);

// From the first to the last work or wait in [from, to), cut to it.
std::vector<Spell> spellsBetween(const std::vector<Spell> &spells, Time from, Time to);

} // namespace highraven
