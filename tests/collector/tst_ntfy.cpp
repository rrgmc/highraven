#include "collector/Ntfy.h"
#include "protocol/Event.h"
#include "support/Wait.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>

using namespace highraven;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

using Tap = Ntfy::Tap;

// Takes what is posted, and answers with `status`, or with nothing when that is 0.
class FakeNtfy : public QTcpServer
{
public:
    FakeNtfy()
    {
        if (!listen(QHostAddress::LocalHost))
            qFatal("cannot listen");
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] { read(socket); });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }

    NtfyAddress address(const QString &token = {}) const
    {
        QString error;
        const auto address = NtfyAddress::fromJson(
            QJsonObject{{"address"_L1, u"http://127.0.0.1:%1/my-topic"_s.arg(serverPort())},
                        {"token"_L1, token}},
            error);
        if (!address)
            qFatal("%s", qPrintable(error));
        return *address;
    }

    int status = 200;
    bool isEndless = false; // its answer
    qint64 sent = 0;        // of an endless one
    QList<QByteArray> heads;
    QList<QJsonObject> bodies;

private:
    void read(QTcpSocket *socket)
    {
        QByteArray &data = m_data[socket];
        data += socket->readAll();
        const qsizetype end = data.indexOf("\r\n\r\n");
        if (end < 0)
            return;
        const QByteArray head = data.first(end);
        const qsizetype at = head.toLower().indexOf("content-length:");
        const qsizetype size = head.sliced(at + 15).split('\r').first().trimmed().toLongLong();
        if (data.size() < end + 4 + size)
            return;
        heads.append(head);
        bodies.append(QJsonDocument::fromJson(data.sliced(end + 4, size)).object());
        data.clear();
        if (isEndless) {
            socket->write("HTTP/1.1 " + QByteArray::number(status) + " x\r\n\r\n");
            connect(socket, &QTcpSocket::bytesWritten, this, [this, socket] {
                sent += 4096;
                socket->write(QByteArray(4096, 'x'));
            });
            return;
        }
        if (status != 0)
            socket->write("HTTP/1.1 " + QByteArray::number(status) +
                          " x\r\nContent-Length: 2\r\n\r\n{}");
    }

    QHash<QTcpSocket *, QByteArray> m_data;
};

Notice aNotice(qint64 id)
{
    Notice notice;
    notice.id = id;
    notice.kind = u"needs_input"_s;
    notice.title = u"Fix the tray icon \u2713"_s;
    notice.project = u"example/shop"_s;
    notice.machine = u"laptop"_s;
    notice.question = u"What is the password?"_s;
    return notice;
}

} // namespace

class NtfyTest : public QObject
{
    Q_OBJECT

private slots:
    void publishes();
    void neverSendsTheQuestion();
    void linksToTheSession();
    void goesOnAfterAFailure();
    void givesUpOnOneThatDoesNotAnswer();
    void endsAnAnswerWithoutAnEnd();
    void leavesOutAWrongToken_data();
    void leavesOutAWrongToken();
    void sendsOneAtATime();
    void readsAnAddress_data();
    void readsAnAddress();
    void refusesAWrongAddress_data();
    void refusesAWrongAddress();
};

void NtfyTest::publishes()
{
    FakeNtfy server;
    Ntfy ntfy(server.address(u"tk_example"_s), 5s);
    QSignalSpy done(&ntfy, &Ntfy::done);
    ntfy.send(aNotice(1), Tap::OpensNtfy);
    QVERIFY(testing::waitForSignal(done));
    QCOMPARE(done.first(), QVariantList({1, true}));
    QVERIFY(server.heads.first().startsWith("POST / HTTP/1.1"));
    QVERIFY(server.heads.first().toLower().contains("authorization: bearer tk_example"));
    const QJsonObject &body = server.bodies.first();
    QCOMPARE(body["topic"_L1].toString(), u"my-topic"_s);
    QCOMPARE(body["title"_L1].toString(), u"shop"_s);
    QCOMPARE(body["message"_L1].toString(), u"Fix the tray icon \u2713\nNeeds input"_s);
    QCOMPARE(body["priority"_L1].toInt(), 4);

    Notice merged = aNotice(2);
    merged.kind = u"pr_merged"_s;
    ntfy.send(merged, Tap::OpensNtfy);
    QVERIFY(testing::waitForSignal(done));
    QCOMPARE(server.bodies.last()["priority"_L1].toInt(), 3);
}

