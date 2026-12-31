#include "FakeForges.h"
#include "TestServer.h"
#include "protocol/Json.h"
#include "support/Wait.h"

#include "collector/SocketOptions.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QMetaMethod>
#include <QSet>
#include <QSignalSpy>
#include <QSslSocket>
#include <QTcpSocket>

#include <memory>
#include <tuple>
#include <utility>
#include <vector>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

// A client that reads, as the UI and Watcher will.
class Reader
{
public:
    struct Message {
        QByteArray event;
        QByteArray id;
        QJsonObject data;
    };

    Reader(const TestServer &server, const QByteArray &lastEventId = {},
           const QString &token = kToken, const QString &query = {})
    {
        m_network.setProxy(QNetworkProxy::NoProxy);
        QNetworkRequest request = server.request(u"/stream"_s + query);
        request.setRawHeader("Authorization", "Bearer " + token.toUtf8());
        if (!lastEventId.isEmpty())
            request.setRawHeader("Last-Event-ID", lastEventId);
        m_reply.reset(m_network.get(request));
        m_reply->ignoreSslErrors();
        QObject::connect(m_reply.get(), &QIODevice::readyRead, m_reply.get(), [this] { read(); });
    }

    QNetworkReply &reply() { return *m_reply; }
    const QList<Message> &messages() const { return m_messages; }
    int comments() const { return m_comments; }
    qsizetype count(const QByteArray &event) const
    {
        return std::count_if(m_messages.begin(), m_messages.end(),
                             [&event](const Message &message) { return message.event == event; });
    }
    // The last thing it heard about a session.
    QString stateOf(const QString &session) const
    {
        for (auto it = m_messages.rbegin(); it != m_messages.rend(); ++it) {
            if (it->event == "session" && it->data.value("id"_L1) == session)
                return it->data.value("state"_L1).toString();
        }
        return {};
    }

private:
    void read()
    {
        m_unread += m_reply->readAll();
        for (qsizetype end; (end = m_unread.indexOf("\n\n")) >= 0;) {
            const QByteArray text = m_unread.first(end);
            m_unread.remove(0, end + 2);
            Message message;
            for (const QByteArray &line : text.split('\n')) {
                if (line.startsWith("event: "))
                    message.event = line.sliced(7);
                else if (line.startsWith("id: "))
                    message.id = line.sliced(4);
                else if (line.startsWith("data: "))
                    message.data = QJsonDocument::fromJson(line.sliced(6)).object();
                else if (line.startsWith(":"))
                    ++m_comments;
            }
            if (!message.event.isEmpty())
                m_messages.append(message);
        }
    }

    // One for each: a manager opens at most six connections to a host.
    QNetworkAccessManager m_network;
    std::unique_ptr<QNetworkReply> m_reply;
    QByteArray m_unread;
    QList<Message> m_messages;
    int m_comments = 0;
};

// One without a client: it takes everything.
class FakeStream : public HttpStream
{
public:
    void write(const QByteArray &data) override { written += data; }
    qint64 unsent() const override { return 0; }
    void end() override {}
    void abort() override {}
    bool isHeard() const
    {
        return isSignalConnected(QMetaMethod::fromSignal(&HttpStream::closed)) ||
               isSignalConnected(QMetaMethod::fromSignal(&HttpStream::progressed));
    }

    QByteArray written;
};

// A client that asks for the stream and then takes nothing from the system's buffers.
std::unique_ptr<QSslSocket> stalled(const TestServer &server)
{
    auto socket = std::make_unique<QSslSocket>();
    socket->setProxy(QNetworkProxy::NoProxy);
    socket->setPeerVerifyMode(QSslSocket::VerifyNone);
    // TLS needs to read before it is there.
    QObject::connect(socket.get(), &QSslSocket::encrypted, socket.get(), [socket = socket.get()] {
        socket->setReadBufferSize(1);
        socket->write("GET /stream HTTP/1.1\r\nHost: 127.0.0.1\r\nHighraven-Protocol: 1\r\n"
                      "Authorization: Bearer " +
                      kToken.toUtf8() + "\r\n\r\n");
    });
    socket->connectToHostEncrypted(u"127.0.0.1"_s, server.server.port());
    return socket;
}

const LiveStream::Timing kQuick{20ms, 25s, 10s};

// Of a phone, which pairs with addViewer().
const QString kViewerToken = u"a-viewer-token-for-tests"_s;

void addViewer(TestServer &server)
{
    PairedMachine phone;
    phone.name = u"phone"_s;
    phone.viewerToken = TokenHash::of(kViewerToken.toUtf8());
    server.machines.add(phone);
}

// PUT /following, with this token.
int follow(TestServer &server, bool following, const QString &token = kToken)
{
    QNetworkRequest request = server.request(u"/following"_s);
    request.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    return server
        .send("PUT", request, QJsonDocument(QJsonObject{{u"following"_s, following}}).toJson())
        .status;
}

Notice aNotice(Time time)
{
    Notice notice;
    notice.kind = u"needs_input"_s;
    notice.time = time;
    notice.sessionId = u"claude:s1"_s;
    return notice;
}

} // namespace

class LiveStreamTest : public QObject
{
    Q_OBJECT

private slots:
    void opensOnlySoManyForOneMachine();
    void forgetsAStreamThatIsClosed();
    void tellsManyClients();
    void foldsABurstIntoOneWrite();
    void resetsInsteadOfTellingTooMuch();
    void resetsWhenSessionsAreDeleted();
    void tellsWhatTheClockChanges();
    void tellsWhatIHaveSeen();
    void dropsAClientThatDoesNotRead();
    void forgetsClientsThatVanish();
    void commentsOnAQuietStream();
    void endsEveryStream();
    void goesOnAfterTheLastNotice();
    void startsAtTheNewestNotice();
    void tellsAWatcherOnlyNotices();
    void tellsAViewerWhatItMayRead();
    void tellsWhichAccountsThereAre();
    void givesTheNoticesAlone();
    void tellsAViewerWhoWaits();
    void tellsWhatWasHandled();
    void holdsBackAViewersNotices();
    void startsAViewerBeforeWhatIsUndecided();
    void goesOnForAViewerWhenItIsTurnedOff();
    void holdsBackOnASecondaryToo();
    void letsAViewerFollow();
    void tellsARemovedMachineAndNoOther();
    void tellsWhatTheForgesSay();
    void tellsThatTheSettingsChanged();
    void tellsASecondaryTheSettingsAlone();
    void endsTheStreamsOfMachinesThatMove();
    void limitsUnacknowledgedData();
    void countsWhoFollows();
    void forgetsAFollowerWithItsStreams();
};

