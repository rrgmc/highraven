// The limits of a secondary that takes other computers (docs/one-app.md, "A secondary for other
// computers"), with three collectors as the real programs, on loopback and in folders of the test:
// the primary, the laptop's collector as its secondary, and the collector of another computer, the
// desk, which reports to the secondary. The desk's sessions and their marks never reach the
// primary, and the desk's collector cannot be a secondary of the secondary.
#include "CollectorPrograms.h"
#include "collector/Events.h"
#include "paired/PairedList.h"
#include "protocol/ProtocolVersion.h"
#include "secure/MachinePairer.h"
#include "secure/PinnedClient.h"
#include "secure/Tls.h"

#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <optional>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// The collector of that name in the machine's list.
std::optional<KnownCollector> knownOf(const Machine &machine, const QString &name)
{
    QString error;
    const auto content = PairedList(machine.paths()).load(&error);
    if (!content) {
        qWarning("no list: %s", qPrintable(error));
        return std::nullopt;
    }
    for (const KnownCollector &known : content->collectors) {
        if (known.name == name)
            return known;
    }
    return std::nullopt;
}

// Asks the collector with one of the machine's tokens, as its programs do.
PinnedAnswer askAs(const KnownCollector &known, const QByteArray &token,
                   const CollectorProgram &collector, const QByteArray &method,
                   const QByteArray &path, const QJsonObject &body = {})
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

// What the machine's app does to let its collector be a secondary (docs/protocol.md, "A
// secondary's token"): it asks with its UI's token, and keeps the answer in its list.
QString takeToken(const Machine &machine, const CollectorProgram &collector, const QString &name)
{
    const auto known = knownOf(machine, name);
    if (!known)
        return u"not in the list"_s;
    const PinnedAnswer answer =
        askAs(*known, known->uiToken, collector, "POST", "/machines/this/secondary");
    const QByteArray token =
        answer.json().value_or(QJsonObject())["collector_token"_L1].toString().toLatin1();
    if (token.isEmpty())
        return u"no token: %1 %2"_s.arg(answer.status).arg(QString::fromUtf8(answer.body));
    QString error;
    const bool kept = PairedList(machine.paths())
                          .change(
                              [&](PairedList::Content &now) {
                                  if (KnownCollector *found = now.find(known->id))
                                      found->collectorToken = token;
                              },
                              &error);
    return kept ? QString() : error;
}

QString allowSecondary(const CollectorProgram &collector, const QString &machine)
{
    Program allow(u"highraven-collector"_s,
                  collector.command({u"machines"_s, u"allow-secondary"_s, machine}));
    if (!allow.run())
        return u"did not run"_s;
    return allow.process().exitCode() == 0
               ? QString()
               : QString::fromUtf8(allow.errorOutput() + allow.output());
}

QJsonArray eventsOf(const QList<Event> &events)
{
    QJsonArray array;
    for (const Event &event : events)
        array.append(event.toJson());
    return array;
}

// As the computer's own Reporter would send them to its collector.
bool postAsOwner(const CollectorProgram &collector, const QList<Event> &events)
{
    return askCollector(collector.paths(), "POST", "/events", {{"events"_L1, eventsOf(events)}})
               .status == 200;
}

QStringList sessionsOf(const CollectorProgram &collector)
{
    QStringList ids;
    const QJsonArray all = collector.ask("GET", "/sessions?archived=1")["sessions"_L1].toArray();
    for (const QJsonValue &session : all)
        ids.append(session["id"_L1].toString());
    ids.sort();
    return ids;
}

QJsonObject sessionOf(const CollectorProgram &collector, const Script &script)
{
    return collector.ask("GET", "/sessions/" + script.key().toUtf8());
}

bool isArchived(const CollectorProgram &collector, const Script &script)
{
    return sessionOf(collector, script)["archived"_L1].toBool();
}

qint64 categoryOf(const CollectorProgram &collector, const Script &script)
{
    return sessionOf(collector, script)["category"_L1]["id"_L1].toInteger(-1);
}

int mark(const CollectorProgram &collector, const Script &script, const QByteArray &what,
         const QJsonObject &body)
{
    return askCollector(collector.paths(), "PUT", "/sessions/" + script.key().toUtf8() + "/" + what,
                        body)
        .status;
}

bool isReadOnly(const PinnedAnswer &answer)
{
    const QJsonObject json = answer.json().value_or(QJsonObject());
    return answer.status == 409 && json["error"_L1] == "read_only"_L1 &&
           json["primary"_L1]["name"_L1] == "Home"_L1;
}

Time now()
{
    return std::chrono::time_point_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now());
}

} // namespace

