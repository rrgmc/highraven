#include "secure/PinnedClient.h"
#include "support/Wait.h"

#include "secure/KeyStores.h"
#include "secure/StoredKey.h"
#include "secure/TestServer.h"
#include "secure/TestTls.h"
#include "secure/Tls.h"

#include <QElapsedTimer>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTcpServer>

using namespace highraven;
using namespace std::chrono_literals;
using Result = PinnedAnswer::Result;

class PinnedClientTest : public QObject
{
    Q_OBJECT

private slots:
    void asksAndGetsJson();
    void givesAnHttpErrorAsAnAnswer();
    void sendsNothingToAnotherKey();
    void sendsNothingToAnyKeyWhenItExpectsNone();
    void checksEveryNewConnection();
    void followsACollectorToAnotherAddress();
    void trustsTheFirstKeyAndKeepsToIt();
    void speaksNoOldTls_data();
    void speaksNoOldTls();
    void doesNotFollowARedirect();
    void refusesAServerWithoutTls();
    void saysWhenNobodyAnswers();
    void givesUpInTime();
    void limitsTheAnswer();
    void saysWhenTheAnswerBreaksOff_data();
    void saysWhenTheAnswerBreaksOff();
    void aborts();
    void endsWhatRunsWhenItGoes();
    void followsAStream();
    void endsASilentStream();
    void leavesNothingInTheKeyStores();
};

namespace
{

const QByteArray kToken = "a-secret-token";

void answerJson(QHttpServerResponder &&responder, const QJsonObject &object,
                QHttpServerResponder::StatusCode status = QHttpServerResponder::StatusCode::Ok)
{
    responder.write(QJsonDocument(object), status);
}

// Answers with what it was sent.
void echo(const QHttpServerRequest &request, QHttpServerResponder &&responder)
{
    answerJson(
        std::move(responder),
        {{QStringLiteral("path"), request.url().path()},
         {QStringLiteral("query"), request.url().query()},
         {QStringLiteral("body"), QString::fromUtf8(request.body())},
         {QStringLiteral("token"), QString::fromUtf8(request.headers().value("Authorization"))},
         {QStringLiteral("version"),
          QString::fromUtf8(request.headers().value("Highraven-Protocol"))}});
}

const Fingerprint &home()
{
    return testIdentity().fingerprint();
}

} // namespace

void PinnedClientTest::asksAndGetsJson()
{
    TlsTestServer server(testIdentity(), echo);
    PinnedClient client(home());
    client.setAddress(QStringLiteral("127.0.0.1"), server.port());
    client.setToken(kToken);
    client.setHeader("Highraven-Protocol", "1");
    QVERIFY(client.server().isNull());

    const PinnedAnswer got = waitFor(client.send("GET", "/sessions/claude%3A1?archived=1"));
    QCOMPARE(got.error, QString());
    QCOMPARE(got.result, Result::Answered);
    QCOMPARE(got.status, 200);
    QVERIFY(got.json());
    QCOMPARE(got.json()->value(QStringLiteral("path")), QStringLiteral("/sessions/claude:1"));
    QCOMPARE(got.json()->value(QStringLiteral("query")), QStringLiteral("archived=1"));
    QCOMPARE(got.json()->value(QStringLiteral("token")), QStringLiteral("Bearer a-secret-token"));
    QCOMPARE(got.json()->value(QStringLiteral("version")), QStringLiteral("1"));
    QCOMPARE(client.server(), home());

    const PinnedAnswer posted =
        waitFor(client.send("POST", "/events", {{QStringLiteral("a"), QStringLiteral("é")}}));
    QCOMPARE(posted.json()->value(QStringLiteral("body")), QStringLiteral(R"({"a":"é"})"));
}

