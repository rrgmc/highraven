#include "QueueFixture.h"
#include "support/Wait.h"
#include "watcher/ClaudeMod.h"
#include "watcher/SessionCommand.h"
#include "watcher/SessionQueues.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSemaphore>
#include <QSignalSpy>

#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// Whatever is not to happen in a test has this much time not to happen.
constexpr auto kNever = 60s;

// A line of a transcript: a reply that read `input` tokens and wrote `output`.
QByteArray replyLine(const char *id, int input, int output)
{
    return QByteArray(R"({"message":{"model":"claude-x","id":")") + id +
           R"(","type":"message","role":"assistant","content":[],"usage":{"input_tokens":)" +
           QByteArray::number(input) + R"(,"output_tokens":)" + QByteArray::number(output) +
           R"(}},"type":"assistant"})" + "\n";
}

} // namespace

class SessionQueuesTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void inTheOrderTheyCame();
    void sessionsGoOnBesideEachOther();
    void gitThatHangs();
    void saysWhereItWorks();
    void forgetsWhatWasDeleted();
    void holdsATurnsEnd();
    void holdsNoLongerThanNeeded();
    void aQuestionCanWaitForWork();
    void anOfferToArchiveIsNoQuestion();
    void saysWhatRunsWithoutAQuestion();
    void aWatchWaitsOnCi();
    void namesWhatIsPushed();
    void theHoldEnds();
    void subagentsToolsHoldNothing();
    void waitsForTheLastReply();
    void waitsNotForEver();
    void readsNoTranscriptElsewhere();
    void countsSubagents();
    void theEffortIsTheSessionsOwn();
    void theModsDetails();
    void theModsReports();
    void theModsSummaries();
    void findsWhereToOpenIt();
    void saysWhetherItIsInATerminal();
    void heartbeatsStayHere();
    void anEndForgets();
    void theSkillsReply();
    void theProgressSkillsReply();
    void theirSchedule();
    void theirPause_data();
    void theirPause();
    void milestones();
    void theSkillsCommand();
    void theSkillWithoutItsName();
    void theAccountStays();
    void commandsOfUnknownSessions();
    void theSameEventAgain();
    void followsTheTasks();
    void dropsTheTasksOfAResumedSession();
    void saysWhatItCannotRead();
    void aTranscriptWithoutReplies();
    void aQueueThatIsFull();
    void manyAtOnce();

private:
    void start(SessionQueues::Options options);
    void take(const HandOver &event) { m_queues->take(event); }
    bool isDone() { return m_queues->isIdle(); }

    std::unique_ptr<QueueFixture> m_fixture;
    std::unique_ptr<SessionQueues> m_queues;
    QStringList m_handled;
    SessionQueues::Options m_options;
};

void SessionQueuesTest::init()
{
    m_queues.reset();
    m_fixture = std::make_unique<QueueFixture>();
    m_handled.clear();
    m_options = {};
    m_options.hold = 20ms;
    m_options.askForRemote = [](const QString &) { return std::optional(QString()); };
    start(m_options);
}

void SessionQueuesTest::start(SessionQueues::Options options)
{
    m_queues =
        std::make_unique<SessionQueues>(m_fixture->paths, m_fixture->config, m_fixture->cache,
                                        m_fixture->sink, nullptr, &m_fixture->accounts, options);
    m_queues->setHandled([this](const QString &id) { m_handled.append(id); });
}

void SessionQueuesTest::inTheOrderTheyCame()
{
    const QSignalSpy idle(m_queues.get(), &SessionQueues::becameIdle);
    take(hook(1, u"SessionStart"_s));
    take(hook(2, u"UserPromptSubmit"_s, {{"prompt"_L1, "Fix it"_L1}}));
    take(hook(3, u"PermissionRequest"_s, {{"tool_name"_L1, "Bash"_L1}}));
    take(hook(4, u"PostToolUse"_s, {{"tool_name"_L1, "Bash"_L1}}));
    take(hook(5, u"Notification"_s)); // says nothing, and is done all the same
    take(hook(6, u"Stop"_s));
    QVERIFY(!m_queues->isIdle());
    QTRY_COMPARE(idle.size(), 1);
    QCOMPARE(m_fixture->sink.types(),
             u"session.start turn.start input.required tool.end turn.end"_s);
    m_handled.sort();
    QCOMPARE(m_handled.size(), 6);
    const Event &prompt = m_fixture->sink.events[1];
    QCOMPARE(prompt.machine, u"laptop"_s);
    QCOMPARE(prompt.accountPlace, u"~/.claude"_s);
    QVERIFY(!prompt.accountId.isEmpty());
    QCOMPARE(prompt.title, u"Fix it"_s);
}

void SessionQueuesTest::sessionsGoOnBesideEachOther()
{
    const auto gate = std::make_shared<QSemaphore>();
    m_options.gitLimit = kNever;
    m_options.askForRemote = [gate](const QString &folder) {
        if (folder.endsWith("slow"_L1))
            gate->acquire();
        return std::optional(QString());
    };
    start(m_options);
    take(hook(1, u"SessionStart"_s, {{"cwd"_L1, m_fixture->at(u"slow"_s)}}));
    take(hook(2, u"SessionStart"_s, {{"cwd"_L1, m_fixture->at(u"fast"_s)}}, u"s2"_s));
    take(hook(3, u"UserPromptSubmit"_s, {}, u"s2"_s));
    take(hook(4, u"UserPromptSubmit"_s));
    QTRY_COMPARE(m_fixture->sink.types(u"s2"_s), u"session.start turn.start"_s);
    QCOMPARE(m_fixture->sink.types(), QString());
    QCOMPARE(m_queues->count(), 2);
    gate->release();
    QTRY_VERIFY(isDone());
    QCOMPARE(m_fixture->sink.types(), u"session.start turn.start"_s);
}

void SessionQueuesTest::gitThatHangs()
{
    const auto gate = std::make_shared<QSemaphore>();
    m_options.gitLimit = 20ms;
    m_options.askForRemote = [gate](const QString &) {
        gate->acquire();
        return std::optional(u"https://github.com/example/shop"_s);
    };
    start(m_options);
    const QJsonObject where{{"cwd"_L1, m_fixture->at(u"shop"_s)}};
    take(hook(1, u"SessionStart"_s, where));
    QTRY_COMPARE(m_fixture->sink.events.size(), 1);
    QCOMPARE(m_fixture->sink.events[0].project, QString());
    take(hook(2, u"UserPromptSubmit"_s, where)); // and it is not asked again at once
    QTRY_COMPARE(m_fixture->sink.events.size(), 2);
    QCOMPARE(gate->available(), 0);
    m_queues.reset(); // with git still hanging
    gate->release();
}

void SessionQueuesTest::saysWhereItWorks()
{
    const QString commit(40, u'a');
    for (const char *name : {"shop", "tools"}) {
        const QString git = QString::fromLatin1(name) + u"/.git/"_s;
        m_fixture->write(git + u"HEAD"_s, "ref: refs/heads/main\n");
        m_fixture->write(git + u"refs/heads/main"_s, commit.toLatin1() + '\n');
    }
    m_options.askForRemote = [](const QString &folder) {
        return std::optional(u"https://github.com/example/"_s + QFileInfo(folder).fileName());
    };
    start(m_options);
    const QString shop = m_fixture->at(u"shop"_s);
    take(hook(1, u"UserPromptSubmit"_s, {{"cwd"_L1, shop}}));
    take(hook(2, u"PostToolUse"_s,
              {{"cwd"_L1, shop},
               {"tool_name"_L1, "Edit"_L1},
               {"tool_input"_L1, QJsonObject{{"file_path"_L1, m_fixture->at(u"tools/a.txt"_s)}}}}));
    QTRY_COMPARE(m_fixture->sink.events.size(), 2);
    const Event &first = m_fixture->sink.events[0];
    QCOMPARE(first.project, u"example/shop"_s);
    const Event &second = m_fixture->sink.events[1];
    QVERIFY(second.repos);
    const auto tools =
        std::find_if(second.repos->cbegin(), second.repos->cend(),
                     [](const Repo &repo) { return repo.repo == "github.com/example/tools"_L1; });
    QVERIFY(tools != second.repos->cend());
    QCOMPARE(tools->branch, u"main"_s);
    QCOMPARE(tools->headSha, commit);
    QCOMPARE(tools->dir, u"tools"_s); // no path to it
    QVERIFY(!tools->isWorktree);

    m_fixture->write(u"shop/.claude/worktrees/tree/.git"_s,
                     "gitdir: ../../../.git/worktrees/tree\n");
    m_fixture->write(u"shop/.git/worktrees/tree/HEAD"_s, "ref: refs/heads/cart\n");
    m_fixture->write(u"shop/.git/worktrees/tree/commondir"_s, "../..\n");
    const QString tree = m_fixture->at(u"shop/.claude/worktrees/tree"_s);
    take(hook(3, u"UserPromptSubmit"_s, {{"cwd"_L1, tree}})); // the shell only went there
    QTRY_COMPARE(m_fixture->sink.events.size(), 3);
    QCOMPARE(m_fixture->sink.events[2].repos.value_or(QList<Repo>()).size(), 2);
    take(hook(4, u"PostToolUse"_s,
              {{"cwd"_L1, tree},
               {"tool_name"_L1, "EnterWorktree"_L1},
               {"tool_input"_L1, QJsonObject{{"name"_L1, "tree"_L1}}}}));
    QTRY_COMPARE(m_fixture->sink.events.size(), 4);
    const QList<Repo> moved = m_fixture->sink.events[3].repos.value_or(QList<Repo>());
    QCOMPARE(moved.size(), 3);
    QStringList folders;
    for (const Repo &repo : moved) {
        folders.append(repo.dir); // the main checkout holds the folder too, but is not "."
        QCOMPARE(repo.isWorktree, repo.dir == "."_L1);
    }
    folders.sort();
    QCOMPARE(folders, (QStringList{u"."_s, u"shop"_s, u"tools"_s}));
}

