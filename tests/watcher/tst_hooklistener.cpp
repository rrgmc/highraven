#include "support/Wait.h"
#include "watcher/HandOver.h"
#include "watcher/HookListener.h"

#include <QCoreApplication>
#include <QHostAddress>
#include <QSignalSpy>
#include <QTcpSocket>

#include <algorithm>
#include <memory>
#include <vector>

using namespace highraven;

namespace
{

const QByteArray kToken(64, 'a');

QByteArray request(const QByteArray &body, const QByteArray &token = kToken,
                   const QByteArray &line = "POST /hook HTTP/1.1")
{
    return line + "\r\nHost: 127.0.0.1\r\nauthorization: Bearer " + token +
           "\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body;
}

} // namespace

class HookListenerTest : public QObject
{
    Q_OBJECT

private slots:
    void answers_data();
    void answers();
    void takesItInPieces();
    void answersBeforeAnyWork();
    void takesAnotherPort();
    void hasRoomForHooks();
    void dropsWhatIsNotWhole();
    void readsTheHandOver();
    void refusesWhatIsNone_data();
    void refusesWhatIsNone();
    void keepsWhatItWrites();
};

void HookListenerTest::answers_data()
{
    QTest::addColumn<QByteArray>("sent");
    QTest::addColumn<int>("status");
    const QByteArray body = "{\"a\":1}";
    QTest::newRow("an event") << request(body) << 202;
    QTest::newRow("a large one") << request(QByteArray(2'000'000, 'x')) << 202;
    QTest::newRow("nothing in it") << request({}) << 202;
    QTest::newRow("another token") << request(body, QByteArray(64, 'b')) << 401;
    QTest::newRow("half a token") << request(body, QByteArray(32, 'a')) << 401;
    QTest::newRow("no token") << QByteArray("POST /hook HTTP/1.1\r\nContent-Length: 0\r\n\r\n")
                              << 401;
    QTest::newRow("another path") << request(body, kToken, "POST /other HTTP/1.1") << 404;
    QTest::newRow("another method") << request(body, kToken, "GET /hook HTTP/1.1") << 404;
    QTest::newRow("no length") << "POST /hook HTTP/1.1\r\nAuthorization: Bearer " + kToken +
                                      "\r\n\r\n"
                               << 400;
    QTest::newRow("far too long") << "POST /hook HTTP/1.1\r\nAuthorization: Bearer " + kToken +
                                         "\r\nContent-Length: 99999999999\r\n\r\n"
                                  << 413;
    QTest::newRow("not HTTP") << QByteArray("hello\r\n\r\n") << 400;
    const QByteArray start = "POST /hook HTTP/1.1\r\nAuthorization: Bearer " + kToken + "\r\n";
    QTest::newRow("a long header that ends")
        << start + "X: " + QByteArray(20000, 'x') + "\r\nContent-Length: 0\r\n\r\n"
        << 400;
    QTest::newRow("two lengths") << start + "Content-Length: 0\r\nContent-Length: 9\r\n\r\n" << 400;
    QTest::newRow("a length below 0") << start + "Content-Length: -5\r\n\r\n" << 400;
    QTest::newRow("two tokens") << start + "Authorization: x\r\nContent-Length: 0\r\n\r\n" << 400;
    QTest::newRow("a line without a name") << start + "hello\r\nContent-Length: 0\r\n\r\n" << 400;
    QTest::newRow("an endless header") << QByteArray(20000, 'x') << 400;
}

void HookListenerTest::answers()
{
    QFETCH(QByteArray, sent);
    QFETCH(int, status);
    HookListener listener(kToken);
    QVERIFY(listener.listen(0));
    QSignalSpy received(&listener, &HookListener::received);
    QTcpSocket client;
    client.connectToHost(QHostAddress::LocalHost, listener.port());
    client.write(sent);
    QTRY_COMPARE(client.state(), QTcpSocket::UnconnectedState);
    const QByteArray answer = client.readAll();
    QVERIFY2(answer.startsWith("HTTP/1.1 " + QByteArray::number(status) + ' '), answer);
    QVERIFY(answer.endsWith("\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"));
    QCOMPARE(received.size(), status == 202 ? 1 : 0);
    if (status == 202)
        QVERIFY(received[0][0].toByteArray() == sent.mid(sent.indexOf("\r\n\r\n") + 4));
}

