// When the agents are asked for the usage of their accounts, with programs in their place and a
// time that the test moves.
#include "QueueFixture.h"
#include "platform/core/SteadyClock.h"
#include "support/TestGuard.h"
#include "support/VirtualTime.h"
#include "support/Wait.h"
#include "watcher/AgentFolders.h"
#include "watcher/TrackingPause.h"
#include "watcher/UsageWatch.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSignalSpy>

#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;
using Trouble = UsageReading::Trouble;

namespace
{

#ifdef Q_OS_WIN
const QString kExe = u".exe"_s;
#else
const QString kExe;
#endif

const Time kStart = timeFromText(u"2026-12-24T10:00:00Z");

QByteArray claudeSays(int used, const QByteArray &more = {})
{
    // moc loses its way in raw strings that are put together.
    const QString text = u"Current session: %1% used%2\n\nWhat's contributing: secret-skill"_s;
    return QJsonDocument(
               QJsonObject{{"local_command"_L1, "usage"_L1},
                           {"result"_L1, text.arg(used).arg(QString::fromUtf8(more))}})
        .toJson();
}

} // namespace

class UsageWatchTest : public QObject
{
    Q_OBJECT

public:
    static void initMain() { VirtualTime::install(); }

private slots:
    void init()
    {
        testing::guardPrograms();
        cleanup();
        m_fixture = std::make_unique<QueueFixture>();
        QVERIFY(QDir().mkpath(m_fixture->paths.dataFolder(App::Watcher)));
        signIn("someone");
        m_fixture->write(u"claude/usage-answer"_s, claudeSays(12));
        QVERIFY(QDir().mkpath(m_fixture->at(u"bin"_s)));
        const QString programs = QCoreApplication::applicationDirPath();
        for (const auto &[from, to] :
             {std::pair(u"/fake_codex"_s, u"bin/codex"_s), std::pair(u"/fake_claude"_s, u"bin/agy"_s)})
            QVERIFY(QFile::copy(programs + from + kExe, m_fixture->at(to) + kExe));
        m_fixture->config.summaries.claude = programs + u"/fake_claude"_s + kExe;
        start();
    }
    void cleanup() // before the folder goes
    {
        m_watch.reset();
        m_accounts.reset();
        m_readings.clear();
        m_checks.clear();
    }

    void asksClaude()
    {
        work();
        QTRY_COMPARE(m_readings.size(), 1);
        const UsageReading reading = m_readings.first();
        QCOMPARE(reading.agent, u"claude"_s);
        QCOMPARE(reading.accountId, idOf("someone"));
        QCOMPARE(reading.accountPlace, u"~/.claude"_s);
        QCOMPARE(reading.takenAt, now());
        QCOMPARE(reading.trouble, Trouble::None);
        QCOMPARE(reading.limits.size(), 1);
        QCOMPARE(reading.limits.first().used, std::optional(12));
        QVERIFY(!QJsonDocument(reading.toJson()).toJson().contains("secret-skill"));
        QVERIFY(m_checks.last().results().value(Reading::Usage).isEmpty());

        // The account first, and then its usage, in no project's folder and with the hooks off.
        const QJsonObject call = calls(u"/usage"_s).first();
        const QStringList arguments = call["arguments"_L1].toVariant().toStringList();
        for (const QString &one : {u"--no-session-persistence"_s, u"{\"disableAllHooks\": true}"_s,
                                   u"--strict-mcp-config"_s, u"json"_s})
            QVERIFY2(arguments.contains(one), qPrintable(one));
        const QJsonObject environment = call["environment"_L1].toObject();
        QCOMPARE(environment["TZ"_L1].toString(), u"UTC"_s);
        QVERIFY(!environment.contains("CLAUDE_CONFIG_DIR"_L1)); // the usual one is not named
        QCOMPARE(QFileInfo(call["folder"_L1].toString()).canonicalFilePath(),
                 QFileInfo(m_fixture->paths.dataFolder(App::Watcher)).canonicalFilePath());
        const QJsonObject status = m_watch->status().first().toObject();
        QCOMPARE(status["read"_L1].toString(), timeToText(now()));
        QCOMPARE(status["error"_L1].toString(), QString());
        QVERIFY(!QJsonDocument(status).toJson().contains("12%"));
    }

