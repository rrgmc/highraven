#include "protocol/Activity.h"
#include "protocol/Hours.h"
#include "protocol/Notice.h"
#include "protocol/SessionFilter.h"

#include <QJsonDocument>
#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

const Time kNow = timeFromText(u"2026-12-18T12:00:00Z");

QJsonObject parse(const QByteArray &text)
{
    return QJsonDocument::fromJson(text).object();
}

Session sample()
{
    Session session;
    session.id = u"claude:s1"_s;
    session.agent = u"claude"_s;
    session.machine = u"laptop"_s;
    session.account = u"work"_s;
    session.project = u"example/shop"_s;
    session.state = SessionState::Working;
    session.lastEventAt = timeFromText(u"2026-12-18T10:30:00Z");
    session.category = {3, u"Work"_s, u"#0d6efd"_s, SessionCategory::Source::Project};
    return session;
}

} // namespace

// What the collector writes, the UI must read back whole.
class SessionTest : public QObject
{
    Q_OBJECT

private slots:
    void namesEveryState();
    void sessionsGoBothWays();
    void categoriesGoBothWays();
    void activityGoesBothWays();
    void hoursGoBothWays();
    void noticesGoBothWays();
    void knowsAnOutdatedSummary();
    void knowsWhenAListBeginsAnew();
    void countsAtThePaceOfTheSteps_data();
    void countsAtThePaceOfTheSteps();
    void filters_data();
    void filters();
    void filtersByAge();
    void narrowsAFilter_data();
    void narrowsAFilter();
};

void SessionTest::namesEveryState()
{
    for (int i = 0; i <= static_cast<int>(SessionState::Unknown); ++i) {
        const auto state = static_cast<SessionState>(i);
        QVERIFY(!toText(state).isEmpty());
        QCOMPARE(sessionStateFromText(toText(state)), state);
    }
}

void SessionTest::sessionsGoBothWays()
{
    const QJsonObject json = parse(R"({
        "id":"claude:s1","agent":"claude","agent_version":"2.1.0","machine":"laptop",
        "account":"work","account_id":"0a1b","account_place":"~/.claude-work",
        "project":"example/shop","cwd":"/code/shop","title":"Add a cart",
        "title_source":"prompt","state":"needs_input","state_since":"2026-12-18T10:30:00.000Z",
        "state_event":"Stop","state_origin":"timer","state_confidence":"inferred",
        "state_event_at":"2026-12-18T10:29:40.000Z","capabilities":{
            "needs":{"approval":"inferred","question":"announced"},"subagents":true,
            "session_end":false,"tokens":"none","context_window":false,"background":true},
        "needs":{"reason":"question","message":"Which one?"},"subagents":2,
        "subagent_runs":[{"id":"a1","type":"Explore","task":"Find all filters","effort":"low",
                          "started_at":"2026-12-18T10:21:00.000Z"},
                         {"id":"a2","type":"Explore","parent":"a1",
                          "started_at":"2026-12-18T10:22:00.000Z",
                          "ended_at":"2026-12-18T10:29:00.000Z"}],
        "wait_pr":"ci","background":true,"offers_archive":true,"wait_since":"2026-12-18T10:29:00.000Z",
        "started_at":"2026-12-18T10:00:00.000Z","last_event_at":"2026-12-18T10:30:00.000Z",
        "last_prompt_at":"2026-12-18T10:20:00.000Z",
        "my_prompt_at":"2026-12-18T10:10:00.000Z","summary":"Adding a cart",
        "summary_at":"2026-12-18T10:25:00.000Z","summary_source":"auto",
        "repos":[{"dir":".","repo":"github.com/example/shop","branch":"cart"}],
        "pulls":[{"url":"https://github.com/example/shop/pull/4","repo":"github.com/example/shop",
                  "number":4,"linked_at":"2026-12-18T10:22:00.000Z"}],
        "tags":[{"repo":"github.com/example/shop","name":"v1.2.0",
                 "linked_at":"2026-12-18T10:23:00.000Z"}],
        "pushes":[{"repo":"github.com/example/shop","branch":"main","sha":"0123abc",
                   "pushed_at":"2026-12-18T10:22:30.000Z"}],
        "forge":[{"dir":".","repo":"github.com/example/shop",
                  "pushed":{"repo":"github.com/example/shop","branch":"main","sha":"0123abc",
                            "pushed_at":"2026-12-18T10:22:30.000Z"},"pulls":[
                  {"number":5,"state":"open"},
                  {"number":4,"state":"merged","merged_at":"2026-12-18T10:23:30.000Z",
                   "merge_seen_at":"2026-12-18T10:24:00.000Z"},
                  {"number":3,"state":"merged"}],"tags":[{"name":"v1.2.0",
                  "url":"https://github.com/example/shop/releases/tag/v1.2.0","sha":"0123abcd",
                  "checks":{"state":"running","total":2,"passed":1,"running":1},
                  "polled_at":"2026-12-18T10:24:00.000Z"}]}],
        "tokens":{"model":"large","effort":"high","context":5},
        "cache":{"until":"2026-12-18T11:30:00.000Z","tokens":5000},"claude":{"remote_control":true},
        "open":{"web":"https://claude.ai/code/session_01AB","app":"claude://claude.ai/code/session_01AB",
                "local":"claude://claude.ai/epitaxy/local_1a-2b"},
        "status":{"kind":"needs_you"},
        "work":{"kind":"not_landed","reason":"no_pr","branch":"cart","left":true},
        "tasks":[{"text":"Look","status":"completed"},
                 {"text":"Build","status":"in_progress","started_at":"2026-12-18T10:29:30.000Z"},
                 {"text":"Test","status":"pending"}],
        "tasks_at":"2026-12-18T10:29:30.000Z",
        "tasks_confirmed_at":"2026-12-18T10:29:40.000Z","tasks_since":"2026-12-18T10:20:00.000Z",
        "compacted_at":"2026-12-18T10:29:50.000Z",
        "unreadable":["tokens"],"wait":"e1",
        "attention":{"level":"on_hold","note":"The vendor","since":"2026-12-18T10:28:00.000Z",
                     "counts":false,"dimmed":false,"held":true},"switches":["ongoing"],
        "unseen_since":"2026-12-18T10:26:00.000Z",
        "stuck":true,"stale":true,"archived":true,
        "category":{"id":3,"name":"Work","colour":"#0d6efd","source":"project"},
        "worked_seconds":600,"waiting_seconds":60,"idle_seconds":6})");
    QVERIFY(!json.isEmpty());
    QCOMPARE(Session::fromJson(json).toJson(), json);
}