void HookListenerTest::takesItInPieces()
{
    HookListener listener(kToken);
    QVERIFY(listener.listen(0));
    QSignalSpy received(&listener, &HookListener::received);
    QTcpSocket client;
    client.connectToHost(QHostAddress::LocalHost, listener.port());
    QVERIFY(client.waitForConnected());
    for (const char c : request("{\"a\":1}")) {
        client.write(&c, 1);
        client.flush();
        QCoreApplication::processEvents();
    }
    QTRY_COMPARE(received.size(), 1);
    QCOMPARE(received[0][0].toByteArray(), QByteArray("{\"a\":1}"));
}

// Whoever gets the event may take its time: the hook has its answer already.
void HookListenerTest::answersBeforeAnyWork()
{
    HookListener listener(kToken);
    QVERIFY(listener.listen(0));
    QTcpSocket client;
    client.connectToHost(QHostAddress::LocalHost, listener.port());
    QVERIFY(client.waitForConnected());
    client.write(request("{}"));
    bool answered = false;
    bool got = false;
    connect(&listener, &HookListener::received, &client, [&] {
        got = true;
        // Without the event loop, which the listener would need to send anything more.
        answered = client.waitForReadyRead(5000) && client.readAll().startsWith("HTTP/1.1 202 ");
    });
    QTRY_VERIFY(got);
    QVERIFY(answered);
}

void HookListenerTest::takesAnotherPort()
{
    QTcpServer other;
    QVERIFY(other.listen(QHostAddress::LocalHost));
    HookListener listener(kToken);
    QVERIFY(listener.listen(other.serverPort()));
    QVERIFY(listener.port() != 0);
    QVERIFY(listener.port() != other.serverPort());
}

// Connections that say nothing take up the places of strangers for a time, and no more.
void HookListenerTest::hasRoomForHooks()
{
    HookListener listener(kToken);
    QVERIFY(listener.listen(0));
    std::vector<std::unique_ptr<QTcpSocket>> silent;
    for (int i = 0; i < 520; ++i) {
        silent.push_back(std::make_unique<QTcpSocket>());
        silent.back()->connectToHost(QHostAddress::LocalHost, listener.port());
        // macOS lets 128 wait to be taken at most, and refuses the others.
        QCoreApplication::processEvents();
    }
    const auto open = [&silent] {
        return std::ranges::count_if(silent, [](const auto &socket) {
            return socket->state() == QTcpSocket::ConnectedState;
        });
    };
    QTRY_COMPARE(open(), 512);
    QTRY_COMPARE(open(), 0); // they never said who they are
    QTcpSocket hook;
    hook.connectToHost(QHostAddress::LocalHost, listener.port());
    hook.write(request("{}"));
    QTRY_COMPARE(hook.state(), QTcpSocket::UnconnectedState);
    QVERIFY(hook.readAll().startsWith("HTTP/1.1 202 "));
}

void HookListenerTest::dropsWhatIsNotWhole()
{
    HookListener listener(kToken);
    QVERIFY(listener.listen(0));
    QSignalSpy received(&listener, &HookListener::received);
    QTcpSocket gone;
    gone.connectToHost(QHostAddress::LocalHost, listener.port());
    QVERIFY(gone.waitForConnected());
    gone.write(request("{\"a\":1}").chopped(3));
    QVERIFY(gone.waitForBytesWritten());
    gone.disconnectFromHost();
    QTcpSocket waiting;
    waiting.connectToHost(QHostAddress::LocalHost, listener.port());
    QVERIFY(waiting.waitForConnected());
    waiting.write(request("{\"a\":1}").chopped(3));
    QVERIFY(waiting.waitForBytesWritten());
    QTest::qWait(50);
    listener.close();
    QTRY_COMPARE(waiting.state(), QTcpSocket::UnconnectedState);
    QCOMPARE(waiting.readAll(), QByteArray());
    QCOMPARE(received.size(), 0);
}

