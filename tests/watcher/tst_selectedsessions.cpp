// When I selected a session in Claude's desktop app, with invented files and a time that the test
// moves.
#include "FakeCollector.h"
#include "QueueFixture.h"
#include "paired/CollectorWatch.h"
#include "platform/core/WallClock.h"
#include "support/VirtualTime.h"
#include "support/Wait.h"
#include "watcher/Agent.h"
#include "watcher/ClaudeDesktop.h"
#include "watcher/Outbox.h"
#include "watcher/SelectedSessions.h"
#include "watcher/SessionQueues.h"
#include "watcher/TrackingPause.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSemaphore>
#include <QSignalSpy>
#include <QTimeZone>

#include <atomic>
#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;
using std::chrono::milliseconds;

namespace
{

const QString kFile = u"apps/Claude/claude-code-sessions/account/organization/local_1a.json"_s;

Time now()
{
    return std::chrono::time_point_cast<milliseconds>(WallClock::now());
}

QJsonObject file(Time selected, const QString &session = u"s1"_s)
{
    return {{"sessionId"_L1, "local_1a"},
            {"cliSessionId"_L1, session},
            {"title"_L1, "secret title"},
            {"lastFocusedAt"_L1, qint64(selected.time_since_epoch().count())}};
}

} // namespace

class SelectedSessionsTest : public QObject
{
    Q_OBJECT

public:
    static void initMain() { VirtualTime::install(); }

private slots:
    void init();
    void cleanup();
    void tellsWhatISelected();
    void saysNothingOfTheMoment();
    void newsOnBothSides();
    void lastEventBeforeTheSelection();
    void nothingToTell_data();
    void nothingToTell();
    void selectedBeforeTheNews();
    void aFileThatIsBeingWritten();
    void aFileThatIsReplacedLater();
    void twoFiles();
    void anotherCopyOfTheApp();
    void aWrongTimeStaysWrong();
    void whatEndsTheLooking_data();
    void whatEndsTheLooking();
    void whatDoesNotEndIt_data();
    void whatDoesNotEndIt();
    void whatIsNoNews_data();
    void whatIsNoNews();
    void aSubagentThatEndsAfterTheTurn();
    void readsNothingOnceAllIsSeen();
    void readsAFileOnlyWhenItChanged();
    void looksLessAndLess();
    void endsAfterAWeek();
    void aSessionOfATerminal();
    void goesOnAfterARestart();
    void notWhilePaused();
    void aQueueThatIsFull();
    void aDiskThatHangs();
    void isNoSignOfLife();
    void nowhereToLook();
    void toEveryCollector();

private:
    void start(EventSink *sink = nullptr);
    void restart()
    {
        m_selected.reset();
        m_queues.reset();
        m_fixture->cache = SessionCache(m_fixture->paths);
        QVERIFY(m_fixture->cache.load(QDateTime::currentDateTimeUtc(), nullptr));
        start();
    }
    // Lets time pass, and each look end.
    void pass(milliseconds time, milliseconds step = 1s)
    {
        for (; time > 0ms; time -= step) {
            VirtualTime::get().advance(std::min(time, step));
            QTRY_VERIFY(!m_selected->isLooking());
        }
    }
    // One hook of the session, at this moment. Gives its time.
    Time hook(const QString &name, const QJsonObject &input = {},
              const QString &app = u"local_1a"_s)
    {
        HandOver event = testing::hook(
            ++m_number, name, input, u"s1"_s,
            QDateTime::fromMSecsSinceEpoch(now().time_since_epoch().count(), QTimeZone::UTC));
        event.appSession = app;
        const Time at = now();
        m_queues->take(event);
        [&] { QTRY_VERIFY(m_queues->isIdle()); }();
        return at;
    }
    // A turn that ends after a minute.
    Time turn(const QString &app = u"local_1a"_s)
    {
        hook(u"UserPromptSubmit"_s, {{"prompt"_L1, "Fix it"}}, app);
        pass(1min);
        return hook(u"Stop"_s, {}, app);
    }
    void write(const QJsonObject &json, const QString &path = kFile) const
    {
        m_fixture->write(path, QJsonDocument(json).toJson());
    }
    // A second after what came before. The app writes the file about a second later.
    Time select()
    {
        pass(1s);
        const Time at = now();
        pass(1s);
        write(file(at));
        return at;
    }
    QList<Event> seen() const
    {
        QList<Event> seen;
        for (const Event &event : m_fixture->sink.events) {
            if (event.type == EventType::Seen)
                seen.append(event);
        }
        return seen;
    }
    qsizetype newsLeft() const { return m_fixture->cache.find(u"claude:s1"_s)->news.size(); }

