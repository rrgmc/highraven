// Agents that end without a word, through the real programs: a stand-in for Claude Code whose hooks
// tell Watcher of its session, and which is killed.
#include "paired/CollectorWatch.h"
#include "platform/core/AppPaths.h"
#include "platform/core/InstanceLock.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"
#include "protocol/Time.h"
#include "support/AskCollector.h"
#include "support/Program.h"
#include "support/TestFolder.h"
#include "support/Wait.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>

#include <memory>

using namespace highraven;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

constexpr auto kLong = 60s; // on a busy computer

// The time now, as the programs write it.
Time now()
{
    return Time(std::chrono::milliseconds(QDateTime::currentMSecsSinceEpoch()));
}

} // namespace

class KilledAgentsTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup() { m_failed = m_failed || QTest::currentTestFailed(); }
    void cleanupTestCase();

    // In this order, each going on with what the one before left.
    void whileWatcherRuns();
    void itIsResumed();
    void whileWatcherIsAway();

private:
    QString at(const QString &path) const { return m_folder.filePath(path); }
    std::unique_ptr<QProcess> startAgent() const;
    // One hook of the agent, from its start to its end.
    static void tell(QProcess &agent, const QString &session, const QString &event);
    static void kill(QProcess &agent);
    void startWatcher();
    bool isWatcherRunning() const
    {
        InstanceLock lock(*m_paths, App::Watcher);
        return lock.take() == InstanceLock::Result::AlreadyRunning;
    }
    QJsonObject session(const QString &id) const;
    QString stateOf(const QString &id) const { return session(id)["state"_L1].toString(); }

    bool m_failed = false;
    TestFolder m_folder{u"data"_s};
    std::unique_ptr<AppPaths> m_paths;
    std::unique_ptr<Program> m_collector;
    std::unique_ptr<Program> m_watcher;
    std::unique_ptr<QProcess> m_survivor; // which nothing may end
    std::unique_ptr<QProcess> m_resumed;
};