void LiveStreamTest::opensOnlySoManyForOneMachine()
{
    TestServer server;
    std::vector<std::unique_ptr<FakeStream>> streams;
    const auto open = [&](const Access &access) {
        server.stream.add(streams.emplace_back(std::make_unique<FakeStream>()).get(), access, {});
    };
    const Access laptop{.everything = true, .machine = 1};
    for (int i = 0; i < 63; ++i)
        open(laptop);
    for (int i = 0; i < 5; ++i)
        open({.everything = true, .machine = 2});
    QVERIFY(server.stream.hasRoomFor(1));
    open(laptop);
    const auto answer = server.get(u"/stream"_s);
    QCOMPARE(answer.status, 503);
    QCOMPARE(answer.json["error"_L1].toString(), u"too_many_streams"_s);
    QVERIFY(server.stream.hasRoomFor(2));
    emit streams.front()->closed();
    const Reader reader(server);
    QTRY_COMPARE(reader.count("reset"), 1);
}

// It can say something once more before it is gone, and its client is not there any more.
void LiveStreamTest::forgetsAStreamThatIsClosed()
{
    TestServer server;
    FakeStream stream;
    server.stream.add(&stream, {.everything = true, .machine = 1}, {});
    QCOMPARE(server.stream.clientCount(), 1);
    QVERIFY(stream.isHeard());
    emit stream.closed();
    QCOMPARE(server.stream.clientCount(), 0);
    QVERIFY(!stream.isHeard());
    emit stream.progressed();
    emit stream.closed();
}

void LiveStreamTest::tellsManyClients()
{
    Script s(u"s1"_s);
    TestServer server(kQuick);
    std::vector<std::unique_ptr<Reader>> readers;
    for (int i = 0; i < 30; ++i)
        readers.push_back(std::make_unique<Reader>(server));
    QTRY_COMPARE(server.stream.clientCount(), 30);
    server.board->apply({s.turn(kNoon)});
    server.board->addCategory(u"Work"_s, {});
    for (const auto &reader : readers) {
        QTRY_COMPARE(reader->stateOf(s.key()), u"working"_s);
        QTRY_COMPARE(reader->count("activity"), 1);
        QTRY_COMPARE(reader->count("categories"), 1);
        QCOMPARE(reader->count("reset"), 1);
    }
    server.board->apply({s.turnEnd(kNoon + 1s)});
    for (const auto &reader : readers)
        QTRY_COMPARE(reader->stateOf(s.key()), u"finished"_s);
}

void LiveStreamTest::foldsABurstIntoOneWrite()
{
    Script s(u"s1"_s);
    TestServer server(kQuick);
    Reader reader(server);
    QTRY_COMPARE(reader.messages().size(), 1);
    for (int i = 0; i < 100; ++i)
        server.board->apply({s.turn(kNoon + std::chrono::milliseconds(i))});
    server.board->apply({s.turnEnd(kNoon + 1s)});
    QTRY_COMPARE(reader.stateOf(s.key()), u"finished"_s);
    QTRY_COMPARE(reader.count("activity"), 1);
    QCOMPARE(reader.count("session"), 1);
}

void LiveStreamTest::resetsInsteadOfTellingTooMuch()
{
    TestServer server(kQuick);
    Reader reader(server);
    QTRY_COMPARE(reader.messages().size(), 1);
    QList<Event> events;
    for (int i = 0; i < 201; ++i)
        events.append(Script(u"s%1"_s.arg(i)).turn(kNoon));
    server.board->apply(events);
    QTRY_COMPARE(reader.count("reset"), 2);
    QCOMPARE(reader.count("session"), 0);
}

// Also with a change of one of them that was not written yet.
void LiveStreamTest::resetsWhenSessionsAreDeleted()
{
    Script s(u"s1"_s);
    TestServer server(kQuick);
    server.board->apply({s.turn(kNoon)});
    Reader reader(server);
    Reader notices(server, {}, kToken, u"?only=notices"_s);
    QTRY_COMPARE(reader.count("reset"), 1);
    QTRY_COMPARE(notices.count("reset"), 1);
    server.board.setTime(kNoon + std::chrono::days(366));
    server.board->tick(); // archives it
    while (server.board->prune()) {
    }
    QTRY_COMPARE(reader.count("reset"), 2);
    QCOMPARE(reader.count("session"), 0);
    QCOMPARE(server.get(u"/sessions/claude:s1"_s).status, 404);
    QCOMPARE(notices.count("reset"), 1);
    // It goes on.
    server.board->apply({s.turn(kNoon + std::chrono::days(366))});
    QTRY_COMPARE(reader.stateOf(s.key()), u"working"_s);
}

void LiveStreamTest::tellsWhatTheClockChanges()
{
    Script s(u"s1"_s);
    TestServer server(kQuick);
    server.board->apply({s.turn(kNoon)});
    Reader reader(server);
    QTRY_COMPARE(reader.messages().size(), 1);
    server.board.setTime(kNoon + 1h);
    server.board->tick();
    QTRY_COMPARE(reader.count("session"), 1);
    QVERIFY(reader.messages().at(1).data.value("stuck"_L1).toBool());
}

// The mark alone changes, for everybody.
void LiveStreamTest::tellsWhatIHaveSeen()
{
    Script s(u"s1"_s);
    TestServer server(kQuick);
    addViewer(server);
    server.board->apply({s.turn(kNoon), s.turnEnd(kNoon + 1s)});
    Reader ui(server);
    Reader phone(server, {}, kViewerToken);
    QTRY_VERIFY(ui.count("reset") == 1 && phone.count("reset") == 1);
    server.board.setTime(kNoon + 16s);
    server.board->tick();
    QTRY_VERIFY(ui.count("session") == 1 && phone.count("session") == 1);
    const QJsonObject news = ui.messages().last().data;
    QCOMPARE(news["unseen_since"_L1].toString(), timeToText(kNoon + 1s));
    server.board->handleNoticesOf(s.key());
    QTRY_VERIFY(ui.count("session") == 2 && phone.count("session") == 2);
    QJsonObject before = news;
    before.remove("unseen_since"_L1);
    before["seen_until"_L1] = timeToText(kNoon + 1s);
    QCOMPARE(ui.messages().last().data, before);
    QCOMPARE(phone.messages().last().data, before);
}

