#include "collector/StateRules.h"
#include "protocol/Rules.h"

#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

using State = SessionState;
using Next = std::optional<SessionState>;

Q_DECLARE_METATYPE(Event)
Q_DECLARE_METATYPE(Situation)
Q_DECLARE_METATYPE(Next)

namespace
{

Event an(EventType type, const QString &subagent = {})
{
    Event event;
    event.type = type;
    event.subagentId = subagent;
    return event;
}

Event asking(EventType type, const QString &message, const QString &subagent = {})
{
    Event event = an(type, subagent);
    event.needs = Needs{u"question"_s, message, {}, subagent};
    return event;
}

// A turn's end with a question that can wait.
Event askingMeanwhile()
{
    Event event = asking(EventType::TurnEnd, u"Which one?"_s);
    event.needs->canWait = true;
    return event;
}

Event planned()
{
    Event event = an(EventType::InputRequired);
    event.needs = Needs{QString::fromLatin1(kReasonPlan), {}, u"ExitPlanMode"_s, {}};
    return event;
}

// One that says what it is for.
Event approving(const QString &subagent = {})
{
    Event event = an(EventType::InputRequired, subagent);
    event.needs = Needs{QString::fromLatin1(kReasonApproval), u"Run make?"_s, u"Bash"_s, subagent};
    return event;
}

Event startedBy(const QString &source)
{
    Event event = an(EventType::SessionStart);
    event.source = source;
    return event;
}

Event endedWith(const QString &stopReason)
{
    Event event = an(EventType::TurnEnd);
    event.stopReason = stopReason;
    return event;
}

Situation in(State state, int subagents = 0, bool waitsOnCi = false)
{
    return {state, std::nullopt, false, subagents, waitsOnCi};
}

Situation asked(const QString &subagent = {})
{
    return {State::NeedsInput, Needs{u"question"_s, u"Which one?"_s, {}, subagent}, true, 0, false};
}

// The same question, while something goes on.
Situation askedMeanwhile(int subagents = 0, bool waitsOnCi = false)
{
    Situation situation = asked();
    situation.state = State::Background;
    situation.needs->canWait = true;
    situation.subagents = subagents;
    situation.waitsOnCi = waitsOnCi;
    return situation;
}

Situation askedToApprove(const QString &subagent = {})
{
    return {State::NeedsInput, approving(subagent).needs, true, 0, false};
}

// Waits only because it was silent for too long.
Situation guessed(State from, const QString &subagent = {})
{
    return {State::NeedsInput, Needs{u"approval"_s, {}, u"run"_s, subagent}, false, 0, false, from};
}

} // namespace

// Every rule of docs/protocol.md, "States", one row each.
class StateRulesTest : public QObject
{
    Q_OBJECT

private slots:
    void leadsTo_data();
    void leadsTo();
    void followsTheWaitOnCi();
    void followsOtherWork();
    void followsTheOfferToArchive();
    void readsRules();
    void refusesOddRules();
    void looksOftenEnough();
};

