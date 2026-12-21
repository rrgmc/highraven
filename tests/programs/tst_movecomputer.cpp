// A computer moving to a new primary, with every program as the real one, on loopback and in
// folders of the test (docs/protocol.md, "A computer moving"): Home is lost for good, the laptop's
// secondary is made the primary, and the desk moves there after one yes, with what waited for Home.
// Home then comes back within the 30 days, is told by the new primary (docs/protocol.md, "Stepping
// down"), and does not stay a second root.
#include "CollectorPrograms.h"
#include "paired/PairedList.h"
#include "protocol/ProtocolVersion.h"
#include "secure/PinnedClient.h"
#include "secure/Tls.h"
#include "tray/CollectorRole.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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

// What the laptop's app does to let its collector be a secondary (docs/protocol.md, "A
// secondary's token").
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

// What a collector answers to `GET /healthz` with a token of a machine, as that machine would ask.
PinnedAnswer healthOf(const CollectorProgram &collector, const KnownCollector &known)
{
    PinnedClient client(known.id);
    client.setAddress(u"127.0.0.1"_s, collector.port());
    client.setToken(known.reporterToken);
    client.setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    PinnedAnswer answer;
    QEventLoop loop;
    QObject::connect(client.send("GET", "/healthz", {}, 30s), &PinnedReply::finished, &loop,
                     [&](const PinnedAnswer &given) {
                         answer = given;
                         loop.quit();
                     });
    loop.exec();
    return answer;
}

// Its config.json with the port that it has now, so that it is started again where the desk's list
// says it is.
bool keepPort(const CollectorProgram &collector)
{
    QFile file(collector.paths().configFile(App::Collector));
    if (!file.open(QIODevice::ReadOnly))
        return false;
    QJsonObject config = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    config.insert("port"_L1, collector.port());
    return write(file.fileName(), config);
}

PairedList::Content listOf(const Machine &machine)
{
    QString error;
    return PairedList(machine.paths()).load(&error).value_or(PairedList::Content());
}

QStringList namesIn(const QJsonArray &machines)
{
    QStringList names;
    for (const QJsonValue &machine : machines)
        names.append(machine["name"_L1].toString());
    names.sort();
    return names;
}

} // namespace

