#pragma once

#include "protocol/Activity.h"

#include <chrono>
#include <optional>
#include <utility>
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

// What a session did for one prompt: from there until it rests, or until my next prompt.
struct SessionTurn {
    Time start{};
    Time end{}; // not set while it goes on
    // As of its last change: "working" or "needs input" while it goes on, and after it what it
    // ended with.
    Activity last;
    // While it goes on: since when it is so, and how it spends that time, which is not counted yet.
    Time since{};
    Spent spent = Spent::Working;
    qint64 workedSeconds = 0;
    qint64 waitedSeconds = 0;
    int waits = 0;
    bool isCut = false; // it began before the first entry, so that its times say too little
    std::vector<Activity> entries; // oldest first, without the one that ended it

    bool goesOn() const;
    bool operator==(const SessionTurn &) const = default;
};

// The timeline of a session, read as turns.
struct SessionTurns {
    // A turn, or something outside of any: a start, an end.
    struct Item {
        std::optional<SessionTurn> turn;
        Activity moment;

        Time time() const { return turn ? turn->start : moment.time; }
    };
    std::vector<Item> items;   // oldest first
    std::vector<Spell> spells; // oldest first, one after the other
};

// Of these entries of one session, newest first, as the collector gives them.
SessionTurns turnsOf(const QList<Activity> &entries);

// From the first to the last work or wait in [from, to), cut to it.
std::vector<Spell> spellsBetween(const std::vector<Spell> &spells, Time from, Time to);

} // namespace highraven
