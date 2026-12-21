// A secondary collector made the primary, as the app's Make This the Primary does it, with both
// collectors as the real programs, on loopback and in folders of the test (docs/one-app.md, "When
// the primary is gone for good"): it keeps what it copied, its settings are its own, and nothing of
// it goes to the old primary any more. That one is told later, once a minute, which
// tst_replacedprimary covers.
#include "CollectorPrograms.h"
#include "collector/Events.h"
#include "paired/PairedList.h"
#include "protocol/ProtocolVersion.h"
#include "secure/PinnedClient.h"
#include "secure/Tls.h"
#include "tray/CollectorRole.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTest>

#include <algorithm>
#include <chrono>
#include <cstdio>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

const QJsonObject kGitLab{
    {"host"_L1, "gitlab.example"_L1}, {"kind"_L1, "gitlab"_L1}, {"token"_L1, "SECRET-1"_L1}};

// What the machine's app does to let its collector be a secondary (docs/protocol.md, "A
// secondary's token"): it asks the primary with its UI's token, and keeps the answer in its list.
QString askForToken(const Machine &laptop, const CollectorProgram &primary)
{
    QString error;
    const PairedList list(laptop.paths());
    const auto content = list.load(&error);
    if (!content || content->collectors.size() != 1)
        return u"no list: "_s + error;
    const KnownCollector known = content->collectors.first();
    PinnedClient client(known.id);
    client.setAddress(u"127.0.0.1"_s, primary.port());
    client.setToken(known.uiToken);
    client.setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    PinnedAnswer answer;
    QEventLoop loop;
    QObject::connect(client.send("POST", "/machines/this/secondary", {}, 30s),
                     &PinnedReply::finished, &loop, [&](const PinnedAnswer &given) {
                         answer = given;
                         loop.quit();
                     });
    loop.exec();
    const QByteArray token =
        answer.json().value_or(QJsonObject())["collector_token"_L1].toString().toLatin1();
    if (token.isEmpty())
        return u"no token: %1 %2"_s.arg(answer.status).arg(QString::fromUtf8(answer.body));
    const bool kept = list.change(
        [&](PairedList::Content &now) {
            if (KnownCollector *found = now.find(known.id))
                found->collectorToken = token;
        },
        &error);
    return kept ? QString() : error;
}

QJsonObject fileOf(const CollectorProgram &collector)
{
    QFile file(collector.paths().configFile(App::Collector));
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()
                                          : QJsonObject();
}

Time now()
{
    return std::chrono::time_point_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now());
}

// As Reporter would send them to each collector that the laptop is paired with.
bool post(const CollectorProgram &collector, const QList<Event> &events)
{
    QJsonArray array;
    for (const Event &event : events)
        array.append(event.toJson());
    return askCollector(collector.paths(), "POST", "/events", {{"events"_L1, array}}).status == 200;
}

bool isArchived(const CollectorProgram &collector, const Script &script)
{
    return collector.ask("GET", "/sessions/" + script.key().toUtf8())["archived"_L1].toBool();
}

// One value from the collector's database, read while it runs; "none" for no row.
QString valueIn(const CollectorProgram &collector, const QString &statement)
{
    QString value = u"cannot open"_s;
    {
        QSqlDatabase database = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"look"_s);
        database.setDatabaseName(collector.paths().dataFolder(App::Collector) + u"/collector.db"_s);
        database.setConnectOptions(u"QSQLITE_OPEN_READONLY"_s);
        if (database.open()) {
            QSqlQuery query(database);
            value = query.exec(statement) && query.next() ? query.value(0).toString() : u"none"_s;
        }
    }
    QSqlDatabase::removeDatabase(u"look"_s);
    return value;
}

QString setting(const CollectorProgram &collector, const QString &name)
{
    return valueIn(collector, u"SELECT value FROM settings WHERE name = '%1'"_s.arg(name));
}

QString unsentMarks(const CollectorProgram &collector)
{
    return valueIn(collector, u"SELECT COUNT(*) FROM sessions WHERE marks_unsent != 0"_s);
}

QString primaryMachines(const CollectorProgram &collector)
{
    return valueIn(collector, u"SELECT COUNT(*) FROM primary_machines"_s);
}

} // namespace

// Once the limit is over it says why.
#define WAIT_UNTIL(condition, limit)                                                               \
    do {                                                                                           \
        if (!QTest::qWaitFor([&] { return condition; }, limit)) {                                  \
            step(("in vain: " #condition "\n" + QJsonDocument(laptop.status()).toJson())           \
                     .constData());                                                                \
            QFAIL("waited in vain for " #condition);                                               \
        }                                                                                          \
    } while (false)

class NewPrimaryTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY(useSystemTls()); }
    void init() { m_since.start(); }
    void becomesThePrimary();

private:
    void step(const char *what) const
    {
        std::fprintf(stderr, "%6.1f s: %s\n", static_cast<double>(m_since.elapsed()) / 1000, what);
        std::fflush(stderr);
    }

    QElapsedTimer m_since;
};