// A worktree is deleted once its work is merged.
void SessionQueuesTest::forgetsWhatWasDeleted()
{
    const QString tree = u"shop/.claude/worktrees/fix"_s;
    m_fixture->write(u"shop/.git/HEAD"_s, "ref: refs/heads/main\n");
    m_fixture->write(tree + u"/.git"_s, "gitdir: nowhere\n"); // there, but not to be read
    const QString shop = m_fixture->at(u"shop"_s);
    const auto edit = [&](int number, const QString &file) {
        take(hook(number, u"PostToolUse"_s,
                  {{"cwd"_L1, shop},
                   {"tool_name"_L1, "Edit"_L1},
                   {"tool_input"_L1, QJsonObject{{"file_path"_L1, m_fixture->at(file)}}}}));
    };
    const auto folders = [&] {
        QStringList folders;
        for (const Repo &repo : m_fixture->sink.events.last().repos.value_or(QList<Repo>()))
            folders.append(repo.dir);
        folders.sort();
        return folders;
    };
    edit(1, tree + u"/a.txt"_s);
    QTRY_COMPARE(m_fixture->sink.events.size(), 1);
    QCOMPARE(folders(), (QStringList{u"."_s, u".claude/worktrees/fix"_s}));
    take(hook(2, u"UserPromptSubmit"_s, {{"cwd"_L1, shop}}));
    QTRY_COMPARE(m_fixture->sink.events.size(), 2);
    QCOMPARE(folders(), (QStringList{u"."_s, u".claude/worktrees/fix"_s}));
    QVERIFY(QDir(m_fixture->at(tree)).removeRecursively());
    edit(3, u"shop/b.txt"_s);
    QTRY_COMPARE(m_fixture->sink.events.size(), 3);
    QCOMPARE(folders(), QStringList{u"."_s});
}

// The end of the turn's last tool call comes a moment after the turn's end, with the question that
// the turn ends in.
void SessionQueuesTest::holdsATurnsEnd()
{
    m_options.hold = 300ms;
    start(m_options);
    take(hook(1, u"UserPromptSubmit"_s, {}, u"s1-of-many"_s));
    take(hook(2, u"Stop"_s, {{"last_assistant_message"_L1, "Ready."_L1}}, u"s1-of-many"_s,
              kMorning.addMSecs(100)));
    QTRY_COMPARE(m_handled.size(), 1);
    QTest::ignoreMessage(
        QtInfoMsg,
        QRegularExpression(u"s1-of-ma: a turn's end was held; the end of "
                           "mcp__ccd_turn__wrap_up arrived \\d+ ms after it and goes first"_s));
    take(hook(3, u"PostToolUse"_s,
              {{"tool_name"_L1, "mcp__ccd_turn__wrap_up"_L1},
               {"tool_input"_L1, QJsonObject{{"ask"_L1, "Merge it?"_L1}}}},
              u"s1-of-many"_s, kMorning.addMSecs(130)));
    QTRY_VERIFY(isDone());
    QCOMPARE(m_handled.last(), u"00000000000000000000000000000002"_s);
    const Event end = m_fixture->sink.events.last();
    QCOMPARE(end.type, EventType::TurnEnd);
    QVERIFY(end.needs);
    QCOMPARE(end.needs->message, u"Merge it?"_s);
    // So that the collector, which goes by the time, does not see it work again.
    QCOMPARE(end.time, timeFromText(u"2026-12-18T09:00:00.130Z"));
}

void SessionQueuesTest::anOfferToArchiveIsNoQuestion()
{
    const auto endOf = [&](int from, const QJsonArray &actions) {
        take(hook(from, u"UserPromptSubmit"_s, {}, u"s1"_s, kMorning.addSecs(from)));
        take(hook(from + 1, u"PostToolUse"_s,
                  {{"tool_name"_L1, "mcp__ccd_turn__wrap_up"_L1},
                   {"tool_input"_L1,
                    QJsonObject{{"ask"_L1, "Archive this session?"_L1}, {"actions"_L1, actions}}}},
                  u"s1"_s, kMorning.addSecs(from + 1)));
        // The reply ends with the same words.
        take(hook(from + 2, u"Stop"_s,
                  {{"last_assistant_message"_L1, "It is merged.\n\nArchive this session?"_L1}},
                  u"s1"_s, kMorning.addSecs(from + 2)));
    };
    const auto isOver = [&](int count) {
        return isDone() && std::ranges::count(m_fixture->sink.events, EventType::TurnEnd,
                                              &Event::type) == count;
    };
    endOf(1, {QJsonObject{{"action"_L1, "archive"_L1}}});
    QTRY_VERIFY(isOver(1));
    QVERIFY(m_fixture->sink.events.last().offersArchive);
    QVERIFY(!m_fixture->sink.events.last().needs);

    // An action that is not known leaves a question, as before.
    endOf(4, {QJsonObject{{"action"_L1, "put_away"_L1}}});
    QTRY_VERIFY(isOver(2));
    QVERIFY(!m_fixture->sink.events.last().offersArchive);
    QCOMPARE(m_fixture->sink.events.last().needs->message, u"Archive this session?"_s);
    QCOMPARE(m_fixture->sink.events.last().needs->options, QStringList{u"Put away"_s});
}

void SessionQueuesTest::aQuestionCanWaitForWork()
{
    const QJsonArray tasks{QJsonObject{{"type"_L1, "shell"_L1}, {"status"_L1, "running"_L1}}};
    const auto endOf = [&](const QString &session, const QJsonObject &asked, const QString &reply) {
        take(hook(1, u"UserPromptSubmit"_s, {}, session));
        take(hook(2, u"PostToolUse"_s,
                  {{"tool_name"_L1, "mcp__ccd_turn__wrap_up"_L1}, {"tool_input"_L1, asked}},
                  session, kMorning.addSecs(1)));
        take(hook(3, u"Stop"_s,
                  {{"last_assistant_message"_L1, reply}, {"background_tasks"_L1, tasks}}, session,
                  kMorning.addSecs(2)));
    };
    const auto last = [&] { return m_fixture->sink.events.last(); };
    endOf(u"s1"_s, {{"ask"_L1, "Merge it?"_L1}}, u"Done."_s);
    QTRY_VERIFY(isDone() && last().type == EventType::TurnEnd && last().sessionId == u"s1"_s);
    QVERIFY(last().needs->canWait);
    QVERIFY(last().background);
    QVERIFY(last().confidence == Confidence::Announced);

    endOf(u"s2"_s, {{"ask"_L1, "Merge it?"_L1}, {"blocked"_L1, true}}, u"Done."_s);
    QTRY_VERIFY(isDone() && last().type == EventType::TurnEnd && last().sessionId == u"s2"_s);
    QVERIFY(!last().needs->canWait);
    QVERIFY(last().background); // what runs is said with any question (M20)

    // Only the reply asks, so it is a guess.
    endOf(u"s3"_s, {{"recap"_L1, "Done."_L1}}, u"Done. Shall I merge it?"_s);
    QTRY_VERIFY(isDone() && last().type == EventType::TurnEnd && last().sessionId == u"s3"_s);
    QCOMPARE(last().needs->message, u"Shall I merge it?"_s);
    QCOMPARE(last().needs->reason, u"question"_s);
    QVERIFY(last().origin == EventOrigin::Text);
    QVERIFY(last().confidence == Confidence::Inferred);
    QVERIFY(last().needs->canWait);
    QVERIFY(last().background);
}