void PinnedClientTest::givesAnHttpErrorAsAnAnswer()
{
    TlsTestServer server(testIdentity(), [](const QHttpServerRequest &request, auto &&responder) {
        const int status = request.url().path().sliced(1).toInt();
        answerJson(std::move(responder), {{QStringLiteral("error"), status}},
                   static_cast<QHttpServerResponder::StatusCode>(status));
    });
    PinnedClient client(home());
    client.setAddress(QStringLiteral("127.0.0.1"), server.port());
    for (const int status : {400, 401, 403, 404, 409, 410, 426, 500, 503}) {
        const PinnedAnswer got = waitFor(client.send("POST", '/' + QByteArray::number(status)));
        QCOMPARE(got.result, Result::Answered);
        QCOMPARE(got.status, status);
        QVERIFY(got.json());
        QCOMPARE(got.json()->value(QStringLiteral("error")), status);
    }
}

void PinnedClientTest::sendsNothingToAnotherKey()
{
    const CollectorIdentity other = testIdentity(QStringLiteral("other"));
    ListeningServer server(serverTls(other));
    PinnedClient client(home());
    client.setAddress(QStringLiteral("127.0.0.1"), server.port());
    client.setToken(kToken);

    for (int i = 0; i < 5; ++i) {
        const PinnedAnswer got = waitFor(client.send("POST", "/events", {{"a", "b"}}));
        QCOMPARE(got.result, Result::WrongServer);
        QCOMPARE(got.status, 0);
        QVERIFY(!got.error.isEmpty());
    }
    const PinnedAnswer stream = waitFor(client.follow("/stream"));
    QCOMPARE(stream.result, Result::WrongServer);
    QCOMPARE(client.refused(), other.fingerprint());
    QVERIFY(client.server().isNull());
    // One that does have the key, so that the events of the others have been handled as well.
    PinnedClient right(other.fingerprint());
    right.setAddress(QStringLiteral("127.0.0.1"), server.port());
    PinnedReply *reply = right.send("GET", "/last");
    QTRY_VERIFY(server.received().contains("GET /last"));
    QVERIFY2(server.received().startsWith("GET /last"), server.received().constData());
    reply->abort();
}

void PinnedClientTest::sendsNothingToAnyKeyWhenItExpectsNone()
{
    TlsTestServer server(testIdentity(), echo);
    PinnedClient client{Fingerprint()};
    client.setAddress(QStringLiteral("127.0.0.1"), server.port());
    QCOMPARE(waitFor(client.send("GET", "/")).result, Result::WrongServer);
    QCOMPARE(server.requests(), 0);
}

void PinnedClientTest::checksEveryNewConnection()
{
    auto server = std::make_unique<TlsTestServer>(testIdentity(), echo);
    const quint16 port = server->port();
    PinnedClient client(home());
    client.setAddress(QStringLiteral("127.0.0.1"), port);
    client.setToken(kToken);
    QCOMPARE(waitFor(client.send("GET", "/")).result, Result::Answered);

    // Another program takes the same port, and the client's connection is gone.
    server.reset();
    QSslServer impostor;
    impostor.setSslConfiguration(serverTls(testIdentity(QStringLiteral("other"))));
    if (!impostor.listen(QHostAddress::LocalHost, port))
        QSKIP("The port was not free again");
    QByteArray received;
    connect(&impostor, &QTcpServer::pendingConnectionAvailable, this, [&] {
        while (QTcpSocket *next = impostor.nextPendingConnection())
            connect(next, &QIODevice::readyRead, this, [&, next] { received += next->readAll(); });
    });
    // Qt may first notice on the old connection that its other end is gone.
    PinnedAnswer got = waitFor(client.send("GET", "/"));
    if (got.result == Result::Unreachable)
        got = waitFor(client.send("GET", "/"));
    QCOMPARE(got.result, Result::WrongServer);
    QCOMPARE(received, QByteArray());
}

