#include "protocol/Event.h"
#include "protocol/Text.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

QJsonObject minimal(const QString &type = u"tool.end"_s)
{
    return {{"v"_L1, 1},
            {"id"_L1, "e1"_L1},
            {"type"_L1, type},
            {"agent"_L1, "claude"_L1},
            {"machine"_L1, "laptop"_L1},
            {"session_id"_L1, "s1"_L1},
            {"time"_L1, "2026-12-18T10:30:00.000Z"_L1}};
}

QJsonObject with(QJsonObject json, QLatin1StringView key, const QJsonValue &value)
{
    json.insert(key, value);
    return json;
}

} // namespace

class EventTest : public QObject
{
    Q_OBJECT

private slots:
    void namesEveryType();
    void keepsEveryField();
    void refuses_data();
    void refuses();
    void dropsWhatTheTypeDoesNotHave();
    void boundsTheRunningSubagents();
    void cleansTexts();
    void keepsOnlyPullRequests();
    void keepsOnlyTags();
    void keepsOnlyPushes();
    void namesTags_data();
    void namesTags();
    void cleansTheWaitOnCi_data();
    void cleansTheWaitOnCi();
    void tellsNoRepositoriesFromNotSaid();
    void cleansTasks();
    void opensOnlyKnownLinks();
    void agentDataNeverTakesAFieldsPlace();
    void dropsTooMuchAgentData();
    void ordersASession();
    void namesEveryOrigin();
    void toleratesOddOrigins();
    void boundsTheWorry_data();
    void boundsTheWorry();
    void readsCapabilities();
};

void EventTest::namesEveryType()
{
    for (int i = 0; i <= static_cast<int>(EventType::CiWaitEnd); ++i) {
        const auto type = static_cast<EventType>(i);
        const QString text = toText(type);
        QVERIFY2(!text.isEmpty(), QByteArray::number(i));
        QCOMPARE(eventTypeFromText(text), type);
    }
    QVERIFY(!eventTypeFromText(u"Stop"));
}

