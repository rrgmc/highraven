// Several collectors and one Reporter, all as the real programs, on loopback and in folders of the
// test: pairing by the commands, a collector that goes away and comes back, one that has moved, a
// stranger at a known address, and a machine that is removed.
#include "platform/channel/ProgramChannel.h"
#include "platform/core/InstanceLock.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"
#include "secure/LocalPairing.h"
#include "support/AskCollector.h"
#include "support/Program.h"
#include "support/TestFolder.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTest>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <utility>

using namespace highraven;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

bool write(const QString &file, const QJsonObject &json)
{
    return ensurePrivateFolder(QFileInfo(file).path()) &&
           writePrivateFile(file, QJsonDocument(json).toJson());
}

// The collector program with a data folder of its own.
class CollectorProgram
{
public:
    explicit CollectorProgram(const QString &name, const QString &folder = {})
        : m_data(folder.isEmpty() ? m_folder.path() : folder), m_paths(m_data), m_name(name)
    {
    }

    // Also when a test fails, as only a collector that stops takes its key out of Windows' store.
    ~CollectorProgram()
    {
        if (m_program && m_program->process().state() == QProcess::Running)
            m_program->stop();
    }
    Q_DISABLE_COPY_MOVE(CollectorProgram)

    const AppPaths &paths() const { return m_paths; }
    quint16 port() const { return m_port; }
    QString place() const { return u"127.0.0.1:%1"_s.arg(m_port); }

    // At the port that it had, or the first time at a free one of the system's choice: another
    // program can take one that was only seen to be free.
    bool start()
    {
        QJsonObject config{{"name"_L1, m_name}, {"listen"_L1, "127.0.0.1"_L1}, {"port"_L1, m_port}};
        // In a machine's folder, Reporter's app would take it for its own: on macOS "start" starts
        // the app, whose first start keeps a collector that runs as the primary, and stops it as it
        // ends. "off" leaves it to the test; the collector runs whatever its role.
        if (m_data != m_folder.path())
            config.insert("role"_L1, "off"_L1);
        if (!write(m_paths.configFile(App::Collector), config))
            return false;
        m_program = std::make_unique<Program>(u"highraven-collector"_s, command({u"run"_s}));
        m_program->start();
        QString error;
        std::optional<LocalPairing> local;
        if (m_program->waitForOutput("running for"))
            local = LocalPairing::read(m_paths.dataFolder(App::Collector), &error);
        if (!local) {
            qWarning("%s %s", qPrintable(error), m_program->errorOutput().constData());
            return false;
        }
        m_port = local->port;
        return true;
    }
    bool startAt(quint16 port)
    {
        m_port = port;
        return start();
    }
    bool stop()
    {
        const bool done = m_program->stop() && m_program->process().exitCode() == 0;
        m_program.reset();
        return done;
    }
    QStringList command(const QStringList &arguments) const
    {
        return QStringList{u"--data"_s, m_data} + arguments;
    }

    // The sessions of the events that it has, in their order, from its database.
    QStringList events() const
    {
        QStringList ids;
        {
            QSqlDatabase database = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"look"_s);
            database.setDatabaseName(m_paths.dataFolder(App::Collector) + u"/collector.db"_s);
            database.setConnectOptions(u"QSQLITE_OPEN_READONLY"_s);
            if (!database.open())
                return {u"cannot open"_s};
            QSqlQuery query(database);
            query.exec(u"SELECT session_id FROM events ORDER BY time, number"_s);
            while (query.next())
                ids.append(query.value(0).toString().section(u':', 1));
        }
        QSqlDatabase::removeDatabase(u"look"_s);
        return ids;
    }
    QJsonArray machines() const
    {
        return testing::askCollector(m_paths, "GET", "/machines")
            .json()
            .value_or(QJsonObject())["machines"_L1]
            .toArray();
    }

private:
    const TestFolder m_folder;
    const QString m_data;
    const AppPaths m_paths;
    const QString m_name;
    quint16 m_port = 0;
    std::unique_ptr<Program> m_program;
};

// The laptop: its hooks, its Reporter and the commands of that.
class Machine
{
public:
    explicit Machine(const QString &name)
    {
        QDir().mkpath(m_folder.filePath(u"home"_s));
        write(paths().configFile(App::Reporter),
              {{"machine"_L1, name}, {"heartbeat_seconds"_L1, 0}});
    }
    ~Machine()
    {
        if (isRunning())
            killProcess(status()["pid"_L1].toInteger());
    }