    std::unique_ptr<QueueFixture> m_fixture;
    std::unique_ptr<SessionQueues> m_queues;
    std::unique_ptr<SelectedSessions> m_selected;
    SelectedSessions::Options m_options;
    std::atomic<int> m_reads = 0;
    std::atomic<int> m_searches = 0;
    int m_number = 0;
};

void SelectedSessionsTest::init()
{
    m_fixture = std::make_unique<QueueFixture>();
    m_reads = 0;
    m_searches = 0;
    m_options = {};
    m_options.limit = 24h * 30; // a slow machine is no reason to give up a look
    m_options.places = [this, place = m_fixture->at(u"apps"_s)](const Agent &) {
        ++m_searches;
        return QStringList{place};
    };
    m_options.read = [this](const QString &path) {
        ++m_reads;
        return readAppFile(path);
    };
    start();
}

void SelectedSessionsTest::cleanup()
{
    m_selected.reset();
    m_queues.reset();
    m_fixture.reset();
}

void SelectedSessionsTest::start(EventSink *sink)
{
    m_selected.reset();
    SessionQueues::Options options;
    options.hold = 0ms;
    options.startHold = 0ms;
    m_queues = std::make_unique<SessionQueues>(m_fixture->paths, m_fixture->config,
                                               m_fixture->cache, sink ? *sink : m_fixture->sink,
                                               nullptr, &m_fixture->accounts, options);
    m_selected = std::make_unique<SelectedSessions>(m_fixture->paths, m_fixture->cache, *m_queues,
                                                    m_options);
    m_selected->start();
}

void SelectedSessionsTest::tellsWhatISelected()
{
    write(file(now()));
    const Time end = turn();
    pass(20s);
    QCOMPARE(seen().size(), 0);
    select();
    pass(3s); // within a few seconds
    QCOMPARE(seen().size(), 1);
    const Event event = seen().first();
    QCOMPARE(event.agent, u"claude"_s);
    QCOMPARE(event.sessionId, u"s1"_s);
    QCOMPARE(event.machine, u"laptop"_s);
    QCOMPARE(event.seenUntil, end);
    QCOMPARE(newsLeft(), 0);
    // The collector takes it.
    QString error;
    QVERIFY2(Event::fromJson(event.toJson(), &error), qPrintable(error));

    // The next news is told for itself.
    const Time next = turn();
    pass(10s);
    QCOMPARE(seen().size(), 1);
    select();
    pass(4s);
    QCOMPARE(seen().size(), 2);
    QCOMPARE(seen().last().seenUntil, next);
    QVERIFY(seen().last().id != event.id);
}

void SelectedSessionsTest::saysNothingOfTheMoment()
{
    turn();
    const Time selected = select();
    pass(5s);
    QCOMPARE(seen().size(), 1);
    QVERIFY(seen().first().time > selected);
    const QJsonObject json = seen().first().toJson();
    QCOMPARE(QStringList(json.keys()),
             (QStringList{u"agent"_s, u"id"_s, u"machine"_s, u"session_id"_s, u"time"_s, u"type"_s,
                          u"until"_s, u"v"_s}));
    const QByteArray text = QJsonDocument(json).toJson();
    QVERIFY(!text.contains(timeToText(selected).toUtf8()));
    QVERIFY(!text.contains(QByteArray::number(qint64(selected.time_since_epoch().count()))));
}