void EventTest::keepsEveryField()
{
    const QByteArray texts[] = {
        R"({"v":1,"id":"e1","type":"turn.end","agent":"claude","agent_version":"2.1.0",
            "native_event":"Stop","machine":"laptop","account_id":"0a1b",
            "account_place":"~/.claude-work","session_id":"s1",
            "turn_id":"t1","time":"2026-12-18T10:30:00.125Z","cwd":"/code/shop",
            "project":"example/shop","title":"Add a cart","title_source":"custom",
            "stop_reason":"end_turn","wait_pr":"https://github.com/example/shop/pull/4",
            "background":true,"offers_archive":true,"running_subagents":2,
            "needs":{"reason":"question","message":"Which one?","tool":"Ask","subagent_id":"a1",
                "can_wait":true},
            "repos":[{"dir":".","repo":"github.com/example/shop","branch":"cart",
                      "head_sha":"0123abcd","touched_at":"2026-12-18T10:29:00.000Z",
                      "worktree":true}],
            "tokens":{"model":"large","context":50000,"window":200000,"input":10,"cache_write":20,
                      "cache_read":30,"output":40},
            "open":{"web":"https://claude.ai/code/session_01AB","app":"claude://claude.ai/code/session_01AB",
                    "local":"claude://claude.ai/epitaxy/local_1a-2b"},
            "tasks":[{"text":"Look","status":"completed"},
                     {"text":"Build","status":"in_progress","started_at":"2026-12-18T10:29:30.000Z"}],
            "unreadable":["tokens"],
            "claude":{"remote_control":true}})",
        R"({"v":1,"id":"e2","type":"subagent.start","agent":"claude","machine":"laptop",
            "session_id":"s1","subagent_id":"a1","subagent_type":"Explore",
            "subagent_effort":"high","time":"2026-12-18T10:30:00.000Z"})",
        R"({"v":1,"id":"e11","type":"details","agent":"claude","machine":"laptop",
            "session_id":"s1","cache":{"until":"2026-12-18T11:30:00.000Z","tokens":40656},
            "time":"2026-12-18T10:30:00.000Z"})",
        R"({"v":1,"id":"e12","type":"details","agent":"claude","machine":"laptop",
            "session_id":"s1","subagent_id":"a2","subagent_task":"Find all filters",
            "subagent_parent":"a1","time":"2026-12-18T10:30:00.000Z"})",
        R"({"v":1,"id":"e13","type":"seen","agent":"claude","machine":"laptop",
            "session_id":"s1","until":"2026-12-18T10:29:00.000Z",
            "time":"2026-12-18T10:30:00.000Z"})",
        R"({"v":1,"id":"e3","type":"session.start","agent":"claude","machine":"laptop",
            "session_id":"s1","source":"resume","time":"2026-12-18T10:30:00.000Z"})",
        R"({"v":1,"id":"e4","type":"session.end","agent":"claude","machine":"laptop",
            "session_id":"s1","reason":"logout","open":{},"time":"2026-12-18T10:30:00.000Z"})",
        R"({"v":1,"id":"e8","type":"session.end","agent":"claude","machine":"laptop",
            "session_id":"s1","reason":"process_exit","origin":"liveness",
            "last_seen_at":"2026-12-18T09:12:00.000Z","time":"2026-12-18T10:30:00.000Z"})",
        R"({"v":1,"id":"e5","type":"tool.end","agent":"claude","machine":"laptop",
            "session_id":"s1","tool":"Bash","pr_urls":["https://github.com/example/shop/pull/4"],
            "tags":[{"repo":"github.com/example/shop","name":"v1.2.0"}],
            "pushes":[{"repo":"github.com/example/shop","branch":"main","sha":"99d072e"}],
            "time":"2026-12-18T10:30:00.000Z"})",
        R"({"v":1,"id":"e14","type":"tool.end","agent":"claude","machine":"laptop",
            "session_id":"s1","tool":"CronCreate","resumes":{"of":"progress",
                "every_seconds":600,"until":"2026-12-18T12:30:00.000Z"},
            "time":"2026-12-18T10:30:00.000Z"})",
        R"({"v":1,"id":"e15","type":"turn.start","agent":"claude","machine":"laptop",
            "session_id":"s1","resumes":[{"of":"progress","every_seconds":600},
                {"of":"summary","every_seconds":1800}],"time":"2026-12-18T10:30:00.000Z"})",
        R"({"v":1,"id":"e6","type":"summary","agent":"claude","machine":"laptop",
            "session_id":"s1","summary":"Adding a cart\n• Tests next","summary_source":"manual",
            "time":"2026-12-18T10:30:00.000Z"})",
        R"({"v":1,"id":"e9","type":"turn.start","agent":"claude","machine":"laptop",
            "session_id":"s1","own":true,"time":"2026-12-18T10:30:00.000Z"})",
        R"({"v":1,"id":"e10","type":"turn.start","agent":"claude","machine":"laptop",
            "session_id":"s1","for_report":true,"time":"2026-12-18T10:30:00.000Z"})",
        R"({"v":1,"id":"e7","type":"tool.start","agent":"other","machine":"laptop",
            "session_id":"s1","native_event":"Before","origin":"hook","confidence":"announced",
            "tool":"run","worry_after_ms":8000,"capabilities":{
                "needs":{"approval":"inferred","question":"none"},"subagents":false,
                "session_end":false,"tokens":"per_turn","context_window":false,
                "background":false,"title":"first_prompt"},
            "time":"2026-12-18T10:30:00.000Z"})",
    };
    for (const QByteArray &text : texts) {
        const QJsonObject json = QJsonDocument::fromJson(text).object();
        QVERIFY(!json.isEmpty());
        QString error;
        const auto event = Event::fromJson(json, &error);
        QVERIFY2(event, qPrintable(error));
        QCOMPARE(event->toJson(), json);
    }
}