void SessionTest::categoriesGoBothWays()
{
    const QJsonObject json = parse(R"({
        "categories":[{"id":1,"name":"Work","colour":"#0d6efd"},
                      {"id":2,"name":"Home","colour":"#198754"}],
        "projects":{"example/shop":1}})");
    QCOMPARE(Categories::fromJson(json).toJson(), json);
}

void SessionTest::activityGoesBothWays()
{
    const QJsonObject json = parse(R"({
        "entries":[{"cursor":"1.2.claude:s1","time":"2026-12-18T10:30:00.000Z","kind":"state",
                    "state":"background","inferred":true,"from":"working","detail":"cap","subagents":1,
                    "wait_pr":"ci","background":true,"session":"claude:s1","title":"Add a cart",
                    "project":"example/shop","machine":"laptop","account":"work"},
                   {"cursor":"1.1.claude:s1","time":"2026-12-18T10:29:00.000Z","kind":"summary",
                    "state":"working","summary":"Adding a cart","summary_source":"auto",
                    "session":"claude:s1"}],
        "more":"1.1.claude:s1","log_start":"2026-11-13T00:00:00.000Z","start_is_cut":true,
        "days":[{"day":"2026-12-18","worked_seconds":60}]})");
    QCOMPARE(SessionHistory::fromJson(json).toJson(), json);
}

void SessionTest::hoursGoBothWays()
{
    const QJsonObject json = parse(R"({
        "day":"2026-12-18","today":"2026-12-18","first_day":"2026-12-01",
        "hours":[{"start":"2026-12-18T10:00:00.000Z","end":"2026-12-18T11:00:00.000Z",
                  "current":true,"needs_input":1,"stuck":2,"ended":3,"worked_seconds":600,
                  "counted_seconds":360,
                  "lines":[{"session":"claude:s1","title":"Add a cart","project":"example/shop",
                            "machine":"laptop","summary":"Adding a cart","state":"working",
                            "summary_at":"2026-12-18T10:25:00.000Z","stuck":true}],
                  "sessions":[{"session":"claude:s1","title":"Add a cart",
                               "project":"example/shop","machine":"laptop","worked_seconds":600,
                               "background_seconds":240,"waiting_seconds":60,
                               "counted_seconds":360}]}]})");
    QCOMPARE(HoursDay::fromJson(json).toJson(), json);

    // What an Hours panel asks to count: each field has its default.
    HoursCount count;
    count.waiting = true;
    count.background = false;
    count.longestWait = std::chrono::minutes(10);
    count.least = std::chrono::seconds(0);
    count.list = HoursCount::List::SummaryOrWorked;
    QCOMPARE(HoursCount::fromJson(count.toJson()), count);
    QCOMPARE(count.toJson(), parse(R"({"waiting":true,"background":false,
        "longest_wait_seconds":600,"least_seconds":0,"list":"summary"})"));
    QCOMPARE(HoursCount::fromJson({}), HoursCount());
    QCOMPARE(HoursCount::fromJson(parse(R"({"least_seconds":-5,"list":"x"})")).least.count(), 0);
}