void StateRulesTest::leadsTo_data()
{
    using enum EventType;
    QTest::addColumn<Event>("event");
    QTest::addColumn<Situation>("before");
    QTest::addColumn<Next>("expected");
    const auto row = [](const char *name, const Event &event, const Situation &before,
                        Next expected) { QTest::newRow(name) << event << before << expected; };
    const Next nothing;

    row("a session opens", startedBy(u"startup"_s), {}, State::Idle);
    row("it opens again", startedBy(u"resume"_s), in(State::Ended), State::Idle);
    row("compaction says nothing", startedBy(u"compact"_s), in(State::Working), nothing);
    row("a turn starts", an(TurnStart), in(State::Idle), State::Working);
    row("a turn starts after an error", an(TurnStart), in(State::Error), State::Working);
    row("a tool ends", an(ToolEnd), in(State::NeedsInput), State::Working);
    row("a tool starts", an(ToolStart), in(State::NeedsInput), State::Working);
    row("a subagent's tool starts", an(ToolStart, u"a1"_s), in(State::Finished, 1),
        State::Background);
    row("the context is compacted", an(ContextCompact), in(State::Working), nothing);

    row("a permission is needed", asking(InputRequired, {}), in(State::Working), State::NeedsInput);
    row("a question is asked", asking(InputRequired, u"Which?"_s), in(State::Working),
        State::NeedsInput);
    row("a plain notice after a question", asking(InputRequired, {}), asked(), nothing);
    row("a plan is to be approved", planned(), in(State::Working), State::NeedsInput);
    row("a plain notice after a plan", asking(InputRequired, {}), asked(), nothing);
    row("an approval beside a question", approving(), asked(), nothing);
    row("an approval beside a question that can wait", approving(u"a1"_s), askedMeanwhile(1),
        State::NeedsInput);
    row("a plain notice after an approval", asking(InputRequired, {}), askedToApprove(), nothing);
    row("another approval after an approval", approving(), askedToApprove(), State::NeedsInput);
    row("a question after an approval", asking(InputRequired, u"Which?"_s), askedToApprove(),
        State::NeedsInput);
    row("another subagent works during an approval", an(ToolEnd, u"a2"_s), askedToApprove(u"a1"_s),
        nothing);
    row("the approved tool ends", an(ToolEnd, u"a1"_s), askedToApprove(u"a1"_s), State::Working);
    row("another question after a question", asking(InputRequired, u"Then?"_s), asked(),
        State::NeedsInput);
    row("a turn ends with a question", asking(TurnEnd, {}), in(State::Working, 1, true),
        State::NeedsInput);
    row("a question that can wait, with nothing left", askingMeanwhile(), in(State::Working),
        State::NeedsInput);
    row("one with a subagent", askingMeanwhile(), in(State::Working, 1), State::Background);
    row("one with ci", askingMeanwhile(), in(State::Working, 0, true), State::Background);
    row("a reminder leaves it open", an(TurnIdle), askedMeanwhile(1), nothing);
    row("a subagent's tool leaves it open", an(ToolEnd, u"a1"_s), askedMeanwhile(1), nothing);
    row("one of two subagents ends before it", an(SubagentEnd, u"a1"_s), askedMeanwhile(1),
        nothing);
    row("the last one ends, and it is due", an(SubagentEnd, u"a1"_s), askedMeanwhile(),
        State::NeedsInput);
    row("the last one ends before ci", an(SubagentEnd, u"a1"_s), askedMeanwhile(0, true), nothing);
    row("a subagent needs an approval meanwhile", asking(InputRequired, {}, u"a1"_s),
        askedMeanwhile(1), State::NeedsInput);
    row("the session goes on without the answer", an(TurnStart), askedMeanwhile(1), State::Working);
    row("a reminder leaves a question open", an(TurnIdle), asked(), nothing);
    row("my answer", an(TurnStart), asked(), State::Working);

    row("a turn ends", an(TurnEnd), in(State::Working), State::Finished);
    row("a turn ends with subagents", an(TurnEnd), in(State::Working, 1), State::Background);
    row("a turn ends with a wait on ci", an(TurnEnd), in(State::Working, 0, true),
        State::Background);
    row("a turn is canceled", endedWith(u"cancelled"_s), in(State::Working), State::Finished);
    row("a turn ends in an error", endedWith(u"error"_s), in(State::Working, 1), State::Error);
    row("a turn fails", an(TurnError), in(State::Working), State::Error);
    row("idle after a lost end", an(TurnIdle), in(State::Working), State::Finished);
    row("a reminder after a failed turn", an(TurnIdle), in(State::Error), nothing);
    row("idle with subagents", an(TurnIdle), in(State::Finished, 2), State::Background);

    row("a subagent starts in a turn", an(SubagentStart, u"a1"_s), in(State::Working, 1), nothing);
    row("a subagent starts after it", an(SubagentStart, u"a1"_s), in(State::Finished, 1),
        State::Background);
    row("the last subagent ends", an(SubagentEnd, u"a1"_s), in(State::Background), State::Finished);
    row("one of two subagents ends", an(SubagentEnd, u"a1"_s), in(State::Background, 1), nothing);
    row("the last one ends, ci goes on", an(SubagentEnd, u"a1"_s), in(State::Background, 0, true),
        nothing);
    row("a subagent ends in a turn", an(SubagentEnd, u"a1"_s), in(State::Working), nothing);
    row("a subagent's tool after the turn", an(ToolEnd, u"a1"_s), in(State::Finished, 1),
        State::Background);
    row("a subagent's tool in the background", an(ToolEnd, u"a1"_s), in(State::Background, 1),
        State::Background);
    row("a subagent's tool in the turn", an(ToolEnd, u"a1"_s), in(State::Working, 1),
        State::Working);
    row("a subagent's tool after a permission", an(ToolEnd, u"a1"_s), in(State::NeedsInput, 1),
        State::Working);
    row("a subagent's tool leaves my question", an(ToolEnd, u"a1"_s), asked(), nothing);
    row("a subagent's tool after its own question", an(ToolEnd, u"a1"_s), asked(u"a1"_s),
        State::Working);
    row("another subagent's tool", an(ToolEnd, u"a2"_s), asked(u"a1"_s), nothing);
    row("a subagent's tool after an error", an(ToolEnd, u"a1"_s), in(State::Error, 1), nothing);
    row("a subagent's tool after the end", an(ToolEnd, u"a1"_s), in(State::Ended), nothing);

    row("it goes on after a guess", an(ToolStart), guessed(State::Working), State::Working);
    row("compaction after a guess", an(ContextCompact), guessed(State::Working), State::Working);
    row("a subagent of it starts", an(SubagentStart, u"a1"_s), guessed(State::Working),
        State::Working);
    row("another one's tool leaves a guess", an(ToolEnd, u"a1"_s), guessed(State::Working),
        nothing);
    row("my agent's tool leaves a subagent's", an(ToolEnd), guessed(State::Working, u"a1"_s),
        nothing);
    row("the silent subagent goes on", an(ToolEnd, u"a1"_s), guessed(State::Working, u"a1"_s),
        State::Working);
    row("it goes on in the background", an(ToolEnd, u"a1"_s), guessed(State::Background, u"a1"_s),
        State::Background);
    row("the silent subagent ends", an(SubagentEnd, u"a1"_s), guessed(State::Background, u"a1"_s),
        State::Finished);
    row("it ends in the turn", an(SubagentEnd, u"a1"_s), guessed(State::Working, u"a1"_s),
        State::Working);
    row("the turn ends all the same", an(TurnEnd), guessed(State::Working, u"a1"_s),
        State::Finished);
    row("my prompt ends a subagent's guess", an(TurnStart), guessed(State::Background, u"a1"_s),
        State::Working);
    row("it is asked for after a guess", asking(InputRequired, {}), guessed(State::Working),
        State::NeedsInput);

    row("the session closes", an(SessionEnd), in(State::Working, 2), State::Ended);
    row("a summary", an(Summary), in(State::Ended), nothing);
    row("a link", an(PullRequestLink), in(State::Finished), nothing);
}

