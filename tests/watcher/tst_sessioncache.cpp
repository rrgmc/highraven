#include "HookEvents.h"
#include "platform/core/AppPaths.h"
#include "platform/core/PrivateFiles.h"
#include "watcher/AgentEvent.h"
#include "watcher/SessionCache.h"

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

AgentEvent prompt(const QString &text)
{
    return *readAgentEvent(hook(1, u"UserPromptSubmit"_s, {{"prompt"_L1, text}}));
}

AgentEvent stop(const QString &reply)
{
    return *readAgentEvent(hook(1, u"Stop"_s, {{"last_assistant_message"_L1, reply}}));
}

AgentEvent wrapUp(const QString &question)
{
    return *readAgentEvent(hook(1, u"PostToolUse"_s,
                                {{"tool_name"_L1, "mcp__ccd_turn__wrap_up"_L1},
                                 {"tool_input"_L1, QJsonObject{{"ask"_L1, question}}}}));
}

AgentEvent autoMerge(bool on)
{
    return *readAgentEvent(
        hook(1, u"PostToolUse"_s,
             {{"tool_name"_L1, "mcp__ccd_pr__set_auto_merge"_L1},
              {"tool_input"_L1, QJsonObject{{"url"_L1, "https://github.com/example/shop/pull/3"_L1},
                                            {"enabled"_L1, on}}}}));
}

QStringList folders(const CachedSession &session)
{
    QStringList folders;
    for (const auto &repository : session.repositories)
        folders.append(repository.folder);
    return folders;
}

} // namespace

class SessionCacheTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void keepsTheLastPrompts();
    void keepsTheLastReply();
    void aPromptEndsWhatWasOpen();
    void theAgentGoesOnByItself();
    void theSkillsTurnIsNoWork();
    void repositories();
    void changedRepositories();
    void whenASummaryIsDue();
    void whenItsProgressIsDue();
    void leavesRestsOutOfThePace();
    void survivesARestart();
    void writesOnlyWhatChanged();
    void goesWithItsSession();
    void goesAfterADay();
    void staysWhileItsProcessIsKnown();
    void dropsABrokenFile();

private:
    QStringList files() const;

    std::unique_ptr<QTemporaryDir> m_folder;
    std::unique_ptr<AppPaths> m_paths;
};

void SessionCacheTest::init()
{
    m_folder = std::make_unique<QTemporaryDir>();
    m_paths = std::make_unique<AppPaths>(m_folder->path());
}

QStringList SessionCacheTest::files() const
{
    const QDir folder(m_paths->dataFolder(App::Watcher) + u"/sessions"_s);
    QStringList files;
    for (const QString &name : folder.entryList(QDir::Files))
        files.append(folder.filePath(name));
    return files;
}

void SessionCacheTest::keepsTheLastPrompts()
{
    CachedSession session;
    for (int i = 1; i <= 7; ++i)
        session.record(prompt(u"prompt %1"_s.arg(i)), 5);
    session.record(prompt(u"  \n "_s), 5); // says nothing
    QCOMPARE(session.prompts.size(), 5);
    QCOMPARE(session.prompts.first(), u"prompt 3"_s);
    QCOMPARE(session.changes, 7);
    session.record(prompt(QString(5000, u'x')), 5);
    QCOMPARE(session.prompts.last().size(), 2000);
    session.record(prompt(u"one more"_s), 0);
    QCOMPARE(session.prompts, QStringList());
}

void SessionCacheTest::keepsTheLastReply()
{
    CachedSession session;
    session.record(stop(u"done"_s), 5);
    session.record(stop(u" "_s), 5);
    QCOMPARE(session.reply, u"done"_s);
    QCOMPARE(session.changes, 1);
    session.record(stop(QString(9000, u'x')), 5);
    QCOMPARE(session.reply.size(), 4000);
}

void SessionCacheTest::aPromptEndsWhatWasOpen()
{
    CachedSession session;
    session.record(wrapUp(u"Merge it?"_s), 5);
    session.record(autoMerge(true), 5);
    QCOMPARE(session.question, u"Merge it?"_s);
    QCOMPARE(session.waits.size(), 1);
    session.record(wrapUp({}), 5); // asked no more
    QCOMPARE(session.question, QString());
    session.record(autoMerge(false), 5);
    QCOMPARE(session.waits.size(), 0);

    session.record(wrapUp(u"Merge it?"_s), 5);
    session.record(autoMerge(true), 5);
    session.record(prompt(u"yes"_s), 5);
    QCOMPARE(session.question, QString());
    QCOMPARE(session.waits.size(), 0);
}