void NtfyTest::neverSendsTheQuestion()
{
    const QByteArray sent =
        QJsonDocument(Ntfy::message(aNotice(1), u"t"_s, Tap::OpensTheSession)).toJson();
    QVERIFY2(!sent.contains("password"), sent);
}

// The one thing that it adds to what is sent without the app.
void NtfyTest::linksToTheSession()
{
    Notice notice = aNotice(1);
    notice.sessionId = u"claude:0a1b-2c3d"_s;
    const QJsonObject without = Ntfy::message(notice, u"t"_s, Tap::OpensNtfy);
    QCOMPARE(QStringList(without.keys()),
             (QStringList{u"message"_s, u"priority"_s, u"tags"_s, u"title"_s, u"topic"_s}));
    Notice approval = aNotice(1);
    approval.reason = QString::fromLatin1(kReasonApproval);
    QCOMPARE(Ntfy::message(approval, u"t"_s, Tap::OpensNtfy)["message"_L1].toString(),
             u"Fix the tray icon \u2713\nNeeds approval"_s);
    QJsonObject message = Ntfy::message(notice, u"t"_s, Tap::OpensTheSession);
    QCOMPARE(message.take("click"_L1).toString(), u"highraven:session/claude:0a1b-2c3d"_s);
    QCOMPARE(message, without);
    notice.sessionId = u"claude:a b?c"_s; // and is a link whatever the agent calls it
    QCOMPARE(Ntfy::message(notice, u"t"_s, Tap::OpensTheSession)["click"_L1].toString(),
             u"highraven:session/claude:a%20b%3Fc"_s);
    notice.sessionId.clear(); // not about one session
    QCOMPARE(Ntfy::message(notice, u"t"_s, Tap::OpensTheSession), without);
}

void NtfyTest::goesOnAfterAFailure()
{
    FakeNtfy server;
    server.status = 500;
    Ntfy ntfy(server.address(), 5s);
    QSignalSpy done(&ntfy, &Ntfy::done);
    QTest::ignoreMessage(QtWarningMsg, "ntfy: notice 1 did not arrive: status 500");
    ntfy.send(aNotice(1), Tap::OpensNtfy);
    QVERIFY(testing::waitForSignal(done));
    QCOMPARE(done.last(), QVariantList({1, false}));
    server.status = 200;
    ntfy.send(aNotice(2), Tap::OpensNtfy);
    QVERIFY(testing::waitForSignal(done));
    QCOMPARE(done.last(), QVariantList({2, true}));
    QCOMPARE(server.bodies.size(), 2); // the first was not tried again
}

void NtfyTest::givesUpOnOneThatDoesNotAnswer()
{
    FakeNtfy server;
    server.status = 0;
    Ntfy ntfy(server.address(), 100ms);
    QSignalSpy done(&ntfy, &Ntfy::done);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"ntfy: notice 1 did not arrive: .+"_s));
    ntfy.send(aNotice(1), Tap::OpensNtfy);
    QVERIFY(testing::waitForSignal(done));
    QCOMPARE(done.last(), QVariantList({1, false}));
}

void NtfyTest::endsAnAnswerWithoutAnEnd()
{
    FakeNtfy server;
    server.isEndless = true;
    Ntfy ntfy(server.address(), 60s);
    QSignalSpy done(&ntfy, &Ntfy::done);
    ntfy.send(aNotice(1), Tap::OpensNtfy);
    QTRY_COMPARE(done.size(), 1);
    QCOMPARE(done.first().at(1).toBool(), true); // it said that it took it
}