void StateRulesTest::leadsTo()
{
    QFETCH(const Event, event);
    QFETCH(const Situation, before);
    QFETCH(const Next, expected);
    const Next got = stateAfter(event, before);
    QCOMPARE(got ? toText(*got) : u"nothing"_s, expected ? toText(*expected) : u"nothing"_s);
}

void StateRulesTest::followsTheWaitOnCi()
{
    const QString wait = u"https://github.com/example/shop/pull/4"_s;
    Event end = an(EventType::TurnEnd);
    end.waitPr = wait;
    QCOMPARE(ciWaitAfter(end, {}), wait);
    QCOMPARE(ciWaitAfter(an(EventType::TurnEnd), wait), QString()); // it armed none
    QCOMPARE(ciWaitAfter(an(EventType::TurnStart), wait), QString());
    QCOMPARE(ciWaitAfter(an(EventType::TurnError), wait), QString());
    QCOMPARE(ciWaitAfter(an(EventType::SessionEnd), wait), QString());
    QCOMPARE(ciWaitAfter(an(EventType::TurnIdle), wait), wait);
    QCOMPARE(ciWaitAfter(an(EventType::ToolEnd, u"a1"_s), wait), wait);
    end.needs = Needs{u"question"_s, u"Which one?"_s, {}, {}};
    QCOMPARE(ciWaitAfter(end, {}), QString());
    end.needs->canWait = true;
    QCOMPARE(ciWaitAfter(end, {}), wait);
    end.stopReason = u"error"_s;
    QCOMPARE(ciWaitAfter(end, {}), QString());
}

void StateRulesTest::followsTheOfferToArchive()
{
    Event end = an(EventType::TurnEnd);
    end.offersArchive = true;
    QVERIFY(offersArchiveAfter(end, false));
    QVERIFY(!offersArchiveAfter(an(EventType::TurnEnd), true));
    QVERIFY(offersArchiveAfter(an(EventType::TurnIdle), true));
    QVERIFY(offersArchiveAfter(an(EventType::Summary), true));
    QVERIFY(offersArchiveAfter(an(EventType::ToolEnd, u"a1"_s), true));
    for (const EventType type :
         {EventType::TurnStart, EventType::ToolStart, EventType::ToolEnd, EventType::InputRequired,
          EventType::TurnError, EventType::SessionStart, EventType::SessionEnd})
        QVERIFY2(!offersArchiveAfter(an(type), true), qPrintable(toText(type)));
    end.needs = Needs{u"question"_s, u"Which one?"_s, {}, {}}; // which wins
    QVERIFY(!offersArchiveAfter(end, false));
}