// M20: when its work in the background ends, the agent goes on by itself. I asked nothing, so its
// waits go on, and nothing of the prompt is kept.
void SessionCacheTest::theAgentGoesOnByItself()
{
    CachedSession session;
    session.record(prompt(u"build it"_s), 5);
    session.record(autoMerge(true), 5);
    session.record(stop(u"Waiting for the build."_s), 5);
    session.record(prompt(u"<task-notification>\n<task-id>b1</task-id>"_s), 5);
    QCOMPARE(session.prompts, QStringList{u"build it"_s});
    QCOMPARE(session.waits.size(), 1);
    session.record(stop(u"It is built."_s), 5);
    QCOMPARE(session.reply, u"It is built."_s);
    // My next prompt ends them, as always.
    session.record(prompt(u"thanks"_s), 5);
    QCOMPARE(session.waits.size(), 0);
    QCOMPARE(session.prompts, (QStringList{u"build it"_s, u"thanks"_s}));
}

void SessionCacheTest::theSkillsTurnIsNoWork()
{
    CachedSession session;
    session.record(prompt(u"build it"_s), 5);
    session.record(autoMerge(true), 5);
    session.record(stop(u"built"_s), 5);
    session.record(prompt(u"/highraven-summary"_s), 5);
    QCOMPARE(session.reportAsked, Report::Summary);
    session.record(stop(u"It is built."_s), 5);
    QCOMPARE(session.prompts, QStringList{u"build it"_s});
    QCOMPARE(session.reply, u"built"_s);
    QCOMPARE(session.waits.size(), 1);
    session.summarizedByHand(kMorning);
    QCOMPARE(session.reportAsked, Report::None);
    QVERIFY(session.reportTurn); // until the next one
    session.record(prompt(u"go on"_s), 5);
    QVERIFY(!session.reportTurn);
}

void SessionCacheTest::repositories()
{
    CachedSession session;
    session.touch({u"/shop"_s, u"/tools"_s}, kMorning);
    QCOMPARE(folders(session), (QStringList{u"/shop"_s, u"/tools"_s}));
    // Nothing is written anew with every event.
    session.touch({u"/tools"_s}, kMorning.addSecs(60));
    QCOMPARE(folders(session), (QStringList{u"/shop"_s, u"/tools"_s}));
    QCOMPARE(session.repositories[1].touched, kMorning);
    session.touch({u"/tools"_s}, kMorning.addSecs(600));
    QCOMPARE(folders(session), (QStringList{u"/tools"_s, u"/shop"_s}));
    // Each goes a day after it was last touched.
    session.touch({}, kMorning.addSecs(24 * 3600 + 60));
    QCOMPARE(folders(session), QStringList{u"/tools"_s});
    QStringList many;
    for (int i = 0; i < 12; ++i)
        many.append(u"/r%1"_s.arg(i));
    session.touch(many, kMorning.addSecs(700));
    QCOMPARE(folders(session), many.first(10));
    session.forget({u"/r0"_s, u"/r2"_s, u"/r11"_s});
    QCOMPARE(folders(session), QStringList{u"/r1"_s} + many.sliced(3, 7));
}

// A look at a repository says nothing of when it was changed.
void SessionCacheTest::changedRepositories()
{
    CachedSession session;
    const QStringList both{u"/shop"_s, u"/tools"_s};
    session.touch(both, kMorning);
    QVERIFY(!session.repositories[0].changed.isValid());
    // The first change counts, however short after the last look.
    session.touch(both, kMorning.addSecs(60), {u"/tools"_s});
    QCOMPARE(folders(session), both);
    QVERIFY(!session.repositories[0].changed.isValid());
    QCOMPARE(session.repositories[1].changed, kMorning.addSecs(60));
    // The next one only a while after it, as with a look.
    session.touch(both, kMorning.addSecs(120), {u"/tools"_s});
    QCOMPARE(session.repositories[1].changed, kMorning.addSecs(60));
    session.touch({u"/tools"_s}, kMorning.addSecs(600));
    QCOMPARE(session.repositories[0].folder, u"/tools"_s);
    QCOMPARE(session.repositories[0].changed, kMorning.addSecs(60));
    session.touch({u"/tools"_s}, kMorning.addSecs(660), {u"/tools"_s});
    QCOMPARE(session.repositories[0].changed, kMorning.addSecs(660));
    QCOMPARE(CachedSession::fromJson(session.toJson()).repositories, session.repositories);
}

