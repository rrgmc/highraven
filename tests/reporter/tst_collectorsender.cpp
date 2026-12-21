#include "FakeCollector.h"
#include "QueueFixture.h"
#include "paired/CollectorWatch.h"
#include "reporter/Outbox.h"
#include "support/Wait.h"

#include <algorithm>
#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

QString idOf(int number)
{
    return u"%1-event"_s.arg(number, 32, 16, QChar(u'0'));
}

QStringList ids(int first, int last)
{
    QStringList ids;
    for (int i = first; i <= last; ++i)
        ids.append(idOf(i));
    return ids;
}

Event numbered(int number)
{
    Event event;
    event.id = idOf(number);
    event.type = EventType::TurnStart;
    event.agent = u"claude"_s;
    event.machine = u"laptop"_s;
    event.sessionId = u"s1"_s;
    event.time = Time(std::chrono::milliseconds(QDateTime::currentMSecsSinceEpoch()));
    return event;
}

} // namespace

class CollectorSenderTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void sends();
    void sendsNothingToAnotherKey();
    void followsNoRedirect();
    void waitsForItsCollector();
    void triesAgain_data();
    void triesAgain();
    void dropsWhatIsRefused();
    void findsTheOneThatIsWrong();
    void inBatches();
    void keepsItAcrossARestart();
    void eachCollectorOnItsOwn();
    void oneThatIsPairedLater();
    void oneThatIsForgotten();
    void oneThatWasMovedFrom();
    void oneThatRemovedThisMachine();
    void anEventThatIsWrong();

private:
    // Also again, as a Reporter that is started again.
    void start(const QList<KnownCollector> &collectors = {});
    void pair(const QList<KnownCollector> &collectors)
    {
        QString error;
        const bool done =
            PairedList(m_fixture->paths)
                .change([&](PairedList::Content &all) { all.collectors = collectors; }, &error);
        QVERIFY2(done, qPrintable(error));
        if (m_watch)
            m_watch->lookNow();
    }
    void send(int first, int last)
    {
        for (int i = first; i <= last; ++i)
            QVERIFY(m_outbox->send(numbered(i)));
    }
    const CollectorSender &sender() const { return *m_outbox->senders().front(); }
    std::unique_ptr<QueueFixture> m_fixture;
    std::unique_ptr<FakeCollector> m_collector;
    std::unique_ptr<CollectorWatch> m_watch;
    std::unique_ptr<Outbox> m_outbox;
    CollectorSender::Options m_options;
};

void CollectorSenderTest::init()
{
    m_outbox.reset();
    m_watch.reset();
    m_fixture = std::make_unique<QueueFixture>();
    m_collector = std::make_unique<FakeCollector>();
    m_collector->listen();
    m_options = {};
    m_options.firstPause = 10ms;
    m_options.longestPause = 40ms;
}

void CollectorSenderTest::start(const QList<KnownCollector> &collectors)
{
    m_outbox.reset();
    m_watch.reset();
    pair(collectors.isEmpty() ? QList<KnownCollector>{m_collector->known()} : collectors);
    m_watch = std::make_unique<CollectorWatch>(
        m_fixture->paths, TokenKind::Reporter,
        CollectorLink::Timing{
            .lookEvery = 1min, .firstPause = 10ms, .lastPause = 40ms, .searchFor = 50ms});
    QString error;
    QVERIFY2(m_watch->start(&error), qPrintable(error));
    m_outbox = std::make_unique<Outbox>(m_fixture->paths, *m_watch, m_options);
    QVERIFY2(m_outbox->start(&error), qPrintable(error));
}