void PinnedClientTest::followsACollectorToAnotherAddress()
{
    TlsTestServer first(testIdentity(), echo);
    TlsTestServer second(testIdentity(), echo);
    PinnedClient client(home());
    client.setAddress(QStringLiteral("127.0.0.1"), first.port());
    QCOMPARE(waitFor(client.send("GET", "/")).result, Result::Answered);
    client.setAddress(QStringLiteral("localhost"), second.port());
    QCOMPARE(waitFor(client.send("GET", "/")).result, Result::Answered);
    QCOMPARE(first.requests(), 1);
    QCOMPARE(second.requests(), 1);
}

void PinnedClientTest::trustsTheFirstKeyAndKeepsToIt()
{
    TlsTestServer server(testIdentity(), echo);
    ListeningServer other(serverTls(testIdentity(QStringLiteral("other"))));
    PinnedClient client{PinnedClient::TrustFirst()};
    client.setAddress(QStringLiteral("127.0.0.1"), server.port());
    const PinnedAnswer got = waitFor(client.send("POST", "/pair", {{"step", "start"}}));
    QCOMPARE(got.result, Result::Answered);
    QCOMPARE(got.json()->value(QStringLiteral("token")), QString());
    QCOMPARE(client.server(), home());

    client.setAddress(QStringLiteral("127.0.0.1"), other.port());
    QCOMPARE(waitFor(client.send("POST", "/pair", {{"step", "reveal"}})).result,
             Result::WrongServer);
    QCOMPARE(client.server(), home());
    QCOMPARE(client.refused(), testIdentity(QStringLiteral("other")).fingerprint());
    QCOMPARE(other.received(), QByteArray());
}

void PinnedClientTest::speaksNoOldTls_data()
{
    QTest::addColumn<bool>("newEnough");
    QTest::newRow("a server of TLS 1.2 only") << true;
    QTest::newRow("a server of TLS 1.1 only") << false;
}

void PinnedClientTest::speaksNoOldTls()
{
    QFETCH(bool, newEnough);
    QSslConfiguration tls = serverTls(testIdentity());
    QT_WARNING_PUSH
    QT_WARNING_DISABLE_DEPRECATED
    tls.setProtocol(newEnough ? QSsl::TlsV1_2 : QSsl::TlsV1_1);
    QT_WARNING_POP
    ListeningServer server(tls);
    PinnedClient client(home());
    client.setAddress(QStringLiteral("127.0.0.1"), server.port());
    PinnedReply *reply = client.send("GET", "/");
    if (newEnough) {
        QTRY_VERIFY(server.received().startsWith("GET / "));
        QCOMPARE(server.socket()->sessionProtocol(), QSsl::TlsV1_2);
        reply->abort();
        return;
    }
    const PinnedAnswer got = waitFor(reply);
    QVERIFY(got.result == Result::WrongServer || got.result == Result::Unreachable);
    QCOMPARE(server.received(), QByteArray());
}

void PinnedClientTest::doesNotFollowARedirect()
{
    TlsTestServer elsewhere(testIdentity(), echo);
    TlsTestServer server(testIdentity(), [&](const QHttpServerRequest &, auto &&responder) {
        QHttpHeaders headers;
        headers.append(QHttpHeaders::WellKnownHeader::Location,
                       "https://127.0.0.1:" + QByteArray::number(elsewhere.port()) + "/");
        responder.write(headers, QHttpServerResponder::StatusCode::TemporaryRedirect);
    });
    PinnedClient client(home());
    client.setAddress(QStringLiteral("127.0.0.1"), server.port());
    client.setToken(kToken);
    const PinnedAnswer got = waitFor(client.send("GET", "/"));
    QCOMPARE(got.result, Result::Answered);
    QCOMPARE(got.status, 307);
    QCOMPARE(elsewhere.requests(), 0);
}