void SessionTest::noticesGoBothWays()
{
    const QJsonObject json = parse(R"({
        "id":7,"kind":"needs_input","time":"2026-12-18T10:30:00.000Z","session":"claude:s1",
        "title":"Add a cart","project":"example/shop","machine":"laptop","question":"Which one?",
        "status":{"kind":"pr_blocked","reason":"conflict",
                  "pull":"https://github.com/example/shop/pull/4"},
        "wait_event_id":"e1"})");
    QCOMPARE(Notice::fromJson(json).toJson(), json);
}

void SessionTest::knowsAnOutdatedSummary()
{
    Session session = sample();
    session.lastPromptAt = session.lastEventAt;
    QVERIFY(!session.isSummaryOutdated());
    session.summary = u"Adding a cart"_s;
    session.summaryAt = session.lastPromptAt - 1s;
    QVERIFY(session.isSummaryOutdated());
    session.summaryAt = session.lastPromptAt;
    QVERIFY(!session.isSummaryOutdated());
}

void SessionTest::knowsWhenAListBeginsAnew()
{
    const QList<Task> going{{u"Look"_s, Task::Status::Completed, {}},
                            {u"Build"_s, Task::Status::InProgress, {}}};
    QVERIFY(beginsAnew({}, going));
    QList<Task> over = going;
    over[1].status = Task::Status::Failed;
    QVERIFY(beginsAnew(over, going));
    QList<Task> further = going;
    further[1].status = Task::Status::Completed;
    further << Task{u"Test"_s, Task::Status::Pending, {}}; // a step added on the way
    QVERIFY(!beginsAnew(going, further));
    const QList<Task> other{{u"Plan"_s, Task::Status::InProgress, {}},
                            {u"Write"_s, Task::Status::Pending, {}}};
    QVERIFY(beginsAnew(further, other)); // fewer done: another list
    QList<Task> refined = other;
    refined << Task{u"Read"_s, Task::Status::Pending, {}};
    QVERIFY(!beginsAnew(other, refined)); // nothing done in either: still the same
}