void CollectorSenderTest::sends()
{
    start();
    send(1, 3);
    QTRY_COMPARE(m_collector->taken, ids(1, 3));
    QTRY_COMPARE(sender().queue().count(), 0);
    QVERIFY(sender().link().isAnswering());
    QVERIFY(sender().lastSent().isValid());
    QCOMPARE(sender().lastError(), QString());

    const FakeCollector::Request &first = m_collector->requests.first();
    QCOMPARE(first.path, "/healthz");
    const FakeCollector::Request &post = m_collector->requests[1];
    QCOMPARE(post.method, "POST");
    QCOMPARE(post.path, "/events");
    QCOMPARE(post.headers.value("authorization"), "Bearer reporter-home");
    QCOMPARE(post.headers.value("highraven-protocol"), "1");
    QCOMPARE(post.headers.value("content-type"), "application/json");
    send(4, 4); // and nothing is asked again while all is well
    QTRY_COMPARE(m_collector->taken, ids(1, 4));
    const auto isQuestion = [](const FakeCollector::Request &request) {
        return request.path == "/healthz";
    };
    QCOMPARE(
        std::count_if(m_collector->requests.cbegin(), m_collector->requests.cend(), isQuestion), 1);
}

void CollectorSenderTest::sendsNothingToAnotherKey()
{
    FakeCollector other(u"other"_s);
    other.listen();
    KnownCollector moved = m_collector->known();
    moved.last = other.known().last;
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"another program or collector"_s));
    start({moved});
    send(1, 1);
    QTRY_VERIFY(!sender().lastError().isEmpty());
    QCOMPARE(other.requests.size(), 0);
    QCOMPARE(sender().queue().count(), 1);
}

void CollectorSenderTest::followsNoRedirect()
{
    FakeCollector other(u"other"_s);
    other.listen();
    m_collector->events = [&other](const FakeCollector::Request &) {
        return FakeCollector::Answer{.status = 307,
                                     .headers = "Location: https://" +
                                                other.known().last->toString().toLatin1() +
                                                "/events\r\n"};
    };
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"answered 307"_s));
    start();
    send(1, 1);
    QTRY_VERIFY(m_collector->requests.size() > 3);
    QCOMPARE(other.requests.size(), 0);
    QCOMPARE(sender().queue().count(), 1);
}

void CollectorSenderTest::waitsForItsCollector()
{
    m_collector->close();
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"cannot be sent to"_s)); // once
    start();
    send(1, 5);
    QTRY_VERIFY_WITH_TIMEOUT(!sender().lastError().isEmpty(), 20000);
    QVERIFY(!sender().link().isAnswering());
    m_collector->listen();
    QTRY_COMPARE_WITH_TIMEOUT(m_collector->taken, ids(1, 5), 20000);
    QTRY_VERIFY(sender().lastError().isEmpty());
    // Reporter must have read the answer too, or it rightly sends all of them again.
    QTRY_COMPARE(sender().queue().count(), 0);
    // It goes away again, in the middle of a day.
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"cannot be sent to"_s));
    m_collector->close();
    send(6, 8);
    QTRY_VERIFY_WITH_TIMEOUT(!sender().link().isAnswering(), 20000);
    m_collector->listen();
    QTRY_COMPARE_WITH_TIMEOUT(m_collector->taken, ids(1, 8), 20000);
}

void CollectorSenderTest::triesAgain_data()
{
    QTest::addColumn<int>("status");
    QTest::addColumn<bool>("cut");
    QTest::newRow("no answer") << 0 << false;
    QTest::newRow("half an answer") << 200 << true;
    for (const int status : {401, 403, 404, 426, 429, 500, 503})
        QTest::addRow("%d", status) << status << false;
}

void CollectorSenderTest::triesAgain()
{
    QFETCH(int, status);
    QFETCH(bool, cut);
    m_options.answerLimit = 1s; // a new connection with its keys included
    int failures = 0;
    m_collector->events =
        [&](const FakeCollector::Request &) -> std::optional<FakeCollector::Answer> {
        if (++failures > 3)
            return FakeCollector::Answer{.body = R"({"refused":[]})"};
        if (status == 0)
            return std::nullopt;
        return FakeCollector::Answer{
            .status = status, .body = R"({"refused":[],"message":"no"})", .cut = cut};
    };
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"did not take events"_s));
    start();
    send(1, 3);
    QTRY_COMPARE(m_collector->taken, ids(1, 3));
    QTRY_COMPARE(sender().queue().count(), 0);
    QCOMPARE(failures, 4);
    QCOMPARE(sender().lastError(), QString());
    QCOMPARE(sender().refused(), 0);
}