// It costs the others nothing, and its changes do not pile up.
void LiveStreamTest::dropsAClientThatDoesNotRead()
{
    TestServer server({5ms, 25s, 1s});
    Reader reader(server);
    const auto slow = stalled(server);
    QTRY_COMPARE(server.stream.clientCount(), 2);
    QSignalSpy left(&server.stream, &LiveStream::clientLeft);

    // About 100 KB each time, until the system's buffers are full and it is given up.
    std::vector<Script> scripts;
    for (int i = 0; i < 100; ++i)
        scripts.emplace_back(u"s%1"_s.arg(i));
    Time time = kNoon;
    qint64 slowest = 0;
    for (int round = 1; left.isEmpty(); ++round) {
        QVERIFY2(round < 3000, "the slow client is still there");
        time += 1ms;
        QList<Event> events;
        for (Script &script : scripts) {
            Event event = script.turn(time);
            event.cwd = u"/code/"_s + QString(900, u'x');
            events.append(event);
        }
        server.board->apply(events);
        QElapsedTimer taken;
        taken.start();
        const QString stamp = timeToText(time);
        QTRY_VERIFY(
            !reader.messages().isEmpty() && reader.count("activity") > 0 &&
            std::any_of(reader.messages().rbegin(),
                        reader.messages().rbegin() + qMin<qsizetype>(reader.messages().size(), 102),
                        [&stamp](const Reader::Message &message) {
                            return message.data.value("last_event_at"_L1) == stamp;
                        }));
        slowest = qMax(slowest, taken.elapsed());
    }
    QCOMPARE(server.stream.clientCount(), 1);
    QCOMPARE(reader.reply().error(), QNetworkReply::NoError);
    // Far below the second that the slow one was waited for.
    QVERIFY2(slowest < 900, QByteArray::number(slowest));
    QTRY_COMPARE(server.server.connectionCount(), 1);
}

// Qt keeps the socket of a stream whose client left, unless the server sees to it.
void LiveStreamTest::forgetsClientsThatVanish()
{
    Script s(u"s1"_s);
    TestServer server(kQuick);
    for (int round = 0; round < 4; ++round) {
        std::vector<std::unique_ptr<QSslSocket>> clients;
        for (int i = 0; i < 10; ++i)
            clients.push_back(stalled(server));
        QTRY_COMPARE(server.stream.clientCount(), 10);
        QCOMPARE(server.server.connectionCount(), 10);
        for (const auto &client : clients)
            client->abort();                                                // without a word
        server.board->apply({s.turn(kNoon + std::chrono::seconds(round))}); // written to nobody
        QTRY_COMPARE(server.stream.clientCount(), 0);
        QTRY_COMPARE(server.server.connectionCount(), 0);
    }
    QVERIFY(server.server.findChildren<HttpStream *>().isEmpty());
}

void LiveStreamTest::commentsOnAQuietStream()
{
    TestServer server({20ms, 100ms, 10s});
    Reader reader(server);
    QTRY_VERIFY(reader.comments() >= 3);
    QCOMPARE(reader.messages().size(), 1);
}

void LiveStreamTest::endsEveryStream()
{
    TestServer server(kQuick);
    Reader first(server);
    Reader second(server);
    QTRY_VERIFY(first.messages().size() == 1 && second.messages().size() == 1);
    server.stream.end();
    QTRY_VERIFY(first.reply().isFinished() && second.reply().isFinished());
    QCOMPARE(first.reply().error(), QNetworkReply::NoError);
    QTRY_COMPARE(server.stream.clientCount(), 0);
    QTRY_COMPARE(server.server.connectionCount(), 0);
    QCOMPARE(server.get(u"/stream"_s).status, 503);
}

void LiveStreamTest::goesOnAfterTheLastNotice()
{
    TestServer server(kQuick);
    server.board->addNotice(aNotice(kNoon - 2h)); // too old to be news
    const qint64 seen = server.board->addNotice(aNotice(kNoon)).id;
    QByteArray last;
    {
        Reader reader(server, QByteArray::number(seen - 1));
        QTRY_COMPARE(reader.messages().size(), 2);
        // The cursor comes first: a client that leaves after the reset has missed nothing.
        QCOMPARE(reader.messages().at(0).event, QByteArray("reset"));
        QCOMPARE(reader.messages().at(0).id, QByteArray::number(seen - 1));
        QCOMPARE(reader.messages().at(1).event, QByteArray("notice"));
        last = reader.messages().at(1).id;
        QCOMPARE(last, QByteArray::number(seen));
    }
    QTRY_COMPARE(server.stream.clientCount(), 0);
    const Notice missed = server.board->addNotice(aNotice(kNoon));
    Reader again(server, last);
    QTRY_COMPARE(again.messages().size(), 2);
    QCOMPARE(again.messages().at(1).data, missed.toJson());
    // Everything once: from an ID of the beginning, only the last hour's.
    Reader all(server, "0");
    QTRY_COMPARE(all.count("notice"), 2);
}

void LiveStreamTest::startsAtTheNewestNotice()
{
    TestServer server(kQuick);
    const Notice old = server.board->addNotice(aNotice(kNoon));
    Reader plain(server);
    Reader odd(server, "999"); // from another collector's database
    QTRY_VERIFY(plain.messages().size() == 1 && odd.messages().size() == 1);
    QCOMPARE(plain.reply().attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), 200);
    QCOMPARE(plain.reply().rawHeader("Content-Type"), QByteArray("text/event-stream"));
    QCOMPARE(plain.reply().rawHeader("Cache-Control"), QByteArray("no-cache"));
    QCOMPARE(plain.messages().first().event, QByteArray("reset"));
    QCOMPARE(plain.messages().first().id, QByteArray::number(old.id));
    QCOMPARE(odd.messages().first().id, QByteArray::number(old.id));
    const Notice news = server.board->addNotice(aNotice(kNoon));
    QTRY_COMPARE(plain.count("notice"), 1);
    QTRY_COMPARE(odd.count("notice"), 1);
    QCOMPARE(plain.messages().last().data, news.toJson());
}

void LiveStreamTest::tellsAWatcherOnlyNotices()
{
    Script s(u"s1"_s);
    TestServer server(kQuick);
    Reader reader(server, {}, kWatcherToken);
    QTRY_COMPARE(reader.messages().size(), 1);
    QCOMPARE(reader.messages().first().event, QByteArray("reset"));
    server.board->apply({s.turn(kNoon)});
    server.board->addCategory(u"Work"_s, {});
    server.board->tellForgeTroubles(); // for the UI only
    server.board->addNotice(aNotice(kNoon));
    QTRY_COMPARE(reader.count("notice"), 1);
    QCOMPARE(reader.messages().size(), 2);
}

