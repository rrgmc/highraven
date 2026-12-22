#include "FakeGitHub.h"
#include "FakeGitLab.h"
#include "forge/ForgeCalls.h"
#include "support/Wait.h"

#include <QElapsedTimer>
#include <QNetworkProxyFactory>
#include <QSemaphore>
#include <QSignalSpy>
#include <QTcpServer>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

using Outcome = ForgeAnswer::Outcome;

ForgeItem pullItem()
{
    ForgeItem item;
    item.path = u"example/shop"_s;
    item.number = 7;
    return item;
}

ForgeEntry entryAt(const QString &api, ForgeKind kind = ForgeKind::GitHub)
{
    return {u"forge.example"_s, kind, api, {}, "SECRET"};
}

// Holds the search for a proxy until a test lets it go, as the system's can.
class SlowProxy : public QNetworkProxyFactory
{
public:
    SlowProxy(std::shared_ptr<QSemaphore> asked, std::shared_ptr<QSemaphore> go)
        : m_asked(std::move(asked)), m_go(std::move(go))
    {
    }

    QList<QNetworkProxy> queryProxy(const QNetworkProxyQuery &) override
    {
        m_asked->release();
        m_go->acquire();
        // One that is not there, so that nothing leaves this machine.
        return {QNetworkProxy(QNetworkProxy::HttpProxy, u"127.0.0.1"_s, 1)};
    }

private:
    std::shared_ptr<QSemaphore> m_asked;
    std::shared_ptr<QSemaphore> m_go;
};

} // namespace

class ForgeCallsTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void answersLater();
    void asksOnceAtATime();
    void asksTwoForgesAtTheSameTime();
    void asksOnlySoManyAtTheSameTime();
    void followsOnlyOnTheSameServer();
    void givesUp_data();
    void givesUp();
    void givesUpWithoutAConnection_data();
    void givesUpWithoutAConnection();
    void neverFollowsToAnotherServer();
    void guardsWhatAnotherComputerAdded();
    void stopsInTheMiddle();
    void stopsWhenTheSystemHangs();

private:
    std::unique_ptr<FakeGitHub> m_forge;
};

void ForgeCallsTest::init()
{
    m_forge = std::make_unique<FakeGitHub>();
    m_forge->tokens.insert("SECRET", {});
    FakeGitHub::Pull pull;
    pull.title = u"Add a cart"_s;
    FakeGitHub::Repository shop;
    shop.pulls.insert(7, pull);
    m_forge->repositories.insert(u"example/shop"_s, shop);
}

void ForgeCallsTest::answersLater()
{
    ForgeCalls calls;
    QSignalSpy answered(&calls, &ForgeCalls::answered);
    calls.ask(3, entryAt(m_forge->address()), {pullItem()});
    QVERIFY(calls.isAsking(3));
    QVERIFY(!calls.isAsking(4));
    QVERIFY(waitForSignal(answered));
    QVERIFY(!calls.isAsking(3));
    QCOMPARE(answered.first().at(0).toInt(), 3);
    const auto answer = answered.first().at(1).value<ForgeAnswer>();
    QCOMPARE(answer.outcome, Outcome::Answered);
    QVERIFY(answer.results.first().pull);
    QCOMPARE(answer.results.first().pull->title, u"Add a cart"_s);
}

void ForgeCallsTest::asksOnceAtATime()
{
    ForgeCalls calls;
    QSignalSpy answered(&calls, &ForgeCalls::answered);
    calls.ask(0, entryAt(m_forge->address()), {pullItem()});
    calls.ask(0, entryAt(m_forge->address()), {pullItem()});
    QVERIFY(waitForSignal(answered));
    QCOMPARE(m_forge->takeCalls().size(), 1);
    calls.ask(0, entryAt(m_forge->address()), {pullItem()});
    QVERIFY(waitForSignal(answered));
    QCOMPARE(m_forge->takeCalls().size(), 1);
}

void ForgeCallsTest::asksTwoForgesAtTheSameTime()
{
    // The first never answers, and does not hold up the second.
    m_forge->always = FakeReply{200, {}, {}, FakeReply::Way::Nothing};
    FakeGitLab other;
    other.tokens.insert("SECRET", {});
    ForgeCalls calls;
    QSignalSpy answered(&calls, &ForgeCalls::answered);
    calls.ask(0, entryAt(m_forge->address()), {pullItem()});
    calls.ask(1, entryAt(other.api(), ForgeKind::GitLab), {pullItem()});
    QVERIFY(waitForSignal(answered));
    QCOMPARE(answered.first().at(0).toInt(), 1);
    QVERIFY(calls.isAsking(0));
}

