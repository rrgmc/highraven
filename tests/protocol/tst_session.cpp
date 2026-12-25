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
    void anUnknownStateIsUnknown();
    void categoriesGoBothWays();
    void activityGoesBothWays();
    void hoursGoBothWays();
    void noticesGoBothWays();
    void knowsAnOutdatedSummary();
    void knowsTasksThatMayBeOutOfDate();
    void knowsWhenItsTasksMayEnd();
    void knowsWhenAListBeginsAnew();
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
        "wait_pr":"ci","background":true,"wait_since":"2026-12-18T10:29:00.000Z",
        "started_at":"2026-12-18T10:00:00.000Z","last_event_at":"2026-12-18T10:30:00.000Z",
        "last_prompt_at":"2026-12-18T10:20:00.000Z",
        "my_prompt_at":"2026-12-18T10:10:00.000Z","summary":"Adding a cart",
        "summary_at":"2026-12-18T10:25:00.000Z","summary_source":"auto",
        "repos":[{"dir":".","repo":"github.com/example/shop","branch":"cart"}],
        "pulls":[{"url":"https://github.com/example/shop/pull/4","repo":"github.com/example/shop",
                  "number":4,"linked_at":"2026-12-18T10:22:00.000Z"}],
        "tags":[{"repo":"github.com/example/shop","name":"v1.2.0",
                 "linked_at":"2026-12-18T10:23:00.000Z"}],
        "forge":[{"dir":".","repo":"github.com/example/shop","pulls":[
                  {"number":5,"state":"open"},
                  {"number":4,"state":"merged","merged_at":"2026-12-18T10:23:30.000Z",
                   "merge_seen_at":"2026-12-18T10:24:00.000Z"},
                  {"number":3,"state":"merged"}],"tags":[{"name":"v1.2.0",
                  "url":"https://github.com/example/shop/releases/tag/v1.2.0","sha":"0123abcd",
                  "checks":{"state":"running","total":2,"passed":1,"running":1},
                  "polled_at":"2026-12-18T10:24:00.000Z"}]}],
        "tokens":{"model":"large","context":5},"claude":{"remote_control":true},
        "open":{"web":"https://claude.ai/code/session_01AB","app":"claude://claude.ai/code/session_01AB",
                "local":"claude://claude.ai/epitaxy/local_1a-2b"},
        "status":{"kind":"not_landed","reason":"no_pr","branch":"cart"},
        "tasks":[{"text":"Look","status":"completed"},
                 {"text":"Build","status":"in_progress","started_at":"2026-12-18T10:29:30.000Z"},
                 {"text":"Test","status":"pending"}],
        "tasks_at":"2026-12-18T10:29:30.000Z","tasks_since":"2026-12-18T10:20:00.000Z",
        "compacted_at":"2026-12-18T10:29:50.000Z",
        "unreadable":["tokens"],"wait":"e1",
        "attention":{"level":"on_hold","note":"The vendor","since":"2026-12-18T10:28:00.000Z",
                     "counts":false,"dimmed":false},"switches":["ongoing"],
        "stuck":true,"stale":true,"archived":true,
        "category":{"id":3,"name":"Work","colour":"#0d6efd","source":"project"},
        "worked_seconds":600,"waiting_seconds":60,"idle_seconds":6})");
    QVERIFY(!json.isEmpty());
    QCOMPARE(Session::fromJson(json).toJson(), json);
}