void SelectedSessionsTest::newsOnBothSides()
{
    const Time first = turn();
    pass(1s);
    const Time selected = now();
    pass(1s);
    // The agent goes on by itself before the app has written its file.
    hook(u"UserPromptSubmit"_s, {{"prompt"_L1, "<task-notification>done</task-notification>"}});
    const Time second = hook(u"Stop"_s);
    write(file(selected));
    pass(5s);
    QCOMPARE(seen().size(), 1);
    QCOMPARE(seen().first().seenUntil, first);
    QCOMPARE(newsLeft(), 1); // so it goes on
    pass(1min);
    QCOMPARE(seen().size(), 1);
    select();
    pass(5s);
    QCOMPARE(seen().size(), 2);
    QCOMPARE(seen().last().seenUntil, second);
}

void SelectedSessionsTest::lastEventBeforeTheSelection()
{
    turn();
    pass(1s);
    const Time own =
        hook(u"UserPromptSubmit"_s, {{"prompt"_L1, "<task-notification>done</task-notification>"}});
    pass(1s);
    select();
    pass(5s);
    QCOMPARE(seen().size(), 1);
    QCOMPARE(seen().first().seenUntil, own);
}

void SelectedSessionsTest::nothingToTell_data()
{
    // An empty one: no file.
    QTest::addColumn<QByteArray>("text");
    const auto text = [](QJsonObject json) { return QJsonDocument(json).toJson(); };
    const Time later = now() + 90s; // after the news
    QJsonObject none = file(later);
    none.remove("lastFocusedAt"_L1);
    QJsonObject null = file(later);
    null.insert("lastFocusedAt"_L1, QJsonValue::Null);
    QJsonObject words = file(later);
    words.insert("lastFocusedAt"_L1, "yesterday");
    QJsonObject seconds = file(later);
    seconds.insert("lastFocusedAt"_L1, qint64(later.time_since_epoch() / 1s));
    QJsonObject huge = file(later);
    huge.insert("lastFocusedAt"_L1, 1e300);
    QJsonObject below = file(later);
    below.insert("lastFocusedAt"_L1, -5);
    QTest::newRow("no file") << QByteArray();
    QTest::newRow("no time") << text(none);
    QTest::newRow("no time yet") << text(null);
    QTest::newRow("words") << text(words);
    QTest::newRow("seconds") << text(seconds);
    QTest::newRow("a huge number") << text(huge);
    QTest::newRow("a negative one") << text(below);
    QTest::newRow("a time to come") << text(file(now() + 24h));
    QTest::newRow("another session") << text(file(later, u"s2"_s));
    QTest::newRow("a list") << QJsonDocument(QJsonArray{file(later)}).toJson();
    QTest::newRow("a number") << QByteArray("12");
    QTest::newRow("half a file") << text(file(later)).chopped(5);
    QTest::newRow("nothing in it") << QByteArray(" ");
}

void SelectedSessionsTest::nothingToTell()
{
    QFETCH(const QByteArray, text);
    QTest::failOnWarning(QRegularExpression(u".*"_s));
    if (!text.isEmpty())
        m_fixture->write(kFile, text);
    turn();
    pass(5min);
    QCOMPARE(seen().size(), 0);
    QCOMPARE(newsLeft(), 1);
    // It still looks.
    select();
    pass(30s);
    QCOMPARE(seen().size(), 1);
}

void SelectedSessionsTest::selectedBeforeTheNews()
{
    hook(u"UserPromptSubmit"_s, {{"prompt"_L1, "Fix it"}});
    select();
    pass(1min);
    const Time end = hook(u"Stop"_s);
    pass(10min);
    QCOMPARE(seen().size(), 0);
    // At the same moment nobody can tell which was first.
    write(file(end));
    pass(1min);
    QCOMPARE(seen().size(), 0);
    write(file(end + 1ms));
    pass(1min);
    QCOMPARE(seen().size(), 1);
}

