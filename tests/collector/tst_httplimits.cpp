#include "TestServer.h"
#include "support/VirtualTime.h"
#include "support/Wait.h"

#include <QSslSocket>

#include <memory>
#include <vector>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

QtHttpServer::Limits limits(int strangers, std::chrono::milliseconds request)
{
    QtHttpServer::Limits limits;
    limits.strangers = strangers;
    limits.strangersRequest = request;
    return limits;
}

// Speaks what it likes.
std::unique_ptr<QSslSocket> client(const TestServer &server)
{
    auto socket = std::make_unique<QSslSocket>();
    socket->setProxy(QNetworkProxy::NoProxy);
    socket->setPeerVerifyMode(QSslSocket::VerifyNone);
    socket->connectToHostEncrypted(u"127.0.0.1"_s, server.server.port());
    return socket;
}

bool isGone(const QSslSocket &socket)
{
    return socket.state() == QAbstractSocket::UnconnectedState;
}

// For a stranger's request, as in the collector itself: the test moves the time to its end.
constexpr std::chrono::seconds kLimit = 10s;

const QByteArray kLarge(2 * 1024 * 1024, ' ');

} // namespace

// What somebody without a token can make the collector hold.
class HttpLimitsTest : public QObject
{
    Q_OBJECT

public:
    static void initMain() { VirtualTime::install(); }

private slots:
    void stopsALargeBodyOfAStranger();
    void stopsABodyWithoutASize();
    void tellsARemovedMachineAlsoWithALargeBody();
    void takesALargeBodyWithAToken();
    void endsASlowStranger();
    void endsAnIdleStranger();
    void leavesASlowOneWithATokenAlone();
    void limitsTheConnectionsOfStrangers();
    void doesNotCountThoseWithAToken();
    void takesOthersBesideUnfinishedHandshakes();
};

void HttpLimitsTest::stopsALargeBodyOfAStranger()
{
    TestServer server;
    for (const QString &path : {u"/events"_s, u"/pair"_s, u"/healthz"_s, u"/nowhere"_s}) {
        QNetworkRequest request = server.request(path);
        request.setRawHeader("Authorization", "Bearer another");
        const auto answer = server.send("POST", request, kLarge);
        QCOMPARE(answer.status, path == "/pair"_L1 ? 413 : 401);
        QVERIFY(answer.json.contains("error"_L1));
    }
    QTRY_COMPARE(server.server.connectionCount(), 0);
}

void HttpLimitsTest::stopsABodyWithoutASize()
{
    TestServer server;
    const auto socket = client(server);
    socket->write("POST /pair HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: chunked\r\n\r\n");
    QTRY_VERIFY(socket->bytesAvailable() > 0);
    QVERIFY(socket->readAll().startsWith("HTTP/1.1 400"));
}

void HttpLimitsTest::tellsARemovedMachineAlsoWithALargeBody()
{
    TestServer server;
    server.machines.remove(1);
    const auto answer = server.send("POST", server.request(u"/events"_s), kLarge);
    QCOMPARE(answer.status, 401);
    QCOMPARE(answer.json.value("error"_L1).toString(), u"removed"_s);
}

void HttpLimitsTest::takesALargeBodyWithAToken()
{
    TestServer server;
    const QByteArray body = kLarge + R"({"events": []})";
    for (int i = 0; i < 2; ++i) // on one connection
        QCOMPARE(server.send("POST", server.request(u"/events"_s), body).status, 200);
}

void HttpLimitsTest::endsASlowStranger()
{
    TestServer server({}, QTimeZone::UTC, limits(64, kLimit));
    const auto silent = client(server);
    const auto slow = client(server);
    QTRY_VERIFY(silent->isEncrypted() && slow->isEncrypted());
    slow->write("GET /healthz HTTP/1.1\r\n");
    // It says something all the time, and still does not get more of it.
    for (auto passed = 0s; passed < kLimit - 1s; passed += 1s) {
        VirtualTime::get().advance(1s);
        slow->write("X: y\r\n");
        QTRY_COMPARE(slow->bytesToWrite() + slow->encryptedBytesToWrite(), 0);
    }
    VirtualTime::get().advance(1s - 1ms);
    QCOMPARE(server.server.connectionCount(), 2);
    VirtualTime::get().advance(1ms);
    QTRY_COMPARE(server.server.connectionCount(), 0);
    QTRY_VERIFY(isGone(*slow) && isGone(*silent));
}