// Only for the prompt that asks for a report: the apps go by earlier lists (tasks.json).
void SessionTest::countsAtThePaceOfTheSteps_data()
{
    using State = SessionState;
    using Status = Task::Status;
    QTest::addColumn<Session>("session");
    QTest::addColumn<std::optional<std::chrono::milliseconds>>("left");
    const auto add = [](const char *name, State state, const QList<Task> &tasks, Time since,
                        Time changed, const TasksRest &rest,
                        std::optional<std::chrono::milliseconds> left) {
        Session session;
        session.state = state;
        session.tasks = tasks;
        session.tasksSince = since;
        session.tasksAt = changed;
        session.tasksRest = rest;
        QTest::newRow(name) << session << left;
    };
    const Task kDone{{}, Status::Completed, {}};
    const Task kFailed{{}, Status::Failed, {}};
    const Task kNext{{}, Status::Pending, {}};
    const auto goingOn = [](Time since) { return Task{{}, Status::InProgress, since}; };
    add("the pace of the finished steps", State::Working, {kDone, goingOn(kNow - 5min), kNext},
        kNow - 15min, kNow - 5min, {}, 900000ms);
    add("a night between two turns", State::Working, {kDone, goingOn(kNow - 5min), kNext},
        kNow - 840min, kNow - 5min, {.done = 49500}, 900000ms);
    add("a rest in the step that goes on", State::Working, {kDone, goingOn(kNow - 60min), kNext},
        kNow - 70min, kNow - 60min, {.step = 3300}, 900000ms);
    add("the session rests now", State::Finished, {kDone, goingOn(kNow - 5min), kNext},
        kNow - 15min, kNow - 5min, {.since = kNow - 3min}, 1080000ms);
    add("a rest that is over, and one that goes on", State::NeedsInput,
        {kDone, goingOn(kNow - 90min), kNext}, kNow - 120min, kNow - 90min,
        {.step = 3000, .since = kNow - 30min}, 3000000ms);
    add("a rest that begins in the future", State::Finished, {kDone, goingOn(kNow - 5min), kNext},
        kNow - 15min, kNow - 5min, {.since = kNow + 1min}, 900000ms);
    add("more rest than time", State::Working, {kDone, goingOn(kNow - 5min), kNext}, kNow - 15min,
        kNow - 5min, {.done = 3600, .step = 3600}, 0ms);
    add("between two steps", State::Working, {kDone, kDone, kNext}, kNow - 15min, kNow - 5min, {},
        300000ms);
    add("a step that takes longer than the others may end now", State::Working,
        {kDone, goingOn(kNow - 60min)}, kNow - 70min, kNow - 60min, {}, 0ms);
    add("the pace is cut to milliseconds", State::Working, {kDone, kDone, kDone, kNext, kNext},
        kNow - 100s, kNow, {}, 66666ms);
    add("a current step without its start", State::Working, {kDone, goingOn(kNoTime)},
        kNow - 15min, kNow - 5min, {}, 600000ms);
    add("a current step that starts in the future", State::Working, {kDone, goingOn(kNow + 1min)},
        kNow - 10min, kNow, {}, 660000ms);
    add("nothing done yet", State::Working, {goingOn(kNow - 5min), kNext}, kNow - 5min,
        kNow - 5min, {}, std::nullopt);
    add("a failed step is over, but not done", State::Working, {kFailed, kNext}, kNow - 15min,
        kNow - 5min, {}, std::nullopt);
    add("a failed step does not count for the pace", State::Working, {kFailed, kDone, kNext},
        kNow - 15min, kNow - 5min, {}, 600000ms);
    add("a list that is over", State::Working, {kDone, kFailed}, kNow - 15min, kNow - 5min, {},
        std::nullopt);
    add("a list whose beginning is not known", State::Working,
        {kDone, goingOn(kNow - 5min), kNext}, kNoTime, kNow - 5min, {}, std::nullopt);
    add("an ended session", State::Ended, {kDone, goingOn(kNow - 5min), kNext}, kNow - 15min,
        kNow - 5min, {}, std::nullopt);
    add("the first of two in progress is the current one", State::Working,
        {kDone, goingOn(kNow - 2min), goingOn(kNow - 4min)}, kNoTime, kNow - 2min, {},
        std::nullopt);
}

void SessionTest::countsAtThePaceOfTheSteps()
{
    QFETCH(const Session, session);
    QFETCH(const std::optional<std::chrono::milliseconds>, left);
    QCOMPARE(session.leftAtPace(kNow), left);
}

void SessionTest::filters_data()
{
    QTest::addColumn<QByteArray>("filter");
    QTest::addColumn<bool>("matches");
    QTest::newRow("nothing said") << QByteArray("{}") << true;
    QTest::newRow("one of the statuses")
        << QByteArray(R"({"status":{"include":["finished","working"]}})") << true;
    QTest::newRow("another status")
        << QByteArray(R"({"status":{"include":["finished"]}})") << false;
    QTest::newRow("excluded wins")
        << QByteArray(R"({"project":{"include":["example/shop"],"exclude":["example/shop"]}})")
        << false;
    QTest::newRow("category, another case")
        << QByteArray(R"({"category":{"include":["wORK"]}})") << true;
    QTest::newRow("uncategorized") << QByteArray(R"({"category":{"include":[""]}})") << false;
    QTest::newRow("every field narrows")
        << QByteArray(R"({"machine":{"include":["laptop"]},"account":{"include":["home"]}})")
        << false;
    QTest::newRow("agent") << QByteArray(R"({"agent":{"exclude":["claude"]}})") << false;
    QTest::newRow("the default level") << QByteArray(R"({"attention":{"include":[""]}})") << true;
    QTest::newRow("another level") << QByteArray(R"({"attention":{"include":["muted"]}})") << false;
    QTest::newRow("a switch") << QByteArray(R"({"switches":{"include":["ongoing"]}})") << false;
    QTest::newRow("without a switch")
        << QByteArray(R"({"switches":{"exclude":["ongoing"]}})") << true;
    QTest::newRow("active now") << QByteArray(R"({"active":{"include":["now"]}})") << true;
    QTest::newRow("not active now") << QByteArray(R"({"active":{"exclude":["now"]}})") << false;
}

