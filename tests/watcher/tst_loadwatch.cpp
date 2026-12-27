// How busy this computer is, on its way to the collectors, with invented numbers and a time that
// the test moves.
#include "FakeCollector.h"
#include "QueueFixture.h"
#include "paired/CollectorWatch.h"
#include "support/VirtualTime.h"
#include "support/Wait.h"
#include "watcher/LoadWatch.h"
#include "watcher/TrackingPause.h"

#include <QRegularExpression>
#include <QScopeGuard>

#include <algorithm>
#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

class LoadWatchTest : public QObject
{
    Q_OBJECT

public:
    static void initMain() { VirtualTime::install(); }

private slots:
    void init()
    {
        cleanup();
        m_fixture = std::make_unique<QueueFixture>();
        m_status = 204;
        m_home = makeCollector(u"home"_s);
        m_cpu = CpuTimes{1000, 10000};
        m_memory = MemoryUse{4, 10};
        m_looks = 0;
    }
    void cleanup()
    {
        m_load.reset();
        m_watch.reset();
    }

    void sendsTwoPercentagesToEach()
    {
        const auto work = makeCollector(u"work"_s);
        start({m_home->known(), work->known()});
        // The first look alone says nothing of the processor.
        QCOMPARE(m_looks, 1);
        QCOMPARE(sent(*m_home), QStringList());
        worked(25);
        pass(5s);
        for (const FakeCollector *collector : {m_home.get(), work.get()}) {
            QTRY_COMPARE(sent(*collector), QStringList{u"25 40"_s});
            const auto request = std::ranges::find(collector->requests, QByteArray("/load"),
                                                   &FakeCollector::Request::path);
            QCOMPARE(request->method, QByteArray("POST"));
            QCOMPARE(request->headers.value("authorization"),
                     "Bearer " + collector->known().watcherToken);
            // Nothing else, such as a name.
            QCOMPARE(QJsonDocument::fromJson(request->body).object().keys(),
                     (QStringList{u"cpu"_s, u"memory"_s}));
        }
    }

    void everyHalfMinute()
    {
        start({m_home->known()});
        worked(10);
        pass(5s);
        QTRY_COMPARE(sent(*m_home).size(), 1);
        worked(20);
        pass(29s);
        QCOMPARE(m_looks, 2);
        pass(1s);
        QTRY_COMPARE(sent(*m_home), (QStringList{u"10 40"_s, u"20 40"_s}));
        // Of the time since the last look, not since the start.
        worked(90);
        m_memory->used = 9;
        pass(30s);
        QTRY_COMPARE(sent(*m_home).last(), u"90 90"_s);
        QCOMPARE(sent(*m_home).size(), 3);
    }