// Once the limit is over it says why.
#define WAIT_UNTIL(condition, limit)                                                               \
    do {                                                                                           \
        if (!QTest::qWaitFor([&] { return condition; }, limit)) {                                  \
            step(("in vain: " #condition "\n" + QJsonDocument(secondary.status()).toJson())        \
                     .constData());                                                                \
            QFAIL("waited in vain for " #condition);                                               \
        }                                                                                          \
    } while (false)

class SecondaryLimitsTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY(useSystemTls()); }
    void init() { m_since.start(); }
    void keepsOtherComputersAtTheSecondary();

private:
    void step(const char *what) const
    {
        std::fprintf(stderr, "%6.1f s: %s\n", static_cast<double>(m_since.elapsed()) / 1000, what);
        std::fflush(stderr);
    }

    QElapsedTimer m_since;
};

void SecondaryLimitsTest::keepsOtherComputersAtTheSecondary()
{
    // The primary, with a category, and the laptop paired with it.
    CollectorProgram home(u"Home"_s);
    QVERIFY(home.start());
    const qint64 work =
        home.ask("POST", "/categories", {{"name"_L1, "Work"_L1}})["id"_L1].toInteger();
    const qint64 garden =
        home.ask("POST", "/categories", {{"name"_L1, "Garden"_L1}})["id"_L1].toInteger();
    QVERIFY(work > 0 && garden > 0);
    const Machine laptop(u"laptop"_s);
    pairWith(laptop, home, {home.place()});
    if (QTest::currentTestFailed())
        return;

    // The laptop's collector is a primary at first. The desk pairs with it, with the laptop's
    // name, which two computers can have, and its collector is let work as a secondary of it.
    CollectorProgram secondary(u"Laptop"_s, laptop.data());
    QVERIFY(secondary.start());
    const Machine desk(u"laptop"_s);
    pairWith(desk, secondary, {secondary.place()});
    if (QTest::currentTestFailed())
        return;
    QString error = allowSecondary(secondary, u"laptop"_s);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    error = takeToken(desk, secondary, u"Laptop"_s);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(secondary.stop());
    step("the desk's collector may copy the laptop's");

    // Then the laptop's collector becomes a secondary of the primary, which takes other computers.
    error = allowSecondary(home, u"laptop"_s);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    error = takeToken(laptop, home, u"Home"_s);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    const auto homeAtLaptop = knownOf(laptop, u"Home"_s);
    QVERIFY(homeAtLaptop);
    secondary.extra = {{"role"_L1, "secondary"_L1},
                       {"primary"_L1, QJsonObject{{"name"_L1, "Home"_L1},
                                                  {"fingerprint"_L1, homeAtLaptop->id.toString()}}},
                       {"other_computers"_L1, true}};
    QVERIFY(secondary.start());
    WAIT_UNTIL(secondary.status()["copy"_L1]["state"_L1] == "copied"_L1, 60000);
    step("a secondary that takes other computers");

    // The desk's collector cannot copy it: its stream is refused, and it says why.
    const auto laptopAtDesk = knownOf(desk, u"Laptop"_s);
    QVERIFY(laptopAtDesk && !laptopAtDesk->collectorToken.isEmpty());
    CollectorProgram third(u"Desk"_s, desk.data());
    third.extra = {{"role"_L1, "secondary"_L1},
                   {"primary"_L1, QJsonObject{{"name"_L1, "Laptop"_L1},
                                              {"fingerprint"_L1, laptopAtDesk->id.toString()}}}};
    QVERIFY(third.start());
    WAIT_UNTIL(third.status()["copy"_L1]["state"_L1] == "failed"_L1, 60000);
    QVERIFY2(third.status()["copy"_L1]["error"_L1].toString().contains("is a secondary itself"_L1),
             QJsonDocument(third.status()).toJson().constData());
    QVERIFY(third.stop());

    // Nor is a token given again: not to the desk that asks, nor by the secondary's owner.
    QVERIFY(isReadOnly(askAs(*laptopAtDesk, laptopAtDesk->uiToken, secondary, "POST",
                             "/machines/this/secondary")));
    qint64 deskId = 0;
    for (const QJsonValue &machine : secondary.machines()) {
        if (machine["name"_L1] == "laptop"_L1)
            deskId = machine["id"_L1].toInteger();
    }
    QVERIFY(deskId > 0);
    QVERIFY(isReadOnly(askCollector(secondary.paths(), "PUT",
                                    "/machines/" + QByteArray::number(deskId) + "/secondary",
                                    {{"allow"_L1, true}})));
    step("the desk's collector is refused");

    // A machine that asks when pairing is paired as any other, without the token.
    MachinePairer tablet(u"tablet"_s);
    tablet.setAsksSecondary(true);
    std::optional<PairedCollector> paired;
    QString failure;
    connect(&tablet, &MachinePairer::numberReady, &tablet, [&tablet] { tablet.confirm(); });
    connect(&tablet, &MachinePairer::paired, &tablet,
            [&paired](const PairedCollector &collector) { paired = collector; });
    connect(&tablet, &MachinePairer::failed, &tablet,
            [&failure](MachinePairer::Failure, const QString &why) { failure = why; });
    QCOMPARE(askCollector(secondary.paths(), "POST", "/pairing").status, 200);
    tablet.start(u"127.0.0.1"_s, secondary.port(), std::nullopt);
    WAIT_UNTIL(!secondary.ask("GET", "/pairing")["request"_L1]["id"_L1].toString().isEmpty(),
               60000);
    const QJsonObject request = secondary.ask("GET", "/pairing")["request"_L1].toObject();
    QVERIFY(!request["secondary"_L1].toBool()); // nobody is asked
    const QByteArray allowing = "/pairing/" + request["id"_L1].toString().toUtf8();
    QVERIFY(isReadOnly(askCollector(secondary.paths(), "PUT", allowing,
                                    {{"allow"_L1, true}, {"secondary"_L1, true}})));
    QCOMPARE(askCollector(secondary.paths(), "PUT", allowing, {{"allow"_L1, true}}).status, 200);
    WAIT_UNTIL(paired || !failure.isEmpty(), 60000);
    QVERIFY2(paired, qPrintable(failure));
    QVERIFY(paired->tokens.collector.isEmpty());
    step("a machine that asks when pairing is refused");

    // The sessions: the laptop's own, which its Reporter sends to both collectors; and the
    // desk's, with its token, one of them to the primary too, as if it was paired with both.
    Script own(u"own"_s), away(u"away"_s), both(u"both"_s);
    const Time at = now();
    const QList<Event> ownEvents{own.start(at)};
    const QList<Event> awayEvents{away.start(at)};
    const QList<Event> bothEvents{both.start(at)};
    QVERIFY(postAsOwner(home, ownEvents + bothEvents));
    QVERIFY(postAsOwner(secondary, ownEvents));
    QCOMPARE(askAs(*laptopAtDesk, laptopAtDesk->reporterToken, secondary, "POST", "/events",
                   {{"events"_L1, eventsOf(awayEvents + bothEvents)}})
                 .status,
             200);
    QCOMPARE(sessionsOf(secondary), (QStringList{away.key(), both.key(), own.key()}));
    QCOMPARE(sessionsOf(home), (QStringList{both.key(), own.key()}));
    QCOMPARE(home.events().size(), 2);
    QCOMPARE(secondary.events().size(), 3);

    // The marks go over the secondary's connection (M15 step 4).
    if (!secondary.status().contains("marks"_L1))
        QSKIP("this secondary does not send its marks yet");

    // Made on the secondary: the desk's first, then the laptop's own. The primary has the laptop's,
    // so the desk's would have gone with them, and are not there.
    QCOMPARE(mark(secondary, both, "archived", {{"archived"_L1, true}}), 204);
    QCOMPARE(mark(secondary, both, "category", {{"category"_L1, work}}), 204);
    QCOMPARE(mark(secondary, away, "archived", {{"archived"_L1, true}}), 204);
    QCOMPARE(mark(secondary, own, "category", {{"category"_L1, work}}), 204);
    WAIT_UNTIL(categoryOf(home, own) == work, 120000);
    WAIT_UNTIL(!secondary.status()["marks"_L1]["synced_at"_L1].toString().isEmpty() &&
                   secondary.status()["marks"_L1]["error"_L1].toString().isEmpty(),
               60000);
    QVERIFY(!isArchived(home, both));
    QVERIFY(categoryOf(home, both) != work);
    QVERIFY(isArchived(secondary, both));
    step("the primary has the laptop's marks alone");

    // Made on the primary: the secondary takes the one of the laptop's session, at its next
    // round, here after a mark of its own, and not the one of the desk's.
    QCOMPARE(mark(home, own, "category", {{"category"_L1, garden}}), 204);
    QCOMPARE(mark(home, both, "category", {{"category"_L1, garden}}), 204);
    QCOMPARE(mark(secondary, own, "archived", {{"archived"_L1, true}}), 204);
    WAIT_UNTIL(categoryOf(secondary, own) == garden && isArchived(home, own), 120000);
    QCOMPARE(categoryOf(secondary, both), work);
    QCOMPARE(categoryOf(home, both), garden);
    step("the secondary has the primary's mark of the laptop's alone");

    // Nothing doubled, and the desk's other session never reached the primary.
    QCOMPARE(home.events().size(), 2);
    QCOMPARE(sessionsOf(home), (QStringList{both.key(), own.key()}));
    QCOMPARE(secondary.events().size(), 3);
    QCOMPARE(sessionsOf(secondary), (QStringList{away.key(), both.key(), own.key()}));

    QVERIFY(secondary.stop());
    QVERIFY(home.stop());
}

QTEST_GUILESS_MAIN(SecondaryLimitsTest)
#include "tst_secondarylimits.moc"
