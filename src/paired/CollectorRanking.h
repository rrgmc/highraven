#pragma once

#include "platform/core/Pace.h"
#include "platform/core/SteadyClock.h"
#include "secure/Fingerprint.h"

#include <QList>

#include <chrono>
#include <optional>

namespace highraven
{

// Which of the paired collectors to follow (docs/design.md, "The main collector"): the first one of
// the list, which is the main one, whether it answers or not. Another one only when the user has
// said so, as the main one's stand-in. Then back to the main one once that has answered steadily
// for a minute, so that one that comes and goes does not take the board and the notifications with
// it.
//
// Pure logic, with no clock of its own: every call says what time it is.
class CollectorRanking
{
public:
    using Clock = SteadyClock;
    using Time = Clock::time_point;

    static constexpr auto kSteady = std::chrono::minutes(1);
    // How long the first choice waits for a better one that has not said anything yet. Without it
    // the fastest would win.
    static constexpr auto kFirstWait = std::chrono::seconds(3);
    // How long the main one is silent before another one is offered: a collector that only starts
    // again is back by then.
    static inline const auto kOfferAfter = paced(std::chrono::seconds(10));

    // The collectors, the main one first. What is known of those that stay is kept. The order is
    // the user's word, so a new one counts at once, without the steady minute.
    void setOrder(const QList<Fingerprint> &order, Time now);
    void noteAnswer(const Fingerprint &id, Time now);
    void noteSilence(const Fingerprint &id, Time now);
    // Nobody has looked for a while, or will: which of them answer is unknown again. The order, the
    // user's words and the one that is followed stay.
    void forgetAnswers(Time now);

    // The one that the user wants while the main one is away, or none.
    void setStandIn(const std::optional<Fingerprint> &id, Time now);
    const std::optional<Fingerprint> &standIn() const { return m_standIn; }
    // The main one is back, and has answered for a minute since the user's word as well: another
    // program can be sooner to see that it is away.
    bool isStandInOver(Time now) const;
    // The one to ask the user about: the main one is away, what is followed does not answer, and
    // this one does.
    std::optional<Fingerprint> offered(Time now) const;

    // By hand: stays with it, also while it does not answer.
    void choose(const Fingerprint &id);
    void chooseAutomatically(Time now);
    bool isAutomatic() const { return !m_chosen; }

    // The one to follow. When neither the main one nor its stand-in answers, the one that was
    // followed last, or else the main one, so that there is one to speak of. Null only without any.
    Fingerprint current(Time now);
    // Whether the one that current() gives answers.
    bool isAnswering(const Fingerprint &id) const;
    // Whether it has been silent for kOfferAfter, as the main one must be before another one is
    // offered (docs/design.md, "The main collector").
    bool isSilent(const Fingerprint &id, Time now) const;
    // When current() or offered() can change by itself, without a note in between.
    std::optional<Time> nextLook(Time now) const;

private:
    enum class State { Unknown, Answering, Silent };
    struct Entry {
        Fingerprint id;
        State state = State::Unknown;
        Time since{}; // of the state
    };

    // The main one, and its stand-in.
    QList<Entry> candidates() const;
    Entry *find(const Fingerprint &id);
    const Entry *find(const Fingerprint &id) const;

    QList<Entry> m_entries;
    std::optional<Fingerprint> m_standIn;
    Time m_standInSince{};
    std::optional<Fingerprint> m_chosen;
    Fingerprint m_current;
    bool m_pickNow = true; // the best that answers, steady or not
    Time m_pickSince{};
};

} // namespace highraven