// A renamed project of GitLab is still found, and the token goes nowhere else.
void ForgeCallsTest::followsOnlyOnTheSameServer()
{
    int asked = 0;
    FakeServer elsewhere([&asked](const FakeRequest &) {
        ++asked;
        return FakeReply{200, "{}", {}};
    });
    FakeServer server([&elsewhere](const FakeRequest &request) {
        if (request.path == "/old")
            return FakeReply{301, {}, {{"Location", "/new"}}};
        if (request.path == "/away")
            return FakeReply{301, {}, {{"Location", elsewhere.address().toUtf8() + "/new"}}};
        return FakeReply{200, "here", {}};
    });
    ForgeHttp http({});
    QCOMPARE(http.get(QNetworkRequest(QUrl(server.address() + u"/old"_s))).body, "here");
    http.get(QNetworkRequest(QUrl(server.address() + u"/away"_s)));
    QCOMPARE(asked, 0);
}

void ForgeCallsTest::asksOnlySoManyAtTheSameTime()
{
    m_forge->always = FakeReply{200, {}, {}, FakeReply::Way::Nothing};
    ForgeLimits limits;
    limits.request = 300ms;
    limits.calls = 2;
    ForgeCalls calls(limits);
    QSignalSpy answered(&calls, &ForgeCalls::answered);
    for (int key = 0; key < 5; ++key)
        calls.ask(key, entryAt(m_forge->address()), {pullItem()});
    QVERIFY(calls.isAsking(4)); // it waits for its turn
    QVERIFY(waitForSignal(answered));
    QVERIFY(m_forge->callCount() <= 3);
    QTRY_COMPARE(answered.size(), 5);
    QCOMPARE(answered.last().at(0).toInt(), 4);
    // One that never began needs no waiting for.
    for (int key = 0; key < 5; ++key)
        calls.ask(key, entryAt(m_forge->address()), {pullItem()});
    QCOMPARE(calls.stop().size(), 0);
}

void ForgeCallsTest::givesUp_data()
{
    QTest::addColumn<FakeReply::Way>("way");
    QTest::addColumn<int>("bytes");
    QTest::newRow("no answer") << FakeReply::Way::Nothing << 0;
    QTest::newRow("a byte now and then") << FakeReply::Way::Drip << 0;
    QTest::newRow("a dropped connection") << FakeReply::Way::Drop << 0;
    QTest::newRow("dropped inside") << FakeReply::Way::DropInside << 100;
    QTest::newRow("a huge answer") << FakeReply::Way::Whole << 3'000'000;
}

void ForgeCallsTest::givesUp()
{
    QFETCH(const FakeReply::Way, way);
    QFETCH(const int, bytes);
    for (const ForgeKind kind : {ForgeKind::GitHub, ForgeKind::GitLab}) {
        FakeServer server(
            [&](const FakeRequest &) { return FakeReply{200, QByteArray(bytes, ' '), {}, way}; });
        ForgeLimits limits;
        limits.request = 300ms;
        limits.bytes = 1'000'000;
        ForgeCalls calls(limits);
        QSignalSpy answered(&calls, &ForgeCalls::answered);
        calls.ask(0, entryAt(server.address(), kind), {pullItem()});
        QVERIFY(waitForSignal(answered));
        const auto answer = answered.first().at(1).value<ForgeAnswer>();
        QCOMPARE(answer.outcome, Outcome::Failed);
        QVERIFY(!answer.error.isEmpty());
        QVERIFY(!answer.error.contains("SECRET"_L1));
        QCOMPARE(answer.results.size(), 1);
    }
}

void ForgeCallsTest::givesUpWithoutAConnection_data()
{
    QTest::addColumn<QString>("scheme");
    QTest::addColumn<bool>("listens");
    // On macOS Qt does not tell a GET of the first one, so only the limit ends it
    // (docs/platforms.md).
    QTest::newRow("refused") << u"http"_s << false;
    QTest::newRow("refused, with TLS") << u"https"_s << false;
    QTest::newRow("silent, with TLS") << u"https"_s << true;
}