// M20: at every turn's end, what still runs, also without a question. The collector lets a server
// that never ends go quiet after its limit.
void SessionQueuesTest::saysWhatRunsWithoutAQuestion()
{
    const auto endOf = [&](const QString &session, const QJsonArray &tasks) {
        take(hook(1, u"UserPromptSubmit"_s, {}, session));
        take(hook(2, u"Stop"_s,
                  {{"last_assistant_message"_L1, "Done."_L1}, {"background_tasks"_L1, tasks}},
                  session, kMorning.addSecs(2)));
    };
    const auto last = [&] { return m_fixture->sink.events.last(); };
    endOf(u"s4"_s, {QJsonObject{{"id"_L1, "b1"_L1},
                                {"type"_L1, "shell"_L1},
                                {"status"_L1, "running"_L1},
                                {"command"_L1, "npm run dev"_L1},
                                {"description"_L1, "the dev server"_L1}},
                    QJsonObject{{"id"_L1, "a1"_L1},
                                {"type"_L1, "subagent"_L1},
                                {"status"_L1, "running"_L1},
                                {"agent_type"_L1, "Explore"_L1}}});
    QTRY_VERIFY(isDone() && last().type == EventType::TurnEnd && last().sessionId == u"s4"_s);
    QVERIFY(!last().needs);
    QVERIFY(last().background);
    QCOMPARE(last().runningSubagents, 1);
    // Nothing else of the list leaves the machine.
    const QByteArray sent = QJsonDocument(last().toJson()).toJson();
    QVERIFY(!sent.contains("npm run dev"));
    QVERIFY(!sent.contains("dev server"));
    QVERIFY(!sent.contains("Explore"));

    endOf(u"s5"_s, {});
    QTRY_VERIFY(isDone() && last().type == EventType::TurnEnd && last().sessionId == u"s5"_s);
    QVERIFY(!last().background);
    QCOMPARE(last().runningSubagents, 0);
}

void SessionQueuesTest::namesWhatIsPushed()
{
    m_fixture->write(u"shop/.git/HEAD"_s, "ref: refs/heads/main\n");
    m_options.askForRemote = [](const QString &folder) {
        return std::optional(u"git@github.com:example/"_s + QFileInfo(folder).fileName() +
                             u".git"_s);
    };
    start(m_options); // whose tool ends are throttled, which a push must pass
    const QString shop = m_fixture->at(u"shop"_s);
    const auto bash = [&](int id, const char *command) {
        take(hook(id, u"PostToolUse"_s,
                  {{"cwd"_L1, shop},
                   {"tool_name"_L1, "Bash"_L1},
                   {"tool_input"_L1, QJsonObject{{"command"_L1, QLatin1StringView(command)}}}},
                  u"s1"_s, kMorning.addSecs(id)));
    };
    take(hook(1, u"UserPromptSubmit"_s, {{"cwd"_L1, shop}}));
    bash(2, "git status");
    bash(3, "git status");
    bash(4, "git tag -a v1.7.0 -m v1.7.0 && git push -q origin v1.7.0");
    bash(5, "git push -q origin HEAD:main");
    QTRY_VERIFY(isDone() && m_handled.size() == 5);
    QCOMPARE(m_fixture->sink.types(), u"turn.start tool.end tool.end"_s); // only the pushes
    const Event &pushed = m_fixture->sink.events.at(1);
    QCOMPARE(pushed.type, EventType::ToolEnd);
    QCOMPARE(pushed.tags, (QList<TagLink>{{u"github.com/example/shop"_s, u"v1.7.0"_s}}));
    QCOMPARE(Event::fromJson(pushed.toJson())->tags, pushed.tags);
    QVERIFY(pushed.pushes.isEmpty());
    const Event &landed = m_fixture->sink.events.last();
    QVERIFY(landed.tags.isEmpty());
    QCOMPARE(landed.pushes, (QList<BranchPush>{{u"github.com/example/shop"_s, u"main"_s, {}}}));
}

void SessionQueuesTest::aWatchWaitsOnCi()
{
    const auto endOf = [&](const QString &session, const QJsonArray &tasks) {
        take(hook(1, u"UserPromptSubmit"_s, {}, session));
        take(hook(2, u"Stop"_s,
                  {{"last_assistant_message"_L1, "Waiting for the run."_L1},
                   {"background_tasks"_L1, tasks}},
                  session, kMorning.addSecs(1)));
    };
    const auto last = [&] { return m_fixture->sink.events.last(); };
    const auto task = [](const char *command) {
        return QJsonObject{{"type"_L1, "shell"_L1},
                           {"status"_L1, "running"_L1},
                           {"command"_L1, QLatin1StringView(command)}};
    };
    endOf(u"s1"_s, {task("gh run watch 7 --exit-status")});
    QTRY_VERIFY(isDone() && last().type == EventType::TurnEnd && last().sessionId == u"s1"_s);
    QCOMPARE(last().waitPr, u"run"_s);
    QVERIFY(!last().background);

    endOf(u"s2"_s, {task("gh pr checks 4 --watch"), task("gh run watch 7")});
    QTRY_VERIFY(isDone() && last().type == EventType::TurnEnd && last().sessionId == u"s2"_s);
    QCOMPARE(last().waitPr, u"ci"_s);

    endOf(u"s3"_s, {task("npm run dev")});
    QTRY_VERIFY(isDone() && last().type == EventType::TurnEnd && last().sessionId == u"s3"_s);
    QVERIFY(last().waitPr.isEmpty());
}

void SessionQueuesTest::holdsNoLongerThanNeeded()
{
    m_options.hold = kNever;
    start(m_options);
    take(hook(1, u"Stop"_s));
    take(hook(2, u"UserPromptSubmit"_s, {}, u"s1"_s, kMorning.addSecs(1)));
    take(hook(3, u"PostToolUse"_s, {}, u"s1"_s, kMorning.addSecs(2))); // of the next turn
    QTRY_COMPARE(m_handled.size(), 3);
    QCOMPARE(m_handled.first(), u"00000000000000000000000000000001"_s);
    QCOMPARE(m_fixture->sink.types(), u"turn.end turn.start"_s);
}

void SessionQueuesTest::theHoldEnds()
{
    take(hook(1, u"Stop"_s));
    QTRY_COMPARE(m_handled.size(), 1);
    take(hook(2, u"PostToolUse"_s, {}, u"s1"_s, kMorning.addSecs(5)));
    QTRY_COMPARE(m_fixture->sink.types(), u"turn.end tool.end"_s);
    QCOMPARE(m_fixture->sink.events[0].time, timeFromText(u"2026-12-18T09:00:00Z"));
}

void SessionQueuesTest::subagentsToolsHoldNothing()
{
    m_options.hold = 100ms;
    start(m_options);
    take(hook(1, u"Stop"_s));
    take(hook(2, u"PostToolUse"_s, {{"agent_id"_L1, "a1"_L1}}));
    QTRY_VERIFY(isDone());
    QCOMPARE(m_handled.first(), u"00000000000000000000000000000001"_s);
}

void SessionQueuesTest::waitsForTheLastReply()
{
    m_options.transcriptWait = kNever;
    start(m_options);
    m_fixture->write(u"t.jsonl"_s, replyLine("msg_a", 10, 1));
    const QJsonObject input{{"transcript_path"_L1, m_fixture->at(u"t.jsonl"_s)}};
    take(hook(1, u"Stop"_s, input));
    QTRY_VERIFY(isDone());
    QCOMPARE(m_fixture->sink.events[0].tokens->input, 10);
    QCOMPARE(m_fixture->sink.events[0].tokens->model, u"claude-x"_s);

    take(hook(2, u"UserPromptSubmit"_s, input));
    take(hook(3, u"Stop"_s, input));
    take(hook(4, u"SessionEnd"_s, {{"reason"_L1, "other"_L1}}));
    QTRY_COMPARE(m_fixture->sink.events.size(), 2);
    QTest::qWait(100);
    QCOMPARE(m_fixture->sink.events.size(), 2); // it waits, and so does what follows
    const QByteArray line = replyLine("msg_b", 25, 3);
    m_fixture->write(u"t.jsonl"_s, line.first(50), QIODevice::Append);
    QTest::qWait(60);
    QCOMPARE(m_fixture->sink.events.size(), 2);
    m_fixture->write(u"t.jsonl"_s, line.sliced(50), QIODevice::Append);
    QTRY_VERIFY(isDone());
    QCOMPARE(m_fixture->sink.types(), u"turn.end turn.start turn.end session.end"_s);
    const Tokens tokens = *m_fixture->sink.events[2].tokens;
    QCOMPARE(tokens.input, 35);
    QCOMPARE(tokens.output, 4);
    QCOMPARE(tokens.context, 25);
}

void SessionQueuesTest::waitsNotForEver()
{
    m_options.transcriptWait = 50ms;
    start(m_options);
    m_fixture->write(u"t.jsonl"_s, "{}\n");
    take(hook(1, u"Stop"_s, {{"transcript_path"_L1, m_fixture->at(u"t.jsonl"_s)}}));
    take(hook(2, u"Stop"_s, {{"transcript_path"_L1, m_fixture->at(u"missing.jsonl"_s)}}, u"s2"_s));
    QTRY_VERIFY(isDone());
    QCOMPARE(m_fixture->sink.types(), u"turn.end"_s);
    QCOMPARE(m_fixture->sink.types(u"s2"_s), u"turn.end"_s);
}