void PinnedClientTest::refusesAServerWithoutTls()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    QByteArray received;
    connect(&server, &QTcpServer::newConnection, this, [&] {
        QTcpSocket *socket = server.nextPendingConnection();
        connect(socket, &QIODevice::readyRead, this, [&received, socket] {
            received += socket->readAll();
            socket->write("HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\n{}");
        });
    });
    PinnedClient client(home());
    client.setAddress(QStringLiteral("127.0.0.1"), server.serverPort());
    client.setToken(kToken);
    const PinnedAnswer got = waitFor(client.send("GET", "/secret-path"));
    QVERIFY(got.result == Result::WrongServer || got.result == Result::Unreachable);
    QVERIFY(!received.isEmpty());
    QVERIFY(!received.contains(kToken));
    QVERIFY(!received.contains("secret-path"));
}

void PinnedClientTest::saysWhenNobodyAnswers()
{
    QTcpServer closed;
    QVERIFY(closed.listen(QHostAddress::LocalHost));
    const quint16 port = closed.serverPort();
    closed.close();
    PinnedClient client(home());
    // A name is looked up again for its other addresses, but not where Qt has tried them already:
    // Windows takes about 4 s to refuse each one, so trying them twice would pass the usual limit.
    // Both at once, as that is long enough.
    QList<std::pair<PinnedAnswer, qint64>> answers;
    QElapsedTimer timer;
    timer.start();
    for (const char *host : {"127.0.0.1", "localhost"}) {
        client.setAddress(QString::fromLatin1(host), port);
        connect(client.send("GET", "/", {}, 30s), &PinnedReply::finished, this,
                [&](const PinnedAnswer &got) { answers.append({got, timer.elapsed()}); });
    }
    QTRY_COMPARE_WITH_TIMEOUT(answers.size(), 2, 35000);
    for (const auto &[got, took] : std::as_const(answers)) {
        QCOMPARE(got.result, Result::Unreachable);
        QVERIFY(!got.error.isEmpty());
        QVERIFY2(took < 10000, qPrintable(QString::number(took)));
    }
    // It ends once, whenever the client goes: before the first try fails, or during the rest.
    for (const int wait : {0, 1, 2, 5}) {
        auto leaving = std::make_unique<PinnedClient>(home());
        leaving->setAddress(QStringLiteral("localhost"), port);
        int ended = 0;
        connect(leaving->send("GET", "/"), &PinnedReply::finished, this, [&] { ++ended; });
        QTest::qWait(wait);
        leaving.reset();
        QCOMPARE(ended, 1);
    }
    // Except to one that goes with the client.
    auto leaving = std::make_unique<PinnedClient>(home());
    leaving->setAddress(QStringLiteral("127.0.0.1"), port);
    QObject owner;
    int told = 0;
    int others = 0;
    const PinnedReply *reply = leaving->send("GET", "/");
    connect(reply, &PinnedReply::finished, &owner, [&] { ++told; });
    connect(reply, &PinnedReply::finished, this, [&] { ++others; });
    leaving->stopTelling(&owner);
    leaving.reset();
    QCOMPARE(told, 0);
    QCOMPARE(others, 1);
}

void PinnedClientTest::givesUpInTime()
{
    // One that accepts and then says nothing, before TLS and after it.
    QTcpServer mute;
    QVERIFY(mute.listen(QHostAddress::LocalHost));
    ListeningServer silent(serverTls(testIdentity()));
    PinnedClient client(home());
    for (const quint16 port : {mute.serverPort(), silent.port()}) {
        client.setAddress(QStringLiteral("127.0.0.1"), port);
        QElapsedTimer timer;
        timer.start();
        const PinnedAnswer got = waitFor(client.send("GET", "/", {}, 300ms));
        QCOMPARE(got.result, Result::TimedOut);
        QVERIFY2(timer.elapsed() >= 250, qPrintable(QString::number(timer.elapsed())));
    }
}