    void namesAnotherFolder()
    {
        const QString other = m_fixture->at(u"config work"_s);
        QVERIFY(QDir().mkpath(other));
        QString error;
        QVERIFY(noteAgentFolder(m_fixture->paths, {u"claude"_s, other}, &error));
        work(u"claude"_s, other);
        QTRY_COMPARE(m_readings.size(), 1);
        const QString named =
            calls(u"/usage"_s).first()["environment"_L1]["CLAUDE_CONFIG_DIR"_L1].toString();
        QCOMPARE(QDir::cleanPath(QDir::fromNativeSeparators(named)), QDir::cleanPath(other));

        // One that nobody chose here is not asked for.
        work(u"claude"_s, m_fixture->at(u"strange"_s));
        advance(2min);
        QCOMPARE(calls(u"/usage"_s).size(), 1);
    }

    void asksWhileItIsInUse()
    {
        work();
        QTRY_COMPARE(m_readings.size(), 1);
        advance(9min + 59s);
        QCOMPARE(m_readings.size(), 1);
        advance(1s);
        QTRY_COMPARE(m_readings.size(), 2);
        // Nobody works any more: the last call is within 30 minutes of the last event.
        advance(10min);
        QTRY_COMPARE(m_readings.size(), 3);
        advance(3h);
        QTest::qWait(50);
        const qsizetype before = m_readings.size();
        QVERIFY(before <= 4);
        advance(3h);
        QTest::qWait(50);
        QCOMPARE(m_readings.size(), before);
        work();
        QTRY_COMPARE(m_readings.size(), before + 1);
    }

    void followsTheSetting()
    {
        m_fixture->config.usage.read = false;
        work();
        advance(5min);
        QCOMPARE(m_readings.size(), 0);
        QCOMPARE(calls(u"/usage"_s).size(), 0);
        m_fixture->config.usage = {.read = true, .interval = 5min};
        m_watch->followConfig();
        QTRY_COMPARE(m_readings.size(), 1);
        advance(5min);
        QTRY_COMPARE(m_readings.size(), 2);
        // Turned off, it ends what runs.
        m_fixture->write(u"claude/usage-wait"_s, {});
        advance(5min);
        QTRY_COMPARE(calls(u"/usage"_s).size(), 3);
        m_fixture->config.usage.read = false;
        m_watch->followConfig();
        QVERIFY(QFile::remove(m_fixture->at(u"claude/usage-wait"_s)));
        advance(20min);
        QTest::qWait(50);
        QCOMPARE(m_readings.size(), 2);
    }

    void restsWhileTrackingIsPaused()
    {
        QString error;
        QVERIFY(setTrackingPaused(m_fixture->paths, true, &error));
        work();
        advance(2min);
        QCOMPARE(calls(u"/usage"_s).size(), 0);
        QVERIFY(setTrackingPaused(m_fixture->paths, false, &error));
        advance(1min);
        QTRY_COMPARE(m_readings.size(), 1);
    }

    void asksWhenALimitStartsAgain()
    {
        m_fixture->write(u"claude/usage-answer"_s,
                         claudeSays(80, " \u00B7 resets 10:05am (UTC)"));
        work();
        QTRY_COMPARE(m_readings.size(), 1);
        QCOMPARE(m_readings.first().limits.first().resetsAt, kStart + 5min);
        advance(5min + 59s);
        QCOMPARE(m_readings.size(), 1);
        advance(1s);
        QTRY_COMPARE(m_readings.size(), 2);
    }