void EventTest::refuses_data()
{
    QTest::addColumn<QJsonObject>("json");
    QTest::addColumn<QString>("error");
    const auto without = [](QLatin1StringView key) {
        QJsonObject json = minimal();
        json.remove(key);
        return json;
    };
    QTest::newRow("no version") << without("v"_L1) << u"v is not 1"_s;
    QTest::newRow("newer version") << with(minimal(), "v"_L1, 2) << u"v is not 1"_s;
    QTest::newRow("no id") << without("id"_L1) << u"id is missing"_s;
    QTest::newRow("long id") << with(minimal(), "id"_L1, QString(201, u'x'))
                             << u"id has over 200 characters, or odd ones"_s;
    QTest::newRow("unknown type") << minimal(u"Stop"_s) << u"unknown type \"Stop\""_s;
    QTest::newRow("no agent") << without("agent"_L1) << u"agent is missing"_s;
    QTest::newRow("a colon in the agent")
        << with(minimal(), "agent"_L1, u"a:b"_s) << u"agent holds a colon"_s;
    QTest::newRow("no machine") << without("machine"_L1) << u"machine is missing"_s;
    QTest::newRow("no session") << without("session_id"_L1) << u"session_id is missing"_s;
    QTest::newRow("no time") << without("time"_L1)
                             << u"time is missing, or is not an RFC 3339 time"_s;
    QTest::newRow("no summary") << minimal(u"summary"_s) << u"a summary needs its text"_s;
    QTest::newRow("no progress") << minimal(u"progress"_s) << u"progress says nothing"_s;
    QTest::newRow("progress that says nothing")
        << with(minimal(u"progress"_s), "progress"_L1, QJsonObject{{"goal"_L1, " "_L1}})
        << u"progress says nothing"_s;
    QTest::newRow("no details") << minimal(u"details"_s) << u"details say nothing"_s;
    QTest::newRow("details of a subagent, on the session")
        << with(minimal(u"details"_s), "subagent_task"_L1, u"Look"_s) << u"details say nothing"_s;
    QTest::newRow("a cache without its time")
        << with(minimal(u"details"_s), "cache"_L1, QJsonObject{{"tokens"_L1, 5}})
        << u"details say nothing"_s;
    QTest::newRow("a look without its time")
        << minimal(u"seen"_s) << u"until is missing, or is not an RFC 3339 time"_s;
    QTest::newRow("a look at what is still to come")
        << with(minimal(u"seen"_s), "until"_L1, u"2099-01-01T00:00:00.000Z"_s)
        << u"until is after the event itself"_s;
    QTest::newRow("no source of the summary")
        << with(minimal(u"summary"_s), "summary"_L1, u"Adding"_s)
        << u"summary_source is not \"auto\" or \"manual\""_s;
}

void EventTest::refuses()
{
    QFETCH(const QJsonObject, json);
    QFETCH(const QString, error);
    QString said;
    QVERIFY(!Event::fromJson(json, &said));
    QCOMPARE(said, error);
    QVERIFY(!Event::fromJson(json));
}