void SessionCacheTest::whenItsProgressIsDue()
{
    CachedSession session;
    QCOMPARE(session.untilProgress(10min, kMorning), std::nullopt);
    session.record(prompt(u"build it"_s), 5);
    QCOMPARE(session.untilProgress(10min, kMorning), std::nullopt); // nothing is done of it yet
    session.record(stop(u"half of it is built"_s), 5);
    QCOMPARE(session.untilProgress(10min, kMorning), 0ms);
    session.progressTried = kMorning;
    QCOMPARE(session.untilProgress(10min, kMorning.addSecs(240)), 6min);
    QCOMPARE(session.untilProgress(10min, kMorning.addSecs(600)), 0ms);
    QCOMPARE(session.untilProgress(10min, kMorning.addDays(-1)), 0ms); // the clock was set back

    // It says so itself every 15 minutes, and one can be late.
    session.progressedByHand({.percent = 50, .everySeconds = 900}, kMorning);
    QCOMPARE(session.untilProgress(10min, kMorning.addSecs(600)), std::nullopt);
    session.record(stop(u"more of it is built"_s), 5);
    QCOMPARE(session.untilProgress(10min, kMorning.addSecs(600)), 20min);
    session.record(prompt(u"/highraven-progress"_s), 5); // and its turn is no news
    session.progressChanged = false;
    session.record(stop(u"Progress: 60%"_s), 5);
    QCOMPARE(session.untilProgress(10min, kMorning.addDays(1)), std::nullopt);
}

void SessionCacheTest::whenASummaryIsDue()
{
    CachedSession session;
    QVERIFY(!session.isSummaryDue(15min, kMorning)); // nothing to say
    session.record(prompt(u"build it"_s), 5);
    QVERIFY(session.isSummaryDue(15min, kMorning));
    const qint64 before = session.changes;
    session.summaryTried = kMorning;
    QVERIFY(!session.isSummaryDue(15min, kMorning.addSecs(899)));
    QVERIFY(session.isSummaryDue(15min, kMorning.addSecs(900)));
    QVERIFY(session.isSummaryDue(0min, kMorning));
    QVERIFY(session.isSummaryDue(15min, kMorning.addDays(-1))); // the clock was set back

    // What changed while it was being written is for the next one.
    session.record(stop(u"built"_s), 5);
    session.summarized(before, kMorning);
    QVERIFY(session.changed);
    session.summarized(session.changes, kMorning);
    QVERIFY(!session.isSummaryDue(15min, kMorning.addDays(1)));

    session.record(stop(u"built again"_s), 5);
    session.summarizedByHand(kMorning.addDays(1));
    session.record(stop(u"and again"_s), 5);
    QVERIFY(!session.isSummaryDue(15min, kMorning.addDays(1).addSecs(60)));
}

void SessionCacheTest::leavesRestsOutOfThePace()
{
    using namespace std::chrono_literals;
    CachedSession session;
    const auto record = [&session](AgentEvent event, std::chrono::minutes at) {
        event.event.time = Time(at);
        session.record(event, 5);
    };
    const auto plan = [](const QJsonObject &input) {
        return *readAgentEvent(
            hook(1, u"PostToolUse"_s,
                 {{"tool_name"_L1, "mcp__ccd_turn__update_plan"_L1}, {"tool_input"_L1, input}}));
    };
    const auto step = [](const QString &text, const QString &status) {
        return QJsonObject{{"content"_L1, text}, {"status"_L1, status}};
    };
    const QJsonObject next{{"advance"_L1, true}};

    // It worked for 4 minutes, rested for 10 hours, and worked for 6 more.
    record(prompt(u"build it"_s), 60min);
    record(plan({{"items"_L1,
                  QJsonArray{step(u"Build"_s, u"in_progress"_s), step(u"Test"_s, u"pending"_s),
                             step(u"Ship"_s, u"pending"_s)}}}),
           60min);
    record(stop(u"half of it"_s), 64min);
    QCOMPARE(session.tasksRest, (TasksRest{.since = Time(64min)}));
    record(prompt(u"go on"_s), 664min);
    QCOMPARE(session.tasksRest, (TasksRest{.step = 10 * 3600}));
    record(plan(next), 670min);
    QCOMPARE(session.tasksRest, (TasksRest{.done = 10 * 3600}));
    QCOMPARE(session.tasksLeft(Time(672min)), std::chrono::milliseconds(18min));
    // The same list again confirms it, and says nothing of the pace or for a report.
    session.tasksChanged = session.progressChanged = false;
    record(plan({{"start"_L1, 2}}), 672min);
    QVERIFY(session.tasksChanged && !session.progressChanged);
    QCOMPARE(session.tasksAt, Time(670min));
    QCOMPARE(session.tasksConfirmedAt, Time(672min));
    QCOMPARE(session.tasksLeft(Time(672min)), std::chrono::milliseconds(18min));
    // While it rests, what is left stays as it is.
    record(stop(u"more of it"_s), 673min);
    QCOMPARE(session.tasksLeft(Time(900min)), std::chrono::milliseconds(17min));
    // Work in the background is no rest.
    record(prompt(u"go on"_s), 673min);
    AgentEvent atWork = stop(u"it runs"_s);
    atWork.event.background = true;
    record(atWork, 674min);
    QVERIFY(!isSet(session.tasksRest.since));
}