// A path to a device, which here leads to the file all the same (OutsideFiles.h).
void SessionQueuesTest::readsNoTranscriptElsewhere()
{
#ifndef Q_OS_WIN
    QSKIP("only Windows has other servers and devices in a path");
#endif
    m_options.transcriptWait = 0ms;
    start(m_options);
    m_fixture->write(u"t.jsonl"_s, replyLine("msg_a", 10, 1));
    const QString path = m_fixture->at(u"t.jsonl"_s);
    QVERIFY(QFile::exists(u"//./"_s + path));
    take(hook(1, u"Stop"_s, {{"transcript_path"_L1, u"//./"_s + path}}));
    take(hook(2, u"Stop"_s, {{"transcript_path"_L1, path}}, u"s2"_s));
    QTRY_VERIFY(isDone());
    QCOMPARE(m_fixture->sink.types(), u"turn.end"_s);
    for (const Event &event : std::as_const(m_fixture->sink.events))
        QCOMPARE(event.tokens.has_value(), event.sessionId == u"s2"_s);
}

void SessionQueuesTest::findsWhereToOpenIt()
{
    m_options.transcriptWait = kNever;
    start(m_options);
    const auto inApp = [this](int number, const QString &name) {
        HandOver event = hook(number, name, {{"transcript_path"_L1, m_fixture->at(u"t.jsonl"_s)}});
        event.appSession = u"local_1a"_s;
        return event;
    };
    const auto open = [this] { return *m_fixture->sink.events.last().open; };
    const QString web = u"https://claude.ai/code/session_01AB"_s;
    const QString local = u"claude://claude.ai/epitaxy/local_1a"_s;
    m_fixture->write(u"t.jsonl"_s,
                     R"({"type":"bridge-session","sessionId":"s1","bridgeSessionId":"cse_01AB"})"
                     "\n");
    take(inApp(1, u"UserPromptSubmit"_s));
    QTRY_VERIFY(isDone());
    QCOMPARE(open(), (OpenLinks{{}, {}, local})); // nothing has read the transcript yet

    // A question reads it, and does not wait for a reply.
    take(inApp(2, u"PermissionRequest"_s));
    QTRY_VERIFY(isDone());
    QCOMPARE(m_fixture->sink.types(), u"turn.start input.required"_s);
    QCOMPARE(open().web, web);
    QCOMPARE(open().local, local);
    QVERIFY(!m_fixture->sink.events.last().tokens);

    // Later events know it, until it is turned off.
    take(inApp(3, u"UserPromptSubmit"_s));
    QTRY_VERIFY(isDone());
    QCOMPARE(open().web, web);
    m_fixture->write(u"t.jsonl"_s,
                     R"({"type":"bridge-session","sessionId":"s1","bridgeSessionId":""})"
                     "\n" +
                         replyLine("msg_a", 10, 1),
                     QIODevice::Append);
    take(inApp(4, u"Stop"_s));
    QTRY_VERIFY(isDone());
    QCOMPARE(m_fixture->sink.events.last().tokens->input, 10);
    QCOMPARE(open(), (OpenLinks{{}, {}, local}));

    // In a terminal the hook itself says it, whatever the transcript once said.
    take(hook(5, u"UserPromptSubmit"_s));
    QTRY_VERIFY(isDone());
    QCOMPARE(open(), OpenLinks());
}

void SessionQueuesTest::saysWhetherItIsInATerminal()
{
    m_options.transcriptWait = 0ms;
    start(m_options);
    const auto below = [](HandOver event, const QString &agent, const QStringList &above) {
        event.processPlace = processPlace();
        event.processes = {{100, u"t"_s, agent}};
        for (const QString &program : above)
            event.processes.append({200, u"t"_s, program});
        return event;
    };
    const auto open = [this] { return m_fixture->sink.events.last().open; };
    const QStringList terminal{u"C:\\x\\WindowsTerminal.exe"_s};
    const OpenLinks shown{.web = {}, .app = {}, .local = {}, .terminal = true};
    const QString claude = u"C:\\x\\claude.exe"_s;
    take(below(hook(1, u"UserPromptSubmit"_s), claude, terminal));
    QTRY_VERIFY(isDone());
    QCOMPARE(open(), shown);
    // A hook that does not see the processes changes nothing, and neither does a restart.
    take(hook(2, u"Stop"_s));
    QTRY_VERIFY(isDone());
    QCOMPARE(open(), shown);
    QVERIFY(CachedSession::fromJson(m_fixture->cache.find(u"claude:s1"_s)->toJson()).inTerminal);
    // Resumed in the desktop app.
    take(below(hook(3, u"UserPromptSubmit"_s), claude, {u"C:\\x\\Claude_1\\Desktop.exe"_s}));
    QTRY_VERIFY(isDone());
    QCOMPARE(open(), OpenLinks());
    take(below(hook(4, u"UserPromptSubmit"_s), claude, terminal));
    take(hook(5, u"SessionEnd"_s));
    QTRY_VERIFY(isDone());
    QCOMPARE(open(), OpenLinks());

    // An agent without links says it as well, and says nothing without a terminal.
    const QString codex = u"C:\\x\\codex.exe"_s;
    take(below(codexHook(6, u"UserPromptSubmit"_s, {}, u"c1"_s), codex, terminal));
    QTRY_VERIFY(isDone());
    QCOMPARE(open(), shown);
    take(codexHook(7, u"SessionEnd"_s, {}, u"c1"_s));
    QTRY_VERIFY(isDone());
    QCOMPARE(open(), OpenLinks());
    take(codexHook(8, u"UserPromptSubmit"_s, {}, u"c2"_s));
    QTRY_VERIFY(isDone());
    QVERIFY(!open());
}

void SessionQueuesTest::countsSubagents()
{
    m_options.transcriptWait = 0ms;
    start(m_options);
    m_fixture->write(u"t.jsonl"_s, replyLine("msg_a", 10, 1));
    m_fixture->write(u"a1.jsonl"_s, replyLine("msg_s", 100, 5));
    take(hook(
        1, u"SubagentStop"_s,
        {{"agent_id"_L1, "a1"_L1}, {"agent_transcript_path"_L1, m_fixture->at(u"a1.jsonl"_s)}}));
    take(hook(2, u"Stop"_s, {{"transcript_path"_L1, m_fixture->at(u"t.jsonl"_s)}}));
    QTRY_VERIFY(isDone());
    QCOMPARE(m_fixture->sink.events[0].tokens->input, 100);
    QCOMPARE(m_fixture->sink.events[1].tokens->input, 110);
    QCOMPARE(m_fixture->sink.events[1].tokens->context, 10); // the session's own
}

void SessionQueuesTest::theEffortIsTheSessionsOwn()
{
    m_options.transcriptWait = 0ms;
    start(m_options);
    m_fixture->write(u"t.jsonl"_s, replyLine("msg_a", 10, 1));
    const auto with = [](const char *effort, QJsonObject input = {}) {
        input.insert("model"_L1, "claude-opus-5-6"_L1);
        if (*effort)
            input.insert("effort"_L1, QJsonObject{{"level"_L1, QLatin1StringView(effort)}});
        return input;
    };
    const QJsonObject end{{"transcript_path"_L1, m_fixture->at(u"t.jsonl"_s)}};
    take(hook(1, u"UserPromptSubmit"_s, {{"prompt"_L1, "Fix it"_L1}}));
    take(hook(2, u"SubagentStop"_s, with("high", {{"agent_id"_L1, "a1"_L1}})));
    take(hook(3, u"Stop"_s, with("medium", end)));
    QTRY_VERIFY(isDone());
    QCOMPARE(m_fixture->sink.types(), u"turn.start subagent.end turn.end"_s);
    QCOMPARE(m_fixture->sink.events[1].subagentEffort, u"high"_s);
    QCOMPARE(m_fixture->sink.events[2].tokens->effort, u"medium"_s);
    // A model without one says none.
    take(hook(4, u"Stop"_s, with("", end)));
    QTRY_VERIFY(isDone());
    QVERIFY(m_fixture->sink.events.last().tokens->effort.isEmpty());
}

// They go out beside the session's work, and take nothing along.
void SessionQueuesTest::theModsDetails()
{
    const QJsonObject cache{
        {"cache"_L1, QJsonObject{{"until"_L1, kMorning.addSecs(3600).toMSecsSinceEpoch()}}}};
    take(hook(1, kModDetails, cache)); // of a session that no hook told of
    QTRY_VERIFY(isDone());
    QVERIFY(m_fixture->sink.events.isEmpty());
    QVERIFY(!m_fixture->cache.find(u"claude:s1"_s));

    take(hook(2, u"UserPromptSubmit"_s, {{"prompt"_L1, "Fix it"_L1}}));
    take(hook(3, kModDetails, {{"agent_id"_L1, "a1"_L1}, {"task"_L1, "Look around"_L1}}));
    take(hook(4, u"Stop"_s));
    take(hook(5, kModDetails, cache));
    QTRY_VERIFY(isDone());
    QCOMPARE(m_fixture->sink.types(), u"turn.start details turn.end details"_s);
    QCOMPARE(m_fixture->sink.events[1].subagentTask, u"Look around"_s);
    QCOMPARE(m_fixture->sink.events[3].machine, u"laptop"_s);
    QVERIFY(m_fixture->sink.events[3].cache);
    QVERIFY(!m_fixture->sink.events[3].capabilities);
    QCOMPARE(m_handled.size(), 5);
}