void CollectorSenderTest::dropsWhatIsRefused()
{
    m_collector->isAway = true; // until all three wait
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"cannot be sent to: .* answered 502"_s));
    m_collector->events = [](const FakeCollector::Request &request) {
        return FakeCollector::Answer{.body = R"({"refused":[{"index":1,"id":")" +
                                             request.ids().value(1).toLatin1() +
                                             R"(","error":"unknown type"}]})"};
    };
    start();
    send(1, 3);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"refused event "_s + idOf(2) +
                                                          u" turn.start unknown type"_s));
    QTRY_VERIFY(!sender().lastError().isEmpty());
    m_collector->isAway = false;
    QTRY_COMPARE(sender().queue().count(), 0);
    QCOMPARE(sender().refused(), 1);
    QCOMPARE(m_collector->taken, ids(1, 3)); // in one request, and not again
}

// A batch that is refused as a whole, such as by a collector with another limit.
void CollectorSenderTest::findsTheOneThatIsWrong()
{
    m_collector->isAway = true;
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"cannot be sent to: .* answered 502"_s));
    m_collector->events = [](const FakeCollector::Request &request) {
        if (request.ids().contains(idOf(3)))
            return FakeCollector::Answer{.status = 413, .body = R"({"message":"too large"})"};
        return FakeCollector::Answer{.body = R"({"refused":[]})"};
    };
    start();
    send(1, 5);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"dropping an event .* 413"_s));
    QTRY_VERIFY(!sender().lastError().isEmpty());
    m_collector->isAway = false;
    QTRY_COMPARE(sender().queue().count(), 0);
    QCOMPARE(m_collector->taken, (QStringList{idOf(1), idOf(2), idOf(4), idOf(5)}));
    QCOMPARE(sender().refused(), 1);
}

void CollectorSenderTest::inBatches()
{
    m_options.batchEvents = 10;
    m_collector->isAway = true;
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"cannot be sent to: .* answered 502"_s));
    start();
    send(1, 95);
    QTRY_VERIFY(!sender().lastError().isEmpty());
    m_collector->isAway = false;
    QTRY_COMPARE(m_collector->taken, ids(1, 95));
    for (const FakeCollector::Request &request : std::as_const(m_collector->requests))
        QVERIFY(request.ids().size() <= 10);
}

void CollectorSenderTest::keepsItAcrossARestart()
{
    m_collector->isAway = true;
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"cannot be sent to: .* answered 502"_s));
    start();
    send(1, 5);
    QTRY_VERIFY(!sender().lastError().isEmpty());
    m_collector->isAway = false;
    start();
    send(6, 6);
    QTRY_COMPARE(m_collector->taken, ids(1, 6));
}

void CollectorSenderTest::eachCollectorOnItsOwn()
{
    FakeCollector second(u"work"_s);
    second.listen();
    m_collector->isAway = true;
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"cannot be sent to: .* answered 502"_s));
    start({m_collector->known(), second.known()});
    send(1, 3);
    QTRY_COMPARE(second.taken, ids(1, 3));
    QCOMPARE(sender().queue().count(), 3);
    for (const FakeCollector::Request &request : std::as_const(second.requests))
        QCOMPARE(request.headers.value("authorization"), "Bearer reporter-work");
    QTRY_VERIFY(!sender().lastError().isEmpty());
    m_collector->isAway = false;
    QTRY_COMPARE(m_collector->taken, ids(1, 3));
    QCOMPARE(second.taken, ids(1, 3));
}