void KilledAgentsTest::initTestCase()
{
    m_paths = std::make_unique<AppPaths>(at(u"data"_s));
    QVERIFY(QDir().mkpath(at(u"home"_s)));
    const QString config = m_paths->configFile(App::Watcher);
    QVERIFY(ensurePrivateFolder(QFileInfo(config).path()));
    QVERIFY(writePrivateFile(config, R"({"machine":"laptop"})"));
    m_collector = std::make_unique<Program>(
        u"highraven-collector"_s, QStringList{u"--data"_s, at(u"data"_s), u"run"_s, u"storing"_s},
        at(u"home"_s));
    m_collector->start();
    QVERIFY2(m_collector->waitForOutput("running for"), m_collector->errorOutput().constData());
    // Pairs by itself, as they share a computer.
    QVERIFY(useSystemTls());
    CollectorWatch watch(*m_paths, TokenKind::Watcher);
    QString error;
    QVERIFY2(watch.start(&error), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(watch.current() && watch.current()->isAnswering(), kLong);
    startWatcher();
}

void KilledAgentsTest::init()
{
    if (m_failed)
        QSKIP("what comes before it failed");
}

void KilledAgentsTest::cleanupTestCase()
{
    for (const auto &agent : {m_survivor.get(), m_resumed.get()}) {
        if (agent)
            kill(*agent);
    }
    m_watcher.reset();
    m_collector.reset();
    QVERIFY2(!isWatcherRunning(), "a Watcher was left running");
    if (m_failed) {
        QFile log(m_paths->dataFolder(App::Watcher) + u"/watcher.log"_s);
        if (log.open(QIODevice::ReadOnly))
            qInfo("%s", log.readAll().constData());
    }
}

std::unique_ptr<QProcess> KilledAgentsTest::startAgent() const
{
    auto agent = std::make_unique<QProcess>();
    Program hook(u"highraven-hook"_s, {}, at(u"home"_s));
    QProcessEnvironment environment = hook.process().processEnvironment();
    const QStringList variables = environment.keys();
    for (const QString &variable : variables) { // of a session that runs this test
        if (variable.startsWith("CLAUDE"_L1) || variable.startsWith("HIGHRAVEN"_L1))
            environment.remove(variable);
    }
    agent->setProcessEnvironment(environment);
    agent->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    agent->start(QStringLiteral(HIGHRAVEN_AGENT),
                 {hook.process().program(), u"--data"_s, at(u"data"_s), u"--agent"_s, u"claude"_s});
    return agent;
}

void KilledAgentsTest::tell(QProcess &agent, const QString &session, const QString &event)
{
    const QJsonObject input{{"session_id"_L1, session},
                            {"hook_event_name"_L1, event},
                            {"prompt"_L1, "Fix the cart"_L1}};
    agent.write(QJsonDocument(input).toJson(QJsonDocument::Compact) + '\n');
    QVERIFY(agent.waitForReadyRead(60000));
    QCOMPARE(agent.readAll().trimmed(), QByteArray("told"));
}

void KilledAgentsTest::kill(QProcess &agent)
{
    agent.kill();
    QVERIFY(agent.waitForFinished(60000));
}

void KilledAgentsTest::startWatcher()
{
    m_watcher = std::make_unique<Program>(
        u"highraven-collector"_s, QStringList{u"--data"_s, at(u"data"_s), u"run"_s, u"watching"_s},
        at(u"home"_s));
    m_watcher->start();
    QVERIFY2(m_watcher->waitForOutput("running for"), m_watcher->errorOutput().constData());
}

QJsonObject KilledAgentsTest::session(const QString &id) const
{
    return testing::askCollector(*m_paths, "GET", "/sessions/claude:" + id.toUtf8())
        .json()
        .value_or(QJsonObject());
}

void KilledAgentsTest::whileWatcherRuns()
{
    m_survivor = startAgent();
    tell(*m_survivor, u"survivor"_s, u"UserPromptSubmit"_s);
    const auto agent = startAgent();
    tell(*agent, u"cart"_s, u"UserPromptSubmit"_s);
    QTRY_COMPARE_WITH_TIMEOUT(stateOf(u"cart"_s), u"working"_s, kLong);
    const Time before = now();
    kill(*agent);
    const Time after = now();
    QTRY_COMPARE_WITH_TIMEOUT(stateOf(u"cart"_s), u"ended"_s, kLong);
    const QJsonObject cart = session(u"cart"_s);
    QCOMPARE(cart["state_origin"_L1].toString(), u"liveness"_s);
    QVERIFY(!cart.contains("state_event_at"_L1)); // Watcher saw it
    const auto since = timeFromText(cart["state_since"_L1].toString());
    QVERIFY(isSet(since));
    QVERIFY(since >= before - 50ms); // the clock of a process's end ticks more slowly on Windows
#ifdef Q_OS_WIN
    QVERIFY(since <= after + 50ms);
#else
    Q_UNUSED(after) // it is when Watcher noticed
#endif
}

void KilledAgentsTest::itIsResumed()
{
    m_resumed = startAgent();
    tell(*m_resumed, u"cart"_s, u"UserPromptSubmit"_s);
    QTRY_COMPARE_WITH_TIMEOUT(stateOf(u"cart"_s), u"working"_s, kLong);
}

void KilledAgentsTest::whileWatcherIsAway()
{
    const auto agent = startAgent();
    tell(*agent, u"shop"_s, u"UserPromptSubmit"_s);
    QTRY_COMPARE_WITH_TIMEOUT(stateOf(u"shop"_s), u"working"_s, kLong);
    // On purpose, or the next hook would start it again.
    Program stop(u"highraven-collector"_s, {u"--data"_s, at(u"data"_s), u"stop"_s, u"watching"_s},
                 at(u"home"_s));
    QVERIFY(stop.run());
    QCOMPARE(stop.process().exitCode(), 0);
    QVERIFY(m_watcher->process().waitForFinished(60000));
    tell(*agent, u"shop"_s, u"Stop"_s); // into the spool
    kill(*agent);
    QVERIFY(!isWatcherRunning());
    QCOMPARE(stateOf(u"shop"_s), u"working"_s); // nobody has said more
    const Time before = now();
    startWatcher();
    QTRY_COMPARE_WITH_TIMEOUT(stateOf(u"shop"_s), u"ended"_s, kLong);
    const QJsonObject shop = session(u"shop"_s);
    QCOMPARE(shop["state_origin"_L1].toString(), u"liveness"_s);
    // When it was noticed, and the last that was heard.
    const auto since = timeFromText(shop["state_since"_L1].toString());
    const auto heard = timeFromText(shop["state_event_at"_L1].toString());
    QVERIFY(isSet(since) && isSet(heard));
    QVERIFY(since >= before);
    QVERIFY(heard < before);

    QCOMPARE(stateOf(u"survivor"_s), u"working"_s);
    QCOMPARE(stateOf(u"cart"_s), u"working"_s);
}

QTEST_GUILESS_MAIN(KilledAgentsTest)
#include "tst_killedagents.moc"