void SessionQueuesTest::theModsReports()
{
    const auto report = [](bool isPaused) {
        return QJsonObject{{"text"_L1, u"40% · 20m left · Tests"_s},
                           {"every_seconds"_L1, 600},
                           {"paused"_L1, isPaused}};
    };
    take(hook(1, kModProgress, report(false))); // of a session that no hook told of
    QTRY_VERIFY(isDone());
    QVERIFY(m_fixture->sink.events.isEmpty());
    QVERIFY(!m_fixture->cache.find(u"claude:s1"_s));

    // One comes while the turn goes on, and one that says that no other does for now.
    take(hook(2, u"UserPromptSubmit"_s, {{"prompt"_L1, "Fix it"_L1}}));
    take(hook(3, kModProgress, report(false)));
    take(hook(4, u"Stop"_s));
    take(hook(5, kModProgress, report(true)));
    QTRY_VERIFY(isDone());
    const auto &events = m_fixture->sink.events;
    QCOMPARE(m_fixture->sink.types(), u"turn.start progress turn.end progress"_s);
    QCOMPARE(events[1].progress->everySeconds, 600);
    QCOMPARE(events[1].machine, u"laptop"_s);
    QVERIFY(events[2].resumes.isEmpty());
    QCOMPARE(events[3].progress->everySeconds, 0);
    const CachedSession *session = m_fixture->cache.find(u"claude:s1"_s);
    QVERIFY(session->progressByHand.isValid()); // which holds back the automatic ones
    QCOMPARE(session->progressSchedule.pausedSeconds, 600);

    // They go on with the next turn, and once only.
    take(hook(6, u"UserPromptSubmit"_s, {{"prompt"_L1, "Go on"_L1}}));
    take(hook(7, u"Stop"_s));
    take(hook(8, u"UserPromptSubmit"_s, {{"prompt"_L1, "And on"_L1}}));
    QTRY_VERIFY(isDone());
    const ResumedReports expected{.areSummaries = false, .everySeconds = 600};
    QCOMPARE(events[4].resumes, QList{expected});
    QVERIFY(events[6].resumes.isEmpty());

    // After the end nothing goes on.
    take(hook(9, kModProgress, report(true)));
    take(hook(10, kModProgress, {{"ended"_L1, true}}));
    take(hook(11, u"UserPromptSubmit"_s, {{"prompt"_L1, "More"_L1}}));
    QTRY_VERIFY(isDone());
    QCOMPARE(events.size(), 9);
    QVERIFY(events[8].resumes.isEmpty());
    QVERIFY(!m_fixture->cache.find(u"claude:s1"_s)->progressSchedule.isKnown());
}

void SessionQueuesTest::theModsSummaries()
{
    const QJsonObject summary{{"text"_L1, u"The cart works.\n- Now: tests"_s},
                              {"every_seconds"_L1, 1800},
                              {"paused"_L1, true}};
    const QJsonObject progress{
        {"text"_L1, u"40% · 20m left"_s}, {"every_seconds"_L1, 600}, {"paused"_L1, true}};
    take(hook(1, kModSummary, summary)); // of a session that no hook told of
    QTRY_VERIFY(isDone());
    QVERIFY(m_fixture->sink.events.isEmpty());

    take(hook(2, u"UserPromptSubmit"_s, {{"prompt"_L1, "Fix it"_L1}}));
    take(hook(3, u"Stop"_s));
    take(hook(4, kModSummary, summary));
    take(hook(5, kModProgress, progress));
    QTRY_VERIFY(isDone());
    const auto &events = m_fixture->sink.events;
    QCOMPARE(m_fixture->sink.types(), u"turn.start turn.end summary progress"_s);
    QCOMPARE(events[2].summarySource, SummarySource::Manual);
    QCOMPARE(events[2].everySeconds, 0);
    QCOMPARE(events[2].machine, u"laptop"_s);
    const CachedSession *session = m_fixture->cache.find(u"claude:s1"_s);
    QVERIFY(session->summaryByHand.isValid());
    QCOMPARE(session->summarySchedule.pausedSeconds, 1800);

    // Both go on with the same prompt, but not with one that only asks for a report.
    take(hook(6, u"UserPromptSubmit"_s, {{"prompt"_L1, "/highraven-progress"_L1}}));
    take(hook(7, kModSummary, summary)); // which is not the reply
    take(hook(8, u"Stop"_s, {{"last_assistant_message"_L1, u"60% · 9m left"_s}}));
    take(hook(9, u"UserPromptSubmit"_s, {{"prompt"_L1, "Go on"_L1}}));
    QTRY_VERIFY(isDone());
    QCOMPARE(m_fixture->sink.types(), u"turn.start turn.end summary progress turn.start summary "
                                      "turn.end progress turn.start"_s);
    QVERIFY(events[4].resumes.isEmpty());
    QCOMPARE(events[7].progress->percent, 60);
    QCOMPARE(events[8].resumes,
             (QList<ResumedReports>{{.areSummaries = false, .everySeconds = 600},
                                    {.areSummaries = true, .everySeconds = 1800}}));
    session = m_fixture->cache.find(u"claude:s1"_s);
    QCOMPARE(session->summarySchedule.everySeconds, 1800);
    QCOMPARE(session->progressSchedule.everySeconds, 600);

    // One asked for in between leaves the interval as it is.
    take(hook(10, u"Stop"_s));
    take(hook(11, u"UserPromptSubmit"_s, {{"prompt"_L1, "/highraven-progress"_L1}}));
    take(hook(12, u"Stop"_s, {{"last_assistant_message"_L1, u"70% · 5m left"_s}}));
    QTRY_VERIFY(isDone());
    QCOMPARE(events.last().progress->everySeconds, 600);

    take(hook(13, kModSummary, {{"ended"_L1, true}}));
    QTRY_VERIFY(isDone());
    session = m_fixture->cache.find(u"claude:s1"_s);
    QVERIFY(!session->summarySchedule.isKnown());
    QVERIFY(session->progressSchedule.isKnown());
}

void SessionQueuesTest::heartbeatsStayHere()
{
    take(hook(1, u"UserPromptSubmit"_s));
    for (int i = 2; i <= 10; ++i)
        take(
            hook(i, u"PostToolUse"_s, {{"tool_name"_L1, "Read"_L1}}, u"s1"_s, kMorning.addSecs(i)));
    QTRY_VERIFY(isDone());
    QCOMPARE(m_fixture->sink.types(), u"turn.start"_s);
    QCOMPARE(m_handled.size(), 10);
    take(hook(11, u"PostToolUse"_s, {{"tool_name"_L1, "Read"_L1}}, u"s1"_s, kMorning.addSecs(31)));
    QTRY_VERIFY(isDone());
    QCOMPARE(m_fixture->sink.types(), u"turn.start tool.end"_s);
}

void SessionQueuesTest::anEndForgets()
{
    take(hook(1, u"UserPromptSubmit"_s, {{"prompt"_L1, "Fix it"_L1}}));
    QTRY_VERIFY(isDone());
    QVERIFY(m_fixture->cache.find(u"claude:s1"_s));
    take(hook(2, u"SessionEnd"_s));
    QTRY_VERIFY(isDone());
    QVERIFY(!m_fixture->cache.find(u"claude:s1"_s));
    QCOMPARE(m_fixture->sink.types(), u"turn.start session.end"_s);
}

// The skill ends in a reply with the summary. Its command did not come, so the reply is taken.
void SessionQueuesTest::theSkillsReply()
{
    take(hook(1, u"UserPromptSubmit"_s, {{"prompt"_L1, "/highraven-summary"_L1}}));
    take(hook(
        2, u"Stop"_s,
        {{"last_assistant_message"_L1, "The cart works.\n\n- Tests next: /Users/me/shop"_L1}}));
    take(hook(3, u"Stop"_s, {{"last_assistant_message"_L1, "Something else."_L1}}));
    QTRY_VERIFY(isDone());
    QCOMPARE(m_fixture->sink.types(), u"turn.start turn.end summary turn.end"_s);
    const Event &summary = m_fixture->sink.events[2];
    QCOMPARE(summary.summary, u"The cart works.\n• Tests next: shop"_s);
    QCOMPARE(summary.summarySource, SummarySource::Manual);
    QCOMPARE(summary.id, u"00000000000000000000000000000002-summary"_s);
    QCOMPARE(summary.accountPlace, u"~/.claude"_s);
    QVERIFY(!summary.accountId.isEmpty());
}

