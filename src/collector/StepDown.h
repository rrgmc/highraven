#pragma once

#include "collector/Access.h"
#include "collector/CollectorConfig.h"
#include "paired/Successors.h"
#include "platform/core/AppPaths.h"
#include "protocol/Machine.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>

#include <chrono>
#include <functional>
#include <optional>

namespace highraven
{

class Machines;

// A primary that steps down for one of its secondaries (docs/protocol.md, "Stepping down"): the
// secondary asks with POST /machines/this/primary, while it is still to be made the primary, or
// once it was made one while this one was away. This collector's owner answers with
// PUT /machines/{id}/primary. With the yes it writes `replaced_by` in its config.json, with the
// role that its owner chose, and from then on its machines are told that it has moved.
//
// What is asked is kept in memory alone: the secondary asks again and again, every few seconds
// while it waits, and once a minute when it was made the primary meanwhile.
class StepDown : public QObject
{
    Q_OBJECT

public:
    using Clock = std::function<Time()>;
    struct Timing {
        // How long a question stays without being asked again: its secondary has stopped waiting.
        // One that it took this one's place stays until the collector stops.
        std::chrono::milliseconds askLasts = std::chrono::seconds(30);
    };

    // What becomes of this collector after the yes.
    enum class Then { Secondary, Off };

    // What POST /machines/this/primary answers.
    struct State {
        enum class Kind { Asked, Refused, SteppedDown };
        Kind kind = Kind::Asked;
        std::optional<Successor> primary; // of SteppedDown: the one in this one's place
        // Of SteppedDown: the revision of the last list of machines, which the new primary fetches
        // with GET /successors/machines before it becomes the primary.
        qint64 revision = 0;

        QJsonObject toJson() const;
    };

    // `running` is what the collector started with: a `replaced_by` there means that it has
    // stepped down already. `machines` must outlive this.
    StepDown(const AppPaths &paths, Machines &machines, const CollectorConfig &running, Clock clock,
             Timing timing = {}, QObject *parent = nullptr);

    // The secondary of `machine` asks, with `since` once it took this one's place. Throws a
    // RequestError when its collector has not named itself.
    State ask(qint64 machine, std::optional<Time> since);
    // The owner's answer to the question of `machine`. Throws a RequestError for a machine that
    // does not ask, a no to one that took this one's place already, a secondary of a collector
    // with no computer of its own, and one that cannot be written, and then nothing has changed.
    void answer(qint64 machine, bool allow, Then then);

    bool isSteppedDown() const { return m_replacedBy.has_value(); }
    const std::optional<CollectorConfig::Replacement> &replacedBy() const { return m_replacedBy; }
    // The one that this collector's settings wait for: the one that it stepped down for, or one
    // that says it took this one's place. Nothing while its settings can be changed.
    std::optional<Successor> takesItsPlace() const;
    // A token of a machine that is told that this collector has moved: not a secondary's, and of
    // a machine that was paired before it stepped down.
    bool hasMovedFor(const Access &access) const;
    // The answer to such a token, and the event that ends its streams.
    QJsonObject movedTo() const;

    // Notes the question in the list of machines, as `step_down`.
    void mark(QList<Machine> &machines);
    // For the collector's status: the questions, and once it stepped down, for whom and what it
    // became. Empty when there is nothing to say.
    QJsonObject status();

signals:
    // A question that was not there before, or one that went.
    void questionsChanged();
    // The yes: every stream of a machine ends with `moved`, and the new primary fetches the last
    // list of machines.
    void steppedDown();

private:
    struct Question {
        qint64 machine = 0;
        Successor collector;
        std::optional<Time> since; // it took this one's place then
        Time heard = kNoTime;      // it asked last
        bool isRefused = false;    // and is told so once
    };

    // Forgets the questions that are not asked any more.
    void prune();
    // Of those that took this one's place, the first by the rule: the earlier `since`, and for the
    // same `since` the smaller fingerprint (docs/protocol.md, "Two secondaries that both became the
    // primary").
    const Question *firstClaim() const;
    State steppedDownState() const;

    const AppPaths m_paths;
    Machines &m_machines;
    const Clock m_clock;
    const Timing m_timing;
    QHash<qint64, Question> m_questions; // by machine
    std::optional<CollectorConfig::Replacement> m_replacedBy;
    Then m_then = Then::Off;
};

} // namespace highraven
