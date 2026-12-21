// A computer paired with a secondary alone, whose switch for other computers is off for a while
// (docs/one-app.md, "A secondary for other computers"), with its Reporter and the collectors as
// the real programs, on loopback and in folders of the test, from the hook on: Reporter is
// answered 503 others_off and keeps its events, which arrive once the switch is on again, with
// the same tokens, and never at the primary.
#include "SecondaryPrograms.h"
#include "secure/Tls.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

#include <cstdio>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

// Once the limit is over it says why, with what Reporter says of itself and has logged.
#define WAIT_UNTIL(condition, limit)                                                               \
    do {                                                                                           \
        if (!QTest::qWaitFor([&] { return condition; }, limit)) {                                  \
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
    const Machine *m_watched = nullptr; // whose Reporter a wait in vain tells of
};

// M16: a primary, a secondary of it that takes other computers, and the Reporter of a computer
// that is paired with the secondary alone.
void OthersOffTest::switchOffForAWhile()
{
    CollectorProgram home(u"Home"_s);
    QVERIFY(home.start());
    const qint64 work =
        home.ask("POST", "/categories", {{"name"_L1, "Work"_L1}})["id"_L1].toInteger();
    QVERIFY(work > 0);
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

    // The desk pairs with the secondary, as with any collector, and reports to it.
    const Machine desk(u"desk"_s);
    m_watched = &desk;
    pairWith(desk, secondary, {secondary.place()});
    if (QTest::currentTestFailed())
        return;
    const auto paired = knownOf(desk, u"Laptop"_s);
    QVERIFY(paired && !paired->reporterToken.isEmpty() && !paired->uiToken.isEmpty());
    QVERIFY(paired->collectorToken.isEmpty());
    const auto reporter = runReporter(desk);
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

    // Off for a while: Reporter is answered 503 others_off, and its events wait.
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
    QCOMPARE(after->reporterToken, paired->reporterToken);
    QCOMPARE(after->uiToken, paired->uiToken);
    int desks = 0;
    for (const QJsonValue &machine : secondary.machines())
        desks += machine["name"_L1] == "desk"_L1 ? 1 : 0;
    QCOMPARE(desks, 1);
    QCOMPARE(sessionsOf(secondary), (QStringList{u"one"_s, u"three"_s, u"two"_s}));
    QCOMPARE(categoryOf(secondary, u"one"_s), work);

    // None of it reached the primary, which knows the laptop alone.
    QCOMPARE(home.events(), QStringList());
    QCOMPARE(sessionsOf(home), QStringList());
    QCOMPARE(home.machines().size(), 1);
    QCOMPARE(home.machines()[0]["name"_L1].toString(), u"laptop"_s);

    QVERIFY(reporter->stop());
    QVERIFY(secondary.stop());
    QVERIFY(home.stop());
}

QTEST_GUILESS_MAIN(OthersOffTest)
#include "tst_othersoff.moc"