void NtfyTest::leavesOutAWrongToken_data()
{
    QTest::addColumn<QString>("token");
    QTest::newRow("a second header") << u"tk_a\r\nX-Other: 1"_s;
    QTest::newRow("a space") << u"tk a"_s;
    QTest::newRow("a letter that a header has not") << u"tk_\u00e9"_s;
}

void NtfyTest::leavesOutAWrongToken()
{
    QFETCH(const QString, token);
    FakeNtfy server;
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"^ntfy: the token has"_s));
    Ntfy ntfy(server.address(token), 5s);
    QSignalSpy done(&ntfy, &Ntfy::done);
    ntfy.send(aNotice(1), Tap::OpensNtfy);
    QTRY_COMPARE(done.size(), 1);
    QVERIFY(!server.heads.first().toLower().contains("authorization"));
}

void NtfyTest::sendsOneAtATime()
{
    FakeNtfy server;
    server.status = 0; // the first stays under way
    Ntfy ntfy(server.address(), 30s);
    QSignalSpy done(&ntfy, &Ntfy::done);
    ntfy.send(aNotice(1), Tap::OpensNtfy);
    QTRY_COMPARE(server.bodies.size(), 1);
    for (int id = 2; id <= 65; ++id)
        ntfy.send(aNotice(id), Tap::OpensNtfy);
    QCOMPARE(done.count(), 0);
    QTest::ignoreMessage(QtWarningMsg, "ntfy: too many notices wait, so the oldest is dropped");
    ntfy.send(aNotice(66), Tap::OpensNtfy);
    QCOMPARE(done.last(), QVariantList({2, false}));
    QCOMPARE(server.bodies.size(), 1);
}

void NtfyTest::readsAnAddress_data()
{
    QTest::addColumn<QString>("address");
    QTest::addColumn<QString>("server");
    QTest::addColumn<QString>("topic");
    QTest::newRow("none") << u""_s << u""_s << u""_s;
    QTest::newRow("plain") << u"http://ntfy.example/mine"_s << u"http://ntfy.example/"_s
                           << u"mine"_s;
    QTest::newRow("port and slash")
        << u"https://ntfy.example:8443/mine/"_s << u"https://ntfy.example:8443/"_s << u"mine"_s;
    QTest::newRow("below a path") << u"http://nas.example/ntfy/mine"_s
                                  << u"http://nas.example/ntfy/"_s << u"mine"_s;
}

void NtfyTest::readsAnAddress()
{
    QFETCH(QString, address);
    QFETCH(QString, server);
    QFETCH(QString, topic);
    QString error;
    const auto read = NtfyAddress::fromJson(QJsonObject{{"address"_L1, address}}, error);
    QVERIFY2(read, qPrintable(error));
    QCOMPARE(read->server.toString(), server);
    QCOMPARE(read->topic, topic);
    QCOMPARE(read->isSet(), !topic.isEmpty());
}

void NtfyTest::refusesAWrongAddress_data()
{
    QTest::addColumn<QJsonValue>("json");
    const auto address = [](const QString &text) {
        return QJsonValue(QJsonObject{{"address"_L1, text}, {"token"_L1, u"secret"_s}});
    };
    QTest::newRow("no object") << QJsonValue(u"http://ntfy.example/mine"_s);
    QTest::newRow("unknown name") << QJsonValue(QJsonObject{{"topic"_L1, u"mine"_s}});
    QTest::newRow("no topic") << address(u"http://ntfy.example/"_s);
    QTest::newRow("odd topic") << address(u"http://ntfy.example/my topic"_s);
    QTest::newRow("no web address") << address(u"file:///mine"_s);
    QTest::newRow("query") << address(u"http://ntfy.example/mine?a=b"_s);
    QTest::newRow("user") << address(u"http://me:pass@ntfy.example/mine"_s);
}

void NtfyTest::refusesAWrongAddress()
{
    QFETCH(QJsonValue, json);
    QString error;
    QVERIFY(!NtfyAddress::fromJson(json, error));
    QVERIFY(error.startsWith("\"ntfy\" "_L1));
    QVERIFY(!error.contains("secret"_L1));
}

QTEST_GUILESS_MAIN(NtfyTest)
#include "tst_ntfy.moc"
