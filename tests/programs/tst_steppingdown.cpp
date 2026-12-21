// A primary that steps down for its secondary (docs/protocol.md, "Stepping down"), with both
// collectors as the real programs, on loopback and in folders of the test: the secondary asks, as
// the app's Make This the Primary does it while the old primary answers; the old primary's owner
// says yes with the command; the old primary then tells the computers that it has moved, the
// secondary becomes the primary, and the old primary its secondary; the desk, told that Home has
// moved while Home still answers, moves to the new primary after one yes.
#include "CollectorPrograms.h"
#include "paired/PairedList.h"
#include "paired/PrimaryRequest.h"
#include "protocol/ProtocolVersion.h"
#include "secure/MachinePairer.h"
#include "secure/PinnedClient.h"
#include "secure/Tls.h"
#include "support/Wait.h"
#include "tray/CollectorRole.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>

#include <chrono>
#include <cstdio>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// As the laptop's app would ask the collector that it is paired with.
PinnedAnswer askWith(const KnownCollector &known, const CollectorProgram &collector,
                     const QByteArray &token, const QByteArray &method, const QByteArray &path,
                     const QJsonObject &body = {})
{
    PinnedClient client(known.id);
    client.setAddress(u"127.0.0.1"_s, collector.port());
    client.setToken(token);
    client.setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    PinnedAnswer answer;
    QEventLoop loop;
    QObject::connect(client.send(method, path, body, 30s), &PinnedReply::finished, &loop,
                     [&](const PinnedAnswer &given) {
                         answer = given;
                         loop.quit();
                     });
    loop.exec();
    return answer;
}

std::optional<KnownCollector> knownBy(const Machine &machine)
{
    QString error;
    const auto content = PairedList(machine.paths()).load(&error);
    if (!content || content->collectors.size() != 1)
        return std::nullopt;
    return content->collectors.first();
}

// What the machine's app does to let its collector be a secondary (docs/protocol.md, "A
// secondary's token").
QString askForToken(const Machine &laptop, const CollectorProgram &primary)
{
    const auto known = knownBy(laptop);
    if (!known)
        return u"no list"_s;
    const PinnedAnswer answer =
        askWith(*known, primary, known->uiToken, "POST", "/machines/this/secondary");
    const QByteArray token =
        answer.json().value_or(QJsonObject())["collector_token"_L1].toString().toLatin1();
    if (token.isEmpty())
        return u"no token: %1 %2"_s.arg(answer.status).arg(QString::fromUtf8(answer.body));
    QString error;
    const bool kept = PairedList(laptop.paths())
                          .change(
                              [&](PairedList::Content &now) {
                                  if (KnownCollector *found = now.find(known->id))
                                      found->collectorToken = token;
                              },
                              &error);
    return kept ? QString() : error;
}

PairedList::Content listOf(const Machine &machine)
{
    QString error;
    return PairedList(machine.paths()).load(&error).value_or(PairedList::Content());
}

QString stepDownOf(const QJsonArray &machines, const QString &name)
{
    for (const QJsonValue &machine : machines) {
        if (machine["name"_L1] == name)
            return machine["step_down"_L1].toString();
    }
    return u"none"_s;
}

QJsonObject fileOf(const CollectorProgram &collector)
{
    QFile file(collector.paths().configFile(App::Collector));
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()
                                          : QJsonObject();
}

} // namespace

// Once the limit is over it says why.
#define WAIT_UNTIL(condition, limit)                                                               \
    do {                                                                                           \
        if (!waitUntil([&] { return condition; }, std::chrono::milliseconds(limit))) {             \
            step(("in vain: " #condition "\n" + QJsonDocument(home.status()).toJson() +            \
                  QJsonDocument(laptop.status()).toJson())                                         \
                     .constData());                                                                \
            QFAIL("waited in vain for " #condition);                                               \
        }                                                                                          \
    } while (false)

class SteppingDownTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY(useSystemTls()); }
    void init() { m_since.start(); }
    void stepsDownForItsSecondary();

private:
    void step(const char *what) const
    {
        std::fprintf(stderr, "%6.1f s: %s\n", static_cast<double>(m_since.elapsed()) / 1000, what);
        std::fflush(stderr);
    }

    QElapsedTimer m_since;
};