    AppPaths paths() const { return AppPaths(data()); }
    QString data() const { return m_folder.filePath(u"data"_s); }
    std::unique_ptr<Program> command(const QStringList &arguments) const
    {
        return std::make_unique<Program>(u"highraven-reporter"_s,
                                         QStringList{u"--data"_s, data()} + arguments,
                                         m_folder.filePath(u"home"_s));
    }
    QString say(const QStringList &arguments) const
    {
        const auto program = command(arguments);
        program->run();
        return QString::fromUtf8(program->output() + program->errorOutput());
    }
    bool isRunning() const
    {
        InstanceLock lock(paths(), App::Reporter);
        return lock.take() == InstanceLock::Result::AlreadyRunning;
    }
    QJsonObject status() const
    {
        return askProgram(paths(), App::Reporter, {{"do"_L1, "status"_L1}}, 2s)
            .value_or(QJsonObject());
    }
    // What Reporter says of the collector with this name.
    QJsonObject collector(const QString &name) const
    {
        const QJsonArray all = status()["collectors"_L1].toArray();
        for (const QJsonValue &one : all) {
            if (one["name"_L1] == name)
                return one.toObject();
        }
        return {};
    }
    // One event of a new session, from the hook program. The hook's own time in milliseconds.
    qint64 work(const QString &session) const
    {
        Program hook(u"highraven-hook"_s, {u"--data"_s, data(), u"--agent"_s, u"claude"_s},
                     m_folder.filePath(u"home"_s));
        QProcessEnvironment environment = hook.process().processEnvironment();
        for (const QString &variable : environment.keys()) { // of a session that runs this test
            if (variable.startsWith("CLAUDE"_L1) || variable.startsWith("HIGHRAVEN"_L1))
                environment.remove(variable);
        }
        hook.process().setProcessEnvironment(environment);
        const QJsonObject input{{"hook_event_name"_L1, "UserPromptSubmit"_L1},
                                {"session_id"_L1, session},
                                {"cwd"_L1, m_folder.filePath(u"home"_s)}};
        QElapsedTimer timer;
        timer.start();
        hook.run(QJsonDocument(input).toJson());
        return timer.elapsed();
    }

private:
    const TestFolder m_folder{u"data"_s};
};

// What the user types. On Unix QProcess only keeps it until that program has its turn, so waiting
// for another one would leave it unsent.
bool type(Program &program, const QByteArray &text)
{
    return program.process().write(text) == text.size() && program.process().waitForBytesWritten();
}

QByteArray numberIn(const QByteArray &output)
{
    static const QRegularExpression six(u"\\d{6}"_s);
    const qsizetype at = output.indexOf("number");
    return six.match(QString::fromUtf8(output.mid(at))).captured().toLatin1();
}

// What Reporter says of itself and has logged, for a wait that was in vain.
QByteArray storyOf(const Machine &machine)
{
    QFile log(machine.paths().dataFolder(App::Reporter) + u"/reporter.log"_s);
    QByteArray lines = "no log";
    if (log.open(QIODevice::ReadOnly))
        lines = log.readAll();
    return QJsonDocument(machine.status()).toJson() + lines.last(std::min(lines.size(), 8000LL));
}

} // namespace

