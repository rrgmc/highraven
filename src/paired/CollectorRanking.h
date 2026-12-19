#pragma once

#include "secure/Fingerprint.h"

#include <QList>

#include <chrono>
#include <optional>

namespace highraven
{

// Which of the paired collectors to follow (docs/design.md, "Finding and preferring"): the highest
// one that answers. When it stops answering, the next one at once; and back to a better one only
// after that has answered steadily for a minute, so that one that comes and goes does not take the
// board and the notifications with it.
//
// Pure logic, with no clock of its own: every call says what time it is.
class CollectorRanking
{
public:
    using Clock = std::chrono::steady_clock;
    using Time = Clock::time_point;

    static constexpr auto kSteady = std::chrono::minutes(1);
    // How long the first choice waits for a better one that has not said anything yet. Without it
    // the fastest would win.
    static constexpr auto kFirstWait = std::chrono::seconds(3);

    // The collectors, the preferred one first. What is known of those that stay is kept. The order
    // is the user's word, so a new one counts at once, without the steady minute.
    void setOrder(const QList<Fingerprint> &order, Time now);
    void noteAnswer(const Fingerprint &id, Time now);
    void noteSilence(const Fingerprint &id, Time now);

    // By hand: stays with it, also while it does not answer.
    void choose(const Fingerprint &id);
    void chooseAutomatically(Time now);
    bool isAutomatic() const { return !m_chosen; }

    // The one to follow. While none answers, the one that was followed last, or else the preferred
    // one, so that there is one to speak of. Null only without any, or while the first choice
    // waits.
    Fingerprint current(Time now);
    // Whether the one that current() gives answers.
    bool isAnswering(const Fingerprint &id) const;
    // When current() can change by itself, without a note in between.
    std::optional<Time> nextLook() const;

private:
    enum class State { Unknown, Answering, Silent };
    struct Entry {
        Fingerprint id;
        State state = State::Unknown;
        Time since{}; // of the state
    };

    Entry *find(const Fingerprint &id);
    const Entry *find(const Fingerprint &id) const;

    QList<Entry> m_entries;
    std::optional<Fingerprint> m_chosen;
    Fingerprint m_current;
    bool m_pickNow = true; // the best that answers, steady or not
    Time m_pickSince{};
};

} // namespace highraven