void SessionTest::filters()
{
    QFETCH(const QByteArray, filter);
    const SessionFilter parsed = SessionFilter::fromJson(parse(filter));
    QCOMPARE(parsed.toJson(), parse(filter));
    QTEST(parsed.matches(sample(), {SessionStatus::Kind::Working}, sample().lastEventAt),
          "matches");
}

void SessionTest::filtersByAge()
{
    const SessionFilter filter = SessionFilter::fromJson(parse(R"({"max_age_seconds":60})"));
    const Session session = sample();
    QVERIFY(filter.matches(session, session.lastEventAt + 60s));
    QVERIFY(!filter.matches(session, session.lastEventAt + 61s));
}

void SessionTest::narrowsAFilter_data()
{
    QTest::addColumn<QByteArray>("one");
    QTest::addColumn<QByteArray>("other");
    QTest::addColumn<bool>("matches"); // the working session of example/shop

    const auto row = [](const char *name, const char *one, const char *other, bool matches) {
        QTest::newRow(name) << QByteArray(one) << QByteArray(other) << matches;
    };
    row("with nothing", R"({"project":{"include":["example/shop"]}})", "{}", true);
    row("another field", R"({"project":{"include":["example/shop"]}})",
        R"({"machine":{"include":["desktop"]}})", false);
    row("a value of both, in another case", R"({"project":{"include":["example/shop","a"]}})",
        R"({"project":{"include":["b","Example/Shop"]}})", true);
    row("no value of both", R"({"project":{"include":["example/shop"]}})",
        R"({"project":{"include":["example/site"]}})", false);
    row("an exclusion wins", R"({"project":{"include":["example/shop"]}})",
        R"({"project":{"exclude":["example/shop"]}})", false);
    row("exclusions of both", R"({"project":{"exclude":["a"]}})",
        R"({"project":{"exclude":["b"]}})", true);
}

// Whichever comes first, it lets in what both do.
void SessionTest::narrowsAFilter()
{
    QFETCH(QByteArray, one);
    QFETCH(QByteArray, other);
    const SessionFilter a = SessionFilter::fromJson(parse(one));
    const SessionFilter b = SessionFilter::fromJson(parse(other));
    const Session session = sample();
    QTEST(a.narrowedBy(b).matches(session, statusThen(session), session.lastEventAt), "matches");
    QTEST(b.narrowedBy(a).matches(session, statusThen(session), session.lastEventAt), "matches");

    // Idle and finished are two statuses, and the shorter age counts.
    SessionFilter resting;
    resting.status.include = {u"idle"_s, u"finished"_s};
    resting.maxAge = 60s;
    SessionFilter finished;
    finished.status.include = {u"finished"_s};
    QVERIFY(resting.narrowedBy(finished).matches(session, {SessionStatus::Kind::Finished},
                                                 session.lastEventAt));
    QVERIFY(!finished.narrowedBy(resting).matches(session, {SessionStatus::Kind::Idle},
                                                  session.lastEventAt));
    QCOMPARE(finished.narrowedBy(resting).maxAge, 60s);
    finished.maxAge = 90s;
    QCOMPARE(finished.narrowedBy(resting).maxAge, 60s);
    QCOMPARE(resting.narrowedBy(finished).maxAge, 60s);

    // An approval is a part of what needs me.
    const StatusThen approval{SessionStatus::Kind::NeedsYou, true};
    const StatusThen question{SessionStatus::Kind::NeedsYou};
    SessionFilter needsMe;
    needsMe.status.include = {u"needs_you"_s, u"failed"_s};
    SessionFilter approvals;
    approvals.status.include = {u"needs_approval"_s};
    for (const SessionFilter &both : {needsMe.narrowedBy(approvals), approvals.narrowedBy(needsMe),
                                      approvals.narrowedBy(approvals)}) {
        QVERIFY(both.matches(session, approval, session.lastEventAt));
        QVERIFY(!both.matches(session, question, session.lastEventAt));
        QVERIFY(!both.matches(session, {SessionStatus::Kind::Failed}, session.lastEventAt));
    }
    const SessionFilter none = approvals.narrowedBy(finished);
    QVERIFY(!none.matches(session, approval, session.lastEventAt));
    QVERIFY(!none.matches(session, {SessionStatus::Kind::Finished}, session.lastEventAt));
}

QTEST_GUILESS_MAIN(SessionTest)
#include "tst_session.moc"