    // A percentage that is not known is left out, and never 0.
    void whatCannotBeRead()
    {
        start({m_home->known()});
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"does not say how much"_s));
        m_memory.reset();
        worked(10);
        pass(5s);
        QTRY_COMPARE(sent(*m_home), QStringList{u"10 -"_s});
        m_memory = MemoryUse{5, 10};
        const CpuTimes before = *m_cpu;
        m_cpu.reset(); // it is told once alone
        pass(30s);
        QTRY_COMPARE(sent(*m_home).size(), 2);
        QCOMPARE(sent(*m_home).last(), u"- 50"_s);
        // The next one has nothing to be compared with.
        m_cpu = CpuTimes{before.busy + 10, before.total + 100};
        pass(30s);
        QTRY_COMPARE(sent(*m_home).size(), 3);
        QCOMPARE(sent(*m_home).last(), u"- 50"_s);
        worked(30);
        pass(30s);
        QTRY_COMPARE(sent(*m_home).size(), 4);
        QCOMPARE(sent(*m_home).last(), u"30 50"_s);
        // With neither there is nothing to send.
        m_cpu.reset();
        m_memory.reset();
        pass(30s);
        QVERIFY(staysFalse([this] { return sent(*m_home).size() > 4; }, 100ms));
    }

    void turnedOffAndOn()
    {
        m_fixture->config.sendLoad = false;
        start({m_home->known()});
        pass(5min);
        QCOMPARE(m_looks, 0); // it does not even look
        QVERIFY(staysFalse([this] { return !sent(*m_home).isEmpty(); }, 100ms));

        m_fixture->config.sendLoad = true;
        m_load->followConfig();
        m_load->followConfig(); // for another change
        QCOMPARE(m_looks, 1);
        worked(30);
        pass(5s);
        QTRY_COMPARE(sent(*m_home), QStringList{u"30 40"_s});

        m_fixture->config.sendLoad = false;
        m_load->followConfig();
        const int looks = m_looks;
        pass(5min);
        QCOMPARE(m_looks, looks);
        QVERIFY(staysFalse([this] { return sent(*m_home).size() > 1; }, 100ms));
        // Nor does a collector that comes back get the last one.
        goAway();
        pass(30s);
        comeBack();
        QVERIFY(staysFalse([this] { return !sent(*m_home).isEmpty(); }, 100ms));
    }

    // "Pause tracking" holds for this too, and then it starts over.
    void whileTrackingIsPaused()
    {
        start({m_home->known()});
        QString error;
        QVERIFY2(setTrackingPaused(m_fixture->paths, true, &error), qPrintable(error));
        worked(30);
        pass(2min);
        QVERIFY(staysFalse([this] { return !sent(*m_home).isEmpty(); }, 100ms));
        QVERIFY2(setTrackingPaused(m_fixture->paths, false, &error), qPrintable(error));
        // To its next look, and not past it, as a request is on its way then.
        pass(5s);
        QTRY_COMPARE(sent(*m_home), QStringList{u"- 40"_s});
        worked(20);
        pass(30s);
        QTRY_COMPARE(sent(*m_home), (QStringList{u"- 40"_s, u"20 40"_s}));
    }

    // It gets the newest alone, and nothing of what it missed.
    void sendsTheNewestWhenItIsBack()
    {
        start({m_home->known()});
        worked(10);
        pass(5s);
        QTRY_COMPARE(sent(*m_home).size(), 1);
        goAway();
        for (const int share : {20, 30, 40}) {
            worked(share);
            pass(30s);
        }
        comeBack();
        QTRY_COMPARE(sent(*m_home), QStringList{u"40 40"_s});
        QVERIFY(staysFalse([this] { return sent(*m_home).size() > 1; }, 100ms));
    }

    // The collector counts the age from when it comes, so an old one would look new.
    void sendsNoOldOne()
    {
        start({m_home->known()});
        worked(10);
        pass(5s);
        QTRY_COMPARE(sent(*m_home).size(), 1);
        goAway();
        // As when the computer slept: time went by and no timer ran out.
        m_load->stop();
        m_load.reset();
        NewestSender sender(*m_watch,
                            {.path = "/load",
                             .what = u"a test"_s,
                             .body = [](const QJsonArray &all) { return all.first().toObject(); },
                             .goodFor = 30s});
        sender.send(u"one"_s, {{"cpu"_L1, 1}});
        pass(31s);
        comeBack();
        QVERIFY(staysFalse([this] { return !sent(*m_home).isEmpty(); }, 100ms));
        sender.send(u"one"_s, {{"cpu"_L1, 2}});
        QTRY_COMPARE(sent(*m_home), QStringList{u"2 -"_s});
    }

    // One that fails gets the newest later, never one after the other.
    void afterAFailure()
    {
        m_status = 500;
        start({m_home->known()});
        worked(10);
        pass(5s);
        QTRY_COMPARE(sent(*m_home).size(), 1);
        m_status = 204;
        worked(20);
        pass(30s);
        QTRY_COMPARE(sent(*m_home), (QStringList{u"10 40"_s, u"20 40"_s}));
        QVERIFY(staysFalse([this] { return sent(*m_home).size() > 2; }, 100ms));
    }

    void stops()
    {
        start({m_home->known()});
        m_load->stop();
        const int looks = m_looks;
        m_load->followConfig();
        pass(5min);
        QCOMPARE(m_looks, looks);
        QVERIFY(staysFalse([this] { return !sent(*m_home).isEmpty(); }, 100ms));
    }