// Its place is for another, once it has its answer. One with a token takes no place.
void HttpLimitsTest::endsAnIdleStranger()
{
    TestServer server({}, QTimeZone::UTC, limits(64, kLimit));
    const auto known = client(server);
    known->write("GET /machines HTTP/1.1\r\nHost: x\r\nHighraven-Protocol: 1\r\n"
                 "Authorization: Bearer " +
                 kToken.toUtf8() + "\r\n\r\n");
    QTRY_VERIFY(known->bytesAvailable() > 0);
    const auto stranger = client(server);
    // It may ask again on the same connection. Its first answer says that TLS is there, before any
    // time passes: Qt gives a handshake 5 s, which one step would use up.
    for (int i = 0; i < 3; ++i) {
        if (i > 0)
            VirtualTime::get().advance(kLimit / 2);
        stranger->write("GET /healthz HTTP/1.1\r\nHost: x\r\n\r\n");
        QTRY_VERIFY(stranger->bytesAvailable() > 0);
        QVERIFY(stranger->readAll().startsWith("HTTP/1.1 200"));
    }
    VirtualTime::get().advance(kLimit - 1ms);
    QCOMPARE(server.server.connectionCount(), 2);
    VirtualTime::get().advance(1ms);
    QTRY_VERIFY(isGone(*stranger));
    QTRY_COMPARE(server.server.connectionCount(), 1);
    QVERIFY(!isGone(*known));
}

void HttpLimitsTest::leavesASlowOneWithATokenAlone()
{
    TestServer server({}, QTimeZone::UTC, limits(64, kLimit));
    const QByteArray head = " HTTP/1.1\r\nHost: x\r\nHighraven-Protocol: 1\r\n"
                            "Authorization: Bearer " +
                            kToken.toUtf8() + "\r\n";
    const auto slow = client(server);
    // A whole one first: its answer says that the token was seen, before any time passes.
    slow->write("GET /machines" + head + "\r\n");
    QTRY_VERIFY(slow->bytesAvailable() > 0);
    slow->readAll();
    const QByteArray body = R"({"events": []})";
    QVERIFY(body.size() * 1s > kLimit);
    slow->write("POST /events" + head + "Content-Length: " + QByteArray::number(body.size()) +
                "\r\n\r\n");
    for (qsizetype at = 0; at < body.size(); ++at) {
        VirtualTime::get().advance(1s);
        QCOMPARE(server.server.connectionCount(), 1);
        slow->write(body.mid(at, 1));
        QTRY_COMPARE(slow->bytesToWrite() + slow->encryptedBytesToWrite(), 0);
    }
    QTRY_VERIFY(slow->bytesAvailable() > 0);
    QVERIFY(slow->readAll().startsWith("HTTP/1.1 200"));
}

void HttpLimitsTest::limitsTheConnectionsOfStrangers()
{
    TestServer server({}, QTimeZone::UTC, limits(5, kLimit));
    std::vector<std::unique_ptr<QSslSocket>> some;
    for (int i = 0; i < 5; ++i)
        some.push_back(client(server));
    for (const auto &socket : some)
        QTRY_VERIFY(socket->isEncrypted());
    const auto oneMore = client(server);
    QTRY_VERIFY(isGone(*oneMore));
    QCOMPARE(server.server.connectionCount(), 5);
    some.pop_back();
    QTRY_COMPARE(server.server.connectionCount(), 4);
    QCOMPARE(server.get(u"/sessions"_s).status, 200); // there is room again
}

void HttpLimitsTest::doesNotCountThoseWithAToken()
{
    TestServer server({}, QTimeZone::UTC, limits(1, kLimit));
    std::vector<std::unique_ptr<QSslSocket>> streams;
    for (int i = 0; i < 4; ++i) {
        streams.push_back(client(server));
        streams.back()->write("GET /stream HTTP/1.1\r\nHost: x\r\nHighraven-Protocol: 1\r\n"
                              "Authorization: Bearer " +
                              kToken.toUtf8() + "\r\n\r\n");
        QTRY_COMPARE(server.stream.clientCount(), i + 1);
    }
}

// Qt stops at 30 of them by itself, and then everybody else would hang.
void HttpLimitsTest::takesOthersBesideUnfinishedHandshakes()
{
    TestServer server;
    std::vector<std::unique_ptr<QTcpSocket>> silent;
    for (int i = 0; i < 40; ++i) {
        silent.push_back(std::make_unique<QTcpSocket>());
        silent.back()->connectToHost(u"127.0.0.1"_s, server.server.port());
    }
    QTRY_COMPARE(server.server.connectionCount(), 40);
    // Qt gives the silent ones up after 5 s, and no time passes here.
    QCOMPARE(server.get(u"/sessions"_s).status, 200);
    QCOMPARE(server.server.connectionCount(), 41);
}

QTEST_GUILESS_MAIN(HttpLimitsTest)
#include "tst_httplimits.moc"