// Once the limit is over it says why. The macros of Qt Test wait twice as long again before that,
// and then the limit of the whole test comes first.
#define WAIT_UNTIL(condition, limit)                                                               \
    do {                                                                                           \
        if (!QTest::qWaitFor([&] { return condition; }, limit)) {                                  \
            step(("in vain: " #condition "\n" + storyOf(laptop)).constData());                     \
            QFAIL("waited in vain for " #condition);                                               \
        }                                                                                          \
    } while (false)

class SeveralCollectorsTest : public QObject
{
    Q_OBJECT

private slots:
    void init() { m_since.start(); }
    void pairsAndFollows();
    void refusedByHand();
    void findsOneThatHasMoved();

private:
    // At once, unlike the messages of Qt Test, which come when a test function has ended: one that
    // is stopped for its time limit says only this.
    void step(const char *what) const
    {
        std::fprintf(stderr, "%6.1f s: %s\n", static_cast<double>(m_since.elapsed()) / 1000, what);
        std::fflush(stderr);
    }
    // Both commands, each with its user. `first` is what the machine's user types to choose.
    void pair(const Machine &machine, const CollectorProgram &collector,
              const QStringList &arguments, const QByteArray &choice = {}, bool agree = true);

    QElapsedTimer m_since;
};

void SeveralCollectorsTest::pair(const Machine &machine, const CollectorProgram &collector,
                                 const QStringList &arguments, const QByteArray &choice, bool agree)
{
    Program there(u"highraven-collector"_s, collector.command({u"pair"_s}));
    there.start();
    QVERIFY2(there.waitForOutput("Open for pairing"), there.errorOutput().constData());
    const auto here = machine.command(QStringList{u"pair"_s} + arguments);
    here->start();
    if (!choice.isEmpty()) {
        QVERIFY2(here->waitForOutput("Type its number"), here->output().constData());
        QVERIFY(type(*here, choice));
    }
    QVERIFY2(here->waitForOutput("(y/n)"), here->errorOutput().constData());
    QVERIFY2(there.waitForOutput("(y/n)"), there.errorOutput().constData());
    QCOMPARE(numberIn(here->output()).size(), 6);
    QCOMPARE(numberIn(here->output()), numberIn(there.output()));
    QVERIFY(there.output().contains("\"laptop\" wants to connect"));
    QVERIFY(type(there, agree ? "y\n" : "n\n"));
    if (!agree) {
        QVERIFY(here->process().waitForFinished());
        QCOMPARE(here->process().exitCode(), 1);
        QVERIFY(there.kill());
        return;
    }
    QVERIFY(type(*here, "y\n"));
    QVERIFY(here->process().state() == QProcess::NotRunning || here->process().waitForFinished());
    QVERIFY2(here->process().exitCode() == 0, here->errorOutput().constData());
    QVERIFY(there.process().state() == QProcess::NotRunning || there.process().waitForFinished());
    QVERIFY2(there.process().exitCode() == 0, there.errorOutput().constData());
}

void SeveralCollectorsTest::pairsAndFollows()
{
    CollectorProgram home(u"Home"_s);
    CollectorProgram office(u"Office"_s);
    QVERIFY(home.start());
    QVERIFY(office.start());
    const Machine laptop(u"laptop"_s);
    pair(laptop, home, {home.place()});
    if (QTest::currentTestFailed())
        return;
    pair(laptop, office, {office.place()});
    if (QTest::currentTestFailed())
        return;
    step("both are paired");
    QCOMPARE(home.machines().size(), 1);
    QCOMPARE(home.machines()[0]["name"_L1].toString(), u"laptop"_s);

    QCOMPARE(laptop.command({u"start"_s})->run(), true);
    WAIT_UNTIL(laptop.collector(u"Home"_s)["followed"_L1].toBool(), 30000);
    step("the main one is followed");
    laptop.work(u"one"_s);
    WAIT_UNTIL(home.events() == QStringList{u"one"_s}, 30000);
    WAIT_UNTIL(office.events() == QStringList{u"one"_s}, 30000);
    step("both have the first event");

    // The main one stops. The other goes on getting events at once, and is followed when the user
    // says so.
    const QString tooEarly = laptop.say({u"collectors"_s, u"use"_s, u"Office"_s});
    QVERIFY2(tooEarly.contains("only used while"_L1), qPrintable(tooEarly));
    QVERIFY(home.stop());
    QVERIFY(laptop.work(u"two"_s) < 5000); // no session waits for it
    WAIT_UNTIL(office.events() == (QStringList{u"one"_s, u"two"_s}), 10000);
    QVERIFY(laptop.collector(u"Home"_s)["followed"_L1].toBool());
    step("the other has the second");
    const QString agreed = laptop.say({u"collectors"_s, u"use"_s, u"Office"_s});
    QVERIFY2(agreed.contains("until \"Home\" is back"_L1), qPrintable(agreed));
    WAIT_UNTIL(laptop.collector(u"Office"_s)["followed"_L1].toBool(), 30000);
    step("the other is followed");
    laptop.work(u"three"_s);
    WAIT_UNTIL(office.events().size() == 3, 10000);
    QCOMPARE(laptop.collector(u"Home"_s)["queued"_L1].toInt(), 2);
    QCOMPARE(home.events(), QStringList{u"one"_s});
    step("the other has the third");

    // It comes back, and gets what it missed, once and in order. It is not followed yet.
    QVERIFY(home.start());
    const QStringList all{u"one"_s, u"two"_s, u"three"_s};
    WAIT_UNTIL(home.events() == all, 60000);
    step("the main one has what it missed");
    QVERIFY(laptop.collector(u"Office"_s)["followed"_L1].toBool());

    // Meanwhile a stranger with another key takes the place of the second one.
    const quint16 place = office.port();
    QVERIFY(office.stop());
    CollectorProgram stranger(u"Office"_s);
    QVERIFY(stranger.startAt(place));
    // There is nothing better than the main one now, steady or not.
    WAIT_UNTIL(laptop.collector(u"Home"_s)["followed"_L1].toBool(), 30000);
    step("the main one is followed again");
    laptop.work(u"four"_s);
    WAIT_UNTIL(home.events().size() == 4, 10000);
    QVERIFY(!laptop.collector(u"Office"_s)["reached"_L1].toBool());
    QVERIFY(laptop.collector(u"Office"_s)["queued"_L1].toInt() >= 1);
    QCOMPARE(stranger.events(), QStringList());
    QCOMPARE(stranger.machines().size(), 0);
    step("the stranger got nothing");
    QVERIFY(stranger.stop());
    QVERIFY(office.start());
    WAIT_UNTIL(office.events() == all + QStringList{u"four"_s}, 60000);
    step("the other has what it missed");

    // Where there is no screen, its owner lets it work as a secondary, and takes that back.
    for (const auto &[word, state] : {std::pair{u"allow-secondary"_s, u"allowed"_s},
                                      std::pair{u"deny-secondary"_s, QString()}}) {
        Program secondary(u"highraven-collector"_s,
                          office.command({u"machines"_s, word, u"laptop"_s}));
        QVERIFY(secondary.run());
        QVERIFY2(secondary.process().exitCode() == 0, secondary.errorOutput().constData());
        QCOMPARE(office.machines().first()["secondary"_L1].toString(), state);
    }
    Program nobody(u"highraven-collector"_s,
                   office.command({u"machines"_s, u"allow-secondary"_s, u"nobody"_s}));
    QVERIFY(nobody.run());
    QCOMPARE(nobody.process().exitCode(), 1);
    step("a secondary allowed and taken back");

    // Removed at the collector: refused at once, and told so. The other one goes on.
    Program remove(u"highraven-collector"_s,
                   office.command({u"machines"_s, u"remove"_s, u"laptop"_s}));
    QVERIFY(remove.run());
    QVERIFY2(remove.process().exitCode() == 0, remove.errorOutput().constData());
    QCOMPARE(office.machines().size(), 0);
    laptop.work(u"five"_s);
    WAIT_UNTIL(home.events().size() == 5, 10000);
    WAIT_UNTIL(laptop.collector(u"Office"_s)["last_error"_L1].toString().contains("removed"_L1),
               30000);
    step("the other has removed it");
    QCOMPARE(office.events().size(), 4);
    const QString said = laptop.say({u"collectors"_s});
    QVERIFY2(said.contains("removed from the collector"_L1), qPrintable(said));

    // Paired again, it gets what came since, and the laptop is one machine there.
    pair(laptop, office, {office.place()});
    if (QTest::currentTestFailed())
        return;
    WAIT_UNTIL(office.events().size() == 5, 60000);
    QCOMPARE(office.machines().size(), 1);
    step("paired again, with all events");

    // Off the list from the machine's side: the collector forgets it too.
    const QString forgotten = laptop.say({u"collectors"_s, u"remove"_s, u"Office"_s});
    QVERIFY2(forgotten.contains("off the list"_L1), qPrintable(forgotten));
    QCOMPARE(office.machines().size(), 0);
    WAIT_UNTIL(laptop.status()["collectors"_L1].toArray().size() == 1, 30000);
    step("off the list");

    QCOMPARE(laptop.command({u"stop"_s})->run(), true);
    QVERIFY(!laptop.isRunning());
    QVERIFY(home.stop());
    QVERIFY(office.stop());
    QCOMPARE(home.events().size(), 5); // nothing twice
    QCOMPARE(office.events().size(), 5);
}

void SeveralCollectorsTest::refusedByHand()
{
    CollectorProgram home(u"Home"_s);
    QVERIFY(home.start());
    const Machine laptop(u"laptop"_s);
    pair(laptop, home, {home.place()}, {}, false);
    if (QTest::currentTestFailed())
        return;
    QCOMPARE(home.machines().size(), 0);
    QVERIFY(laptop.say({u"collectors"_s}).contains("no collector is paired"_L1));
    QVERIFY(home.stop());
}

// With the discovery port of one folder, as test copies have: so the collector shares the laptop's.
// Without its pairing.json it is a stranger's computer all the same.
void SeveralCollectorsTest::findsOneThatHasMoved()
{
    const Machine laptop(u"laptop"_s);
    CollectorProgram home(u"Home"_s, laptop.data());
    QVERIFY(home.start());
    pair(laptop, home, {}, "1\n"); // chosen from what discovery found
    if (QTest::currentTestFailed())
        return;
    const quint16 before = home.port();
    QVERIFY(home.stop());
    QVERIFY(home.startAt(0));
    QVERIFY(home.port() != before);
    QVERIFY(QFile::remove(laptop.paths().dataFolder(App::Collector) + u"/pairing.json"_s));

    QCOMPARE(laptop.command({u"start"_s})->run(), true);
    step("it has moved");
    laptop.work(u"one"_s);
    // Longer than the minute between two searches, as the answer to the first can be lost.
    WAIT_UNTIL(home.events() == QStringList{u"one"_s}, 80000);
    step("it was found");
    QCOMPARE(laptop.collector(u"Home"_s)["address"_L1].toString(), home.place());
    QCOMPARE(laptop.status()["collectors"_L1].toArray().size(), 1);
    QCOMPARE(laptop.command({u"stop"_s})->run(), true);
    QVERIFY(home.stop());
}

QTEST_GUILESS_MAIN(SeveralCollectorsTest)
#include "tst_severalcollectors.moc"
