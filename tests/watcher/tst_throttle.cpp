#include "watcher/Throttle.h"

#include <QTest>

using namespace highraven;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

const Time kStart = timeFromText(u"2026-12-18T09:00:00Z");

Event made(EventType type, Time time, const QString &subagent = {})
{
    Event event;
    event.type = type;
    event.agent = u"claude"_s;
    event.sessionId = u"s1"_s;
    event.time = time;
    event.subagentId = subagent;
    return event;
}

Event tool(Time time, const QString &subagent = {})
{
    return made(EventType::ToolEnd, time, subagent);
}

Event toolIn(Time time, const QString &branch, const QString &commit = {})
{
    Event inRepository = tool(time);
    inRepository.repos =
        QList<Repo>{{.dir = u"."_s, .repo = {}, .branch = branch, .headSha = commit}};
    return inRepository;
}

} // namespace

class ThrottleTest : public QObject
{
    Q_OBJECT

private slots:
    void oneInAWhile();
    void afterAWaitAtOnce_data();
    void afterAWaitAtOnce();
    void repositories();
    void pullRequests();
    void tasks();
    void titles();
    void reportsThatGoOn();
    void aSubagentsQuestion();
    void afterAToolThatBegan();
    void aSubagentAfterTheTurn();
    void off();
    void aClockSetBack();
};

void ThrottleTest::oneInAWhile()
{
    Throttle throttle(30s);
    QVERIFY(throttle.passes(made(EventType::TurnStart, kStart)));
    QVERIFY(!throttle.passes(tool(kStart + 5s)));
    QVERIFY(!throttle.passes(tool(kStart + 29s)));
    QVERIFY(throttle.passes(tool(kStart + 30s)));
    QVERIFY(!throttle.passes(tool(kStart + 59s))); // counted from the last one that passed
    QVERIFY(throttle.passes(tool(kStart + 60s)));
    // Each session on its own, and a new one at once.
    Event other = tool(kStart + 61s);
    other.sessionId = u"s2"_s;
    QVERIFY(throttle.passes(other));
    // Nothing else is ever held back.
    QVERIFY(throttle.passes(made(EventType::SubagentStart, kStart + 61s)));
    QVERIFY(throttle.passes(made(EventType::SubagentEnd, kStart + 61s)));
}

void ThrottleTest::afterAWaitAtOnce_data()
{
    QTest::addColumn<int>("type");
    QTest::newRow("a permission") << int(EventType::InputRequired);
    QTest::newRow("a turn's end") << int(EventType::TurnEnd);
    QTest::newRow("a reminder") << int(EventType::TurnIdle);
    QTest::newRow("an error") << int(EventType::TurnError);
    QTest::newRow("a start") << int(EventType::SessionStart);
    QTest::newRow("an end") << int(EventType::SessionEnd);
}

void ThrottleTest::afterAWaitAtOnce()
{
    QFETCH(int, type);
    Throttle throttle(30s);
    QVERIFY(throttle.passes(made(EventType::TurnStart, kStart)));
    QVERIFY(throttle.passes(made(EventType(type), kStart + 1s)));
    QVERIFY(throttle.passes(tool(kStart + 2s)));
    QVERIFY(!throttle.passes(tool(kStart + 3s)));
}

void ThrottleTest::repositories()
{
    Throttle throttle(30s);
    QVERIFY(throttle.passes(toolIn(kStart, u"main"_s)));
    QVERIFY(!throttle.passes(toolIn(kStart + 1s, u"main"_s)));
    QVERIFY(throttle.passes(toolIn(kStart + 2s, u"fix"_s)));
    QVERIFY(!throttle.passes(tool(kStart + 3s))); // not said is no change
    QVERIFY(throttle.passes(toolIn(kStart + 4s, u"fix"_s, u"abc"_s)));
    Event touched = toolIn(kStart + 5s, u"fix"_s, u"abc"_s);
    touched.repos->first().touchedAt = kStart + 5s; // nor when it was last touched
    touched.repos->first().changedAt = kStart + 5s; // or changed
    QVERIFY(!throttle.passes(touched));
}

