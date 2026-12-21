#include "../paired/RunningCollector.h"
#include "paired/CollectorPairer.h"
#include "secure/Tls.h"
#include "support/TestFolder.h"
#include "support/Wait.h"
#include "ui/data/CollectorData.h"
#include "ui/data/PairedChoice.h"

#include <QSignalSpy>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

// The UI's choice of a collector, over real ones that this computer is paired with.
class PairedChoiceTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY(useSystemTls()); }
    void init() { m_folder = std::make_unique<TestFolder>(u"this"_s); }
    void none();
    void asksBeforeAnotherOne();
    void byHand();
    void tellsThatItWasRemoved();

private:
    // A data folder of its own for each collector, whose ports no other test can have.
    QString folder(const QString &name) const { return m_folder->data(name); }
    AppPaths paths() const { return AppPaths(folder(u"this"_s)); }
    static CollectorLink::Timing quick()
    {
        return {.lookEvery = 50ms, .firstPause = 50ms, .lastPause = 200ms, .searchFor = 100ms};
    }
    void pairWith(RunningCollector &collector)
    {
        allowNext(collector->pairing());
        CollectorPairer pairer(paths());
        connect(&pairer, &CollectorPairer::numberReady, &pairer, &CollectorPairer::confirm);
        QSignalSpy paired(&pairer, &CollectorPairer::paired);
        QVERIFY(pairer.connectTo(u"127.0.0.1:%1"_s.arg(collector.port())));
        QTRY_COMPARE(paired.size(), 1);
    }

    std::unique_ptr<TestFolder> m_folder;
};

void PairedChoiceTest::none()
{
    PairedChoice choice(paths(), quick());
    CollectorData data(choice);
    data.start();
    QVERIFY(!choice.current());
    QCOMPARE(data.client().state(), CollectorClient::State::NoCollector);
    QTRY_VERIFY2(data.client().problem().contains("not paired"_L1),
                 qPrintable(data.client().problem()));
    // The one of this computer comes by itself, as soon as it runs.
    RunningCollector own(folder(u"this"_s), u"Laptop"_s);
    choice.lookNow();
    QTRY_VERIFY_WITH_TIMEOUT(data.isLive(), 30000);
    QCOMPARE(data.collectorName(), u"Laptop"_s);
}

void PairedChoiceTest::asksBeforeAnotherOne()
{
    RunningCollector home(folder(u"home"_s), u"Home"_s);
    RunningCollector office(folder(u"office"_s), u"Office"_s);
    pairWith(home);
    pairWith(office);
    CollectorRanking::Time now(1000s);
    PairedChoice choice(paths(), quick(), [&now] { return now; });
    CollectorData data(choice);
    QSignalSpy moved(&choice, &CollectorChoice::currentChanged);
    data.start();
    QTRY_VERIFY(data.isLive());
    QCOMPARE(data.collectorName(), u"Home"_s);
    moved.clear();
    home.stop();
    QTRY_COMPARE_WITH_TIMEOUT(choice.watch()->main()->state(), CollectorLink::State::Silent, 15000);
    // After ten seconds, so that a restart of the collector asks nothing.
    now += 9s;
    choice.watch()->decide();
    QVERIFY(!choice.offered());
    now += 2s;
    choice.watch()->decide();
    QVERIFY(choice.offered());
    QCOMPARE(choice.offered()->name, u"Office"_s);
    QCOMPARE(data.collectorName(), u"Home"_s);
    QVERIFY(moved.isEmpty());
    QCOMPARE(choice.useInstead(choice.offered()->id), QString());
    QCOMPARE(data.collectorName(), u"Office"_s);
    QTRY_VERIFY(data.isLive());
    QCOMPARE(moved.size(), 1);
    QVERIFY(choice.isAutomatic());
    QVERIFY(!choice.offered());
    const auto entries = choice.collectors();
    QCOMPARE(entries.size(), 2);
    QVERIFY(entries.first().isMain && !entries.last().isMain);
    QVERIFY(!entries.first().isAnswering && !entries.first().problem.isEmpty());
    QCOMPARE(choice.useMain(), QString());
    QCOMPARE(data.collectorName(), u"Home"_s);
}

void PairedChoiceTest::byHand()
{
    RunningCollector home(folder(u"home"_s), u"Home"_s);
    RunningCollector office(folder(u"office"_s), u"Office"_s);
    pairWith(home);
    pairWith(office);
    PairedChoice choice(paths(), quick());
    CollectorData data(choice);
    data.start();
    QTRY_VERIFY(data.isLive());
    choice.choose(choice.collectors().last().id);
    QVERIFY(!choice.isAutomatic());
    QTRY_VERIFY(data.isLive() && data.collectorName() == "Office"_L1);
    office.stop();
    QTRY_VERIFY_WITH_TIMEOUT(!data.isLive(), 30000);
    QCOMPARE(data.collectorName(), u"Office"_s); // it was chosen
    office.startAgain();
    QTRY_VERIFY_WITH_TIMEOUT(data.isLive(), 30000);
    QCOMPARE(choice.useMain(), QString());
    QVERIFY(choice.isAutomatic());
    QTRY_VERIFY(data.isLive() && data.collectorName() == "Home"_L1);
}

void PairedChoiceTest::tellsThatItWasRemoved()
{
    RunningCollector home(folder(u"home"_s), u"Home"_s);
    pairWith(home);
    PairedChoice choice(paths(), quick());
    CollectorData data(choice);
    data.start();
    QTRY_VERIFY(data.isLive());
    home->machines().remove(home->machines().list().first().id);
    QTRY_COMPARE(data.client().state(), CollectorClient::State::Refused);
    QVERIFY2(data.client().problem().contains("removed"_L1), qPrintable(data.client().problem()));
    pairWith(home);
    choice.lookNow();
    QTRY_VERIFY_WITH_TIMEOUT(data.isLive(), 30000);
}

QTEST_GUILESS_MAIN(PairedChoiceTest)
#include "tst_pairedchoice.moc"