void PinnedClientTest::limitsTheAnswer()
{
    TlsTestServer server(testIdentity(), [](const QHttpServerRequest &, auto &&responder) {
        responder.write(QByteArray(200'000, 'x'), "text/plain");
    });
    PinnedClient client(home());
    client.setAddress(QStringLiteral("127.0.0.1"), server.port());
    const PinnedAnswer large = waitFor(client.send("GET", "/", {}, 10s, 100'000));
    QCOMPARE(large.result, Result::TooLarge);
    QVERIFY(large.body.isEmpty());
    const PinnedAnswer fits = waitFor(client.send("GET", "/", {}, 10s, 200'000));
    QCOMPARE(fits.result, Result::Answered);
    QCOMPARE(fits.body.size(), 200'000);
    QVERIFY(!fits.json());
}

void PinnedClientTest::saysWhenTheAnswerBreaksOff_data()
{
    QTest::addColumn<QByteArray>("half");
    QTest::addColumn<bool>("cleanly");
    const QByteArray sized = "HTTP/1.1 200 OK\r\nContent-Length: 100\r\n\r\n{\"half\":";
    const QByteArray chunked =
        "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n8\r\n{\"half\":\r\n";
    QTest::newRow("sized, broken") << sized << false;
    QTest::newRow("chunked, broken") << chunked << false;
    QTest::newRow("sized, closed") << sized << true;
    QTest::newRow("chunked, closed") << chunked << true;
}

void PinnedClientTest::saysWhenTheAnswerBreaksOff()
{
    QFETCH(QByteArray, half);
    QFETCH(bool, cleanly);
    ListeningServer server(serverTls(testIdentity()));
    PinnedClient client(home());
    client.setAddress(QStringLiteral("127.0.0.1"), server.port());
    PinnedReply *reply = client.send("GET", "/", {}, cleanly ? 2s : 30s);
    QTRY_VERIFY_WITH_TIMEOUT(!server.received().isEmpty(), 20000); // a busy machine's handshake
    server.socket()->write(half);
    if (cleanly) {
        server.socket()->disconnectFromHost();
    } else {
        server.socket()->flush();
        server.socket()->abort();
    }
    const PinnedAnswer got = waitFor(reply);
    // With Schannel Qt's client often misses a clean end in the middle of an answer
    // (docs/platforms.md, "TLS"). The limit then ends it.
    QVERIFY(got.result == Result::Unreachable || (cleanly && got.result == Result::TimedOut));
    QVERIFY(!got.json());
}

void PinnedClientTest::aborts()
{
    ListeningServer server(serverTls(testIdentity()));
    PinnedClient client(home());
    client.setAddress(QStringLiteral("127.0.0.1"), server.port());
    PinnedReply *reply = client.send("GET", "/");
    QSignalSpy finished(reply, &PinnedReply::finished);
    QTRY_VERIFY_WITH_TIMEOUT(!server.received().isEmpty(), 20000); // a busy machine's handshake
    reply->abort();
    QCOMPARE(finished.count(), 1);
    QCOMPARE(finished.first().first().value<PinnedAnswer>().result, Result::Aborted);
    reply->abort();
    QCOMPARE(finished.count(), 1);
    QSignalSpy destroyed(reply, &QObject::destroyed);
    QVERIFY(testing::waitForSignal(destroyed));
}

void PinnedClientTest::endsWhatRunsWhenItGoes()
{
    ListeningServer server(serverTls(testIdentity()));
    auto client = std::make_unique<PinnedClient>(home());
    client->setAddress(QStringLiteral("127.0.0.1"), server.port());
    QList<Result> results;
    for (PinnedReply *reply : {client->send("GET", "/"), client->follow("/stream")})
        connect(reply, &PinnedReply::finished, this,
                [&](const PinnedAnswer &answer) { results.append(answer.result); });
    QTRY_COMPARE(server.connections(), 2);
    client.reset();
    QCOMPARE(results, (QList<Result>{Result::Aborted, Result::Aborted}));
}

void PinnedClientTest::followsAStream()
{
    std::vector<QHttpServerResponder> streams;
    QByteArray lastEvent;
    TlsTestServer server(testIdentity(), [&](const QHttpServerRequest &request, auto &&responder) {
        lastEvent = request.headers().value("Last-Event-ID").toByteArray();
        responder.writeBeginChunked("text/event-stream");
        responder.writeChunk("event: reset\n\n");
        streams.push_back(std::move(responder));
    });
    const auto closed = qScopeGuard([&] { streams.clear(); }); // before their server goes
    PinnedClient client(home());
    client.setAddress(QStringLiteral("127.0.0.1"), server.port());
    QHttpHeaders headers;
    headers.append("Last-Event-ID", "41");
    PinnedReply *stream = client.follow("/stream", headers);
    QSignalSpy opened(stream, &PinnedReply::opened);
    QByteArray received;
    connect(stream, &PinnedReply::received, this,
            [&](const QByteArray &data) { received += data; });
    QTRY_COMPARE(received, QByteArray("event: reset\n\n"));
    QCOMPARE(opened.count(), 1);
    QCOMPARE(opened.first().first(), 200);
    QCOMPARE(lastEvent, QByteArray("41"));
    streams.front().writeChunk("event: notice\n\n");
    QTRY_COMPARE(received, QByteArray("event: reset\n\nevent: notice\n\n"));
    QCOMPARE(opened.count(), 1);

    QSignalSpy finished(stream, &PinnedReply::finished);
    streams.front().writeEndChunked("\n");
    QVERIFY(testing::waitForSignal(finished));
    const auto answer = finished.first().first().value<PinnedAnswer>();
    QCOMPARE(answer.result, Result::Answered);
    QCOMPARE(answer.status, 200);
    QVERIFY(answer.body.isEmpty());
}

void PinnedClientTest::endsASilentStream()
{
    std::vector<QHttpServerResponder> streams;
    TlsTestServer server(testIdentity(), [&](const QHttpServerRequest &, auto &&responder) {
        responder.writeBeginChunked("text/event-stream");
        responder.writeChunk(": here\n\n");
        streams.push_back(std::move(responder));
    });
    const auto closed = qScopeGuard([&] { streams.clear(); }); // before their server goes
    PinnedClient client(home());
    client.setAddress(QStringLiteral("127.0.0.1"), server.port());
    PinnedReply *stream = client.follow("/stream", {}, 400ms);
    QTimer beat;
    int beats = 0;
    connect(&beat, &QTimer::timeout, this, [&] {
        if (!streams.empty() && ++beats <= 10)
            streams.front().writeChunk(": beat\n\n");
    });
    beat.start(100);
    QElapsedTimer timer;
    timer.start();
    const PinnedAnswer got = waitFor(stream);
    QCOMPARE(got.result, Result::TimedOut);
    QVERIFY(beats >= 10); // far longer than the limit, as long as something came
    QVERIFY(timer.elapsed() >= 1000);
}

void PinnedClientTest::leavesNothingInTheKeyStores()
{
    const CollectorIdentity identity = testIdentity();
    auto server = std::make_unique<TlsTestServer>(identity, echo);
    const auto ask = [&] {
        PinnedClient client(home());
        client.setAddress(QStringLiteral("127.0.0.1"), server->port());
        return waitFor(client.send("GET", "/")).result;
    };
    QCOMPARE(ask(), Result::Answered);
    // Schannel needs the key there while it serves.
    const bool isSchannel = QSslSocket::activeBackend() == QStringLiteral("schannel");
    QCOMPARE(placesInKeyStores(identity).size(), isSchannel ? 1 : 0);

    // Taking it away in the middle, as a start after a crash does, harms no later connection.
    QString error;
    QVERIFY2(removeStoredKey(identity, &error), qPrintable(error));
    QCOMPARE(placesInKeyStores(identity), QStringList());
    QCOMPARE(ask(), Result::Answered);

    server.reset();
    QVERIFY2(removeStoredKey(identity, &error), qPrintable(error));
    QCOMPARE(placesInKeyStores(identity), QStringList());
    QVERIFY2(removeStoredKey(identity, &error), qPrintable(error)); // none is fine too
}

HIGHRAVEN_TLS_TEST_MAIN(PinnedClientTest)
#include "tst_pinnedclient.moc"
