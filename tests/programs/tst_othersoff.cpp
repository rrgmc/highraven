// A computer paired with a secondary alone, whose switch for other computers is off for a while
// (docs/one-app.md, "A secondary for other computers"), with its Watcher and the collectors as
// the real programs, on loopback and in folders of the test, from the hook on: Watcher is
// answered 503 others_off and keeps its events, which arrive once the switch is on again, with
// the same tokens, and never at the primary. Nor do the marks of its sessions go between the
// secondary and the primary, though both computers have the same name.
#include "SecondaryPrograms.h"
#include "collector/Events.h"
#include "secure/Tls.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>

#include <chrono>
#include <cstdio>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

namespace
{

// As the owner, whose Watcher sends the sessions of the collector's own computer.
bool postAsOwner(const CollectorProgram &collector, const QList<Event> &events)
{
    QJsonArray array;
    for (const Event &event : events)
        array.append(event.toJson());
    return askCollector(collector.paths(), "POST", "/events", {{"events"_L1, array}}).status == 200;
}

} // namespace

// Once the limit is over it says why, with what Watcher says of itself and has logged.
#define WAIT_UNTIL(condition, limit)                                                               \
    do {                                                                                           \
        if (!waitUntil([&] { return condition; }, limit)) {                                        \
            step(("in vain: " #condition "\n" + storyOf(*m_watched)).constData());                 \
            QFAIL("waited in vain for " #condition);                                               \
        }                                                                                          \
    } while (false)

class OthersOffTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY(useSystemTls()); }
    void init() { m_since.start(); }
    void switchOffForAWhile();

private:
    // At once, unlike the messages of Qt Test, which come when a test function has ended.
    void step(const char *what) const
    {
        std::fprintf(stderr, "%6.1f s: %s\n", static_cast<double>(m_since.elapsed()) / 1000, what);
        std::fflush(stderr);
    }

    QElapsedTimer m_since;
    const Machine *m_watched = nullptr; // whose Watcher a wait in vain tells of
};

// M16: a primary, a secondary of it that takes other computers, and the Watcher of a computer
// that is paired with the secondary alone.
void OthersOffTest::switchOffForAWhile()
{
    CollectorProgram home(u"Home"_s);
    QVERIFY(home.start());
    const qint64 work =
        home.ask("POST", "/categories", {{"name"_L1, "Work"_L1}})["id"_L1].toInteger();
    const qint64 garden =
        home.ask("POST", "/categories", {{"name"_L1, "Garden"_L1}})["id"_L1].toInteger();
    QVERIFY(work > 0 && garden > 0);
    const Machine laptop(u"laptop"_s);
    m_watched = &laptop;
    pairWith(laptop, home, {home.place()});
    if (QTest::currentTestFailed())
        return;
    CollectorProgram secondary(u"Laptop"_s, laptop.data());
    QString error = makeSecondary(secondary, laptop, home, u"Home"_s, true);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    WAIT_UNTIL(secondary.status()["copy"_L1]["state"_L1] == "copied"_L1, 60000);
    step("a secondary that takes other computers");

    // The desk pairs with the secondary, as with any collector, and reports to it. It has the
    // laptop's name, which two computers can have.
    const Machine desk(u"laptop"_s);
    m_watched = &desk;
    pairWith(desk, secondary, {secondary.place()});
    if (QTest::currentTestFailed())
        return;
    const auto paired = knownOf(desk, u"Laptop"_s);
    QVERIFY(paired && !paired->watcherToken.isEmpty() && !paired->uiToken.isEmpty());
    QVERIFY(paired->collectorToken.isEmpty());
    const auto watcher = runWatcher(desk);
    desk.work(u"one"_s);
    WAIT_UNTIL(secondary.events() == QStringList{u"one"_s}, 30000);
    step("the desk's first session is at the secondary");

    // Its sessions take the primary's categories, which it cannot change.
    QCOMPARE(categoriesOf(secondary), categoriesOf(home));
    QCOMPARE(askAs(*paired, paired->uiToken, secondary, "PUT", "/sessions/claude:one/category",
                   {{"category"_L1, work}})
                 .status,
             204);
    QCOMPARE(categoryOf(secondary, u"one"_s), work);
    const PinnedAnswer refused =
        askAs(*paired, paired->uiToken, secondary, "POST", "/categories", {{"name"_L1, "Mine"_L1}});
    QCOMPARE(refused.status, 409);
    QCOMPARE(refused.json().value_or(QJsonObject())["error"_L1].toString(), u"read_only"_s);

    // Off for a while: Watcher is answered 503 others_off, and its events wait.
    error = turnOthers(secondary, false);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(!secondary.ask("GET", "/settings/own")["other_computers"_L1].toBool());
    step("the switch is off");
    desk.work(u"two"_s);
    WAIT_UNTIL(desk.collector(u"Laptop"_s)["last_error"_L1].toString().contains(
                   "is a secondary that takes no other computers now"_L1),
               60000);
    QVERIFY(!desk.collector(u"Laptop"_s)["reached"_L1].toBool());
    desk.work(u"three"_s);
    WAIT_UNTIL(desk.collector(u"Laptop"_s)["queued"_L1].toInt() == 2, 30000);
    QCOMPARE(secondary.events(), QStringList{u"one"_s});
    step("the desk's events wait");

    // On again: what waited arrives, once and in order, with the same tokens.
    error = turnOthers(secondary, true);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    step("the switch is on");
    const QStringList all{u"one"_s, u"two"_s, u"three"_s};
    WAIT_UNTIL(secondary.events() == all, 120000);
    WAIT_UNTIL(desk.collector(u"Laptop"_s)["queued"_L1].toInt() == 0 &&
                   desk.collector(u"Laptop"_s)["last_error"_L1].toString().isEmpty(),
               60000);
    step("the desk's events are caught up");
    const auto after = knownOf(desk, u"Laptop"_s);
    QVERIFY(after);
    QCOMPARE(after->watcherToken, paired->watcherToken);
    QCOMPARE(after->uiToken, paired->uiToken);
    QCOMPARE(secondary.machines().size(), 1);
    QCOMPARE(sessionsOf(secondary), (QStringList{u"one"_s, u"three"_s, u"two"_s}));
    QCOMPARE(categoryOf(secondary, u"one"_s), work);

    // None of it reached the primary, which knows the laptop alone.
    QCOMPARE(home.events(), QStringList());
    QCOMPARE(sessionsOf(home), QStringList());
    QCOMPARE(home.machines().size(), 1);

    // The laptop's own session, which its Watcher would send to both collectors, and one of the
    // desk's at the primary too, as if the desk was paired with both.
    QVERIFY(watcher->stop());
    Script own(u"own"_s), one(u"one"_s);
    const Time at =
        std::chrono::time_point_cast<std::chrono::milliseconds>(std::chrono::system_clock::now());
    const Event ownStart = own.start(at);
    QVERIFY(postAsOwner(home, {ownStart, one.start(at)}));
    QVERIFY(postAsOwner(secondary, {ownStart}));

    // Made on the secondary, first the desk's and then the laptop's: the primary gets the laptop's
    // alone, as the desk's would have gone before it.
    QCOMPARE(mark(secondary, u"one"_s, "archived", {{"archived"_L1, true}}), 204);
    QCOMPARE(mark(secondary, u"own"_s, "category", {{"category"_L1, work}}), 204);
    WAIT_UNTIL(categoryOf(home, u"own"_s) == work, 120000);
    WAIT_UNTIL(!secondary.status()["marks"_L1]["synced_at"_L1].toString().isEmpty() &&
                   secondary.status()["marks"_L1]["error"_L1].toString().isEmpty(),
               60000);
    QVERIFY(!isArchived(home, u"one"_s));
    QVERIFY(categoryOf(home, u"one"_s) != work);
    QVERIFY(isArchived(secondary, u"one"_s));
    step("the primary has the laptop's marks alone");

    // Made on the primary: the secondary takes the laptop's alone, at its next round, which a mark
    // of its own begins at once.
    QCOMPARE(mark(home, u"one"_s, "category", {{"category"_L1, garden}}), 204);
    QCOMPARE(mark(home, u"own"_s, "category", {{"category"_L1, garden}}), 204);
    QCOMPARE(mark(secondary, u"own"_s, "archived", {{"archived"_L1, true}}), 204);
    WAIT_UNTIL(categoryOf(secondary, u"own"_s) == garden && isArchived(home, u"own"_s), 120000);
    QCOMPARE(categoryOf(secondary, u"one"_s), work);
    step("the secondary has the primary's marks of the laptop's alone");

    QVERIFY(secondary.stop());
    QVERIFY(home.stop());
}

QTEST_GUILESS_MAIN(OthersOffTest)
#include "tst_othersoff.moc"