void EventTest::dropsWhatTheTypeDoesNotHave()
{
    QJsonObject json = minimal(u"turn.start"_s);
    json.insert("reason"_L1, u"x"_s);
    json.insert("last_seen_at"_L1, u"2026-12-18T09:12:00.000Z"_s);
    json.insert("source"_L1, u"x"_s);
    json.insert("stop_reason"_L1, u"x"_s);
    json.insert("tool"_L1, u"x"_s);
    json.insert("summary"_L1, u"x"_s);
    json.insert("wait_pr"_L1, u"ci"_s);
    json.insert("background"_L1, true);
    json.insert("offers_archive"_L1, true);
    json.insert("running_subagents"_L1, 2);
    json.insert("needs"_L1, QJsonObject{{"reason"_L1, "question"_L1}});
    json.insert("tokens"_L1, QJsonObject{{"input"_L1, 5}});
    json.insert("pr_urls"_L1, QJsonArray{"https://github.com/example/shop/pull/4"_L1});
    json.insert("cache"_L1, QJsonObject{{"until"_L1, "2026-12-18T11:30:00.000Z"_L1}});
    json.insert("subagent_task"_L1, u"x"_s);
    json.insert("subagent_effort"_L1, u"x"_s); // of no subagent
    json.insert("prompt"_L1, u"a secret that Watcher should never have sent"_s);
    const auto event = Event::fromJson(json);
    QVERIFY(event);
    QCOMPARE(event->toJson(), minimal(u"turn.start"_s));

    json = minimal(u"turn.end"_s);
    json.insert("own"_L1, true);
    json.insert("for_report"_L1, true);
    QCOMPARE(Event::fromJson(json)->toJson(), minimal(u"turn.end"_s));
}

// M20: how many subagents still run at a turn's end, within reason.
void EventTest::boundsTheRunningSubagents()
{
    const auto read = [](const QJsonValue &value) {
        QJsonObject json = minimal(u"turn.end"_s);
        json.insert("running_subagents"_L1, value);
        return Event::fromJson(json)->runningSubagents;
    };
    QCOMPARE(read(0), 0);
    QCOMPARE(read(3), 3);
    QCOMPARE(read(-2), 0);
    QCOMPARE(read(100000), 100); // more is a mistake
    QVERIFY(!read(u"3"_s));
    QVERIFY(!read(QJsonValue()));
}

void EventTest::cleansTexts()
{
    QJsonObject json = minimal(u"input.required"_s);
    json.insert("title"_L1, u"Add\na cart "_s + QString(100, u'x'));
    json.insert("title_source"_L1, u"prompt"_s);
    json.insert("needs"_L1, QJsonObject{{"message"_L1, QString(400, u'?')}});
    const auto event = Event::fromJson(json);
    QVERIFY(event);
    QCOMPARE(event->title.size(), kMaxTitle);
    QVERIFY(event->title.startsWith("Add a cart x"_L1));
    QVERIFY(event->needs);
    QCOMPARE(event->needs->reason, u"other"_s);
    QCOMPARE(event->needs->message.size(), kMaxLine);
    // A title without its source says nothing.
    json.remove("title_source"_L1);
    QCOMPARE(Event::fromJson(json)->title, QString());
}

void EventTest::keepsOnlyPullRequests()
{
    QJsonArray urls{"https://example.test/"_L1, 5, "https://github.com/example/shop/pull/1"_L1,
                    "https://github.com/example/shop/pull/1"_L1};
    for (int i = 2; i < 10; ++i)
        urls.append(u"https://github.com/example/shop/pull/%1"_s.arg(i));
    const auto event = Event::fromJson(with(minimal(u"pr.link"_s), "pr_urls"_L1, urls));
    QVERIFY(event);
    QCOMPARE(event->prUrls.size(), 5);
    QCOMPARE(event->prUrls.first(), u"https://github.com/example/shop/pull/1"_s);
    QCOMPARE(event->prUrls.last(), u"https://github.com/example/shop/pull/5"_s);
}