    void asksWhenATurnMetALimit()
    {
        work();
        QTRY_COMPARE(m_readings.size(), 1);
        advance(10s);
        Event failed = eventOf(u"claude"_s, {});
        failed.type = EventType::TurnError;
        failed.failure = Failure{.reason = u"server"_s, .limit = {}, .until = {}};
        m_watch->note(failed);
        advance(2min);
        QCOMPARE(m_readings.size(), 1);
        failed.failure->reason = u"limit"_s;
        m_watch->note(failed);
        QTRY_COMPARE(m_readings.size(), 2);
        // Never within a minute of the last one.
        advance(10s);
        m_watch->note(failed);
        advance(49s);
        QCOMPARE(m_readings.size(), 2);
        advance(1s);
        QTRY_COMPARE(m_readings.size(), 3);
    }

    void waitsLongerAfterAFailure()
    {
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"^cannot read how much"_s));
        m_fixture->write(u"claude/usage-answer"_s, "secret-answer");
        work();
        QTRY_COMPARE(m_readings.size(), 1);
        QCOMPARE(m_readings.first().trouble, Trouble::Unreadable);
        const QString why = m_checks.last().results().value(Reading::Usage);
        QVERIFY(!why.isEmpty() && !why.contains("secret"_L1));
        QCOMPARE(m_watch->status().first()["error"_L1].toString(), why);
        int asked = 1;
        for (const auto pause : {20min, 40min, 60min, 60min}) {
            for (auto waited = 0min; waited < pause - 1min; waited += 1min) {
                work(); // somebody is at it all the time
                advance(1min);
            }
            QCOMPARE(calls(u"/usage"_s).size(), asked);
            advance(1min);
            ++asked;
            QTRY_COMPARE(m_readings.size(), asked);
        }
        // One that works ends it.
        m_fixture->write(u"claude/usage-answer"_s, claudeSays(1));
        work();
        advance(30min);
        work();
        advance(30min);
        QTRY_COMPARE(m_readings.last().trouble, Trouble::None);
        const qsizetype before = m_readings.size();
        work();
        advance(10min);
        QTRY_COMPARE(m_readings.size(), before + 1);
    }

    // The collector keeps one reading of this machine: a failure does not take a fresh one away.
    void aFailureHidesNoFreshReading()
    {
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"^cannot read how much"_s));
        work();
        QTRY_COMPARE(m_readings.size(), 1);
        m_fixture->write(u"claude/usage-answer"_s, "nothing");
        advance(10min);
        QTRY_VERIFY(!m_watch->status().first()["error"_L1].toString().isEmpty());
        QCOMPARE(m_readings.size(), 1);
        work();
        advance(20min); // 30 minutes old, not more
        QTRY_COMPARE(calls(u"/usage"_s).size(), 3);
        QTest::qWait(50);
        QCOMPARE(m_readings.size(), 1);
        work();
        advance(20min);
        work();
        advance(20min);
        QTRY_COMPARE(m_readings.size(), 2);
        QCOMPARE(m_readings.last().trouble, Trouble::Unreadable);
    }

    void endsOneThatHangs()
    {
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"took too long"_s));
        m_fixture->write(u"claude/usage-hang"_s, {});
        work();
        QTRY_VERIFY(!calls(u"/usage"_s).isEmpty());
        advance(1min + 59s);
        QCOMPARE(m_readings.size(), 0);
        advance(1s);
        QTRY_COMPARE(m_readings.size(), 1);
        QCOMPARE(m_readings.first().trouble, Trouble::NoAnswer);
        QCOMPARE(m_checks.size(), 0); // which says nothing of its form
    }

    void asksOneAtATime()
    {
        m_fixture->write(u"codex/limits"_s, kCodexLimits);
        m_fixture->write(u"claude/usage-wait"_s, {});
        work();
        QTRY_COMPARE(calls(u"/usage"_s).size(), 1);
        work(u"codex"_s);
        work();
        advance(10s);
        QTest::qWait(300);
        QCOMPARE(m_readings.size(), 0);
        QVERIFY(!QFile::exists(m_fixture->at(u"codex/home"_s)));
        QCOMPARE(calls(u"/usage"_s).size(), 1);
        QVERIFY(QFile::remove(m_fixture->at(u"claude/usage-wait"_s)));
        QTRY_COMPARE(m_readings.size(), 2);
        QCOMPARE(m_readings.at(0).agent, u"claude"_s);
        QCOMPARE(m_readings.at(1).agent, u"codex"_s);
    }

    void takesNothingOfTheAccountBefore()
    {
        work();
        QTRY_COMPARE(m_readings.size(), 1);
        signIn("another");
        advance(10min);
        QTRY_COMPARE(m_readings.size(), 2);
        QCOMPARE(m_readings.last().accountId, idOf("another"));
        // Nobody can say whose it would be.
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"^cannot read how much"_s));
        m_fixture->write(u"claude/answer"_s, R"({"loggedIn": false})");
        const qsizetype asked = calls(u"/usage"_s).size();
        advance(10min);
        QTRY_VERIFY(!m_watch->status().last()["error"_L1].toString().isEmpty());
        QCOMPARE(calls(u"/usage"_s).size(), asked);
        QCOMPARE(m_readings.size(), 2);
    }

    void leavesTheAppsOwnAccount()
    {
        Event event = eventOf(u"claude"_s, {});
        event.accountId = idOf("the app's");
        event.accountPlace = u"Claude Desktop"_s;
        m_watch->note(event);
        advance(2min);
        QTest::qWait(50);
        QCOMPARE(calls(u"/usage"_s).size(), 0);
        QCOMPARE(m_readings.size(), 0);
        QVERIFY(!m_watch->status().first()["error"_L1].toString().isEmpty());
    }

    void asksCodex()
    {
        m_fixture->write(u"codex/limits"_s, kCodexLimits);
        work(u"codex"_s);
        QTRY_COMPARE(m_readings.size(), 1);
        QCOMPARE(m_readings.first().agent, u"codex"_s);
        QCOMPARE(m_readings.first().limits.first().minutes, 43200);
        QFile home(m_fixture->at(u"codex/home"_s));
        QVERIFY(home.open(QIODevice::ReadOnly));
        QCOMPARE(home.readAll(), QByteArray()); // the usual folder is not named
    }

    void keepsCodexsWordsHere()
    {
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"codex does not say$"_s));
        work(u"codex"_s);
        QTRY_COMPARE(m_readings.size(), 1);
        QCOMPARE(m_readings.first().trouble, Trouble::NoAnswer);
        QVERIFY(!QJsonDocument(m_watch->status()).toJson().contains("example.com"));
    }

    void asksAntigravity()
    {
        m_fixture->write(u"claude/usage-answer"_s, R"({"command": {"name": "usage", "data":
            {"groups": [{"name": "Models", "buckets": [
                {"window": "5h", "remaining_fraction": 0.5}]}]}}})");
        work(u"antigravity"_s);
        QTRY_COMPARE(m_readings.size(), 1);
        QCOMPARE(m_readings.first().limits.first().used, std::optional(50));
        QCOMPARE(calls(u"--json"_s).size(), 1);
    }

    // A test copy runs none that its config does not name.
    void aTestCopyLooksForNone()
    {
        m_mayLook = false;
        start();
        m_fixture->write(u"codex/limits"_s, kCodexLimits);
        work(u"codex"_s);
        work(u"antigravity"_s);
        work();
        QTRY_COMPARE(m_readings.size(), 1);
        QCOMPARE(m_readings.first().agent, u"claude"_s);
        advance(2min);
        QTest::qWait(50);
        QCOMPARE(m_readings.size(), 1);
        m_mayLook = true;
    }