// Only when one comes or gets another name, not with everything that their sessions do.
void LiveStreamTest::tellsWhichAccountsThereAre()
{
    const auto of = [](Event event, const QString &account) {
        event.accountId = account;
        return event;
    };
    Script one(u"s1"_s);
    Script two(u"s2"_s);
    TestServer server(kQuick);
    addViewer(server);
    server.board->apply({of(one.start(kNoon), u"0a1b"_s)});
    const Reader ui(server);
    const Reader phone(server, {}, kViewerToken);
    QTRY_VERIFY(ui.count("reset") == 1 && phone.count("reset") == 1);
    server.board->apply({of(one.turn(kNoon + 1min), u"0a1b"_s)});
    QTRY_VERIFY(ui.count("session") >= 1 && phone.count("session") >= 1);
    QCOMPARE(ui.count("accounts"), 0);

    const auto last = [](const Reader &reader) {
        QJsonObject data;
        for (const Reader::Message &message : reader.messages()) {
            if (message.event == "accounts")
                data = message.data;
        }
        return data;
    };
    server.board->apply({of(two.start(kNoon + 2min), u"2c3d"_s)});
    QTRY_VERIFY(ui.count("accounts") == 1 && phone.count("accounts") == 1);
    QCOMPARE(last(ui), server.get(u"/accounts"_s).json);
    server.board->setAccountName(u"2c3d"_s, u"home"_s);
    QTRY_VERIFY(ui.count("accounts") == 2 && phone.count("accounts") == 2);
    QCOMPARE(last(phone), server.get(u"/accounts"_s).json);
}

