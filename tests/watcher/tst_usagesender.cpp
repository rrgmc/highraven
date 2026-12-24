// The readings on their way to the collectors.
#include "FakeCollector.h"
#include "QueueFixture.h"
#include "paired/CollectorWatch.h"
#include "support/Wait.h"
#include "watcher/UsageSender.h"

#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

class UsageSenderTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        cleanup();
        m_fixture = std::make_unique<QueueFixture>();
        m_home = std::make_unique<FakeCollector>();
        m_home->events = [this](const FakeCollector::Request &) {
            return FakeCollector::Answer{.status = m_status};
        };
        m_status = 204;
        m_home->listen();
    }
    void cleanup()
    {
        m_sender.reset();
        m_watch.reset();
    }

    void sendsToEach()
    {
        FakeCollector work(u"work"_s);
        work.events = m_home->events;
        work.listen();
        start({m_home->known(), work.known()});
        m_sender->send(reading(u"a"_s, 1));
        for (const FakeCollector *collector : {m_home.get(), &work}) {
            QTRY_COMPARE(sent(*collector), (QStringList{u"a:1"_s}));
            const auto request = std::ranges::find(collector->requests, QByteArray("/usage"),
                                                   &FakeCollector::Request::path);
            QCOMPARE(request->method, QByteArray("POST"));
            QCOMPARE(request->headers.value("authorization"),
                     "Bearer " + collector->known().watcherToken);
        }
    }

    // Only the newest, and all accounts, when it is back.
    void sendsThemWhenItIsBack()
    {
        start({m_home->known()});
        m_sender->send(reading(u"a"_s, 1));
        QTRY_COMPARE(sent(*m_home), QStringList{u"a:1"_s});
        m_home->close();
        m_watch->lookNow();
        QTRY_VERIFY(!m_watch->links().front()->isAnswering());
        m_sender->send(reading(u"b"_s, 2));
        m_sender->send(reading(u"b"_s, 3));
        m_home->requests.clear();
        m_home->listen();
        m_watch->lookNow();
        QTRY_COMPARE(sent(*m_home).size(), 2);
        QCOMPARE(sent(*m_home), (QStringList{u"a:1"_s, u"b:3"_s}));
    }

    void leavesAnOlderCollectorAlone()
    {
        m_status = 404;
        start({m_home->known()});
        m_sender->send(reading(u"a"_s, 1));
        QTRY_COMPARE(sent(*m_home).size(), 1);
        m_sender->send(reading(u"a"_s, 2));
        QVERIFY(staysFalse([this] { return sent(*m_home).size() > 1; }, 100ms));
        // Until it connects again: it can have been upgraded.
        m_home->close();
        m_watch->lookNow();
        QTRY_VERIFY(!m_watch->links().front()->isAnswering());
        m_status = 204;
        m_home->requests.clear();
        m_home->listen();
        m_watch->lookNow();
        QTRY_COMPARE(sent(*m_home), QStringList{u"a:2"_s});
    }

    void triesAgain()
    {
        m_status = 500;
        start({m_home->known()});
        m_sender->send(reading(u"a"_s, 1));
        QTRY_VERIFY(sent(*m_home).size() >= 2);
        m_status = 204;
        const qsizetype before = sent(*m_home).size();
        QTRY_VERIFY(sent(*m_home).size() > before);
        const qsizetype after = sent(*m_home).size();
        QVERIFY(staysFalse([&] { return sent(*m_home).size() > after; }, 100ms));
    }

    void dropsWhatIsRefused()
    {
        m_status = 400;
        start({m_home->known()});
        m_sender->send(reading(u"a"_s, 1));
        QTRY_COMPARE(sent(*m_home).size(), 1);
        QVERIFY(staysFalse([this] { return sent(*m_home).size() > 1; }, 100ms));
        m_status = 204;
        m_sender->send(reading(u"b"_s, 2));
        QTRY_COMPARE(sent(*m_home), (QStringList{u"a:1"_s, u"b:2"_s}));
    }

    // As many as a request may have, and the rest behind them.
    void inSeveralRequests()
    {
        m_home->close();
        start({m_home->known()});
        for (int i = 0; i < UsageReading::kMostInRequest + 5; ++i)
            m_sender->send(reading(QString::number(i), i));
        m_home->listen();
        m_watch->lookNow();
        QTRY_COMPARE(sent(*m_home).size(), UsageReading::kMostInRequest + 5);
        const auto requests =
            std::ranges::count(m_home->requests, QByteArray("/usage"), &FakeCollector::Request::path);
        QCOMPARE(requests, 2);
    }

    void oneThatIsForgotten()
    {
        start({m_home->known()});
        m_sender->send(reading(u"a"_s, 1));
        QTRY_COMPARE(sent(*m_home).size(), 1);
        pair({});
        m_watch->lookNow();
        QTRY_VERIFY(m_watch->links().empty());
        m_sender->send(reading(u"a"_s, 2));
        // Paired again, it is another one.
        pair({m_home->known()});
        QTRY_VERIFY(sent(*m_home).contains(u"a:2"_s));
    }

private:
    static UsageReading reading(const QString &account, int used)
    {
        UsageReading reading;
        reading.agent = u"claude"_s;
        reading.accountId = account;
        reading.takenAt = timeFromText(u"2026-12-24T10:00:00Z");
        UsageLimit limit;
        limit.minutes = 300;
        limit.used = used;
        reading.limits = {limit};
        return reading;
    }
    // "account:used" of each reading that came, in order, and by account in a request.
    static QStringList sent(const FakeCollector &collector)
    {
        QStringList all;
        for (const FakeCollector::Request &request : collector.requests) {
            if (request.path != "/usage")
                continue;
            QStringList some;
            const QJsonArray readings =
                QJsonDocument::fromJson(request.body).object()["readings"_L1].toArray();
            for (const QJsonValue &one : readings)
                some.append(u"%1:%2"_s.arg(one["account_id"_L1].toString())
                                .arg(one["limits"_L1][0]["used"_L1].toInt()));
            some.sort();
            all += some;
        }
        return all;
    }
    void pair(const QList<KnownCollector> &collectors)
    {
        QString error;
        const bool done =
            PairedList(m_fixture->paths)
                .change([&](PairedList::Content &all) { all.collectors = collectors; }, &error);
        QVERIFY2(done, qPrintable(error));
    }
    void start(const QList<KnownCollector> &collectors)
    {
        pair(collectors);
        m_watch = std::make_unique<CollectorWatch>(
            m_fixture->paths, TokenKind::Watcher,
            CollectorLink::Timing{.lookEvery = 1min,
                                  .firstPause = 10ms,
                                  .lastPause = 40ms,
                                  .searchFor = 50ms,
                                  .lookAtFiles = 20ms});
        QString error;
        QVERIFY2(m_watch->start(&error), qPrintable(error));
        m_sender = std::make_unique<UsageSender>(*m_watch, UsageSender::Options{.pause = 20ms});
    }

    std::unique_ptr<QueueFixture> m_fixture;
    std::unique_ptr<FakeCollector> m_home;
    std::unique_ptr<CollectorWatch> m_watch;
    std::unique_ptr<UsageSender> m_sender;
    int m_status = 204;
};

QTEST_GUILESS_MAIN(UsageSenderTest)
#include "tst_usagesender.moc"