private:
    std::unique_ptr<FakeCollector> makeCollector(const QString &name)
    {
        auto collector = std::make_unique<FakeCollector>(name);
        collector->events = [this](const FakeCollector::Request &) {
            return FakeCollector::Answer{.status = m_status};
        };
        collector->listen();
        return collector;
    }
    // The cores did something for this share of the time since the last call.
    void worked(int percent)
    {
        m_cpu = CpuTimes{m_cpu->busy + quint64(percent) * 10, m_cpu->total + 1000};
    }
    // The last answer comes first: its request has a limit, which counts by this time.
    void pass(std::chrono::milliseconds time)
    {
        QTRY_VERIFY(!m_load || !m_load->isSending());
        VirtualTime::get().advance(time);
    }
    void goAway()
    {
        m_home->close();
        m_home->requests.clear();
        m_watch->lookNow();
        QTRY_VERIFY(!m_watch->links().front()->isAnswering());
    }
    void comeBack()
    {
        m_home->listen();
        // A search for it may go on, which has a time of its own.
        VirtualTime::get().passWhileWaiting();
        const auto stop = qScopeGuard([] { VirtualTime::get().passWhileWaiting(false); });
        m_watch->lookNow();
        QTRY_VERIFY(m_watch->links().front()->isAnswering());
    }
    // "cpu memory" of each reading that came, with "-" for one that is missing.
    static QStringList sent(const FakeCollector &collector)
    {
        QStringList all;
        for (const FakeCollector::Request &request : collector.requests) {
            if (request.path != "/load")
                continue;
            const QJsonObject body = QJsonDocument::fromJson(request.body).object();
            const auto part = [&body](QLatin1StringView key) {
                return body.contains(key) ? QString::number(body[key].toInt()) : u"-"_s;
            };
            all << part("cpu"_L1) + u' ' + part("memory"_L1);
        }
        return all;
    }
    void start(const QList<KnownCollector> &collectors, LoadWatch::Options options = {})
    {
        QString error;
        const bool isPaired =
            PairedList(m_fixture->paths)
                .change([&](PairedList::Content &all) { all.collectors = collectors; }, &error);
        QVERIFY2(isPaired, qPrintable(error));
        // It asks the collectors only when it is told to: no answer comes while time is moved, so
        // that the limit of a request would run out.
        CollectorLink::Timing timing;
        timing.lookEvery = 24h;
        m_watch = std::make_unique<CollectorWatch>(m_fixture->paths, TokenKind::Watcher, timing);
        QVERIFY2(m_watch->start(&error), qPrintable(error));
        for (const auto &link : m_watch->links())
            QTRY_VERIFY(link->isAnswering());
        options.cpu = [this] {
            ++m_looks;
            return m_cpu;
        };
        options.memory = [this] { return m_memory; };
        m_load =
            std::make_unique<LoadWatch>(m_fixture->paths, m_fixture->config, *m_watch, options);
    }

    std::unique_ptr<QueueFixture> m_fixture;
    std::unique_ptr<FakeCollector> m_home;
    std::unique_ptr<CollectorWatch> m_watch;
    std::unique_ptr<LoadWatch> m_load;
    std::optional<CpuTimes> m_cpu;
    std::optional<MemoryUse> m_memory;
    int m_looks = 0; // at the processor
    int m_status = 204;
};

QTEST_GUILESS_MAIN(LoadWatchTest)
#include "tst_loadwatch.moc"