void SessionQueuesTest::theProgressSkillsReply()
{
    const QString reply = u"60% · 3/4 · the cart in /Users/me/shop"_s;
    take(hook(1, u"UserPromptSubmit"_s, {{"prompt"_L1, "/highraven-progress every 5m"_L1}}));
    take(hook(2, u"Stop"_s, {{"last_assistant_message"_L1, reply}}));
    // A reply without any is no report, and the end of the schedule asks for none.
    take(hook(3, u"UserPromptSubmit"_s, {{"prompt"_L1, "/highraven-progress"_L1}}));
    take(hook(4, u"Stop"_s, {{"last_assistant_message"_L1, "I cannot tell."_L1}}));
    take(hook(5, u"UserPromptSubmit"_s, {{"prompt"_L1, "/highraven-progress stop"_L1}}));
    take(hook(6, u"Stop"_s, {{"last_assistant_message"_L1, "10%"_L1}}));
    QTRY_VERIFY(isDone());
    QCOMPARE(m_fixture->sink.types(),
             u"turn.start turn.end progress turn.start turn.end turn.start turn.end"_s);
    QVERIFY(m_fixture->sink.events[0].forReport);
    const Event &report = m_fixture->sink.events[2];
    QCOMPARE(report.id, u"00000000000000000000000000000002-progress"_s);
    QVERIFY(report.progress);
    QCOMPARE(report.progress->percent.value_or(-1), 60); // its own figure, not that of its count
    QCOMPARE(report.progress->total, 4);
    QVERIFY(!report.progress->now.contains(u"/Users"_s));
    const CachedSession *known = m_fixture->cache.find(u"claude:s1"_s);
    QVERIFY(known && known->progressByHand.isValid()); // which holds automatic ones back
    QCOMPARE(known->progress, report.progress);
    QVERIFY(!report.accountId.isEmpty());
}

// The prompt that sets one up says how often, and until when.
void SessionQueuesTest::theirSchedule()
{
    auto run = [this, number = 0](const QString &prompt, const QString &reply) mutable {
        take(hook(++number, u"UserPromptSubmit"_s, {{"prompt"_L1, prompt}}));
        take(hook(++number, u"Stop"_s, {{"last_assistant_message"_L1, reply}}));
    };
    const auto last = [this] { return m_fixture->sink.events.last(); };
    run(u"/highraven-summary every 10 minutes for 2 hours"_s, u"The cart works."_s);
    QTRY_VERIFY(isDone());
    QCOMPARE(last().everySeconds, 600);
    const Time until = last().until;
    QVERIFY(until > last().time + 119min && until <= last().time + 2h);
    run(u"/highraven-summary"_s, u"The cart still works."_s); // the scheduler's
    QTRY_VERIFY(isDone());
    QCOMPARE(last().summary, u"The cart still works."_s);
    QCOMPARE(last().everySeconds, 600);
    QCOMPARE(last().until, until);
    run(u"/highraven-summary every hour forever"_s, u"Again."_s);
    QTRY_VERIFY(isDone());
    QCOMPARE(last().everySeconds, 3600);
    QCOMPARE(last().until, kNoTime);
    run(u"/highraven-summary stop"_s, u"It is stopped."_s);
    run(u"/highraven-summary"_s, u"Only once."_s);
    QTRY_VERIFY(isDone());
    QCOMPARE(last().summary, u"Only once."_s);
    QCOMPARE(last().everySeconds, 0);

    run(u"/highraven-progress every 5m for 1h"_s, u"60% · every 5m · Tests"_s);
    QTRY_VERIFY(isDone());
    QCOMPARE(last().progress->everySeconds, 300);
    QVERIFY(isSet(last().progress->until));
    run(u"/highraven-progress"_s, u"100%"_s); // its work is done, so it has ended the schedule
    QTRY_VERIFY(isDone());
    QCOMPARE(last().progress->until, kNoTime);
    QCOMPARE(m_fixture->cache.find(u"claude:s1"_s)->progressSchedule.everySeconds, 0);
}

// A question waits for me, so the agent takes the schedule off its list, and puts it back later.
void SessionQueuesTest::theirPause_data()
{
    QTest::addColumn<QString>("skill");
    QTest::addColumn<QString>("every");  // what its reply says of the interval
    QTest::addColumn<QString>("before"); // I typed this while it was paused
    QTest::addColumn<bool>("goesOn");
    QTest::newRow("progress") << u"/highraven-progress"_s << u" · every 5m"_s << QString() << true;
    QTest::newRow("summary") << u"/highraven-summary"_s << QString() << QString() << true;
    QTest::newRow("progress, stopped")
        << u"/highraven-progress"_s << QString() << u" stop"_s << false;
    QTest::newRow("summary, stopped")
        << u"/highraven-summary"_s << QString() << u" stop"_s << false;
}

void SessionQueuesTest::theirPause()
{
    QFETCH(QString, skill);
    QFETCH(QString, every);
    QFETCH(QString, before);
    QFETCH(bool, goesOn);
    int number = 0;
    const auto prompt = [&](const QString &text) {
        take(hook(++number, u"UserPromptSubmit"_s, {{"prompt"_L1, text}}));
    };
    const auto cron = [&](const QString &tool, const QJsonObject &input) {
        take(hook(++number, u"PostToolUse"_s, {{"tool_name"_L1, tool}, {"tool_input"_L1, input}}));
    };
    const auto stop = [&](const QString &reply) {
        take(hook(++number, u"Stop"_s, {{"last_assistant_message"_L1, reply}}));
        QTRY_VERIFY(isDone());
    };
    const QJsonObject again{{"cron"_L1, "*/5 * * * *"_L1}, {"prompt"_L1, skill}};
    const auto schedule = [&] {
        const CachedSession *session = m_fixture->cache.find(u"claude:s1"_s);
        return skill.endsWith("summary"_L1) ? session->summarySchedule : session->progressSchedule;
    };
    prompt(skill + u" every 5m for 2h"_s);
    cron(u"CronCreate"_s, again);
    stop(u"60%"_s + every);
    const CachedSession::Schedule first = schedule();
    for (const Event &event : std::as_const(m_fixture->sink.events))
        QVERIFY(event.resumes.isEmpty()); // the prompt set it up, and the report says so
    QCOMPARE(schedule().everySeconds, skill.endsWith("summary"_L1) || !every.isEmpty() ? 300 : 0);
    QVERIFY(isSet(first.until));

    prompt(skill);
    cron(u"CronDelete"_s, {{"id"_L1, "1"_L1}});
    stop(u"60%"_s);
    QCOMPARE(schedule().everySeconds, 0);
    const Event &paused = m_fixture->sink.events.last();
    QCOMPARE(paused.progress ? paused.progress->everySeconds : paused.everySeconds, 0);
    QCOMPARE(paused.progress ? paused.progress->until : paused.until, kNoTime);
    if (!before.isEmpty()) {
        prompt(skill + before);
        stop(u"It is stopped."_s);
    }

    prompt(u"The first one"_s);
    cron(u"CronCreate"_s, again);
    QTRY_VERIFY(isDone());
    QCOMPARE(schedule().everySeconds, goesOn ? 300 : 0);
    // The collector learns it at once: the next report can be a long turn away.
    const QList<ResumedReports> resumes = m_fixture->sink.events.last().resumes;
    QCOMPARE(resumes.size(), goesOn ? 1 : 0);
    if (goesOn) {
        QCOMPARE(schedule(), first); // also when it ends
        QCOMPARE(resumes.first(), (ResumedReports{.areSummaries = skill.endsWith("summary"_L1),
                                                  .everySeconds = 300,
                                                  .until = first.until}));
    }
}

