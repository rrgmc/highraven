// The questions that the UI asks GitHub itself, with the tokens that a real collector gives it.
#include "../forge/FakeGitHub.h"
#include "Fakes.h"
#include "support/Wait.h"
#include "ui/data/ForgeDesk.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>

#include <optional>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;
using Outcome = ForgeAnswer::Outcome;

class ForgeDeskTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        github = std::make_unique<FakeGitHub>();
        github->tokens["SECRET-1"] = {};
        FakeGitHub::Pull pull;
        pull.title = u"Add the cart"_s;
        pull.headBranch = u"cart"_s;
        pull.headSha = QString(40, u'a');
        pull.queue = 3;
        github->repositories[u"example/shop"_s].pulls.insert(7, pull);
        github->repositories[u"example/shop"_s].commits.insert(pull.headSha,
                                                               {FakeGitHub::running(u"build"_s)});
        setUp(TestServer::Config{"{}"});
    }
    void cleanup()
    {
        desk.reset();
        client.reset();
        choice.reset();
        server.reset();
        github.reset();
    }

    void asksWithTheCollectorsToken()
    {
        client->start();
        QTRY_COMPARE(client->state(), CollectorClient::State::Connected);
        QVERIFY(!desk->canAsk(kRepo));
        ask();
        QTRY_VERIFY(answer);
        QCOMPARE(answer->outcome, Outcome::Failed);

        // A token that is added counts at once.
        addToken("SECRET-1");
        QTRY_VERIFY(desk->canAsk(kRepo));
        QVERIFY(!desk->canAsk(u"gitlab.example/team/shop"_s));
        github->takeCalls(); // the collector tries it too
        ask();
        QTRY_VERIFY(answer);
        QCOMPARE(answer->outcome, Outcome::Answered);
        QVERIFY(answer->result.pull);
        QCOMPARE(answer->result.pull->mergeQueue, 3);
        QCOMPARE(answer->result.pull->checks.size(), 1);
        const auto calls = github->takeCalls();
        QVERIFY(!calls.isEmpty());
        QVERIFY(calls.last().token.contains("SECRET-1"));

        // Taken away, it is forgotten.
        const QString id =
            server->get(u"/forges/tokens"_s).json["tokens"_L1][0]["id"_L1].toString();
        QCOMPARE(server->send("DELETE", u"/forges/tokens/"_s + id).status, 200);
        QTRY_VERIFY(!desk->canAsk(kRepo));
    }

    // One that the forge refuses is not tried with every question.
    void leavesARejectedTokenAlone()
    {
        github->tokens["SECRET-1"].isRejected = true;
        addToken("SECRET-1");
        client->start();
        QTRY_VERIFY(desk->canAsk(kRepo));
        ask();
        QTRY_VERIFY(answer);
        QCOMPARE(answer->outcome, Outcome::Rejected);
        github->takeCalls();
        ask();
        QTRY_VERIFY(answer);
        QCOMPARE(answer->outcome, Outcome::Rejected);
        QCOMPARE(github->callCount(), 0);
    }

    // A computer that was removed keeps nothing.
    void forgetsWhenRemoved()
    {
        addToken("SECRET-1");
        client->start();
        QTRY_VERIFY(desk->canAsk(kRepo));
        server->machines.remove(1);
        QTRY_COMPARE(client->state(), CollectorClient::State::Refused);
        QVERIFY(!desk->canAsk(kRepo));
    }

    // A secondary gives its primary's tokens to no other computer.
    void noneFromASecondary()
    {
        setUp(TestServer::secondary(
            R"(, "forges": [{"host": "github.com", "kind": "github", "token": "SECRET-1"}])"));
        client->start();
        QTRY_COMPARE(client->state(), CollectorClient::State::Connected);
        QCOMPARE(server->get(u"/forges/access"_s).status, 403);
        QVERIFY(!desk->canAsk(kRepo));
    }

private:
    void setUp(const TestServer::Config &config)
    {
        desk.reset();
        client.reset();
        choice.reset();
        server = std::make_unique<TestServer>(config);
        choice = std::make_unique<FakeChoice>(server->place(), kToken,
                                              TestServer::identity().fingerprint());
        client = std::make_unique<CollectorClient>(*choice, quickClient());
        desk = std::make_unique<ForgeDesk>(*client);
    }
    void addToken(const QString &token)
    {
        // By the collector's own user: the invented forge is on that one's computer.
        QNetworkRequest request = server->request(u"/forges/tokens"_s);
        request.setRawHeader("Authorization", "Bearer " + kOwnerToken.toUtf8());
        const QJsonObject entry{{"host"_L1, "github.com"_L1},
                                {"kind"_L1, "github"_L1},
                                {"api"_L1, github->address()},
                                {"token"_L1, token}};
        QCOMPARE(server->send("POST", request, QJsonDocument(entry).toJson()).status, 201);
    }
    void ask()
    {
        answer.reset();
        ForgeItem item;
        item.number = 7;
        desk->ask(kRepo, item, this, [this](const ForgeDesk::Answer &given) { answer = given; });
        QVERIFY(!answer); // never at once
    }

    const QString kRepo = u"github.com/example/shop"_s;
    std::unique_ptr<FakeGitHub> github;
    std::unique_ptr<TestServer> server;
    std::unique_ptr<FakeChoice> choice;
    std::unique_ptr<CollectorClient> client;
    std::unique_ptr<ForgeDesk> desk;
    std::optional<ForgeDesk::Answer> answer;
};

QTEST_MAIN(ForgeDeskTest)
#include "tst_forgedesk.moc"