// docs/protocol.md, "A viewer's token": the board and the notices, and nothing of a
// setting or a token for GitHub or GitLab that changed, which it may not read.
void LiveStreamTest::tellsAViewerWhatItMayRead()
{
    Script s(u"s1"_s);
    TestServer server(kQuick);
    addViewer(server);
    const Reader ui(server);
    const Reader phone(server, {}, kViewerToken);
    QTRY_VERIFY(ui.count("reset") == 1 && phone.count("reset") == 1);
    server.board->apply({s.turn(kNoon)});
    server.board->addCategory(u"Work"_s, {}); // which is a change of the settings too
    server.board->setLook({u"machine"_s, u"laptop"_s, {{}, PillLook::Shows::Icon, {}}});
    UsageReading usage;
    usage.agent = u"claude"_s;
    usage.accountId = u"0a1b"_s;
    usage.takenAt = kNoon;
    usage.trouble = UsageReading::Trouble::NoPlan;
    server.board->usage().take({usage}, 1, u"laptop"_s);
    server.board->loads().take({.cpu = 20, .memory = 40}, 1, u"laptop"_s);
    server.board->tellForgeTroubles();
    server.board->addNotice(aNotice(kNoon));
    QCOMPARE(server.send("PUT", u"/settings"_s, {{"rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}}}})
                 .status,
             200);
    server.machines.add({u"desk"_s, TokenHash::of("another"), TokenHash::of("one more"), false});
    QTRY_VERIFY(ui.count("settings") >= 1 && ui.count("notice") == 1);
    QTRY_COMPARE(phone.count("notice"), 1);
    const qsizetype settings = ui.count("settings");
    QCOMPARE(server
                 .send("POST", u"/forges/tokens"_s,
                       {{"host"_L1, "github.com"_L1},
                        {"kind"_L1, "github"_L1},
                        {"token"_L1, "SECRET-1"_L1}})
                 .status,
             201);
    QTRY_VERIFY(ui.count("settings") > settings);
    QSet<QByteArray> events;
    for (const Reader::Message &message : phone.messages()) {
        events.insert(message.event);
        QVERIFY(!QJsonDocument(message.data).toJson().contains("SECRET-1"));
    }
    QCOMPARE(events, (QSet<QByteArray>{"reset", "session", "categories", "looks", "usage",
                                       "activity", "forges", "notice"}));
    // Copies: get() handles events, and a message that comes meanwhile moves the reader's list.
    const QList<Reader::Message> phoneMessages = phone.messages();
    for (const Reader::Message &message : phoneMessages) {
        if (message.event == "usage")
            QCOMPARE(message.data, server.get(u"/usage"_s).json);
    }
    // No app for phones shows how busy a computer is, so no message about it wakes one.
    QCOMPARE(phone.count("load"), 0);
    QCOMPARE(ui.count("load"), 1);
    const QList<Reader::Message> uiMessages = ui.messages();
    for (const Reader::Message &message : uiMessages) {
        if (message.event == "load")
            // The history is only for who asks.
            QCOMPARE(message.data["load"_L1].toArray(),
                     toJsonArray(server.board->loads().current()));
    }
}

// GET /stream?only=notices, as an app in the background keeps it.
void LiveStreamTest::givesTheNoticesAlone()
{
    Script s(u"s1"_s);
    TestServer server(kQuick);
    addViewer(server);
    const QString only = u"?only=notices"_s;
    Reader phone(server, {}, kViewerToken, only);
    const Reader ui(server, {}, kToken, only); // any token that may read them
    QTRY_VERIFY(phone.count("reset") == 1 && ui.count("reset") == 1);
    QTRY_COMPARE(phone.count("waiting"), 1); // tellsAViewerWhoWaits()
    server.board->apply({s.turn(kNoon)});
    server.board->addCategory(u"Work"_s, {});
    server.board->tellForgeTroubles();
    const Notice first = server.board->addNotice(aNotice(kNoon));
    for (const Reader *reader : {&std::as_const(phone), &ui}) {
        QTRY_COMPARE(reader->count("notice"), 1);
        QCOMPARE(reader->messages().size(), reader == &ui ? 2 : 3);
        QCOMPARE(reader->messages().last().data, first.toJson());
        QCOMPARE(reader->messages().last().id, QByteArray::number(first.id));
    }

    // Away for a while, it gets what it missed, each once.
    phone.reply().abort();
    QTRY_COMPARE(server.stream.clientCount(), 1);
    const Notice missed = server.board->addNotice(aNotice(kNoon));
    for (const QString &query : {only, QString()}) {
        const Reader again(server, QByteArray::number(first.id), kViewerToken, query);
        QTRY_COMPARE(again.count("notice"), 1);
        QCOMPARE(again.messages().at(1).data, missed.toJson());
    }

    // Nothing else can be asked for alone, and a secondary's collector gets no notices this way.
    const QByteArray secondary = newToken(TokenKind::Collector);
    server.machines.add({u"desk"_s, TokenHash::of("another"), TokenHash::of("one more"), false,
                         TokenHash::of(secondary)});
    for (const auto &[token, query, status] :
         {std::tuple{kViewerToken, u"?only=sessions"_s, 400},
          std::tuple{QString::fromLatin1(secondary), only, 403}}) {
        Reader refused(server, {}, token, query);
        QTRY_VERIFY(refused.reply().isFinished());
        QCOMPARE(refused.reply().attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(),
                 status);
    }
}

// `waiting`, for the number on the icon of an app in the background.
void LiveStreamTest::tellsAViewerWhoWaits()
{
    TestServer server(kQuick);
    addViewer(server);
    Script asks(u"asks"_s), other(u"other"_s), goesOn(u"goes-on"_s);
    server.board->apply({asks.turn(kNoon), asks.ask(kNoon + 1s, u"Which one?"_s)});
    const Reader phone(server, {}, kViewerToken, u"?only=notices"_s);
    const Reader open(server, {}, kViewerToken); // it sees the sessions themselves
    const Reader watcher(server, {}, kWatcherToken);
    const auto last = [&phone](QLatin1StringView which) {
        QStringList ids;
        const QJsonArray all = phone.messages().last().data[which].toArray();
        for (const QJsonValue &id : all)
            ids.append(id.toString());
        return ids;
    };
    QTRY_COMPARE(phone.count("waiting"), 1);
    QTRY_VERIFY(open.count("reset") == 1 && watcher.count("reset") == 1);
    QCOMPARE(phone.messages().first().event, QByteArray("reset"));
    QCOMPARE(last("sessions"_L1), QStringList{asks.key()});
    QCOMPARE(last("meanwhile"_L1), QStringList());

    // Not for what changes nothing of it.
    server.board->apply({other.turn(kNoon + 2s)});
    QTRY_COMPARE(open.stateOf(other.key()), u"working"_s);
    server.board->apply({other.ask(kNoon + 3s, u"And here?"_s)});
    QTRY_COMPARE(phone.count("waiting"), 2);
    QCOMPARE(last("sessions"_L1), (QStringList{asks.key(), other.key()}));

    // Set aside, and taken back.
    server.board->setAside(asks.key(), server.board->session(asks.key()).wait);
    QTRY_COMPARE(last("sessions"_L1), QStringList{other.key()});
    server.board->setAside(asks.key(), {});
    QTRY_COMPARE(last("sessions"_L1), (QStringList{asks.key(), other.key()}));

    // By its level, which the others hear of with the session.
    server.board->setAttention(asks.key(), u"muted"_s, {});
    QTRY_COMPARE(last("sessions"_L1), QStringList{other.key()});
    const auto said = [&open] { return open.messages().last().data.value("attention"_L1); };
    QTRY_COMPARE(said()["level"_L1].toString(), u"muted"_s);
    server.board->setAttention(asks.key(), u"normal"_s, {});
    QTRY_COMPARE(last("sessions"_L1), (QStringList{asks.key(), other.key()}));
    QTRY_VERIFY(said().isUndefined());

    // Answered, archived, and one that asks while its subagent works.
    server.board->apply({asks.turn(kNoon + 4s)});
    QTRY_COMPARE(last("sessions"_L1), QStringList{other.key()});
    server.board->setArchived(other.key(), true);
    QTRY_COMPARE(last("sessions"_L1), QStringList());
    server.board->apply({goesOn.turn(kNoon + 5s),
                         goesOn.subagent(EventType::SubagentStart, kNoon + 6s, u"a1"_s),
                         goesOn.questionMeanwhile(kNoon + 7s, u"Later?"_s)});
    QTRY_COMPARE(last("meanwhile"_L1), QStringList{goesOn.key()});
    QCOMPARE(last("sessions"_L1), QStringList());
    QCOMPARE(open.count("waiting") + watcher.count("waiting"), 0);

    // Its notice comes first, so that this tells whether it is over.
    const Notice read = server.board->addNotice(aNotice(kNoon));
    server.board->addNotice(aNotice(kNoon));
    const Reader later(server, QByteArray::number(read.id), kViewerToken, u"?only=notices"_s);
    QTRY_COMPARE(later.count("waiting"), 1);
    QCOMPARE(later.count("notice"), 1);
    QCOMPARE(later.messages().last().event, QByteArray("waiting"));
}

// `handled`, to every client that gets notices.
void LiveStreamTest::tellsWhatWasHandled()
{
    TestServer server(kQuick);
    addViewer(server);
    const qint64 early = server.board->addNotice(aNotice(kNoon)).id;
    const QString only = u"?only=notices"_s;
    const Reader ui(server), watcher(server, {}, kWatcherToken);
    const Reader phone(server, {}, kViewerToken), background(server, {}, kViewerToken, only);
    const QList<const Reader *> all{&ui, &watcher, &phone, &background};
    for (const Reader *reader : all)
        QTRY_COMPARE(reader->count("reset"), 1);
    const qint64 shown = server.board->addNotice(aNotice(kNoon)).id;
    for (const Reader *reader : all) {
        QTRY_COMPARE(reader->count("notice"), 1);
        QCOMPARE(reader->count("handled"), 0); // there was none
    }
    const auto last = [](const Reader &reader) {
        for (auto it = reader.messages().rbegin(); it != reader.messages().rend(); ++it) {
            if (it->event == "handled")
                return it->data["notices"_L1].toArray();
        }
        return QJsonArray();
    };
    server.board->handleNotices({shown});
    server.board->handleNotices({early});
    for (const Reader *reader : all) {
        QTRY_VERIFY(last(*reader).contains(early));
        QVERIFY(last(*reader) == QJsonArray({early, shown}) || reader->count("handled") == 2);
    }

    // One that was away hears of all of them, and not of the notices themselves.
    const qint64 open = server.board->addNotice(aNotice(kNoon)).id;
    for (const auto &[token, query] : {std::pair{kToken, QString()}, {kViewerToken, only}}) {
        const Reader back(server, QByteArray::number(early), token, query);
        QTRY_COMPARE(back.count("handled"), 1);
        QCOMPARE(last(back), QJsonArray({early, shown}));
        QCOMPARE(back.count("notice"), 1);
        QCOMPARE(back.messages().at(1).id, QByteArray::number(open));
    }
}

namespace
{

NoticeRules onlyWhenAway()
{
    NoticeRules rules;
    rules.phones = NoticeRules::Phones::Away;
    return rules;
}

// The notices that it got, by their IDs.
QList<qint64> noticesOf(const Reader &reader)
{
    QList<qint64> ids;
    for (const Reader::Message &message : reader.messages()) {
        if (message.event == "notice")
            ids.append(message.id.toLongLong());
    }
    return ids;
}

} // namespace

// docs/collector.md, "Phones only when away". The computers hear of each notice at once.
void LiveStreamTest::holdsBackAViewersNotices()
{
    using Ids = QList<qint64>;
    Script s(u"s1"_s);
    TestServer server(kQuick, QTimeZone::UTC, {}, 0, TestServer::identity(), onlyWhenAway());
    server.claimTime = ClaimDesk::Time(1000h);
    addViewer(server);
    const QString only = u"?only=notices"_s;
    const Reader ui(server);
    const Reader watcher(server, {}, kWatcherToken);
    Reader phone(server, {}, kViewerToken);
    Reader background(server, {}, kViewerToken, only);
    QTRY_VERIFY(ui.count("reset") == 1 && watcher.count("reset") == 1 &&
                phone.count("reset") == 1 && background.count("reset") == 1);
    const auto pass = [&server](std::chrono::milliseconds time) {
        *server.claimTime += time;
        server.phones.look();
    };

    // The first waits for a claim, and the second is decided before it. The board goes on.
    const qint64 first = server.board->addNotice(aNotice(kNoon)).id;
    pass(100ms);
    const qint64 second = server.board->addNotice(aNotice(kNoon)).id;
    server.phones.claimed(second, 10min);
    pass(50ms);
    QTRY_VERIFY(noticesOf(ui) == (Ids{first, second}) &&
                noticesOf(watcher) == (Ids{first, second}));
    server.board->apply({s.turn(kNoon)});
    QTRY_COMPARE(phone.stateOf(s.key()), u"working"_s);
    server.board->apply({s.turnEnd(kNoon + 1s)});
    QTRY_COMPARE(phone.stateOf(s.key()), u"finished"_s);
    QCOMPARE(noticesOf(phone), Ids());
    QCOMPARE(noticesOf(background), Ids());
    pass(50ms);
    QTRY_COMPARE(noticesOf(phone), (Ids{first, second}));
    QTRY_COMPARE(noticesOf(background), (Ids{first, second}));

    // Held back, it is told to no phone, now or later. The next one is.
    const qint64 held = server.board->addNotice(aNotice(kNoon)).id;
    server.phones.claimed(held, 1s);
    pass(50ms);
    const qint64 last = server.board->addNotice(aNotice(kNoon)).id;
    pass(200ms);
    QTRY_COMPARE(noticesOf(phone), (Ids{first, second, last}));
    QTRY_COMPARE(noticesOf(background), (Ids{first, second, last}));
    QTRY_COMPARE(noticesOf(ui), (Ids{first, second, held, last}));
    for (const auto &[since, missed] : {std::pair{first, Ids{second, last}},
                                        std::pair{second, Ids{last}}, std::pair{held, Ids{last}}}) {
        for (const QString &query : {only, QString()}) {
            const Reader again(server, QByteArray::number(since), kViewerToken, query);
            QTRY_COMPARE(noticesOf(again), missed);
        }
    }
    const Reader computer(server, QByteArray::number(second));
    QTRY_COMPARE(noticesOf(computer), (Ids{held, last}));
}

// The cursor of its `reset` is no notice that it could still get.
void LiveStreamTest::startsAViewerBeforeWhatIsUndecided()
{
    using Ids = QList<qint64>;
    TestServer server(kQuick, QTimeZone::UTC, {}, 0, TestServer::identity(), onlyWhenAway());
    server.claimTime = ClaimDesk::Time(1000h);
    addViewer(server);
    const qint64 old = server.board->addNotice(aNotice(kNoon)).id;
    *server.claimTime += 200ms;
    server.phones.look();
    const qint64 undecided = server.board->addNotice(aNotice(kNoon)).id;
    const Reader ui(server);
    const Reader fresh(server, {}, kViewerToken);
    const Reader back(server, QByteArray::number(old), kViewerToken);
    const Reader odd(server, "999", kViewerToken); // from another collector's database
    QTRY_VERIFY(ui.count("reset") == 1 && fresh.count("reset") == 1 && back.count("reset") == 1 &&
                odd.count("reset") == 1);
    QCOMPARE(ui.messages().first().id, QByteArray::number(undecided));
    for (const Reader *reader : {&fresh, &back, &odd})
        QCOMPARE(reader->messages().first().id, QByteArray::number(old));
    *server.claimTime += 200ms;
    server.phones.look();
    for (const Reader *reader : {&fresh, &back, &odd})
        QTRY_COMPARE(noticesOf(*reader), Ids{undecided});
    QCOMPARE(noticesOf(ui), Ids());
}

void LiveStreamTest::goesOnForAViewerWhenItIsTurnedOff()
{
    using Ids = QList<qint64>;
    TestServer server(kQuick);
    server.claimTime = ClaimDesk::Time(1000h);
    addViewer(server);
    const auto set = [&server](const QJsonObject &notify) {
        return server.send("PUT", u"/settings"_s, {{"notify"_L1, notify}}).status;
    };
    const Reader phone(server, {}, kViewerToken);
    QTRY_COMPARE(phone.count("reset"), 1);
    QCOMPARE(set({{"phones"_L1, "away"_L1}}), 200);
    const qint64 first = server.board->addNotice(aNotice(kNoon)).id;
    server.phones.claimed(first, 0ms);
    server.board->tellForgeTroubles();
    QTRY_COMPARE(phone.count("forges"), 1);
    QCOMPARE(noticesOf(phone), Ids());
    QCOMPARE(set({{"phones"_L1, "always"_L1}, {"computers"_L1, "all"_L1}}), 200);
    QTRY_COMPARE(noticesOf(phone), Ids{first});
    const qint64 second = server.board->addNotice(aNotice(kNoon)).id;
    QTRY_COMPARE(noticesOf(phone), (Ids{first, second}));
}

// docs/one-app.md, "What is copied": it takes the setting from its primary, and goes by the claims
// that it gets itself. A computer that follows the primary sends it none.
void LiveStreamTest::holdsBackOnASecondaryToo()
{
    using Ids = QList<qint64>;
    TestServer server(TestServer::secondary());
    server.claimTime = ClaimDesk::Time(1000h);
    addViewer(server);
    CollectorConfig copied = server.settings.running();
    copied.notices = onlyWhenAway();
    server.settings.takeCopy(copied);
    const Reader phone(server, {}, kViewerToken);
    QTRY_COMPARE(phone.count("reset"), 1);
    const qint64 held = server.board->addNotice(aNotice(kNoon)).id;
    QCOMPARE(server.send("POST", u"/notices/%1/claim"_s.arg(held), {{"idle_ms"_L1, 0}}).status,
             200);
    *server.claimTime += 50ms;
    server.phones.look();
    const qint64 unclaimed = server.board->addNotice(aNotice(kNoon)).id;
    *server.claimTime += 200ms;
    server.phones.look();
    QTRY_COMPARE(noticesOf(phone), Ids{unclaimed});
}

// With the stream of what it shows: that of the notices alone, which goes on while nobody looks,
// does not keep it following.
void LiveStreamTest::letsAViewerFollow()
{
    TestServer server(kQuick);
    addViewer(server);
    const Reader notices(server, {}, kViewerToken, u"?only=notices"_s);
    QTRY_COMPARE(notices.count("reset"), 1);
    QCOMPARE(follow(server, true, kViewerToken), 409);
    auto phone = std::make_unique<Reader>(server, QByteArray(), kViewerToken);
    QTRY_COMPARE(phone->count("reset"), 1);
    QCOMPARE(follow(server, true, kViewerToken), 204);
    QCOMPARE(server.stream.followerCount(), 1);
    QCOMPARE(follow(server, false, kViewerToken), 204);
    QCOMPARE(server.stream.followerCount(), 0);
    QCOMPARE(follow(server, true, kViewerToken), 204);
    phone->reply().abort();
    QTRY_COMPARE(server.stream.followerCount(), 0);
    QCOMPARE(server.stream.clientCount(), 1);
}

void LiveStreamTest::tellsARemovedMachineAndNoOther()
{
    TestServer server(kQuick);
    server.machines.add({u"desktop"_s, TokenHash::of("another"), TokenHash::of("one more"), false});
    addViewer(server); // 3
    Reader ui(server);
    Reader watcher(server, {}, kWatcherToken);
    Reader phone(server, {}, kViewerToken);
    Reader background(server, {}, kViewerToken, u"?only=notices"_s);
    Reader other(server, {}, u"one more"_s);
    QTRY_COMPARE(server.stream.clientCount(), 5);
    QTRY_VERIFY(ui.count("reset") == 1 && watcher.count("reset") == 1 &&
                phone.count("reset") == 1 && background.count("reset") == 1);
    QVERIFY(server.machines.remove(1));
    QCOMPARE(server.stream.clientCount(), 3); // at once, whatever the clients do
    QVERIFY(server.machines.remove(3));
    QCOMPARE(server.stream.clientCount(), 1);
    for (Reader *reader : {&ui, &watcher, &phone, &background}) {
        QTRY_VERIFY(reader->reply().isFinished());
        QCOMPARE(reader->messages().last().event, QByteArray("removed"));
        QCOMPARE(reader->reply().error(), QNetworkReply::NoError);
    }
    const auto again = server.get(u"/stream"_s);
    QCOMPARE(again.status, 401);
    QCOMPARE(again.json.value("error"_L1).toString(), u"removed"_s);
    server.board->addCategory(u"Work"_s, {});
    QTRY_COMPARE(other.count("categories"), 1);
    QCOMPARE(other.count("removed"), 0);
}

void LiveStreamTest::tellsWhatTheForgesSay()
{
    FakeForges forges;
    TestServer server(kQuick);
    Script s(u"s1"_s);
    server.board->apply({s.turn(kNoon)});
    server.board->setForges(&forges);
    const Reader reader(server);
    QTRY_COMPARE(reader.count("reset"), 1);
    forges.trouble = {{u"github.com"_s, u"github"_s, {}, u"rate_limited"_s, kNoon}};
    server.board->tellForgeTroubles();
    QTRY_COMPARE(reader.count("forges"), 1);
    QCOMPARE(reader.messages().last().data["troubles"_L1].toArray(),
             QJsonArray{forges.trouble.first().toJson()});

    forges.statuses.insert(s.key(),
                           {RepoStatus{u"."_s, u"github.com/example/shop"_s, {}, {}, {}, {}}});
    server.board->tellForgeNews({s.key()});
    QTRY_COMPARE(reader.count("session"), 1);
    QCOMPARE(reader.messages().last().data["forge"_L1].toArray().size(), 1);
    server.board->setForges(nullptr);
}

void LiveStreamTest::tellsThatTheSettingsChanged()
{
    TestServer server(kQuick);
    const Reader ui(server);
    const Reader watcher(server, {}, kWatcherToken);
    QTRY_VERIFY(ui.count("reset") == 1 && watcher.count("reset") == 1);
    server.board->addCategory(u"Work"_s, {});
    QTRY_COMPARE(ui.count("settings"), 1);
    QCOMPARE(ui.count("categories"), 1);
    QCOMPARE(ui.messages().last().data, QJsonObject());
    const auto changed =
        server.send("PUT", u"/settings"_s, {{"rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}}}});
    QCOMPARE(changed.status, 200);
    QTRY_COMPARE(ui.count("settings"), 2);
    QCOMPARE(ui.count("categories"), 1);
    QCOMPARE(watcher.messages().size(), 1); // the reset alone
}

void LiveStreamTest::tellsASecondaryTheSettingsAlone()
{
    Script s(u"s1"_s);
    TestServer server(kQuick);
    const QByteArray token = newToken(TokenKind::Collector);
    server.machines.add({u"desk"_s, TokenHash::of("another"), TokenHash::of("one more"), false,
                         TokenHash::of(token)});
    Reader secondary(server, {}, QString::fromLatin1(token));
    Reader ui(server, {}, u"one more"_s);
    QTRY_COMPARE(secondary.messages().size(), 1);
    QCOMPARE(secondary.messages().first().event, QByteArray("settings")); // in place of a reset
    QTRY_COMPARE(ui.count("reset"), 1);
    server.board->apply({s.turn(kNoon)});
    server.board->addNotice(aNotice(kNoon));
    server.board->tellForgeTroubles();
    QTRY_VERIFY(ui.count("session") == 1 && ui.count("notice") == 1 && ui.count("forges") == 1);
    server.board->addCategory(u"Work"_s, {});
    QTRY_COMPARE(secondary.count("settings"), 2);
    QTRY_COMPARE(ui.count("categories"), 1);
    QCOMPARE(secondary.messages().size(), 2);
    // A new revision of the successors and the machines, for it alone (docs/protocol.md, "Moving
    // to a new primary").
    QVERIFY(server.machines.nameCollector(2, {u"Desk"_s, Fingerprint::ofPublicKey("desk")}));
    QTRY_COMPARE(secondary.count("successors"), 1);
    QCOMPARE(ui.count("successors"), 0);
    QCOMPARE(secondary.messages().size(), 3);

    // A new token in its place: the old one has no channel left.
    const QByteArray replaced = token;
    const QByteArray newer = server.machines.askSecondary(2)->token;
    QVERIFY(newer != replaced);
    QTRY_VERIFY(secondary.reply().isFinished());
    QCOMPARE(secondary.messages().last().event, QByteArray("revoked"));
    QCOMPARE(server.stream.clientCount(), 1);
    QCOMPARE(server.get(u"/healthz"_s).status, 200);
    Reader again(server, {}, QString::fromLatin1(replaced));
    QTRY_VERIFY(again.reply().isFinished());
    QCOMPARE(again.reply().attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), 401);
    Reader fresh(server, {}, QString::fromLatin1(newer));
    QTRY_COMPARE(fresh.count("settings"), 1);
    QCOMPARE(ui.count("revoked"), 0);

    // Taken back: that stream ends, and the machine's others go on.
    QVERIFY(server.machines.allowSecondary(2, false));
    QTRY_VERIFY(fresh.reply().isFinished());
    QCOMPARE(fresh.messages().last().event, QByteArray("revoked"));
    QCOMPARE(fresh.reply().error(), QNetworkReply::NoError);
    QCOMPARE(server.stream.clientCount(), 1);
    server.board->addCategory(u"Home"_s, {});
    QTRY_COMPARE(ui.count("categories"), 2);
    QCOMPARE(ui.count("revoked"), 0);
}

// docs/protocol.md, "Stepping down": with the yes, every machine's stream ends with `moved`, and
// that of the secondary that took the place of this collector goes on, for the last list.
void LiveStreamTest::endsTheStreamsOfMachinesThatMove()
{
    TestServer server(kQuick);
    const QByteArray token = newToken(TokenKind::Collector);
    server.machines.add({u"desk"_s, TokenHash::of("another"), TokenHash::of("one more"), true,
                         TokenHash::of(token)});
    const Successor desk{u"Desk"_s, Fingerprint::ofPublicKey("desk")};
    QVERIFY(server.machines.nameCollector(2, desk));
    addViewer(server);
    Reader secondary(server, {}, QString::fromLatin1(token));
    Reader ui(server);
    Reader watcher(server, {}, kWatcherToken);
    Reader own(server, {}, u"one more"_s);
    Reader phone(server, {}, kViewerToken);
    Reader background(server, {}, kViewerToken, u"?only=notices"_s);
    QTRY_COMPARE(secondary.count("settings"), 1);
    QTRY_VERIFY(ui.count("reset") == 1 && watcher.count("reset") == 1 && own.count("reset") == 1 &&
                phone.count("reset") == 1 && background.count("reset") == 1);
    QCOMPARE(server.stepDown.ask(2, std::nullopt).kind, StepDown::State::Kind::Asked);
    server.stepDown.answer(2, true, StepDown::Then::Secondary);

    for (Reader *reader : {&ui, &watcher, &own, &phone, &background}) {
        QTRY_VERIFY(reader->reply().isFinished());
        QCOMPARE(reader->messages().last().event, QByteArray("moved"));
        QCOMPARE(Successor::fromJson(reader->messages().last().data["primary"_L1]), desk);
    }
    QTRY_COMPARE(secondary.count("successors"), 1); // the last revision
    QVERIFY(!secondary.reply().isFinished());
    QCOMPARE(server.stream.clientCount(), 1);
    QCOMPARE(secondary.count("moved"), 0);
    // A new one is told at once.
    Reader late(server);
    QTRY_VERIFY(late.reply().isFinished());
    QCOMPARE(late.reply().attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), 401);
}

// That the system then ends such a connection was seen by hand (docs/platforms.md): it takes a
// network that can be pulled out.
void LiveStreamTest::limitsUnacknowledgedData()
{
    QTcpSocket socket;
    socket.setProxy(QNetworkProxy::NoProxy);
    TestServer server(kQuick);
    socket.connectToHost(QHostAddress::LocalHost, server.server.port());
    QVERIFY(socket.waitForConnected());
    QVERIFY(setUnacknowledgedLimit(socket.socketDescriptor(), 30s));
    QVERIFY(!setUnacknowledgedLimit(-1, 30s));
}

void LiveStreamTest::countsWhoFollows()
{
    TestServer server(kQuick);
    const QSignalSpy changed(&server.stream, &LiveStream::followersChanged);
    // Without a stream there is nothing to follow with.
    QCOMPARE(follow(server, true), 409);
    QCOMPARE(server.stream.followerCount(), 0);

    Reader ui(server);
    Reader owner(server, {}, kOwnerToken);
    QTRY_COMPARE(server.stream.clientCount(), 2);
    for (const QJsonObject &wrong :
         {QJsonObject{{u"following"_s, 1}}, QJsonObject{{u"other"_s, true}}})
        QCOMPARE(server.send("PUT", u"/following"_s, wrong).status, 400);
    QCOMPARE(server.stream.followerCount(), 0);
    QCOMPARE(follow(server, true), 204);
    QCOMPARE(follow(server, true), 204); // the same one
    QCOMPARE(server.stream.followerCount(), 1);
    QCOMPARE(follow(server, true, kOwnerToken), 204);
    QCOMPARE(server.stream.followerCount(), 2);
    QCOMPARE(changed.size(), 2);

    QCOMPARE(follow(server, false), 204);
    QCOMPARE(server.stream.followerCount(), 1);
    QCOMPARE(follow(server, false), 204); // also when it did not follow
    QCOMPARE(changed.size(), 3);
    owner.reply().abort();
    QTRY_COMPARE(server.stream.followerCount(), 0);
    QCOMPARE(changed.size(), 4);
}

void LiveStreamTest::forgetsAFollowerWithItsStreams()
{
    TestServer server(kQuick);
    auto first = std::make_unique<Reader>(server);
    auto second = std::make_unique<Reader>(server);
    QTRY_COMPARE(server.stream.clientCount(), 2);
    QCOMPARE(follow(server, true), 204);
    // It counts while any stream of its token is open.
    first->reply().abort();
    QTRY_COMPARE(server.stream.clientCount(), 1);
    QCOMPARE(server.stream.followerCount(), 1);
    second->reply().abort();
    QTRY_COMPARE(server.stream.followerCount(), 0);
    // A new stream does not follow until it says so.
    Reader third(server);
    QTRY_COMPARE(server.stream.clientCount(), 1);
    QCOMPARE(server.stream.followerCount(), 0);
    QCOMPARE(follow(server, true), 204);
    QCOMPARE(server.stream.followerCount(), 1);
    // A machine that is removed follows no more.
    QVERIFY(server.machines.remove(1));
    QCOMPARE(server.stream.followerCount(), 0);
}

QTEST_GUILESS_MAIN(LiveStreamTest)
#include "tst_livestream.moc"