private:
    static constexpr char kCodexLimits[] =
        R"({"rateLimits": {"primary": {"usedPercent": 3, "windowDurationMins": 43200}}})";

    static QString idOf(const QByteArray &who)
    {
        return accountId(u"claude"_s, QString::fromLatin1(who + "@example.com"), u"1a-2b"_s);
    }
    void signIn(const QByteArray &who)
    {
        const QJsonObject answer{{"loggedIn"_L1, true},
                                 {"email"_L1, QString::fromLatin1(who + "@example.com")},
                                 {"orgId"_L1, "1a-2b"_L1}};
        m_fixture->write(u"claude/answer"_s, QJsonDocument(answer).toJson());
    }
    Time now() const
    {
        return kStart + std::chrono::duration_cast<std::chrono::milliseconds>(SteadyClock::now() -
                                                                              m_started);
    }
    static void advance(std::chrono::milliseconds by) { VirtualTime::get().advance(by); }

    void start()
    {
        m_watch.reset();
        m_started = SteadyClock::now();
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        QString path = m_fixture->at(u"bin"_s);
#ifdef Q_OS_WIN
        // The programs there are copies, which find Qt nowhere else.
        path += QDir::listSeparator() + environment.value(u"PATH"_s);
#endif
        environment.insert(u"PATH"_s, path);
        environment.insert(u"FAKE_CLAUDE_FOLDER"_s, m_fixture->at(u"claude"_s));
        environment.insert(u"FAKE_CODEX_FOLDER"_s, m_fixture->at(u"codex"_s));
        m_accounts = std::make_unique<AccountIds>(
            m_fixture->paths, m_fixture->config,
            AccountIds::Options{.environment = environment, .mayLookForClaude = m_mayLook});
        UsageWatch::Options options;
        options.environment = environment;
        options.mayLookForPrograms = m_mayLook;
        options.clock = [this] { return now(); };
        m_watch = std::make_unique<UsageWatch>(m_fixture->paths, m_fixture->config, *m_accounts,
                                               options);
        connect(m_watch.get(), &UsageWatch::taken, this,
                [this](const UsageReading &reading) { m_readings.append(reading); });
        connect(m_watch.get(), &UsageWatch::checked, this,
                [this](const QString &, const FormatCheck &check) { m_checks.append(check); });
    }

    Event eventOf(const QString &agent, const QString &configFolder)
    {
        AgentEvent read;
        read.event.agent = agent;
        read.event.type = EventType::TurnStart;
        read.event.time = now();
        read.configFolder = configFolder;
        if (!waitUntil([&] { return !m_accounts->of(read).id.isEmpty(); }))
            qFatal("no account");
        const AccountIds::Known known = m_accounts->of(read);
        read.event.accountId = known.id;
        read.event.accountPlace = known.place;
        return read.event;
    }
    void work(const QString &agent = u"claude"_s, const QString &configFolder = {})
    {
        m_watch->note(eventOf(agent, configFolder));
    }

    // Those that the program in the place of claude got with that argument.
    QList<QJsonObject> calls(const QString &argument) const
    {
        QList<QJsonObject> calls;
        const QDir folder(m_fixture->at(u"claude"_s));
        for (const QString &name : folder.entryList({u"*.json"_s}, QDir::Files)) {
            QFile file(folder.filePath(name));
            if (!file.open(QIODevice::ReadOnly))
                continue;
            const QJsonObject call = QJsonDocument::fromJson(file.readAll()).object();
            if (call["arguments"_L1].toArray().contains(argument) &&
                !call["arguments"_L1].toArray().contains("auth"_L1))
                calls.append(call);
        }
        return calls;
    }

    std::unique_ptr<QueueFixture> m_fixture;
    std::unique_ptr<AccountIds> m_accounts;
    std::unique_ptr<UsageWatch> m_watch;
    QList<UsageReading> m_readings;
    QList<FormatCheck> m_checks;
    SteadyClock::time_point m_started;
    bool m_mayLook = true;
};

QTEST_GUILESS_MAIN(UsageWatchTest)
#include "tst_usagewatch.moc"