void SelectedSessionsTest::aFileThatIsBeingWritten()
{
    write(file(now()));
    turn();
    pass(4s);
    const QByteArray whole = QJsonDocument(file(now())).toJson();
    m_fixture->write(kFile, whole.first(whole.size() / 2));
    pass(4s);
    QCOMPARE(seen().size(), 0);
    m_fixture->write(kFile, whole);
    pass(4s);
    QCOMPARE(seen().size(), 1);
}

void SelectedSessionsTest::aFileThatIsReplacedLater()
{
    write(file(now()));
    turn();
    pass(10s);
    QVERIFY(QFile::remove(m_fixture->at(kFile)));
    pass(10s);
    QCOMPARE(seen().size(), 0);
    // Now in another folder, as after another sign-in.
    write(file(now()),
          u"apps/Claude/claude-code-sessions/account/another organization/local_1a.json"_s);
    pass(10s);
    QCOMPARE(seen().size(), 1);
}

void SelectedSessionsTest::twoFiles()
{
    const QString other = u"apps/Claude/claude-code-sessions/account/second/local_1a.json"_s;
    write(file(now()));
    write(file(now()), other);
    const Time end = turn();
    pass(2s);
    write(file(now()), other); // the later one counts
    pass(4s);
    QCOMPARE(seen().size(), 1);
    QCOMPARE(seen().first().seenUntil, end);
    // And the other one again. Beside one that cannot be read.
    turn();
    pass(2s);
    m_fixture->write(other, "[");
    write(file(now()));
    pass(4s);
    QCOMPARE(seen().size(), 2);
}

void SelectedSessionsTest::anotherCopyOfTheApp()
{
    const QString inside = u"/claude-code-sessions/account/organization/local_1a.json"_s;
    turn();
    pass(1s);
    const QJsonObject selected = file(now());
    write(selected, u"apps/Claudette"_s + inside);
    write(selected, u"apps/Other"_s + inside);
    write(selected, u"apps/Claude/other/account/organization/local_1a.json"_s);
    write(selected, u"apps/Claude/claude-code-sessions/local_1a.json"_s);
    pass(1min);
    QCOMPARE(m_reads, 0);
    write(selected, u"apps/Claude-work"_s + inside);
    pass(10s);
    QCOMPARE(seen().size(), 1);

    // No link leads out of the folders.
    const QStringList places{m_fixture->at(u"apps"_s)};
    QCOMPARE(claudeAppFiles(places, claudeAppLink(u"local_1a"_s)).size(), 1);
    QCOMPARE(claudeAppFiles(places, u"claude://claude.ai/epitaxy/../local_1a"_s), QStringList());
    QCOMPARE(claudeAppFiles(places, u"https://example.com/local_1a"_s), QStringList());
}

// Also once its time has come.
void SelectedSessionsTest::aWrongTimeStaysWrong()
{
    turn();
    write(file(now() + 2min));
    pass(10min);
    QCOMPARE(seen().size(), 0);
}

void SelectedSessionsTest::whatEndsTheLooking_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QJsonObject>("input");
    QTest::newRow("my prompt") << u"UserPromptSubmit"_s << QJsonObject{{"prompt"_L1, "And this"}};
    QTest::newRow("I break it off") << u"Interrupt"_s << QJsonObject();
    QTest::newRow("its end") << u"SessionEnd"_s << QJsonObject{{"reason"_L1, "other"}};
}

void SelectedSessionsTest::whatEndsTheLooking()
{
    QFETCH(const QString, name);
    QFETCH(const QJsonObject, input);
    write(file(now()));
    turn();
    pass(10s);
    hook(name, input);
    m_reads = 0;
    m_searches = 0;
    select();
    pass(1h, 1min);
    QCOMPARE(m_reads, 0);
    QCOMPARE(m_searches, 0);
    QCOMPARE(seen().size(), 0);
}