void SessionCacheTest::survivesARestart()
{
    QJsonObject before;
    {
        SessionCache cache(*m_paths);
        QVERIFY(cache.load(kMorning, nullptr));
        CachedSession &session = cache.at(u"claude:s1"_s);
        session.agent = u"claude"_s;
        session.id = u"s1"_s;
        session.accountId = u"0a1b"_s;
        session.accountPlace = u"~/.claude-work"_s;
        session.configFolder = u"/config"_s;
        session.folder = u"/shop"_s;
        session.lastEvent = kMorning;
        session.lastEventId = u"abc"_s;
        session.record(prompt(u"build it"_s), 5);
        session.record(wrapUp(u"Merge it?"_s), 5);
        session.options = {u"Yes"_s, u"Not now"_s};
        session.questions = 3;
        session.record(autoMerge(true), 5);
        session.record(stop(u"built"_s), 5);
        session.questionOpen = true;
        session.openTurn = CachedSession::OpenTurn{u"t.jsonl"_s, 5, 6};
        session.touch({u"/shop"_s}, kMorning);
        session.summaryTried = session.summarySent = session.summaryByHand = kMorning;
        session.progressTried = session.progressSent = kMorning;
        session.progressedByHand({.percent = 40, .goal = u"Build it"_s}, kMorning);
        session.progressChanged = true;
        session.tasksSince = Time(1s);
        session.tasksAt = Time(2s);
        session.tasksConfirmedAt = Time(7s);
        session.tasksRest = {.done = 4, .step = 5, .since = Time(6s)};
        session.compactedAt = Time(3s);
        session.reportAsked = Report::Progress;
        session.reportTurn = true;
        session.reportTurnId = session.turn = u"t1"_s;
        session.model = u"some-model"_s;
        session.window = 5;
        session.newest = Time(std::chrono::milliseconds(kMorning.toMSecsSinceEpoch() + 1));
        session.process = ProcessIdentity{4711, u"134253720000000000"_s, u"here"_s};
        session.localLink = u"app://s1"_s;
        cache.save(u"claude:s1"_s);
        before = session.toJson();
    }
    const QStringList written = files();
    QCOMPARE(written.size(), 1);
    QVERIFY(isPrivate(written.first()));
    QVERIFY(!written.first().contains("s1"_L1)); // an ID can hold anything
    SessionCache cache(*m_paths);
    QVERIFY(cache.load(kMorning.addSecs(3600), nullptr));
    const CachedSession *session = cache.find(u"claude:s1"_s);
    QVERIFY(session);
    QCOMPARE(session->prompts, QStringList{u"build it"_s});
    QCOMPARE(session->question, u"Merge it?"_s);
    QCOMPARE(session->options, (QStringList{u"Yes"_s, u"Not now"_s}));
    QCOMPARE(session->questions, 3);
    QVERIFY(session->questionOpen);
    QVERIFY(session->openTurn == (CachedSession::OpenTurn{u"t.jsonl"_s, 5, 6}));
    QCOMPARE(session->waits.size(), 1);
    QCOMPARE(session->repositories, (QList<CachedSession::Repository>{{u"/shop"_s, kMorning}}));
    QCOMPARE(session->summaryByHand, kMorning);
    QCOMPARE(session->accountId, u"0a1b"_s);
    QCOMPARE(session->accountPlace, u"~/.claude-work"_s);
    QCOMPARE(session->process, (ProcessIdentity{4711, u"134253720000000000"_s, u"here"_s}));
    QCOMPARE(session->localLink, u"app://s1"_s);
    QJsonObject after = session->toJson();
    for (QJsonObject *json : {&before, &after})
        json->remove("last_event"_L1);
    QCOMPARE(after, before);
}