void EventTest::keepsOnlyPushes()
{
    const auto push = [](const char *repo, const char *branch, const char *sha) {
        return QJsonObject{{"repo"_L1, QLatin1StringView(repo)},
                           {"branch"_L1, QLatin1StringView(branch)},
                           {"sha"_L1, QLatin1StringView(sha)}};
    };
    const QJsonArray pushes{push("github.com/example/shop", "main", "99d072e"),
                            push("github.com/example/shop", "main", "99d072e"),
                            push("github.com/example/shop", "a b", "99d072e"),
                            push("github.com", "main", "99d072e"),
                            push("github.com/example/shop", "cart", "no hash"),
                            5};
    auto event = Event::fromJson(with(minimal(u"tool.end"_s), "pushes"_L1, pushes));
    QVERIFY(event);
    QCOMPARE(event->pushes,
             (QList<BranchPush>{{u"github.com/example/shop"_s, u"main"_s, u"99d072e"_s},
                                {u"github.com/example/shop"_s, u"cart"_s, {}}}));
    QCOMPARE(Event::fromJson(event->toJson())->pushes, event->pushes);
    event = Event::fromJson(with(minimal(u"turn.end"_s), "pushes"_L1, pushes));
    QVERIFY(event && event->pushes.isEmpty());
}

void EventTest::keepsOnlyTags()
{
    const auto tag = [](const char *repo, const char *name) {
        return QJsonObject{{"repo"_L1, QLatin1StringView(repo)},
                           {"name"_L1, QLatin1StringView(name)}};
    };
    QJsonArray tags{tag("github.com/example/shop", "v1.0.0"),
                    tag("github.com/example/shop", "v1.0.0"), tag("github.com/example/shop", "-rf"),
                    tag("github.com", "v1.0.0"), 5};
    for (int i = 1; i < 10; ++i)
        tags.append(tag("gitlab.example/team/shop", qPrintable(u"v1.0.%1"_s.arg(i))));
    auto event = Event::fromJson(with(minimal(u"tool.end"_s), "tags"_L1, tags));
    QVERIFY(event);
    QCOMPARE(event->tags.size(), 5);
    QCOMPARE(event->tags.first(), (TagLink{u"github.com/example/shop"_s, u"v1.0.0"_s}));
    QCOMPARE(event->tags.last().name, u"v1.0.4"_s);
    event = Event::fromJson(with(minimal(u"turn.end"_s), "tags"_L1, tags));
    QVERIFY(event && event->tags.isEmpty());
}

void EventTest::namesTags_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<bool>("is");
    QTest::newRow("a version") << u"v1.7.0"_s << true;
    QTest::newRow("a candidate") << u"v2.0.0-rc.1"_s << true;
    QTest::newRow("with a folder") << u"cli/v0.3.1"_s << true;
    QTest::newRow("build data") << u"1.2.3+build.7"_s << true;
    QTest::newRow("empty") << QString() << false;
    QTest::newRow("an option") << u"-v1"_s << false;
    QTest::newRow("dots") << u"v1..2"_s << false;
    QTest::newRow("a space") << u"v1 2"_s << false;
    QTest::newRow("a query") << u"v1?x=1"_s << false;
    QTest::newRow("a lock") << u"v1.lock"_s << false;
    QTest::newRow("a hidden part") << u"cli/.v1"_s << false;
    QTest::newRow("too long") << QString(101, u'a') << false;
}

void EventTest::namesTags()
{
    QFETCH(QString, name);
    QFETCH(bool, is);
    QCOMPARE(isTagName(name), is);
}

void EventTest::cleansTheWaitOnCi_data()
{
    QTest::addColumn<QString>("wait");
    QTest::addColumn<QString>("expected");
    QTest::newRow("none") << u""_s << u""_s;
    QTest::newRow("a pull request") << u"https://github.com/example/shop/pull/4"_s
                                    << u"https://github.com/example/shop/pull/4"_s;
    QTest::newRow("not known") << u"ci"_s << u"ci"_s;
    QTest::newRow("a run") << u"run"_s << u"run"_s;
    QTest::newRow("something else") << u"https://example.test/"_s << u"ci"_s;
}

void EventTest::cleansTheWaitOnCi()
{
    QFETCH(const QString, wait);
    const auto event = Event::fromJson(with(minimal(u"turn.end"_s), "wait_pr"_L1, wait));
    QVERIFY(event);
    QTEST(event->waitPr, "expected");
}