void SelectedSessionsTest::whatDoesNotEndIt_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QJsonObject>("input");
    QTest::newRow("its own prompt")
        << u"UserPromptSubmit"_s
        << QJsonObject{{"prompt"_L1, "<task-notification>done</task-notification>"}};
    QTest::newRow("a report") << u"UserPromptSubmit"_s
                              << QJsonObject{{"prompt"_L1, "/highraven-progress"}};
    QTest::newRow("a tool") << u"PostToolUse"_s << QJsonObject{{"tool_name"_L1, "Bash"}};
    QTest::newRow("a compaction") << u"PreCompact"_s << QJsonObject();
}

void SelectedSessionsTest::whatDoesNotEndIt()
{
    QFETCH(const QString, name);
    QFETCH(const QJsonObject, input);
    turn();
    pass(10s);
    hook(name, input);
    QCOMPARE(newsLeft(), 1);
    select();
    pass(10s);
    QCOMPARE(seen().size(), 1);
}

void SelectedSessionsTest::whatIsNoNews_data()
{
    QTest::addColumn<QStringList>("names");
    QTest::addColumn<QList<QJsonObject>>("inputs");
    QTest::addColumn<int>("news");
    using Inputs = QList<QJsonObject>;
    const QJsonObject mine{{"prompt"_L1, "Fix it"}};
    const QJsonObject bash{{"tool_name"_L1, "Bash"}};
    QTest::newRow("it works") << QStringList{u"UserPromptSubmit"_s, u"PostToolUse"_s}
                              << Inputs{mine, bash} << 0;
    QTest::newRow("a report") << QStringList{u"UserPromptSubmit"_s, u"Stop"_s}
                              << Inputs{{{"prompt"_L1, "/highraven-progress"}}, {}} << 0;
    QTest::newRow("a subagent in a turn")
        << QStringList{u"UserPromptSubmit"_s, u"SubagentStart"_s, u"SubagentStop"_s}
        << Inputs{mine, {{"agent_id"_L1, "a1"}}, {{"agent_id"_L1, "a1"}}} << 0;
    QTest::newRow("it finished") << QStringList{u"UserPromptSubmit"_s, u"Stop"_s}
                                 << Inputs{mine, {}} << 1;
    QTest::newRow("it failed") << QStringList{u"UserPromptSubmit"_s, u"StopFailure"_s}
                               << Inputs{mine, {{"error"_L1, "server_error"}}} << 1;
    QTest::newRow("it asks") << QStringList{u"UserPromptSubmit"_s, u"PermissionRequest"_s}
                             << Inputs{mine, bash} << 1;
    QTest::newRow("it asked") << QStringList{u"UserPromptSubmit"_s, u"PermissionRequest"_s,
                                             u"PostToolUse"_s}
                              << Inputs{mine, bash, bash} << 0;
}

void SelectedSessionsTest::whatIsNoNews()
{
    QFETCH(const QStringList, names);
    QFETCH(const QList<QJsonObject>, inputs);
    QFETCH(const int, news);
    write(file(now()));
    for (qsizetype i = 0; i < names.size(); ++i) {
        hook(names[i], inputs[i]);
        pass(1s);
    }
    QCOMPARE(newsLeft(), news);
    pass(1min);
    QCOMPARE(m_reads > 0, news > 0);
    QCOMPARE(m_searches > 0, news > 0);
}

// The turn has finished only then.
void SelectedSessionsTest::aSubagentThatEndsAfterTheTurn()
{
    hook(u"UserPromptSubmit"_s, {{"prompt"_L1, "Fix it"}});
    hook(u"SubagentStart"_s, {{"agent_id"_L1, "a1"}});
    pass(1s);
    hook(u"Stop"_s, {{"background_tasks"_L1, QJsonArray{QJsonObject{{"type"_L1, "shell"_L1},
                                                                    {"status"_L1, "running"_L1},
                                                                    {"command"_L1, "make"_L1}}}}});
    select();
    pass(5s);
    QCOMPARE(seen().size(), 1);
    pass(1min);
    const Time end = hook(u"SubagentStop"_s, {{"agent_id"_L1, "a1"}});
    pass(1min);
    QCOMPARE(seen().size(), 1);
    select();
    pass(10s);
    QCOMPARE(seen().size(), 2);
    QCOMPARE(seen().last().seenUntil, end);
}