void ForgeCallsTest::givesUpWithoutAConnection()
{
    QFETCH(const QString, scheme);
    QFETCH(const bool, listens);
    QTcpServer server; // takes connections and says nothing
    QVERIFY(server.listen(QHostAddress::LocalHost));
    const QString address = u"%1://127.0.0.1:%2"_s.arg(scheme).arg(server.serverPort());
    if (!listens)
        server.close();

    ForgeLimits limits;
    limits.request = 300ms;
    ForgeCalls calls(limits);
    QSignalSpy answered(&calls, &ForgeCalls::answered);
    calls.ask(0, entryAt(address, ForgeKind::GitHub), {pullItem()});
    calls.ask(1, entryAt(address, ForgeKind::GitLab), {pullItem()});
    QTRY_COMPARE(answered.size(), 2);
    for (const QList<QVariant> &call : std::as_const(answered)) {
        const auto answer = call.at(1).value<ForgeAnswer>();
        QCOMPARE(answer.outcome, Outcome::Failed);
        QVERIFY(!answer.error.isEmpty());
    }

    ForgeCalls patient; // and those with the usual limits stop at once
    patient.ask(0, entryAt(address, ForgeKind::GitHub), {pullItem()});
    patient.ask(1, entryAt(address, ForgeKind::GitLab), {pullItem()});
    QTest::qWait(100);
    QCOMPARE(patient.stop().size(), 0);
}

void ForgeCallsTest::neverFollowsToAnotherServer()
{
    int others = 0;
    FakeServer other([&others](const FakeRequest &) {
        ++others;
        return FakeReply{200, "{}", {}, {}};
    });
    for (const ForgeKind kind : {ForgeKind::GitHub, ForgeKind::GitLab}) {
        FakeServer server([&other](const FakeRequest &) {
            return FakeReply{302, {}, {{"Location", other.address().toLatin1() + "/x"}}, {}};
        });
        ForgeCalls calls;
        QSignalSpy answered(&calls, &ForgeCalls::answered);
        calls.ask(0, entryAt(server.address(), kind), {pullItem()});
        QVERIFY(waitForSignal(answered));
        QCOMPARE(answered.first().at(1).value<ForgeAnswer>().outcome, Outcome::Failed);
        answered.clear();
        calls.check(0, entryAt(server.address(), kind));
        QVERIFY(waitForSignal(answered));
        QCOMPARE(answered.first().at(1).value<ForgeAnswer>().outcome, Outcome::Failed);
    }
    QCOMPARE(others, 0);
}

// The collector's own computer is off limits for it.
void ForgeCallsTest::guardsWhatAnotherComputerAdded()
{
    ForgeEntry entry = entryAt(m_forge->address());
    entry.isByOther = true;
    ForgeCalls calls;
    QSignalSpy answered(&calls, &ForgeCalls::answered);
    calls.ask(0, entry, {pullItem()});
    QVERIFY(waitForSignal(answered));
    calls.check(0, entry);
    QVERIFY(waitForSignal(answered));
    for (const QList<QVariant> &call : std::as_const(answered)) {
        const auto answer = call.at(1).value<ForgeAnswer>();
        QCOMPARE(answer.outcome, Outcome::Failed);
        QVERIFY(answer.error.contains("the collector's own computer"_L1));
    }
    QCOMPARE(m_forge->takeCalls().size(), 0);
}

void ForgeCallsTest::stopsInTheMiddle()
{
    int asked = 0;
    FakeServer server([&asked](const FakeRequest &) {
        ++asked;
        return FakeReply{200, {}, {}, FakeReply::Way::Nothing};
    });
    ForgeCalls calls;
    QSignalSpy answered(&calls, &ForgeCalls::answered);
    for (int key = 0; key < 4; ++key)
        calls.ask(key, entryAt(server.address()), {pullItem()});
    QTRY_COMPARE(asked, 4);
    QCOMPARE(calls.stop().size(), 0); // none left behind
    QVERIFY(!calls.isAsking(0));
    calls.ask(9, entryAt(server.address()), {pullItem()});
    QVERIFY(!calls.isAsking(9));
    QCoreApplication::processEvents();
    QCOMPARE(answered.size(), 0);
}

void ForgeCallsTest::stopsWhenTheSystemHangs()
{
    const auto asked = std::make_shared<QSemaphore>();
    const auto go = std::make_shared<QSemaphore>();
    QNetworkProxyFactory::setApplicationProxyFactory(new SlowProxy(asked, go));
    ForgeCalls calls;
    // Qt asks for no proxy for an address on loopback.
    calls.ask(0, entryAt(u"http://forge.invalid"_s), {pullItem()});
    QVERIFY(asked->tryAcquire(1, 10s));
    QElapsedTimer taken;
    taken.start();
    const QList<QPointer<QThread>> left = calls.stop();
    QCOMPARE(left.size(), 1);
    QVERIFY(taken.elapsed() < 5000);

    // It ends by itself once the system answers. Only then may the factory go, which Qt deletes.
    QVERIFY(left.first());
    go->release(100);
    QTRY_VERIFY(!left.first());
    QNetworkProxyFactory::setApplicationProxyFactory(nullptr);
}

QTEST_GUILESS_MAIN(ForgeCallsTest)
#include "tst_forgecalls.moc"
