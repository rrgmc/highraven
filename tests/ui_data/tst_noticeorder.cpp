// The bell of a notice that the UI is told of before it hears of the session: GET /notices can be
// newer than the sessions, which come over the stream or with an answer of their own.
#include "Fakes.h"
#include "protocol/Json.h"

#include <QHash>
#include <QJsonArray>
#include <QTest>

#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

namespace
{

const QString kSession = u"claude:1"_s;

// Answers when the test says so. What the stream says, the test emits.
class HeldClient : public CollectorClient
{
public:
    explicit HeldClient(CollectorChoice &choice) : CollectorClient(CustomTransport{}, choice) {}

    void connectTo(qint64 newestNotice)
    {
        setState(State::Connected);
        emit reset(newestNotice);
    }
    void answer(const QString &path, const QJsonObject &json)
    {
        const Done done = m_asked.take(path);
        QVERIFY2(done, qPrintable(path));
        done({.status = 200, .json = json, .error = {}});
    }

    PinnedReply *get(const QString &path, const QUrlQuery & /*query*/, QObject * /*context*/,
                     const Done &done) override
    {
        m_asked.insert(path, done);
        return nullptr;
    }

private:
    QHash<QString, Done> m_asked;
};

Notice question(qint64 id)
{
    Notice notice;
    notice.id = id;
    notice.kind = u"needs_input"_s;
    notice.time = currentTime();
    notice.sessionId = kSession;
    return notice;
}

} // namespace

class NoticeOrderTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_choice = std::make_unique<FakeChoice>();
        auto client = std::make_unique<HeldClient>(*m_choice);
        m_client = client.get();
        m_data = std::make_unique<CollectorData>(*m_choice, std::move(client));
    }
    void cleanup()
    {
        m_data.reset();
        m_choice.reset();
    }

    void whileTheSessionIsAsBefore()
    {
        m_client->connectTo(4);
        load({madeSession(kSession)});
        listNotices({question(5)});
        QVERIFY(hasBell());
        // Also sent before the question.
        emit m_client->sessionChanged(madeSession(kSession));
        QVERIFY(hasBell());

        emit m_client->sessionChanged(madeSession(kSession, SessionState::NeedsInput));
        emit m_client->noticeSent(question(5));
        QVERIFY(hasBell());
        emit m_client->sessionChanged(madeSession(kSession));
        QVERIFY(!hasBell());
    }

    void whileTheSessionIsMissing()
    {
        m_client->connectTo(4);
        listNotices({question(5)});
        load({});
        QVERIFY(m_data->isLive());
        QVERIFY(hasBell());
        emit m_client->sessionChanged(madeSession(kSession, SessionState::NeedsInput));
        emit m_client->noticeSent(question(5));
        QVERIFY(hasBell());
    }

    // The session is told of once, with the answer in it, and then the notice.
    void anAnswerBeforeTheStreamTellsOfTheNotice()
    {
        m_client->connectTo(4);
        load({madeSession(kSession)});
        listNotices({question(5)});
        emit m_client->sessionChanged(madeSession(kSession));
        emit m_client->noticeSent(question(5));
        QVERIFY(!hasBell());
    }

    // What the stream says meanwhile counts once the sessions are there.
    void aNoticeWhileTheSessionsLoad()
    {
        m_client->connectTo(4);
        emit m_client->noticeSent(question(5));
        QCOMPARE(m_data->upToNotice(), 0);
        QVERIFY(hasBell());
        load({madeSession(kSession)});
        QCOMPARE(m_data->upToNotice(), 5);
        QVERIFY(!hasBell());
    }

    // As after a start of the UI: the sessions are newer than all the notices.
    void oneThatWasAnsweredBefore()
    {
        m_client->connectTo(5);
        load({madeSession(kSession)});
        listNotices({question(5)});
        QVERIFY(!hasBell());
    }

private:
    void load(const QList<Session> &sessions)
    {
        m_client->answer(u"/sessions"_s, {{"sessions"_L1, toJsonArray(sessions)}});
        m_client->answer(u"/categories"_s, Categories().toJson());
    }
    void listNotices(const QList<Notice> &notices)
    {
        m_client->answer(u"/notices"_s, {{"notices"_L1, toJsonArray(notices)}});
    }
    bool hasBell() const { return m_data->noticeOf(kSession) != nullptr; }

    std::unique_ptr<FakeChoice> m_choice;
    std::unique_ptr<CollectorData> m_data;
    HeldClient *m_client = nullptr;
};

QTEST_GUILESS_MAIN(NoticeOrderTest)
#include "tst_noticeorder.moc"