void StateRulesTest::followsOtherWork()
{
    Event end = an(EventType::TurnEnd);
    end.background = true;
    QVERIFY(hasOtherWorkAfter(end, false));
    QVERIFY(!hasOtherWorkAfter(an(EventType::TurnEnd), true)); // the next end, when all is over
    QVERIFY(hasOtherWorkAfter(an(EventType::TurnIdle), true));
    QVERIFY(hasOtherWorkAfter(an(EventType::ToolEnd, u"a1"_s), true));
    QVERIFY(hasOtherWorkAfter(an(EventType::SubagentEnd, u"a1"_s), true));
    for (const EventType type :
         {EventType::TurnStart, EventType::ToolStart, EventType::ToolEnd, EventType::TurnError,
          EventType::SessionStart, EventType::SessionEnd})
        QVERIFY2(!hasOtherWorkAfter(an(type), true), qPrintable(toText(type)));
    end.needs = Needs{u"question"_s, u"Which one?"_s, {}, {}}; // which wins
    QVERIFY(!hasOtherWorkAfter(end, false));
    end.needs->canWait = true;
    QVERIFY(hasOtherWorkAfter(end, false));
    // A count of subagents alone says nothing of other work.
    Event counted = an(EventType::TurnEnd);
    counted.runningSubagents = 2;
    QVERIFY(!hasOtherWorkAfter(counted, false));

    Situation atWork;
    atWork.state = SessionState::Background;
    atWork.hasOtherWork = true;
    QCOMPARE(stateAfter(an(EventType::TurnEnd), atWork), SessionState::Background);
    QCOMPARE(stateAfter(an(EventType::SubagentEnd, u"a1"_s), atWork), std::nullopt);
    // The agent's own prompt, when the work ends, is a turn's start as any other.
    QCOMPARE(stateAfter(an(EventType::TurnStart), atWork), SessionState::Working);
}

void StateRulesTest::readsRules()
{
    QString error;
    const auto rules = Rules::fromJson(
        {{"stuck"_L1, "90s"_L1}, {"keep_events"_L1, "0"_L1}, {"stale"_L1, "2d"_L1}}, error);
    QVERIFY(rules);
    QVERIFY(rules->stuck == 90s);
    QVERIFY(rules->keepEvents == 0s);
    QVERIFY(rules->keepSessions == std::chrono::days(365));
    QVERIFY(rules->stale == 48h);
    QVERIFY(rules->ciWait == 2h);
    QVERIFY(rules->prAfterWork == 1min);
    const auto none = Rules::fromJson({{"pr_after_work"_L1, "0"_L1}}, error);
    QVERIFY(none);
    QVERIFY(none->prAfterWork == 0s);
    QVERIFY(Rules::fromJson({{"pr_after_work"_L1, "3m"_L1}}, error)->prAfterWork == 3min);
}

void StateRulesTest::refusesOddRules()
{
    QString error;
    QVERIFY(!Rules::fromJson({{"stucc"_L1, "90s"_L1}}, error));
    QCOMPARE(error, u"unknown rule \"stucc\""_s);
    for (const QJsonValue &value : {QJsonValue(20), QJsonValue(u"20"_s), QJsonValue(u"m"_s),
                                    QJsonValue(u"-5m"_s), QJsonValue(u"5 parsecs"_s)}) {
        error.clear();
        QVERIFY(!Rules::fromJson({{"stuck"_L1, value}}, error));
        QVERIFY(error.contains("\"stuck\""_L1));
    }
}

void StateRulesTest::looksOftenEnough()
{
    Rules rules;
    QVERIFY(rules.tickInterval() == 30s);
    rules.stuck = 60s;
    QVERIFY(rules.tickInterval() == 6s);
    rules.stuck = 2s;
    QVERIFY(rules.tickInterval() == 1s);
    rules.stuck = rules.backgroundStuck = 0s;
    QVERIFY(rules.tickInterval() == 30s);
}

QTEST_GUILESS_MAIN(StateRulesTest)
#include "tst_staterules.moc"