void ThrottleTest::pullRequests()
{
    Throttle throttle(30s);
    QVERIFY(throttle.passes(tool(kStart)));
    Event linked = tool(kStart + 1s);
    linked.prUrls = {u"https://github.com/example/shop/pull/3"_s};
    QVERIFY(throttle.passes(linked));
}

void ThrottleTest::tasks()
{
    Throttle throttle(30s);
    QVERIFY(throttle.passes(made(EventType::TurnStart, kStart)));
    Event changed = tool(kStart + 1s);
    changed.tasks.emplace(); // that there is none any more is news too
    QVERIFY(throttle.passes(changed));
    QVERIFY(!throttle.passes(tool(kStart + 2s)));
}

void ThrottleTest::titles()
{
    Throttle throttle(30s);
    QVERIFY(throttle.passes(made(EventType::TurnStart, kStart)));
    Event named = tool(kStart + 1s);
    named.title = u"Repair the shop"_s;
    named.titleSource = TitleSource::Custom;
    QVERIFY(throttle.passes(named));
    QVERIFY(!throttle.passes(tool(kStart + 2s)));
}

void ThrottleTest::reportsThatGoOn()
{
    Throttle throttle(30s);
    QVERIFY(throttle.passes(made(EventType::TurnStart, kStart)));
    Event resumed = tool(kStart + 1s); // right after my answer
    resumed.resumes = ResumedReports{.areSummaries = false, .everySeconds = 600};
    QVERIFY(throttle.passes(resumed));
    QVERIFY(!throttle.passes(tool(kStart + 2s)));
}

// The question ends only with the same subagent's next event (docs/protocol.md, "Questions"), so
// the others' tools must not use up the one that passes.
void ThrottleTest::aSubagentsQuestion()
{
    Throttle throttle(30s);
    QVERIFY(throttle.passes(made(EventType::TurnStart, kStart)));
    QVERIFY(throttle.passes(made(EventType::InputRequired, kStart + 1s, u"a1"_s)));
    QVERIFY(!throttle.passes(tool(kStart + 2s, u"a2"_s)));
    QVERIFY(throttle.passes(tool(kStart + 40s, u"a2"_s)));
    QVERIFY(throttle.passes(tool(kStart + 41s, u"a1"_s)));
    QVERIFY(!throttle.passes(tool(kStart + 42s, u"a1"_s)));
}

// Its start would look like a wait if its end were held back.
void ThrottleTest::afterAToolThatBegan()
{
    Throttle throttle(30s);
    QVERIFY(throttle.passes(made(EventType::TurnStart, kStart)));
    QVERIFY(throttle.passes(made(EventType::ToolStart, kStart + 1s, u"a1"_s)));
    QVERIFY(!throttle.passes(tool(kStart + 2s))); // of another one
    QVERIFY(throttle.passes(tool(kStart + 3s, u"a1"_s)));
    QVERIFY(!throttle.passes(tool(kStart + 4s, u"a1"_s)));
}

// That a subagent works is no sign that the session itself does again.
void ThrottleTest::aSubagentAfterTheTurn()
{
    Throttle throttle(30s);
    QVERIFY(throttle.passes(made(EventType::TurnStart, kStart)));
    QVERIFY(throttle.passes(made(EventType::TurnEnd, kStart + 1s)));
    QVERIFY(throttle.passes(tool(kStart + 2s, u"a1"_s)));
    QVERIFY(!throttle.passes(tool(kStart + 3s, u"a1"_s)));
    QVERIFY(throttle.passes(tool(kStart + 4s)));
    QVERIFY(!throttle.passes(tool(kStart + 5s)));
}

void ThrottleTest::off()
{
    Throttle throttle(0s);
    QVERIFY(throttle.passes(tool(kStart)));
    QVERIFY(throttle.passes(tool(kStart)));
}

void ThrottleTest::aClockSetBack()
{
    Throttle throttle(30s);
    QVERIFY(throttle.passes(tool(kStart)));
    QVERIFY(throttle.passes(tool(kStart - 1h)));
    QVERIFY(!throttle.passes(tool(kStart - 1h + 1s)));
}

QTEST_GUILESS_MAIN(ThrottleTest)
#include "tst_throttle.moc"