void EventTest::tellsNoRepositoriesFromNotSaid()
{
    QVERIFY(!Event::fromJson(minimal())->repos);
    const auto none = Event::fromJson(with(minimal(), "repos"_L1, QJsonArray()));
    QVERIFY(none->repos);
    QVERIFY(none->repos->isEmpty());
    QVERIFY(none->toJson().contains("repos"_L1));
}

void EventTest::cleansTasks()
{
    QVERIFY(!Event::fromJson(minimal())->tasks);
    QVERIFY(Event::fromJson(with(minimal(), "tasks"_L1, QJsonArray()))->tasks);
    QJsonArray tasks{QJsonObject{{"text"_L1, "a\n b"_L1}, {"status"_L1, "someday"_L1}},
                     QJsonObject(), "c"_L1,
                     QJsonObject{{"text"_L1, QString(500, u'x')}, {"status"_L1, "completed"_L1}}};
    const auto read = Event::fromJson(with(minimal(), "tasks"_L1, tasks))->tasks;
    QVERIFY(read);
    QCOMPARE(read->size(), 2);
    QCOMPARE(read->first().text, u"a b"_s);
    QCOMPARE(read->first().status, Task::Status::Pending);
    QCOMPARE(read->last().text.size(), kMaxTask);
    const QJsonArray failed{QJsonObject{{"text"_L1, "a"_L1}, {"status"_L1, "failed"_L1}}};
    const auto over = Event::fromJson(with(minimal(), "tasks"_L1, failed))->tasks;
    QCOMPARE(over->first().status, Task::Status::Failed);
    QCOMPARE(over->first().toJson().value("status"_L1), QJsonValue("failed"_L1));
    QCOMPARE(completedTasks(*over), 0);
    QVERIFY(isOver(*over));
    const QJsonValue first = tasks.first();
    for (int i = 0; i < 100; ++i)
        tasks.append(first);
    QCOMPARE(Event::fromJson(with(minimal(), "tasks"_L1, tasks))->tasks->size(), kMaxTasks);
    const QJsonObject link = with(minimal(u"pr.link"_s), "pr_urls"_L1,
                                  QJsonArray{"https://github.com/example/shop/pull/4"_L1});
    QVERIFY(!Event::fromJson(with(link, "tasks"_L1, tasks))->tasks);
}

// Which ones are known: tests/cases/link.json.
void EventTest::opensOnlyKnownLinks()
{
    const QJsonObject links{{"web"_L1, "http://claude.ai/code/session_01AB"_L1},
                            {"app"_L1, "claude://code/new?q=hello"_L1},
                            {"local"_L1, "claude://claude.ai/epitaxy/local_"_L1}};
    const auto event = Event::fromJson(with(minimal(), "open"_L1, links));
    QVERIFY(event && event->open);
    QVERIFY(event->open->isEmpty());
}

void EventTest::agentDataNeverTakesAFieldsPlace()
{
    QJsonObject json = minimal();
    json.insert("agent"_L1, u"machine"_s);
    const auto event = Event::fromJson(json);
    QVERIFY(event);
    QVERIFY(event->agentData.isEmpty());
    Event odd = *event;
    odd.agentData = {{"x"_L1, 1}};
    QCOMPARE(odd.toJson().value("machine"_L1).toString(), u"laptop"_s);
}

void EventTest::dropsTooMuchAgentData()
{
    const auto event =
        Event::fromJson(with(minimal(), "claude"_L1, QJsonObject{{"x"_L1, QString(5000, u'x')}}));
    QVERIFY(event);
    QVERIFY(event->agentData.isEmpty());
}