// What it writes between two tools, only while reports come at an interval.
void SessionQueuesTest::milestones()
{
    const QString path = m_fixture->at(u"s1.jsonl"_s);
    const auto write = [&](const QString &text) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::Append));
        const QJsonObject line{
            {"type"_L1, "assistant"_L1},
            {"message"_L1,
             QJsonObject{{"role"_L1, "assistant"_L1},
                         {"id"_L1, text},
                         {"usage"_L1, QJsonObject{{"input_tokens"_L1, 1}, {"output_tokens"_L1, 1}}},
                         {"content"_L1,
                          QJsonArray{QJsonObject{{"type"_L1, "text"_L1}, {"text"_L1, text}}}}}}};
        file.write(QJsonDocument(line).toJson(QJsonDocument::Compact) + '\n');
    };
    const auto with = [&](QJsonObject input) {
        input.insert("transcript_path"_L1, path);
        return input;
    };
    const auto reports = [this] {
        QStringList works;
        for (const Event &event : std::as_const(m_fixture->sink.events)) {
            if (event.type == EventType::ProgressReport)
                works << event.progress->now;
        }
        return works;
    };
    const QJsonObject tool{{"tool_name"_L1, "Bash"_L1}};

    write(u"High Raven: 10% · Too early"_s); // with no schedule
    take(hook(1, u"PostToolUse"_s, with(tool)));
    take(hook(2, u"UserPromptSubmit"_s, with({{"prompt"_L1, "/highraven-progress every 5m"_L1}})));
    write(u"every 5m"_s); // which is no report
    take(hook(3, u"Stop"_s, with({{"last_assistant_message"_L1, u"every 5m"_s}})));
    QTRY_VERIFY(isDone()); // so it does not read what is written from here on

    take(hook(4, u"UserPromptSubmit"_s, with({{"prompt"_L1, "Build it"_L1}})));
    write(u"The pages work.\n\nHigh Raven: 50% · 45m · Build"_s);
    take(hook(5, u"PostToolUse"_s, with(tool)));
    QTRY_VERIFY(isDone()); // with the report, which the event did not wait for
    QCOMPARE(reports(), QStringList{u"Build"_s});
    const Event &milestone = m_fixture->sink.events.last();
    QCOMPARE(milestone.id, u"00000000000000000000000000000005-milestone"_s);
    QCOMPARE(milestone.progress->everySeconds, 300);
    QCOMPARE(milestone.progress->etaSeconds, 45 * 60);
    take(hook(6, u"PostToolUse"_s, with(tool))); // nothing new
    write(u"High Raven: 90% · Test"_s);
    take(hook(7, u"Stop"_s, with({{"last_assistant_message"_L1, u"High Raven: 90% · Test"_s}})));
    QTRY_COMPARE(reports(), QStringList({u"Build"_s, u"Test"_s}));

    // The work can only wait, so it paused the schedule. My answer has it wait on.
    take(hook(8, u"UserPromptSubmit"_s, with({{"prompt"_L1, "/highraven-progress"_L1}})));
    const QString waits = u"90% · 5m left after !123 merges · Merge"_s;
    write(waits);
    take(hook(9, u"Stop"_s, with({{"last_assistant_message"_L1, waits}})));
    QTRY_COMPARE(reports(), QStringList({u"Build"_s, u"Test"_s, u"Merge"_s}));
    QTRY_VERIFY(isDone());
    take(hook(10, u"UserPromptSubmit"_s, with({{"prompt"_L1, "I will let you know"_L1}})));
    const QString still = u"High Raven: 90% · 5m left after !123 merges · Release"_s;
    write(still);
    take(hook(11, u"Stop"_s, with({{"last_assistant_message"_L1, still}})));
    QTRY_COMPARE(reports().last(), u"Release"_s);
    QCOMPARE(m_fixture->sink.events.last().progress->everySeconds, 0);
    QCOMPARE(m_fixture->sink.events.last().progress->after, u"!123 merges"_s);
    // It goes on, and what was read is not read again.
    take(hook(12, u"UserPromptSubmit"_s, with({{"prompt"_L1, "It is merged"_L1}})));
    const QJsonObject again{{"cron"_L1, "*/5 * * * *"_L1}, {"prompt"_L1, "/highraven-progress"_L1}};
    take(hook(13, u"PostToolUse"_s,
              with({{"tool_name"_L1, "CronCreate"_L1}, {"tool_input"_L1, again}})));
    take(hook(14, u"PostToolUse"_s, with(tool)));
    QTRY_VERIFY(isDone());
    QCOMPARE(reports().size(), 4);

    take(hook(15, u"UserPromptSubmit"_s, with({{"prompt"_L1, "/highraven-progress stop"_L1}})));
    QTRY_VERIFY(isDone());
    write(u"High Raven: 95% · Too late"_s);
    take(hook(16, u"PostToolUse"_s, with(tool)));
    QTRY_VERIFY(isDone());
    const bool isQuiet = staysFalse([&] { return reports().size() > 4; }, 200ms);
    QVERIFY2(isQuiet, qPrintable(reports().join(u", "_s)));
    QCOMPARE(reports().last(), u"Release"_s);
}

void SessionQueuesTest::theSkillsCommand()
{
    SessionCommand command;
    command.agent = u"claude"_s;
    command.sessionId = u"s1"_s;
    command.summary = u"The cart works."_s;
    take(hook(1, u"UserPromptSubmit"_s, {{"prompt"_L1, "/highraven-summary"_L1}}));
    take(command.handOver());
    take(hook(3, u"Stop"_s, {{"last_assistant_message"_L1, "The cart works."_L1}}));
    QTRY_VERIFY(isDone());
    QCOMPARE(m_fixture->sink.types(), u"turn.start summary turn.end"_s); // once
    // Known here, from the hooks: the command was not told it.
    QCOMPARE(m_fixture->sink.events[1].accountId, m_fixture->sink.events[0].accountId);
    QVERIFY(!m_fixture->sink.events[1].accountId.isEmpty());
}

// The user asks for it in other words, and the agent takes the skill itself.
void SessionQueuesTest::theSkillWithoutItsName()
{
    const QJsonObject skill{{"tool_name"_L1, "Skill"_L1},
                            {"tool_input"_L1, QJsonObject{{"skill"_L1, "highraven-summary"_L1}}}};
    take(hook(1, u"UserPromptSubmit"_s, {{"prompt"_L1, "Send the status"_L1}}));
    take(hook(2, u"PostToolUse"_s, skill));
    take(hook(3, u"Stop"_s, {{"last_assistant_message"_L1, "The cart works."_L1}}));
    QTRY_VERIFY(isDone());
    QVERIFY(m_fixture->sink.types().endsWith(u"turn.end summary"_s));
    QCOMPARE(m_fixture->sink.events.last().summary, u"The cart works."_s);

    // For a link, whose reply is only what the command printed.
    SessionCommand command;
    command.agent = u"claude"_s;
    command.sessionId = u"s1"_s;
    command.pullRequests = {u"https://github.com/example/shop/pull/7"_s};
    take(hook(4, u"UserPromptSubmit"_s, {{"prompt"_L1, "Link the pull request"_L1}}));
    take(hook(5, u"PostToolUse"_s, skill));
    take(command.handOver());
    take(hook(7, u"Stop"_s, {{"last_assistant_message"_L1, "link sent"_L1}}));
    QTRY_VERIFY(isDone());
    QVERIFY(m_fixture->sink.types().endsWith(u"turn.end"_s));
}

// An event whose processes are hidden may be the app's or not.
void SessionQueuesTest::theAccountStays()
{
    HandOver first = hook(1, u"UserPromptSubmit"_s, {{"prompt"_L1, "Fix it"_L1}});
    first.appEmail = u"someone@example.com"_s;
    first.processes = {{10, u"1"_s, u"C:\\x\\claude.exe"_s},
                       {9, u"1"_s, u"C:\\x\\WindowsApps\\Claude_1\\app\\claude.exe"_s}};
    HandOver hidden = hook(2, u"PermissionRequest"_s, {{"tool_name"_L1, "Bash"_L1}});
    hidden.appEmail = first.appEmail;
    HandOver unknown = hook(3, u"UserPromptSubmit"_s, {{"prompt"_L1, "x"_L1}}, u"s2"_s);
    unknown.appEmail = first.appEmail;
    take(first);
    take(hidden);
    take(unknown);
    QTRY_VERIFY(isDone());
    QCOMPARE(m_fixture->sink.events.size(), 3);
    const auto of = [this](const QString &session) {
        QStringList places;
        for (const Event &event : std::as_const(m_fixture->sink.events)) {
            if (event.sessionId == session)
                places.append(event.accountPlace);
        }
        return places;
    };
    QCOMPARE(of(u"s1"_s), QStringList({u"Claude Desktop"_s, u"Claude Desktop"_s}));
    QCOMPARE(of(u"s2"_s), QStringList{u"~/.claude"_s}); // all that can be said of it
    for (const Event &event : std::as_const(m_fixture->sink.events))
        QVERIFY(!QJsonDocument(event.toJson()).toJson().contains("someone"));
}

void SessionQueuesTest::commandsOfUnknownSessions()
{
    SessionCommand command;
    command.agent = u"claude"_s;
    command.sessionId = u"s9"_s;
    command.pullRequests = {u"https://github.com/example/shop/pull/3"_s};
    take(command.handOver());
    QTRY_COMPARE(m_fixture->sink.types(u"s9"_s), u"pr.link"_s);
    QVERIFY(!m_fixture->cache.find(u"claude:s9"_s)); // it needs no memory
}

// Such as after a crash between its sending and its file's end.
void SessionQueuesTest::theSameEventAgain()
{
    for (int i = 0; i < 2; ++i)
        take(hook(1, u"UserPromptSubmit"_s, {{"prompt"_L1, "Fix it"_L1}}));
    QTRY_VERIFY(isDone());
    QCOMPARE(m_fixture->cache.find(u"claude:s1"_s)->prompts.size(), 1);
    QCOMPARE(m_fixture->sink.events.size(), 2);
    QCOMPARE(m_fixture->sink.events[0].id, m_fixture->sink.events[1].id); // counted once
}