void SessionTest::anUnknownStateIsUnknown()
{
    QCOMPARE(Session::fromJson(parse(R"({"state":"dreaming"})")).state, SessionState::Unknown);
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

    // A collector from before M19 counted working time alone.
    const Hour older = Hour::fromJson(parse(R"({"worked_seconds":600,
        "sessions":[{"session":"claude:s1","worked_seconds":600}]})"));
    QCOMPARE(older.countedSeconds, 600);
    QCOMPARE(older.sessions.first().countedSeconds, 600);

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

void SessionTest::knowsTasksThatMayBeOutOfDate()
{
    Session session = sample();
    session.compactedAt = session.lastEventAt;
    QVERIFY(!session.tasksMayBeOutOfDate()); // there is no list
    session.tasks = {{u"Build"_s, Task::Status::InProgress, session.lastEventAt - 1min},
                     {u"Test"_s, Task::Status::Pending, {}}};
    session.tasksAt = session.lastEventAt - 1min;
    QVERIFY(session.tasksMayBeOutOfDate());
    session.tasksAt = session.compactedAt; // changed on the same event: not after it
    QVERIFY(session.tasksMayBeOutOfDate());
    session.tasksAt = session.compactedAt + 1ms;
    QVERIFY(!session.tasksMayBeOutOfDate());
    session.tasksAt = kNoTime; // from before the collector kept it
    QVERIFY(session.tasksMayBeOutOfDate());
    session.compactedAt = kNoTime; // its agent never said
    QVERIFY(!session.tasksMayBeOutOfDate());
    session.compactedAt = session.lastEventAt;
    session.tasks[0].status = Task::Status::Completed;
    session.tasks[1].status = Task::Status::Failed; // nothing goes on in it
    QVERIFY(!session.tasksMayBeOutOfDate());
    // Without a list there is no time of it either.
    session.tasks.clear();
    session.tasksAt = session.lastEventAt;
    QVERIFY(!Session::fromJson(session.toJson()).toJson().contains("tasks_at"_L1));
}

// At the pace of the steps that it finished: here 10 min each.
void SessionTest::knowsWhenItsTasksMayEnd()
{
    Session session = sample();
    const Time since = session.lastEventAt - 1h;
    const Time now = since + 25min;
    session.tasks = {{u"Look"_s, Task::Status::Completed, {}},
                     {u"Build"_s, Task::Status::Completed, {}},
                     {u"Test"_s, Task::Status::InProgress, since + 20min},
                     {u"Ship"_s, Task::Status::Pending, {}}};
    session.tasksAt = since + 20min;
    QVERIFY(!session.timeLeft(now)); // since when is not known: it began before it was kept
    session.tasksSince = since;
    QCOMPARE(session.timeLeft(now), std::chrono::milliseconds(15min)); // 5 min more, and Ship
    // A step that takes longer than the others may end any moment.
    QCOMPARE(session.timeLeft(since + 50min), std::chrono::milliseconds(0));
    // Between two steps the pace goes to the last change.
    session.tasks[2].status = Task::Status::Completed;
    session.tasksAt = since + 30min;
    QCOMPARE(session.timeLeft(now), std::chrono::milliseconds(10min));
    // Nothing done yet, nothing to go by.
    for (Task &task : session.tasks)
        task.status = Task::Status::Pending;
    QVERIFY(!session.timeLeft(now));
    // A list that is over, or may be out of date, or of an ended session, says nothing.
    session.tasks = {{u"Look"_s, Task::Status::Completed, {}},
                     {u"Build"_s, Task::Status::InProgress, since + 10min}};
    QVERIFY(session.timeLeft(now));
    session.compactedAt = session.tasksAt;
    QVERIFY(!session.timeLeft(now));
    session.compactedAt = kNoTime;
    session.state = SessionState::Ended;
    QVERIFY(!session.timeLeft(now));
    session.state = SessionState::Working;
    session.tasks[1].status = Task::Status::Failed;
    QVERIFY(!session.timeLeft(now));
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

void SessionTest::filters_data()
{
    QTest::addColumn<QByteArray>("filter");
    QTest::addColumn<bool>("matches");
    QTest::newRow("nothing said") << QByteArray("{}") << true;
    QTest::newRow("one of the states")
        << QByteArray(R"({"state":{"include":["finished","working"]}})") << true;
    QTest::newRow("another state") << QByteArray(R"({"state":{"include":["finished"]}})") << false;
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
}

void SessionTest::filters()
{
    QFETCH(const QByteArray, filter);
    const SessionFilter parsed = SessionFilter::fromJson(parse(filter));
    QCOMPARE(parsed.toJson(), parse(filter));
    QTEST(parsed.matches(sample(), SessionState::Working), "matches");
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
    QTEST(a.narrowedBy(b).matches(session, session.state), "matches");
    QTEST(b.narrowedBy(a).matches(session, session.state), "matches");

    // Idle and finished are one state, and the shorter age counts.
    SessionFilter idle;
    idle.state.include = {u"idle"_s};
    idle.maxAge = 60s;
    SessionFilter finished;
    finished.state.include = {u"finished"_s};
    QVERIFY(idle.narrowedBy(finished).matches(session, SessionState::Finished));
    QVERIFY(finished.narrowedBy(idle).matches(session, SessionState::Idle));
    QCOMPARE(finished.narrowedBy(idle).maxAge, 60s);
    finished.maxAge = 90s;
    QCOMPARE(finished.narrowedBy(idle).maxAge, 60s);
    QCOMPARE(idle.narrowedBy(finished).maxAge, 60s);
}

QTEST_GUILESS_MAIN(SessionTest)
#include "tst_session.moc"