void SessionCacheTest::writesOnlyWhatChanged()
{
    SessionCache cache(*m_paths);
    QVERIFY(cache.load(kMorning, nullptr));
    CachedSession &session = cache.at(u"claude:s1"_s);
    session.agent = u"claude"_s;
    session.id = u"s1"_s;
    session.lastEvent = kMorning;
    cache.save(u"claude:s1"_s);
    QCOMPARE(files(), QStringList()); // nothing worth a file
    session.record(prompt(u"build it"_s), 5);
    cache.save(u"claude:s1"_s);
    QCOMPARE(files().size(), 1);
    QVERIFY(QFile::remove(files().first()));
    session.lastEvent = kMorning.addSecs(60);
    cache.save(u"claude:s1"_s);
    QCOMPARE(files().size(), 0); // so it was not written again
}

void SessionCacheTest::goesWithItsSession()
{
    SessionCache cache(*m_paths);
    QVERIFY(cache.load(kMorning, nullptr));
    cache.at(u"claude:s1"_s).record(prompt(u"build it"_s), 5);
    cache.save(u"claude:s1"_s);
    QCOMPARE(files().size(), 1);
    cache.remove(u"claude:s1"_s);
    QCOMPARE(files().size(), 0);
    QVERIFY(!cache.find(u"claude:s1"_s));
    cache.save(u"claude:s1"_s); // by something that outlived it
    QCOMPARE(files().size(), 0);
}

void SessionCacheTest::goesAfterADay()
{
    const auto fill = [](SessionCache &cache) {
        CachedSession &session = cache.at(u"claude:s1"_s);
        session.agent = u"claude"_s;
        session.id = u"s1"_s;
        session.lastEvent = kMorning;
        session.record(prompt(u"build it"_s), 5);
        cache.save(u"claude:s1"_s);
    };
    SessionCache cache(*m_paths);
    QVERIFY(cache.load(kMorning, nullptr));
    fill(cache);
    cache.prune(kMorning.addSecs(23 * 3600));
    QVERIFY(cache.find(u"claude:s1"_s));
    cache.prune(kMorning.addSecs(24 * 3600));
    QVERIFY(!cache.find(u"claude:s1"_s));
    QCOMPARE(files().size(), 0);

    fill(cache);
    SessionCache later(*m_paths);
    QVERIFY(later.load(kMorning.addDays(2), nullptr));
    QVERIFY(!later.find(u"claude:s1"_s));
    QCOMPARE(files().size(), 0);
}

// Until somebody notices its end, which may be at the next start of the computer.
void SessionCacheTest::staysWhileItsProcessIsKnown()
{
    SessionCache cache(*m_paths);
    QVERIFY(cache.load(kMorning, nullptr));
    for (const QString &id : {u"here"_s, u"elsewhere"_s}) {
        CachedSession &session = cache.at(u"claude:"_s + id);
        session.agent = u"claude"_s;
        session.id = id;
        session.lastEvent = kMorning;
        session.process = ProcessIdentity{4711, u"1"_s, processPlace()};
        if (id == "elsewhere"_L1)
            session.process->place += u" elsewhere"_s; // which nobody watches here
        cache.save(u"claude:"_s + id);
    }
    QCOMPARE(files().size(), 2); // worth a file with nothing else
    cache.prune(kMorning.addDays(29));
    QCOMPARE(cache.keys(), QStringList{u"claude:here"_s});
    cache.prune(kMorning.addDays(30));
    QCOMPARE(cache.keys(), QStringList());
}

void SessionCacheTest::dropsABrokenFile()
{
    const QString folder = m_paths->dataFolder(App::Watcher) + u"/sessions"_s;
    QVERIFY(ensurePrivateFolder(folder));
    QFile broken(folder + u"/0123.json"_s);
    QVERIFY(broken.open(QIODevice::WriteOnly));
    broken.write("{\"agent\":");
    broken.close();
    SessionCache cache(*m_paths);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"broken session file"_s));
    QVERIFY(cache.load(kMorning, nullptr));
    QCOMPARE(cache.keys(), QStringList());
    QCOMPARE(files().size(), 0);
}

QTEST_GUILESS_MAIN(SessionCacheTest)
#include "tst_sessioncache.moc"