void HookListenerTest::readsTheHandOver()
{
    const auto event = HandOver::fromJson(
        R"({"id":"00112233445566778899aabbccddeeff","at":"2026-12-18T10:30:00.123456Z",
            "agent":"claude","config_dir":"/home/me/.claude-work",
            "remote_control":true,"version":"9.9.9","input":{"session_id":"s1","n":12345678901234},
            "from_the_future":[1]})");
    QVERIFY(event);
    QCOMPARE(event->id, QStringLiteral("00112233445566778899aabbccddeeff"));
    QCOMPARE(event->at, QDateTime(QDate(2026, 12, 18), QTime(10, 30, 0, 123), QTimeZone::UTC));
    QCOMPARE(event->agent, QStringLiteral("claude"));
    QCOMPARE(event->configDir, QStringLiteral("/home/me/.claude-work"));
    QVERIFY(event->remoteControl);
    QCOMPARE(event->version, QStringLiteral("9.9.9"));
    QCOMPARE(event->input["session_id"].toString(), QStringLiteral("s1"));
    QCOMPARE(event->input["n"].toInteger(), 12345678901234);
    // Half of a character costs that character only.
    const auto cut =
        HandOver::fromJson("{\"id\":\"00112233445566778899aabbccddeeff\","
                           "\"at\":\"2026-12-18T10:30:00Z\",\"input\":{\"a\":\"x\xc3\"}}");
    QVERIFY(cut);
    QCOMPARE(cut->input["a"].toString(), QStringLiteral("x\ufffd"));
}

void HookListenerTest::refusesWhatIsNone_data()
{
    QTest::addColumn<QByteArray>("json");
    QTest::newRow("nothing") << QByteArray();
    QTest::newRow("cut short") << QByteArray("{\"id\":");
    QTest::newRow("a list") << QByteArray("[]");
    const QByteArray id = "\"id\":\"00112233445566778899aabbccddeeff\"";
    const QByteArray at = "\"at\":\"2026-12-18T10:30:00Z\"";
    QTest::newRow("no input") << "{" + id + "," + at + "}";
    QTest::newRow("no time") << "{" + id + ",\"input\":{}}";
    QTest::newRow("no ID") << "{" + at + ",\"input\":{}}";
    QTest::newRow("an ID that leads elsewhere")
        << QByteArray("{\"id\":\"../../../../../../../../../../aa\",") + at + ",\"input\":{}}";
}

void HookListenerTest::refusesWhatIsNone()
{
    QFETCH(QByteArray, json);
    QVERIFY(!HandOver::fromJson(json));
}

void HookListenerTest::keepsWhatItWrites()
{
    HandOver event;
    event.id = QStringLiteral("00112233445566778899aabbccddeeff");
    event.at = QDateTime::fromMSecsSinceEpoch(1797589800123, QTimeZone::UTC);
    event.agent = QStringLiteral("claude");
    event.appEmail = QStringLiteral("someone@example.com");
    event.appOrganization = QStringLiteral("1a-2b");
    event.configDir = QStringLiteral("C:\\x");
    event.remoteControl = true;
    event.remoteSession = QStringLiteral("session_01AB");
    event.appSession = QStringLiteral("local_1a-2b");
    event.version = QStringLiteral("1.2.3");
    event.processes = {{100, QStringLiteral("134253720000000000"), QStringLiteral("C:\\x\\a.exe")},
                       {7, QStringLiteral("1@b"), QStringLiteral("sh")}};
    event.processPlace = QStringLiteral("m pid:[1]");
    event.input = {{QStringLiteral("prompt"), QStringLiteral("hi")}};
    const auto read = HandOver::fromJson(event.toJson());
    QVERIFY(read);
    QCOMPARE(read->id, event.id);
    QCOMPARE(read->at, event.at);
    QCOMPARE(read->appEmail, event.appEmail);
    QCOMPARE(read->appOrganization, event.appOrganization);
    QCOMPARE(read->configDir, event.configDir);
    QVERIFY(read->remoteControl);
    QCOMPARE(read->remoteSession, event.remoteSession);
    QCOMPARE(read->appSession, event.appSession);
    QCOMPARE(read->version, event.version);
    QCOMPARE(read->processes, event.processes);
    QCOMPARE(read->processPlace, event.processPlace);
    QCOMPARE(read->input, event.input);
}

QTEST_GUILESS_MAIN(HookListenerTest)
#include "tst_hooklistener.moc"