void SelectedSessionsTest::readsNothingOnceAllIsSeen()
{
    write(file(now()));
    turn();
    select();
    pass(5s);
    QCOMPARE(seen().size(), 1);
    m_reads = 0;
    m_searches = 0;
    select(); // again
    pass(24h, 1h);
    QCOMPARE(m_reads, 0);
    QCOMPARE(m_searches, 0);
    QCOMPARE(seen().size(), 1);
}

void SelectedSessionsTest::readsAFileOnlyWhenItChanged()
{
    write(file(now()));
    // Those of other sessions are never read.
    for (int i = 0; i < 50; ++i)
        write(file(now(), u"other"_s),
              u"apps/Claude/claude-code-sessions/account/organization/local_%1b.json"_s.arg(i));
    turn();
    pass(24h, 5min);
    QCOMPARE(m_reads, 1);
    QCOMPARE(m_searches, 1); // it is found once
    write(file(now()));
    pass(5min, 5min);
    QCOMPARE(m_reads, 2);
    QCOMPARE(seen().size(), 1);
}

void SelectedSessionsTest::looksLessAndLess()
{
    // With no file it searches at each look.
    turn();
    pass(1min);
    QCOMPARE(m_searches, 20); // every 3 s
    pass(59min);
    const int inAnHour = m_searches;
    QVERIFY2(inAnHour < 110, qPrintable(QString::number(inAnHour)));
    pass(24h, 1min);
    const int inADay = m_searches - inAnHour;
    QVERIFY2(inADay <= 24 * 12 + 10, qPrintable(QString::number(inADay)));
    // Something new, and it looks often again.
    m_searches = 0;
    hook(u"UserPromptSubmit"_s, {{"prompt"_L1, "<task-notification>done</task-notification>"}});
    hook(u"Stop"_s);
    pass(1min);
    QCOMPARE(m_searches, 20);
}

void SelectedSessionsTest::endsAfterAWeek()
{
    turn();
    pass(24h * 6, 5min);
    QCOMPARE(newsLeft(), 1);
    pass(25h, 5min);
    QCOMPARE(newsLeft(), 0);
    m_searches = 0;
    select();
    pass(24h, 5min);
    QCOMPARE(m_searches, 0);
    QCOMPARE(seen().size(), 0);
}

void SelectedSessionsTest::aSessionOfATerminal()
{
    write(file(now()));
    turn({});
    select();
    pass(1h, 1min);
    QCOMPARE(m_reads, 0);
    QCOMPARE(m_searches, 0);
    QCOMPARE(newsLeft(), 0);
    QCOMPARE(seen().size(), 0);
}

void SelectedSessionsTest::goesOnAfterARestart()
{
    write(file(now()));
    const Time end = turn();
    pass(10s);
    m_selected.reset();
    write(file(now())); // selected while it was not running
    restart();
    VirtualTime::get().advance(4s);
    QTRY_COMPARE(seen().size(), 1);
    QCOMPARE(seen().first().seenUntil, end);
    // Nothing is left for the next one.
    restart();
    m_reads = 0;
    pass(1min);
    QCOMPARE(m_reads, 0);
    QCOMPARE(seen().size(), 1);
}

void SelectedSessionsTest::notWhilePaused()
{
    turn();
    QString error;
    QVERIFY2(setTrackingPaused(m_fixture->paths, true, &error), qPrintable(error));
    select();
    pass(1min);
    QCOMPARE(m_searches, 0);
    QCOMPARE(seen().size(), 0);
    QVERIFY2(setTrackingPaused(m_fixture->paths, false, &error), qPrintable(error));
    pass(1min);
    QCOMPARE(seen().size(), 1);
}