// The collector is told of each change once, and the next event says what could not go out.
void SessionQueuesTest::followsTheTasks()
{
    int number = 0;
    const auto send = [&](const QString &name, const QJsonObject &input) {
        ++number;
        take(hook(number, name, input, u"s1"_s, kMorning.addSecs(number)));
        return waitUntil([this] { return isDone(); });
    };
    const auto tool = [&](const QString &name, const QJsonObject &input) {
        return send(u"PostToolUse"_s, {{"tool_name"_L1, name}, {"tool_input"_L1, input}});
    };
    const auto step = [](const QString &text, const QString &status) {
        return QJsonObject{{"content"_L1, text}, {"status"_L1, status}};
    };
    const QString plan = u"mcp__ccd_turn__update_plan"_s;
    const QList<Event> &events = m_fixture->sink.events;
    const auto told = [&] {
        if (!events.last().tasks)
            return u"nothing"_s;
        QStringList told;
        for (const Task &task : *events.last().tasks)
            told.append(task.text + u' ' + toText(task.status));
        return told.join(u", "_s);
    };

    QVERIFY(send(u"UserPromptSubmit"_s, {{"prompt"_L1, "Fix it"_L1}}));
    QCOMPARE(told(), u"nothing"_s);
    QVERIFY(tool(plan, {{"items"_L1, QJsonArray{step(u"Look"_s, u"in_progress"_s),
                                                step(u"Test"_s, u"pending"_s)}}}));
    QCOMPARE(events.size(), 2);
    QCOMPARE(told(), u"Look in_progress, Test pending"_s);
    QVERIFY(events.last().tasks->first().startedAt == events.last().time);
    QVERIFY(tool(u"Read"_s, {}));
    QCOMPARE(events.size(), 2); // a heartbeat
    QVERIFY(tool(plan, {{"advance"_L1, true}}));
    QCOMPARE(events.size(), 3);
    QCOMPARE(told(), u"Look completed, Test in_progress"_s);
    // The same again goes out too, and confirms the list. A step that it has not does not.
    QVERIFY(tool(plan, {{"start"_L1, 2}}));
    QCOMPARE(events.size(), 4);
    QCOMPARE(told(), u"Look completed, Test in_progress"_s);
    QCOMPARE(*events.last().tasks, *events[2].tasks);
    QVERIFY(tool(plan, {{"start"_L1, 7}}));
    QCOMPARE(events.size(), 4);

    m_fixture->sink.isFull = true;
    QVERIFY(tool(u"mcp__ccd_turn__wrap_up"_s, {{"recap"_L1, "Done."_L1}}));
    QCOMPARE(m_fixture->sink.refused, 1);
    m_fixture->sink.isFull = false;
    QVERIFY(send(u"Stop"_s, {}));
    QCOMPARE(events.last().type, EventType::TurnEnd);
    QCOMPARE(told(), u"Look completed, Test completed"_s);
    QVERIFY(send(u"Stop"_s, {}));
    QCOMPARE(told(), u"nothing"_s);
    QVERIFY(send(u"UserPromptSubmit"_s, {{"prompt"_L1, "And now"_L1}}));
    QCOMPARE(told(), QString()); // an empty list

    // One that stops for my answer is ticked off too, and kept for the turn of the answer.
    QVERIFY(tool(plan, {{"items"_L1, QJsonArray{step(u"Build"_s, u"in_progress"_s),
                                                step(u"Ship"_s, u"pending"_s)}}}));
    QVERIFY(tool(u"mcp__ccd_turn__wrap_up"_s,
                 {{"ask"_L1, "Ship it?"_L1}, {"recap"_L1, "Built."_L1}, {"blocked"_L1, true}}));
    QCOMPARE(told(), u"Build completed, Ship completed"_s);
    QVERIFY(send(u"Stop"_s, {}));
    QVERIFY(send(u"UserPromptSubmit"_s, {{"prompt"_L1, "Yes"_L1}}));
    QCOMPARE(told(), u"nothing"_s);
    QVERIFY(tool(plan, {{"advance"_L1, true}}));
    QCOMPARE(told(), u"Build completed, Ship in_progress"_s);
}

// The list goes with the session's end, but the collector keeps it. When the session is resumed and
// goes on with it, nobody knows its steps, and the collector is told that there is none.
void SessionQueuesTest::dropsTheTasksOfAResumedSession()
{
    int number = 0;
    const auto send = [&](const QString &name, const QJsonObject &input) {
        ++number;
        take(hook(number, name, input, u"s1"_s, kMorning.addSecs(number)));
        return waitUntil([this] { return isDone(); });
    };
    const auto tool = [&](const QString &name, const QJsonObject &input) {
        return send(u"PostToolUse"_s, {{"tool_name"_L1, name}, {"tool_input"_L1, input}});
    };
    const QString plan = u"mcp__ccd_turn__update_plan"_s;
    const QString wrapUp = u"mcp__ccd_turn__wrap_up"_s;
    const QJsonObject recap{{"recap"_L1, "Done."_L1}};
    const QJsonObject list{{"items"_L1, QJsonArray{QJsonObject{{"content"_L1, "Test"_L1},
                                                               {"status"_L1, "in_progress"_L1}}}}};
    const QList<Event> &events = m_fixture->sink.events;
    const auto isDropped = [&] { return events.last().tasks && events.last().tasks->isEmpty(); };
    const auto resume = [&] {
        return tool(plan, list) && send(u"SessionEnd"_s, {{"reason"_L1, "other"_L1}}) &&
               send(u"SessionStart"_s, {{"source"_L1, "resume"_L1}}) && !events.last().tasks;
    };

    QVERIFY(resume()); // what it had to do still shows
    QVERIFY(tool(wrapUp, recap));
    QVERIFY(isDropped());
    const qsizetype sent = events.size();
    QVERIFY(tool(wrapUp, recap));
    QCOMPARE(events.size(), sent); // once

    QVERIFY(resume());
    QVERIFY(tool(plan, {{"advance"_L1, true}}));
    QVERIFY(isDropped());

    QVERIFY(resume());
    QVERIFY(send(u"UserPromptSubmit"_s, {{"prompt"_L1, "Something else"_L1}}));
    QVERIFY(isDropped());

    // One that it sends whole again is known.
    QVERIFY(resume());
    QVERIFY(tool(plan, list));
    QCOMPARE(events.last().tasks.value_or(QList<Task>()).size(), 1);
    QVERIFY(tool(plan, {{"advance"_L1, true}}));
    QCOMPARE(events.last().tasks.value_or(QList<Task>()).size(), 1);
}

// A tool that writes in another way costs what it said, and no event.
void SessionQueuesTest::saysWhatItCannotRead()
{
    const auto plan = [this](int number, const QJsonObject &input) {
        take(hook(number, u"PostToolUse"_s,
                  {{"tool_name"_L1, "mcp__ccd_turn__update_plan"_L1}, {"tool_input"_L1, input}},
                  u"s1"_s, kMorning.addSecs(number)));
        return waitUntil([this] { return isDone(); });
    };
    const QJsonObject step{{"content"_L1, "Test"_L1}, {"status"_L1, "in_progress"_L1}};
    const QJsonObject list{{"items"_L1, QJsonArray{step}}};
    const QList<Event> &events = m_fixture->sink.events;
    QVERIFY(plan(1, list));
    QVERIFY(!events.last().unreadable);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"cannot read the task list"_s));
    QVERIFY(plan(2, {{"plan"_L1, "Test"_L1}}));
    QCOMPARE(events.size(), 2);
    QCOMPARE(events.last().unreadable.value_or(QStringList()), QStringList{u"task_list"_s});
    QVERIFY(events.last().tasks && events.last().tasks->isEmpty()); // the old one is not true now
    QCOMPARE(m_queues->formats().problems().size(), 1);
    QVERIFY(plan(3, list));
    QVERIFY(events.last().unreadable && events.last().unreadable->isEmpty());
    QCOMPARE(events.last().tasks->size(), 1);
    QVERIFY(m_queues->formats().problems().isEmpty());

    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"cannot read its hooks"_s));
    HandOver other = hook(4, u"Stop"_s);
    other.input = {{"event"_L1, "Stop"_L1}};
    take(other);
    QTRY_VERIFY(isDone());
    QCOMPARE(m_handled.size(), 4); // it does not stay in the spool
    QCOMPARE(m_queues->formats().problems().size(), 1);
}

void SessionQueuesTest::aTranscriptWithoutReplies()
{
    m_options.transcriptWait = 30ms;
    start(m_options);
    m_fixture->write(u"t.jsonl"_s, "{\"kind\":\"answer\"}\n");
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"the transcript has no replies"_s));
    take(hook(1, u"Stop"_s, {{"transcript_path"_L1, m_fixture->at(u"t.jsonl"_s)}}));
    QTRY_VERIFY(isDone());
    const Event &end = m_fixture->sink.events.last();
    QCOMPARE(end.type, EventType::TurnEnd);
    QCOMPARE(end.unreadable.value_or(QStringList()), QStringList{u"tokens"_s});
}

void SessionQueuesTest::aQueueThatIsFull()
{
    m_fixture->sink.isFull = true;
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"could not be queued"_s));
    take(hook(1, u"UserPromptSubmit"_s));
    QTRY_VERIFY(isDone());
    QCOMPARE(m_handled.size(), 0); // so the intake spools it
}

void SessionQueuesTest::manyAtOnce()
{
    int number = 0;
    for (int i = 0; i < 50; ++i) {
        for (int session = 0; session < 40; ++session)
            take(hook(++number, u"SubagentStart"_s, {{"agent_id"_L1, "a"_L1}},
                      u"many-%1"_s.arg(session)));
    }
    QTRY_VERIFY_WITH_TIMEOUT(isDone(), 30000);
    QCOMPARE(m_fixture->sink.events.size(), number);
    QHash<QString, QString> last;
    for (const Event &event : std::as_const(m_fixture->sink.events)) {
        QVERIFY(last.value(event.sessionId) < event.id);
        last[event.sessionId] = event.id;
    }
}

QTEST_GUILESS_MAIN(SessionQueuesTest)
#include "tst_sessionqueues.moc"