void EventTest::ordersASession()
{
    const auto make = [](EventType type, const QString &id, Time time) {
        Event event;
        event.type = type;
        event.id = id;
        event.time = time;
        return event;
    };
    const Time time = timeFromText(u"2026-12-18T10:30:00Z");
    const Event start = make(EventType::SessionStart, u"z"_s, time);
    const Event turn = make(EventType::TurnStart, u"y"_s, time);
    const Event end = make(EventType::SessionEnd, u"a"_s, time);
    const Event later = make(EventType::SessionStart, u"a"_s, time + 1ms);
    QVERIFY(happenedBefore(start, turn));
    QVERIFY(happenedBefore(turn, end));
    QVERIFY(happenedBefore(end, later));
    QVERIFY(!happenedBefore(turn, start));
    QVERIFY(!happenedBefore(turn, turn));
    QVERIFY(happenedBefore(make(EventType::ToolEnd, u"a"_s, time),
                           make(EventType::ToolEnd, u"b"_s, time)));
}

void EventTest::namesEveryOrigin()
{
    for (int i = 1; i <= static_cast<int>(EventOrigin::Liveness); ++i) {
        const auto origin = static_cast<EventOrigin>(i);
        QVERIFY2(!toText(origin).isEmpty(), QByteArray::number(i));
        QCOMPARE(eventOriginFromText(toText(origin)), origin);
    }
    QCOMPARE(toText(EventOrigin::NotSaid), QString());
}

// From a newer Watcher, or a broken one: never a reason to refuse an event.
void EventTest::toleratesOddOrigins()
{
    QJsonObject json = minimal();
    for (const QJsonValue &odd : {QJsonValue(u"telepathy"_s), QJsonValue(5), QJsonValue()}) {
        json.insert("origin"_L1, odd);
        json.insert("confidence"_L1, odd);
        json.insert("capabilities"_L1, odd);
        json.insert("worry_after_ms"_L1, odd);
        const auto event = Event::fromJson(json);
        QVERIFY(event);
        QCOMPARE(event->toJson(), minimal());
    }
}

void EventTest::boundsTheWorry_data()
{
    QTest::addColumn<QString>("type");
    QTest::addColumn<QJsonValue>("value");
    QTest::addColumn<qint64>("expected");
    QTest::newRow("as it is") << u"tool.start"_s << QJsonValue(8000) << qint64(8000);
    QTest::newRow("too short") << u"tool.start"_s << QJsonValue(1) << qint64(1000);
    QTest::newRow("too long") << u"tool.start"_s << QJsonValue(qint64(1) << 60) << qint64(3600000);
    QTest::newRow("negative") << u"tool.start"_s << QJsonValue(-5) << qint64(0);
    QTest::newRow("no number") << u"tool.start"_s << QJsonValue(u"8s"_s) << qint64(0);
    QTest::newRow("another type") << u"tool.end"_s << QJsonValue(8000) << qint64(0);
}

void EventTest::boundsTheWorry()
{
    QFETCH(const QString, type);
    QFETCH(const QJsonValue, value);
    const auto event = Event::fromJson(with(minimal(type), "worry_after_ms"_L1, value));
    QVERIFY(event);
    QTEST(qint64(event->worryAfter.count()), "expected");
}

void EventTest::readsCapabilities()
{
    // What is not said, or not known here, is as for an agent that reports everything.
    const QJsonObject said{{"needs"_L1, QJsonObject{{"approval"_L1, "sometimes"_L1}}},
                           {"tokens"_L1, 7},
                           {"context_window"_L1, false},
                           {"title"_L1, QString(500, u'x')},
                           {"new"_L1, true}};
    const auto event = Event::fromJson(with(minimal(), "capabilities"_L1, said));
    QVERIFY(event && event->capabilities);
    Capabilities expected;
    expected.contextWindow = false;
    expected.title = QString(100, u'x');
    QCOMPARE(event->capabilities->toJson(), expected.toJson());
    QVERIFY(Event::fromJson(with(minimal(), "capabilities"_L1, QJsonObject()))->capabilities ==
            Capabilities());
    QVERIFY(!Event::fromJson(minimal())->capabilities);
}

QTEST_GUILESS_MAIN(EventTest)
#include "tst_event.moc"
