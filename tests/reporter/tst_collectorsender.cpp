#include "FakeCollector.h"
#include "QueueFixture.h"
#include "reporter/Outbox.h"

#include <QTest>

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
    void showsNoTokenToAStranger();
    void followsNoRedirect();
    void waitsForItsCollector();
    void triesAgain_data();
    void triesAgain();
    void dropsWhatIsRefused();
    void findsTheOneThatIsWrong();
    void inBatches();
    void keepsItAcrossARestart();
    void eachCollectorOnItsOwn();
    void aPathInTheAddress();
    void anEventThatIsWrong();

private:
    void start(const QList<ReporterConfig::Collector> &collectors = {});
    void send(int first, int last)
    {
        for (int i = first; i <= last; ++i)
            QVERIFY(m_outbox->send(numbered(i)));
    }
    const CollectorSender &sender() const { return *m_outbox->senders().front(); }
    ReporterConfig::Collector collector(const QString &path = {}) const
    {
        return {
            .name = u"home"_s, .address = QUrl(m_collector->address() + path), .token = u"t0ken"_s};
    }

    std::unique_ptr<QueueFixture> m_fixture;
    std::unique_ptr<FakeCollector> m_collector;
    std::unique_ptr<Outbox> m_outbox;
    CollectorSender::Options m_options;
};

void CollectorSenderTest::init()
{
    m_outbox.reset();
    m_fixture = std::make_unique<QueueFixture>();
    m_collector = std::make_unique<FakeCollector>();
    m_collector->listen();
    m_options = {};
    m_options.firstPause = 10ms;
    m_options.longestPause = 40ms;
}

void CollectorSenderTest::start(const QList<ReporterConfig::Collector> &collectors)
{
    m_outbox.reset();
    m_outbox = std::make_unique<Outbox>(
        m_fixture->paths,
        collectors.isEmpty() ? QList<ReporterConfig::Collector>{collector()} : collectors,
        m_options);
    QString error;
    QVERIFY2(m_outbox->start(&error), qPrintable(error));
}

void CollectorSenderTest::sends()
{
    start();
    send(1, 3);
    QTRY_COMPARE(m_collector->taken, ids(1, 3));
    QTRY_COMPARE(sender().queue().count(), 0);
    QVERIFY(sender().isReached());
    QVERIFY(sender().lastSent().isValid());
    QCOMPARE(sender().lastError(), QString());

    const FakeCollector::Request &first = m_collector->requests.first();
    QCOMPARE(first.path, "/healthz");
    QVERIFY(!first.headers.contains("authorization"));
    const FakeCollector::Request &post = m_collector->requests[1];
    QCOMPARE(post.method, "POST");
    QCOMPARE(post.path, "/events");
    QCOMPARE(post.headers.value("authorization"), "Bearer t0ken");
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

void CollectorSenderTest::showsNoTokenToAStranger()
{
    m_collector->health = [](const FakeCollector::Request &) {
        return FakeCollector::Answer{.body = R"({"app":"something else"})"};
    };
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"is no collector"_s));
    start();
    send(1, 1);
    QTRY_VERIFY(m_collector->requests.size() > 3);
    for (const FakeCollector::Request &request : std::as_const(m_collector->requests)) {
        QCOMPARE(request.path, "/healthz");
        QVERIFY(!request.headers.contains("authorization"));
    }
    QCOMPARE(sender().queue().count(), 1);
    QVERIFY(sender().lastError().contains("is no collector"_L1));
}

void CollectorSenderTest::followsNoRedirect()
{
    FakeCollector other;
    other.listen();
    m_collector->events = [&other](const FakeCollector::Request &) {
        return FakeCollector::Answer{
            .status = 307, .headers = "Location: " + other.address().toLatin1() + "/events\r\n"};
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
    QTRY_VERIFY(!sender().lastError().isEmpty());
    QTest::qWait(100);
    QVERIFY(!sender().isReached());
    m_collector->listen();
    QTRY_COMPARE(m_collector->taken, ids(1, 5));
    QTRY_VERIFY(sender().lastError().isEmpty());
    // It goes away again, in the middle of a day.
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"cannot be sent to"_s));
    m_collector->close();
    send(6, 8);
    QTRY_VERIFY(!sender().isReached());
    m_collector->listen();
    QTRY_COMPARE(m_collector->taken, ids(1, 8));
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
    m_options.answerLimit = 100ms;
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
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"cannot be sent to"_s));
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
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"is no collector"_s));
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
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"is no collector"_s));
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
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"is no collector"_s));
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
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"is no collector"_s));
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
    FakeCollector second;
    second.listen();
    m_collector->isAway = true;
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"is no collector"_s));
    ReporterConfig::Collector away = collector();
    start({away, {.name = u"work"_s, .address = QUrl(second.address()), .token = u"other"_s}});
    send(1, 3);
    QTRY_COMPARE(second.taken, ids(1, 3));
    QCOMPARE(sender().queue().count(), 3);
    for (const FakeCollector::Request &request : std::as_const(second.requests))
        QVERIFY(request.headers.value("authorization") != "Bearer t0ken");
    QTRY_VERIFY(!sender().lastError().isEmpty());
    m_collector->isAway = false;
    QTRY_COMPARE(m_collector->taken, ids(1, 3));
    QCOMPARE(second.taken, ids(1, 3));
}

void CollectorSenderTest::aPathInTheAddress()
{
    start({collector(u"/raven/"_s)});
    send(1, 1);
    QTRY_COMPARE(m_collector->taken, ids(1, 1));
    QCOMPARE(m_collector->requests[0].path, "/raven/healthz");
    QCOMPARE(m_collector->requests[1].path, "/raven/events");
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

QTEST_GUILESS_MAIN(CollectorSenderTest)
#include "tst_collectorsender.moc"
