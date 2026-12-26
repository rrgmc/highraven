// The laptop away from home (docs/one-app.md, "Primary and secondary"), with its Watcher and both
// collectors as the real programs, on loopback and in folders of the test, from the hook on: its
// Watcher sends its sessions to the primary and to the laptop's own collector, a secondary, which
// goes on with the copied settings while the primary is stopped, and takes marks. Back, the primary
// has the marks and the events that waited for it, nothing twice, and the laptop the marks made on
// the primary. At last the primary takes the secondary's token back.
#include "SecondaryPrograms.h"
#include "secure/Tls.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>

#include <cstdio>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

// Once the limit is over it says why, with what Watcher says of itself and has logged.
#define WAIT_UNTIL(condition, limit)                                                               \
    do {                                                                                           \
        if (!waitUntil([&] { return condition; }, limit)) {                                        \
            step(("in vain: " #condition "\n" + storyOf(*m_watched)).constData());                 \
            QFAIL("waited in vain for " #condition);                                               \
        }                                                                                          \
    } while (false)

class LaptopAwayTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY(useSystemTls()); }
    void init() { m_since.start(); }
    void laptopAwayFromHome();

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

// M15: a primary, the laptop's collector as its secondary, and the laptop's Watcher.
void LaptopAwayTest::laptopAwayFromHome()
{
    CollectorProgram home(u"Home"_s);
    QVERIFY(home.start());
    const qint64 work =
        home.ask("POST", "/categories", {{"name"_L1, "Work"_L1}})["id"_L1].toInteger();
    const qint64 garden =
        home.ask("POST", "/categories", {{"name"_L1, "Garden"_L1}})["id"_L1].toInteger();
    QVERIFY(work > 0 && garden > 0);
    QVERIFY(home.ask("POST", "/forges/tokens", kGitHub).contains("tokens"_L1));
    const Machine laptop(u"laptop"_s);
    m_watched = &laptop;
    pairWith(laptop, home, {home.place()});
    if (QTest::currentTestFailed())
        return;

    CollectorProgram secondary(u"Laptop"_s, laptop.data());
    QString error = makeSecondary(secondary, laptop, home, u"Home"_s, false);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    WAIT_UNTIL(secondary.status()["copy"_L1]["state"_L1] == "copied"_L1, 60000);
    QCOMPARE(categoriesOf(secondary), categoriesOf(home));
    QCOMPARE(fileOf(secondary)["forges"_L1].toArray(), QJsonArray{kGitHub});
    step("the laptop's collector is a secondary");

    // Its Watcher pairs with the collector beside it by itself, and sends to both.
    const auto watcher = runWatcher(laptop);
    WAIT_UNTIL(!laptop.collector(u"Laptop"_s).isEmpty() &&
                   laptop.collector(u"Laptop"_s)["reached"_L1].toBool() &&
                   laptop.collector(u"Home"_s)["reached"_L1].toBool(),
               60000);
    laptop.work(u"one"_s);
    laptop.work(u"two"_s);
    const QStringList atHome{u"one"_s, u"two"_s};
    WAIT_UNTIL(home.events() == atHome, 30000);
    WAIT_UNTIL(secondary.events() == atHome, 30000);
    step("both have the laptop's sessions");

    // A change on the primary arrives; one on the secondary is refused.
    QVERIFY(home.ask("PATCH", "/categories/" + QByteArray::number(work), {{"name"_L1, "Job"_L1}})
                .contains("id"_L1));
    WAIT_UNTIL(categoriesOf(secondary) == categoriesOf(home), 30000);
    QCOMPARE(secondary.ask("POST", "/categories", {{"name"_L1, "Mine"_L1}})["error"_L1].toString(),
             u"read_only"_s);

    // Away from home: the secondary goes on with its copy, its events, and marks.
    QVERIFY(home.stop());
    WAIT_UNTIL(secondary.status()["copy"_L1]["state"_L1] == "waiting"_L1, 60000);
    QVERIFY(laptop.work(u"three"_s) < 5000); // no session waits for the primary
    const QStringList all{u"one"_s, u"two"_s, u"three"_s};
    WAIT_UNTIL(secondary.events() == all, 30000);
    WAIT_UNTIL(laptop.collector(u"Home"_s)["queued"_L1].toInt() == 1, 30000);
    QCOMPARE(categoriesOf(secondary).size(), 2);
    QCOMPARE(fileOf(secondary)["forges"_L1].toArray(), QJsonArray{kGitHub});
    QCOMPARE(mark(secondary, u"one"_s, "archived", {{"archived"_L1, true}}), 204);
    QCOMPARE(mark(secondary, u"three"_s, "category", {{"category"_L1, work}}), 204);
    QVERIFY(isArchived(secondary, u"one"_s));
    QCOMPARE(categoryOf(secondary, u"three"_s), work);
    step("the primary is away, marks made on the laptop");

    // Back: it has what waited in the queue, and the marks. The one of a session that began while
    // it was away can come before the session does, and then waits for the secondary's next round
    // (docs/protocol.md, "How a secondary sends and takes them"), which a mark begins at once.
    QVERIFY(home.start());
    WAIT_UNTIL(isArchived(home, u"one"_s), 120000);
    WAIT_UNTIL(home.events() == all, 120000);
    step("the primary is back, with the events that waited");
    // One made on the primary comes with the same round.
    QCOMPARE(mark(home, u"two"_s, "attention",
                  {{"level"_L1, "on_hold"_L1}, {"note"_L1, "The vendor"_L1}}),
             204);
    QCOMPARE(mark(secondary, u"two"_s, "category", {{"category"_L1, garden}}), 204);
    WAIT_UNTIL(categoryOf(home, u"three"_s) == work && categoryOf(home, u"two"_s) == garden, 60000);
    WAIT_UNTIL(!secondary.status()["marks"_L1]["synced_at"_L1].toString().isEmpty() &&
                   secondary.status()["marks"_L1]["error"_L1].toString().isEmpty(),
               60000);
    WAIT_UNTIL(sessionOf(secondary, u"two"_s)["attention"_L1]["note"_L1] == "The vendor"_L1, 60000);
    WAIT_UNTIL(secondary.status()["copy"_L1]["state"_L1] == "copied"_L1, 60000);
    WAIT_UNTIL(laptop.collector(u"Home"_s)["queued"_L1].toInt() == 0 &&
                   laptop.collector(u"Laptop"_s)["queued"_L1].toInt() == 0,
               30000);
    step("each has the other's marks");

    // Nothing doubled: not the events, the sessions, the categories, nor the marks.
    QCOMPARE(home.events(), all);
    QCOMPARE(secondary.events(), all);
    QCOMPARE(sessionsOf(home), (QStringList{u"one"_s, u"three"_s, u"two"_s}));
    QCOMPARE(sessionsOf(secondary), sessionsOf(home));
    QCOMPARE(categoriesOf(home), categoriesOf(secondary));
    QCOMPARE(categoriesOf(home).size(), 2);
    QVERIFY(!isArchived(home, u"two"_s) && !isArchived(home, u"three"_s));
    QCOMPARE(home.machines().size(), 1);

    // Taken back: the copied tokens go from the disk, and the rest stays.
    error = allowSecondary(home, u"laptop"_s, false);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    WAIT_UNTIL(secondary.status()["copy"_L1]["state"_L1] == "revoked"_L1, 60000);
    QVERIFY(!fileOf(secondary).contains("forges"_L1));
    QCOMPARE(categoriesOf(secondary).size(), 2);
    step("the token is taken back");

    QVERIFY(watcher->stop());
    QVERIFY(secondary.stop());
    QVERIFY(home.stop());
}

QTEST_GUILESS_MAIN(LaptopAwayTest)
#include "tst_laptopaway.moc"