void NewPrimaryTest::becomesThePrimary()
{
    CollectorProgram home(u"Home"_s);
    QVERIFY(home.start());
    const Machine machine(u"laptop"_s);
    pairWith(machine, home, {home.place()});
    if (QTest::currentTestFailed())
        return;
    QVERIFY(home.ask("POST", "/categories", {{"name"_L1, "Garden"_L1}}).contains("id"_L1));
    QVERIFY(home.ask("POST", "/forges/tokens", kGitLab).contains("tokens"_L1));
    Program allow(u"highraven-collector"_s,
                  home.command({u"machines"_s, u"allow-secondary"_s, u"laptop"_s}));
    QVERIFY(allow.run());
    QVERIFY2(allow.process().exitCode() == 0, allow.errorOutput().constData());
    const QString asked = askForToken(machine, home);
    QVERIFY2(asked.isEmpty(), qPrintable(asked));

    QString error;
    const auto content = PairedList(machine.paths()).load(&error);
    QVERIFY(content && !content->collectors.isEmpty());
    const QString fingerprint = content->collectors.first().id.toString();
    CollectorProgram laptop(u"Laptop"_s, machine.data());
    laptop.extra = {
        {"role"_L1, "secondary"_L1},
        {"primary"_L1, QJsonObject{{"name"_L1, "Home"_L1}, {"fingerprint"_L1, fingerprint}}}};
    QVERIFY(laptop.start());
    WAIT_UNTIL(laptop.status()["copy"_L1]["state"_L1] == "copied"_L1, 60000);
    QCOMPARE(setting(laptop, u"categories_from"_s), fingerprint);
    // With the primary's machines, for the move of M17.
    WAIT_UNTIL(primaryMachines(laptop) != u"0"_s, 60000);
    step("a secondary that has copied");

    // Sessions of the laptop on both. While it is a secondary, a mark made on it reaches the
    // primary: so the marks go over its connection, and this is how long they take.
    Script one(u"one"_s), two(u"two"_s);
    const Time at = now();
    const QList<Event> events{one.start(at), two.start(at)};
    QVERIFY(post(home, events));
    QVERIFY(post(laptop, events));
    QElapsedTimer took;
    took.start();
    QCOMPARE(askCollector(laptop.paths(), "PUT", "/sessions/claude:two/archived",
                          {{"archived"_L1, true}})
                 .status,
             204);
    WAIT_UNTIL(isArchived(home, two), 60000);
    const qint64 markTook = took.elapsed();
    WAIT_UNTIL(unsentMarks(laptop) == u"0"_s, 60000);
    step("a mark reaches the primary");

    // One made while the primary is away waits for it.
    QVERIFY(home.stop());
    WAIT_UNTIL(laptop.status()["copy"_L1]["state"_L1] == "waiting"_L1, 60000);
    QCOMPARE(askCollector(laptop.paths(), "PUT", "/sessions/claude:one/archived",
                          {{"archived"_L1, true}})
                 .status,
             204);
    QCOMPARE(unsentMarks(laptop), u"1"_s);
    step("a mark waits for the primary");

    // Make This the Primary, as the app does it: config.json, then a restart. The old primary is
    // back first, so that a secondary would reach it at once, and send its mark.
    QVERIFY(laptop.stop());
    QVERIFY(home.start());
    QVERIFY2(writePrimaryRole(laptop.paths(), QDateTime::currentDateTimeUtc(), &error),
             qPrintable(error));
    QVERIFY(laptop.startAsItIs());
    QJsonObject settings = laptop.ask("GET", "/settings");
    QCOMPARE(settings["role"_L1].toString(), u"primary"_s);
    QVERIFY(!settings.contains("copy"_L1));
    QVERIFY(!settings.contains("primary"_L1));
    // Neither copies nor sends marks.
    QVERIFY(!laptop.status().contains("copy"_L1));
    QVERIFY(!laptop.status().contains("marks"_L1));
    // It keeps what it copied, and forgets what it kept for the old primary.
    QCOMPARE(settings["categories"_L1]["categories"_L1].toArray().size(), 1);
    QCOMPARE(fileOf(laptop)["forges"_L1].toArray(), QJsonArray{kGitLab});
    QCOMPARE(fileOf(laptop)["replaces"_L1]["fingerprint"_L1].toString(), fingerprint);
    QVERIFY(isArchived(laptop, one));
    QCOMPARE(setting(laptop, u"categories_from"_s), QString());
    QCOMPARE(setting(laptop, u"marks_fetched"_s), u"0"_s);
    QCOMPARE(unsentMarks(laptop), u"0"_s);
    QVERIFY(primaryMachines(laptop) != u"0"_s); // what it will accept the computers by
    step("the primary now");

    // Its settings are its own.
    QVERIFY(laptop.ask("POST", "/categories", {{"name"_L1, "Mine"_L1}}).contains("id"_L1));
    settings = laptop.ask("PUT", "/settings", {{"rules"_L1, QJsonObject{{"stuck"_L1, "2h"_L1}}}});
    QCOMPARE(settings["rules"_L1]["stuck"_L1].toString(), u"2h"_s);
    QVERIFY(laptop.ask("GET", "/forges/tokens").contains("tokens"_L1));

    // The old primary gets no mark: it is no primary of the laptop's collector any more. Far longer
    // than a mark took above.
    QCOMPARE(home.machines().first()["secondary"_L1].toString(), u"allowed"_s);
    QTest::qWait(int(std::max<qint64>(5000, 3 * markTook))); // to see that nothing arrives
    QVERIFY(!isArchived(home, one));
    QVERIFY(isArchived(home, two));
    QVERIFY(!laptop.status().contains("marks"_L1));
    QCOMPARE(unsentMarks(laptop), u"0"_s);
    step("the old primary gets nothing");

    QVERIFY(laptop.stop());
    QVERIFY(home.stop());
}

QTEST_GUILESS_MAIN(NewPrimaryTest)
#include "tst_newprimary.moc"