// Once the limit is over it says why.
#define WAIT_UNTIL(condition, limit)                                                               \
    do {                                                                                           \
        if (!QTest::qWaitFor([&] { return condition; }, limit)) {                                  \
            step(("in vain: " #condition "\n" + storyOf(desk)).constData());                       \
            QFAIL("waited in vain for " #condition);                                               \
        }                                                                                          \
    } while (false)

class MoveComputerTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY(useSystemTls()); }
    void init() { m_since.start(); }
    void movesAfterOneYes();

private:
    void step(const char *what) const
    {
        std::fprintf(stderr, "%6.1f s: %s\n", static_cast<double>(m_since.elapsed()) / 1000, what);
        std::fflush(stderr);
    }

    QElapsedTimer m_since;
};

void MoveComputerTest::movesAfterOneYes()
{
    CollectorProgram home(u"Home"_s);
    QVERIFY(home.start());
    const Machine machine(u"laptop"_s);
    const Machine desk(u"desk"_s);
    pairWith(machine, home, {home.place()});
    if (QTest::currentTestFailed())
        return;
    pairWith(desk, home, {home.place()});
    if (QTest::currentTestFailed())
        return;
    Program allow(u"highraven-collector"_s,
                  home.command({u"machines"_s, u"allow-secondary"_s, u"laptop"_s}));
    QVERIFY(allow.run());
    QVERIFY2(allow.process().exitCode() == 0, allow.errorOutput().constData());
    const QString asked = askForToken(machine, home);
    QVERIFY2(asked.isEmpty(), qPrintable(asked));
    const Fingerprint homeId = listOf(machine).collectors.first().id;

    // The laptop's collector, a secondary of Home, which Home names as one that may take its
    // place.
    CollectorProgram laptop(u"Laptop"_s, machine.data());
    laptop.extra = {
        {"role"_L1, "secondary"_L1},
        {"primary"_L1, QJsonObject{{"name"_L1, "Home"_L1}, {"fingerprint"_L1, homeId.toString()}}}};
    QVERIFY(laptop.start());
    WAIT_UNTIL(home.ask("GET", "/successors")["successors"_L1].toArray().size() == 1, 60000);
    step("a secondary that Home names");

    // The desk's Reporter, which hears of it from Home.
    QVERIFY(desk.command({u"start"_s})->run());
    desk.work(u"one"_s);
    WAIT_UNTIL(home.events() == QStringList{u"one"_s}, 30000);
    WAIT_UNTIL(!listOf(desk).collectors.isEmpty() &&
                   listOf(desk).collectors.first().successors.successors.size() == 1,
               60000);
    step("the desk knows Home's successor");

    // Home is lost for good, and the laptop's collector is made the primary, as Make This the
    // Primary does it.
    const quint16 homePort = home.port();
    QVERIFY(home.stop());
    QVERIFY(laptop.stop());
    QString error;
    QVERIFY2(writePrimaryRole(laptop.paths(), QDateTime::currentDateTimeUtc(), &error),
             qPrintable(error));
    QVERIFY(laptop.startAsItIs());
    QCOMPARE(laptop.ask("GET", "/healthz")["replaces"_L1]["fingerprint"_L1].toString(),
             homeId.toString());
    QCOMPARE(namesIn(laptop.ask("GET", "/machines")["waiting"_L1].toArray()),
             (QStringList{u"desk"_s, u"laptop"_s}));
    step("the laptop's collector is the primary");

    // What the desk does meanwhile waits for Home.
    desk.work(u"two"_s);
    WAIT_UNTIL(desk.collector(u"Home"_s)["queued"_L1].toInteger() == 1, 30000);
    // Where the laptop is, as discovery does not find it in a test.
    desk.say({u"move"_s, laptop.place()});
    WAIT_UNTIL(desk.status()["moves"_L1]["offers"_L1].toArray().size() == 1, 120000);
    step("the desk offers the move");

    const auto move = desk.command({u"move"_s});
    move->start();
    QVERIFY2(move->waitForOutput("(y/n)"), move->errorOutput().constData());
    QVERIFY2(move->output().contains("Laptop is the new primary, in place of Home."),
             move->output().constData());
    QVERIFY(type(*move, "y\n"));
    QVERIFY(move->process().state() == QProcess::NotRunning || move->process().waitForFinished());
    QVERIFY2(move->process().exitCode() == 0, (move->output() + move->errorOutput()).constData());
    QVERIFY(move->output().contains("This computer uses Laptop now"));
    step("moved");

    // What waited for Home reaches the laptop, and what comes next, each once.
    WAIT_UNTIL(laptop.events() == QStringList{u"two"_s}, 60000);
    desk.work(u"three"_s);
    WAIT_UNTIL(laptop.events() == (QStringList{u"two"_s, u"three"_s}), 60000);
    const PairedList::Content list = listOf(desk);
    QCOMPARE(list.collectors.size(), 1);
    QCOMPARE(list.collectors.first().name, u"Laptop"_s);
    QCOMPARE(list.moved.size(), 1);
    QVERIFY(list.moved.first().collector.id == homeId);
    QVERIFY(list.moving.isEmpty());
    QCOMPARE(desk.status()["collectors"_L1].toArray().size(), 1);
    // Under the name that Home knew it by; the laptop has not moved yet.
    QVERIFY(namesIn(laptop.machines()).contains(u"desk"_s));
    QCOMPARE(namesIn(laptop.ask("GET", "/machines")["waiting"_L1].toArray()),
             QStringList{u"laptop"_s});

    // Home comes back within the 30 days, with its key and its folder. The laptop's collector
    // looks for it once a minute; started again, as after a restart, it looks at once.
    const KnownCollector deskAtHome = list.moved.first().collector;
    // At its port of before, where the laptop's list says it is.
    QVERIFY(home.startAt(homePort));
    QVERIFY(laptop.stop());
    QVERIFY(keepPort(laptop));
    QVERIFY(laptop.startAsItIs());
    WAIT_UNTIL(!home.status()["step_down"_L1]["questions"_L1].toArray().isEmpty(), 60000);
    const QJsonObject question = home.status()["step_down"_L1]["questions"_L1][0].toObject();
    QCOMPARE(question["name"_L1].toString(), u"Laptop"_s);
    QVERIFY(!question["since"_L1].toString().isEmpty());
    WAIT_UNTIL(laptop.status()["replaces"_L1]["state"_L1].toString() == "asked"_L1, 30000);
    // Until its owner answers, it takes no change of its settings: no second root meanwhile.
    QCOMPARE(
        home.ask("PUT", "/settings", {{"rules"_L1, QJsonObject{{"stuck"_L1, "2h"_L1}}}})["error"_L1]
            .toString(),
        u"read_only"_s);
    step("Home is told that the laptop took its place");

    // Its owner's only answers are secondary or Off; with no computer of its own here, Off.
    Program answer(u"highraven-collector"_s, home.command({u"step-down"_s, u"laptop"_s, u"off"_s}));
    QVERIFY(answer.run());
    QVERIFY2(answer.process().exitCode() == 0,
             (answer.output() + answer.errorOutput()).constData());
    QCOMPARE(home.status()["step_down"_L1]["replaced_by"_L1]["name"_L1].toString(), u"Laptop"_s);
    // Its machines are told where it went, the desk's old token too.
    const PinnedAnswer moved = healthOf(home, deskAtHome);
    QCOMPARE(moved.status, 401);
    QCOMPARE(moved.json().value_or(QJsonObject())["error"_L1].toString(), u"moved"_s);
    step("Home has stepped down");

    // The desk's events go on to the laptop alone.
    desk.work(u"four"_s);
    WAIT_UNTIL(laptop.events() == (QStringList{u"two"_s, u"three"_s, u"four"_s}), 60000);
    QCOMPARE(home.events(), QStringList{u"one"_s});
    QCOMPARE(listOf(desk).collectors.size(), 1);
    QVERIFY(home.stop());

    QVERIFY(desk.command({u"stop"_s})->run());
    QCOMPARE(laptop.events(), (QStringList{u"two"_s, u"three"_s, u"four"_s}));
    QVERIFY(laptop.stop());
}

QTEST_GUILESS_MAIN(MoveComputerTest)
#include "tst_movecomputer.moc"