void SteppingDownTest::stepsDownForItsSecondary()
{
    CollectorProgram home(u"Home"_s);
    QVERIFY(home.start());
    // Its own computer reports to it, as Reporter beside it does: so it can be a secondary.
    {
        MachinePairer own(u"home"_s);
        QSignalSpy paired(&own, &MachinePairer::paired);
        own.startLocally(home.paths().dataFolder(App::Collector));
        QVERIFY(waitUntil([&] { return paired.count() == 1; }, 60s));
    }
    const Machine machine(u"laptop"_s);
    pairWith(machine, home, {home.place()});
    if (QTest::currentTestFailed())
        return;
    const Machine desk(u"desk"_s);
    pairWith(desk, home, {home.place()});
    if (QTest::currentTestFailed())
        return;
    Program allow(u"highraven-collector"_s,
                  home.command({u"machines"_s, u"allow-secondary"_s, u"laptop"_s}));
    QVERIFY(allow.run());
    QVERIFY2(allow.process().exitCode() == 0, allow.errorOutput().constData());
    const QString asked = askForToken(machine, home);
    QVERIFY2(asked.isEmpty(), qPrintable(asked));
    const auto known = knownBy(machine);
    QVERIFY(known);
    CollectorProgram laptop(u"Laptop"_s, machine.data());
    laptop.extra = {{"role"_L1, "secondary"_L1},
                    {"primary"_L1, QJsonObject{{"name"_L1, "Home"_L1},
                                               {"fingerprint"_L1, known->id.toString()}}}};
    QVERIFY(laptop.start());
    WAIT_UNTIL(laptop.status()["copy"_L1]["state"_L1] == "copied"_L1, 60000);
    QString error;
    const auto laptopKey = LocalPairing::read(laptop.paths().dataFolder(App::Collector), &error);
    QVERIFY2(laptopKey, qPrintable(error));
    step("a secondary that has copied");

    // The desk's Reporter, which hears of it from Home.
    QVERIFY(desk.command({u"start"_s})->run());
    desk.work(u"one"_s);
    WAIT_UNTIL(home.events() == QStringList{u"one"_s}, 30000);
    WAIT_UNTIL(!listOf(desk).collectors.isEmpty() &&
                   listOf(desk).collectors.first().successors.successors.size() == 1,
               60000);
    step("the desk knows Home's successor");

    // Make This the Primary asks the old primary, which answers.
    PrimaryRequest request(*known, laptopKey->fingerprint, {.askEvery = 500ms});
    QSignalSpy waiting(&request, &PrimaryRequest::waiting);
    QSignalSpy steppedDown(&request, &PrimaryRequest::steppedDown);
    QSignalSpy failed(&request, &PrimaryRequest::failed);
    request.start();
    WAIT_UNTIL(waiting.count() > 0, 60000);
    WAIT_UNTIL(home.status()["step_down"_L1]["questions"_L1][0]["name"_L1] == "Laptop"_L1, 60000);
    QCOMPARE(stepDownOf(home.machines(), u"laptop"_s), u"asked"_s);
    QCOMPARE(stepDownOf(home.machines(), u"desk"_s), QString());
    step("the old primary is asked");

    // Its owner says yes with the command.
    Program yes(u"highraven-collector"_s,
                home.command({u"step-down"_s, u"laptop"_s, u"secondary"_s}));
    QVERIFY(yes.run());
    QVERIFY2(yes.process().exitCode() == 0, yes.errorOutput().constData());
    QVERIFY2(yes.output().contains("stepped down for the collector of \"laptop\""),
             yes.output().constData());
    WAIT_UNTIL(steppedDown.count() == 1, 60000);
    QCOMPARE(failed.count(), 0);
    const qint64 last = steppedDown.first().first().toLongLong();
    QVERIFY(last > 0);
    // The laptop's collector has the last list of machines.
    WAIT_UNTIL(laptop.status()["copy"_L1]["machines"_L1]["revision"_L1].toInteger() >= last, 60000);
    step("the old primary stepped down");

    // It tells the computers that it has moved, and changes no setting any more.
    PinnedAnswer answer = askWith(*known, home, known->uiToken, "GET", "/sessions");
    QCOMPARE(answer.status, 401);
    QJsonObject body = answer.json().value_or(QJsonObject());
    QCOMPARE(body["error"_L1].toString(), u"moved"_s);
    QCOMPARE(body["primary"_L1]["name"_L1].toString(), u"Laptop"_s);
    QCOMPARE(body["primary"_L1]["fingerprint"_L1].toString(), laptopKey->fingerprint.toString());
    answer = askWith(*known, home, known->reporterToken, "GET", "/healthz");
    QCOMPARE(answer.status, 401);
    QCOMPARE(answer.json().value_or(QJsonObject())["error"_L1].toString(), u"moved"_s);
    QCOMPARE(home.ask("PUT", "/settings", {{"rules"_L1, QJsonObject{{"stuck"_L1, "2h"_L1}}}})
                 .value("error"_L1)
                 .toString(),
             u"read_only"_s);
    // In its config.json: who took its place, and that it is that one's secondary now.
    QJsonObject file = fileOf(home);
    QCOMPARE(file["replaced_by"_L1]["name"_L1].toString(), u"Laptop"_s);
    QCOMPARE(file["role"_L1].toString(), u"secondary"_s);
    QCOMPARE(file["primary"_L1]["fingerprint"_L1].toString(), laptopKey->fingerprint.toString());

    // The laptop's collector becomes the primary, as the app does it.
    QVERIFY(laptop.stop());
    QVERIFY2(writePrimaryRole(laptop.paths(), QDateTime::currentDateTimeUtc(), &error),
             qPrintable(error));
    QVERIFY(laptop.startAsItIs());
    QCOMPARE(laptop.ask("GET", "/settings")["role"_L1].toString(), u"primary"_s);
    step("the primary now");

    // The desk is told that Home has moved, while Home still answers, and moves after one yes.
    desk.work(u"two"_s);
    // Where the laptop is, as discovery does not find it in a test.
    desk.say({u"move"_s, laptop.place()});
    WAIT_UNTIL(desk.status()["moves"_L1]["offers"_L1].toArray().size() == 1, 120000);
    // Told so by Home, which still answers, not for its silence.
    QVERIFY2(
        desk.collector(u"Home"_s)["last_error"_L1].toString().contains("Laptop took its place"_L1),
        QJsonDocument(desk.collector(u"Home"_s)).toJson().constData());
    step("the desk offers the move");
    const auto move = desk.command({u"move"_s});
    move->start();
    QVERIFY2(move->waitForOutput("(y/n)"), move->errorOutput().constData());
    QVERIFY(type(*move, "y\n"));
    QVERIFY(move->process().state() == QProcess::NotRunning || move->process().waitForFinished());
    QVERIFY2(move->process().exitCode() == 0, (move->output() + move->errorOutput()).constData());
    QVERIFY2(move->output().contains("This computer uses Laptop now"), move->output().constData());
    step("the desk moved");

    // What waited for Home reaches the laptop, and what comes next, each once.
    WAIT_UNTIL(laptop.events() == QStringList{u"two"_s}, 60000);
    desk.work(u"three"_s);
    WAIT_UNTIL(laptop.events() == (QStringList{u"two"_s, u"three"_s}), 60000);
    const PairedList::Content list = listOf(desk);
    QCOMPARE(list.collectors.size(), 1);
    QCOMPARE(list.collectors.first().name, u"Laptop"_s);
    QVERIFY(desk.command({u"stop"_s})->run());
    QCOMPARE(laptop.events(), (QStringList{u"two"_s, u"three"_s}));
    QCOMPARE(home.events(), QStringList{u"one"_s});

    // The old primary starts again, as its app does, as the secondary of the new one.
    QVERIFY(home.stop());
    QVERIFY(home.startAsItIs());
    const QJsonObject settings = home.ask("GET", "/settings");
    QCOMPARE(settings["role"_L1].toString(), u"secondary"_s);
    QCOMPARE(settings["primary"_L1]["name"_L1].toString(), u"Laptop"_s);
    QCOMPARE(home.status()["step_down"_L1]["replaced_by"_L1]["name"_L1].toString(), u"Laptop"_s);
    answer = askWith(*known, home, known->uiToken, "GET", "/sessions");
    QCOMPARE(answer.json().value_or(QJsonObject())["error"_L1].toString(), u"moved"_s);
    step("the old primary is a secondary of the new one");

    QVERIFY(laptop.stop());
    QVERIFY(home.stop());
}

QTEST_GUILESS_MAIN(SteppingDownTest)
#include "tst_steppingdown.moc"