// Pairing while Reporter runs, such as from the UI.
void CollectorSenderTest::oneThatIsPairedLater()
{
    FakeCollector second(u"work"_s);
    second.listen();
    start();
    send(1, 2);
    pair({m_collector->known(), second.known()});
    QTRY_COMPARE(m_outbox->senders().size(), 2);
    send(3, 4);
    QTRY_COMPARE(second.taken, ids(3, 4));
    QTRY_COMPARE(m_collector->taken, ids(1, 4));
}

// docs/protocol.md, "A computer moving": what waited for Home goes to the one that took its place.
void CollectorSenderTest::oneThatWasMovedFrom()
{
    FakeCollector laptop(u"laptop"_s);
    laptop.listen();
    m_collector->isAway = true;
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"cannot be sent to: .* answered 502"_s));
    start();
    send(1, 3);
    QTRY_VERIFY(!sender().lastError().isEmpty());
    QCOMPARE(sender().queue().count(), 3);
    const QDir queues(m_fixture->paths.dataFolder(App::Reporter) + u"/queues"_s);
    QCOMPARE(queues.entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 1);

    QString error;
    QVERIFY2(PairedList(m_fixture->paths)
                 .change(
                     [&laptop, this](PairedList::Content &content) {
                         content.moveTo(m_collector->known().id, laptop.known(),
                                        QDateTime::currentDateTimeUtc());
                     },
                     &error),
             qPrintable(error));
    m_watch->lookNow();
    QTRY_COMPARE(laptop.taken, ids(1, 3));
    send(4, 5);
    QTRY_COMPARE(laptop.taken, ids(1, 5));
    QCOMPARE(m_outbox->senders().size(), 1);
    QCOMPARE(queues.entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 1);
    QVERIFY(m_collector->taken.isEmpty());
}

void CollectorSenderTest::oneThatIsForgotten()
{
    FakeCollector second(u"work"_s);
    second.listen();
    second.isAway = true;
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"cannot be sent to: .* answered 502"_s));
    start({m_collector->known(), second.known()});
    send(1, 2);
    const QDir queues(m_fixture->paths.dataFolder(App::Reporter) + u"/queues"_s);
    QCOMPARE(queues.entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 2);
    QTRY_VERIFY(!m_outbox->senders().back()->lastError().isEmpty());
    pair({m_collector->known()});
    QTRY_COMPARE(m_outbox->senders().size(), 1);
    QCOMPARE(queues.entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 1);
    send(3, 3);
    QTRY_COMPARE(m_collector->taken, ids(1, 3));
}

// Its queue stays for when it is paired again, with other tokens.
void CollectorSenderTest::oneThatRemovedThisMachine()
{
    const auto whatATokenGets = [](const FakeCollector::Request &request) {
        return request.headers.value("authorization") == "Bearer new"
                   ? FakeCollector::healthy()
                   : FakeCollector::Answer{.status = 401, .body = R"({"error":"removed"})"};
    };
    m_collector->health = whatATokenGets;
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"was removed from the collector"_s));
    start();
    send(1, 2);
    QTRY_COMPARE(sender().link().state(), CollectorLink::State::Removed);
    QVERIFY(m_collector->taken.isEmpty());
    QCOMPARE(sender().queue().count(), 2);
    KnownCollector again = m_collector->known();
    again.reporterToken = "new";
    pair({again});
    QTRY_COMPARE(m_collector->taken, ids(1, 2));
}

void CollectorSenderTest::anEventThatIsWrong()
{
    start();
    Event wrong = numbered(1);
    wrong.sessionId.clear();
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"which is wrong"_s));
    QVERIFY(m_outbox->send(wrong)); // done with: it never gets better
    QCOMPARE(sender().queue().count(), 0);
}

HIGHRAVEN_TLS_TEST_MAIN(CollectorSenderTest)
#include "tst_collectorsender.moc"