void SelectedSessionsTest::aQueueThatIsFull()
{
    turn();
    m_fixture->sink.isFull = true;
    select();
    pass(10s);
    QVERIFY(m_fixture->sink.refused > 0);
    QCOMPARE(newsLeft(), 1);
    m_fixture->sink.isFull = false;
    pass(10s);
    QCOMPARE(seen().size(), 1);
    QCOMPARE(newsLeft(), 0);
}

// The session goes on, and so does the looking once the disk answers.
void SelectedSessionsTest::aDiskThatHangs()
{
    QSemaphore disk;
    m_options.limit = 2s;
    m_options.read = [&disk](const QString &path) {
        disk.acquire();
        return readAppFile(path);
    };
    start();
    write(file(now()));
    turn();
    VirtualTime::get().advance(3s);
    QVERIFY(m_selected->isLooking());
    hook(u"PostToolUse"_s, {{"tool_name"_L1, "Bash"}});
    VirtualTime::get().advance(2s);
    QVERIFY(!m_selected->isLooking());
    disk.release(1000);
    write(file(now()));
    pass(1min);
    QCOMPARE(seen().size(), 1);
}

void SelectedSessionsTest::isNoSignOfLife()
{
    turn();
    pass(1s);
    const QByteArray before = [&] {
        CachedSession session = *m_fixture->cache.find(u"claude:s1"_s);
        session.news.clear();
        return QJsonDocument(session.toJson()).toJson();
    }();
    const QSignalSpy sent(m_queues.get(), &SessionQueues::sent); // what counts as use
    const QSignalSpy moved(m_queues.get(), &SessionQueues::turnMoved);
    select();
    pass(5s);
    QCOMPARE(seen().size(), 1);
    QCOMPARE(sent.count(), 0);
    QCOMPARE(moved.count(), 0);
    QCOMPARE(QJsonDocument(m_fixture->cache.find(u"claude:s1"_s)->toJson()).toJson(), before);
}

// As in a test copy: the user's own app is left alone.
void SelectedSessionsTest::nowhereToLook()
{
    m_options.places = nullptr;
    start();
    turn();
    select();
    pass(1min);
    QCOMPARE(m_reads, 0);
    QCOMPARE(newsLeft(), 0);
    QCOMPARE(seen().size(), 0);
}

void SelectedSessionsTest::toEveryCollector()
{
    FakeCollector home;
    FakeCollector work(u"work"_s);
    home.listen();
    work.listen();
    QString error;
    QVERIFY(
        PairedList(m_fixture->paths)
            .change(
                [&](PairedList::Content &all) { all.collectors = {home.known(), work.known()}; },
                &error));
    CollectorWatch watch(
        m_fixture->paths, TokenKind::Watcher,
        CollectorLink::Timing{
            .lookEvery = 1min, .firstPause = 10ms, .lastPause = 40ms, .searchFor = 50ms});
    QVERIFY2(watch.start(&error), qPrintable(error));
    CollectorSender::Options options;
    options.firstPause = 10ms;
    options.longestPause = 40ms;
    Outbox outbox(m_fixture->paths, watch, options);
    QVERIFY2(outbox.start(&error), qPrintable(error));
    start(&outbox);
    turn();
    select();
    pass(5s);
    VirtualTime::get().passWhileWaiting();
    const auto stop = qScopeGuard([] { VirtualTime::get().passWhileWaiting(false); });
    for (const FakeCollector *collector : {&home, &work}) {
        QTRY_COMPARE(collector->taken.size(), 3);
        QVERIFY(collector->taken.last().endsWith(u"-seen"_s));
    }
    m_selected.reset(); // before what it sends to
    m_queues.reset();
}

QTEST_GUILESS_MAIN(SelectedSessionsTest)
#include "tst_selectedsessions.moc"
