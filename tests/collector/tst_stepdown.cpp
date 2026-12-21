// A primary that steps down for one of its secondaries (docs/protocol.md, "Stepping down"), over
// the API as the secondary and the owner speak to it.
#include "TestServer.h"
#include "protocol/Json.h"

#include <QFile>
#include <QJsonArray>
#include <QSignalSpy>
#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

const Fingerprint kLaptopKey = Fingerprint::ofPublicKey("laptop's collector");
const Fingerprint kDeskKey = Fingerprint::ofPublicKey("desk's collector");

TestServer::Answer withToken(TestServer &server, const QByteArray &token, const QByteArray &method,
                             const QString &path, const QJsonObject &body = {})
{
    QNetworkRequest request = server.request(path);
    request.setRawHeader("Authorization", token.isEmpty() ? QByteArray() : "Bearer " + token);
    return server.send(method, request,
                       body.isEmpty() ? QByteArray() : QJsonDocument(body).toJson());
}

// Makes the machine a secondary whose collector has named itself, and gives its token.
QByteArray secondary(TestServer &server, qint64 machine, const QString &name,
                     const Fingerprint &key)
{
    if (!server.machines.allowSecondary(machine, true))
        return {};
    const QByteArray token = server.machines.askSecondary(machine)->token;
    const auto named = withToken(server, token, "PUT", u"/machines/this/collector"_s,
                                 {{"name"_L1, name}, {"fingerprint"_L1, key.toString()}});
    return named.status == 204 ? token : QByteArray();
}

// The collector's own computer, with Reporter beside it: it can be a secondary after stepping
// down. ID 2.
void addItsOwnComputer(TestServer &server)
{
    server.machines.add({u"home"_s, TokenHash::of("hrr_home"), TokenHash::of("hru_home"), true});
}

QJsonObject asked(const QJsonValue &since = QJsonValue::Null)
{
    return {{"since"_L1, since}};
}

QJsonObject owner(TestServer &server, const QByteArray &method, const QString &path,
                  const QJsonObject &body = {}, int *status = nullptr)
{
    const auto answer = withToken(server, kOwnerToken.toUtf8(), method, path, body);
    if (status)
        *status = answer.status;
    return answer.json;
}

QString stepDownOf(TestServer &server, qint64 machine)
{
    const QJsonArray machines = owner(server, "GET", u"/machines"_s)["machines"_L1].toArray();
    for (const QJsonValue &one : machines) {
        if (one["id"_L1].toInteger() == machine)
            return one["step_down"_L1].toString();
    }
    return u"no such machine"_s;
}

QJsonObject configOf(const TestServer &server)
{
    QFile file(server.paths.configFile(App::Collector));
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()
                                          : QJsonObject();
}

int answer(TestServer &server, qint64 machine, const QJsonObject &body)
{
    int status = 0;
    owner(server, "PUT", u"/machines/%1/primary"_s.arg(machine), body, &status);
    return status;
}

const QJsonObject kSecondaryThen{{"allow"_L1, true}, {"then"_L1, "secondary"_L1}};
const QJsonObject kOffThen{{"allow"_L1, true}, {"then"_L1, "off"_L1}};

} // namespace

class StepDownTest : public QObject
{
    Q_OBJECT

private slots:
    void asksItsOwnerAndStepsDown();
    void tellsItsMachinesThatItMoved();
    void countsTheFirstYes();
    void staysWhenItsOwnerSaysNo();
    void forgetsAQuestionThatIsNotAskedAgain();
    void isOnlyTurnedOffWithoutItsOwnComputer();
    void isToldThatAnotherTookItsPlace();
    void namesTheFirstOfTwoThatTookItsPlace();
    void remembersThatItSteppedDown();
    void refusesOddQuestionsAndAnswers();
};

void StepDownTest::asksItsOwnerAndStepsDown()
{
    TestServer server;
    addItsOwnComputer(server);
    const QByteArray laptop = secondary(server, 1, u"Laptop"_s, kLaptopKey);
    QVERIFY(!laptop.isEmpty());
    QSignalSpy questions(&server.stepDown, &StepDown::questionsChanged);

    // It asks, and asking again changes nothing.
    auto heard = withToken(server, laptop, "POST", u"/machines/this/primary"_s, asked());
    QCOMPARE(heard.status, 200);
    QCOMPARE(heard.json, (QJsonObject{{"state"_L1, "asked"_L1}}));
    QCOMPARE(questions.count(), 1);
    heard = withToken(server, laptop, "POST", u"/machines/this/primary"_s, asked());
    QCOMPARE(heard.json["state"_L1].toString(), u"asked"_s);
    QCOMPARE(questions.count(), 1);
    QCOMPARE(stepDownOf(server, 1), u"asked"_s);
    QCOMPARE(stepDownOf(server, 2), QString());
    const QJsonObject status = server.stepDown.status();
    QCOMPARE(status["questions"_L1][0]["name"_L1].toString(), u"Laptop"_s);
    QVERIFY(status["questions"_L1][0].toObject().value("since"_L1).isUndefined());
    QVERIFY(status["may_be_secondary"_L1].toBool());
    // While it is only asked, the settings are still its own.
    int changed = 0;
    owner(server, "PUT", u"/settings"_s, {{"rules"_L1, QJsonObject{{"stuck"_L1, "2h"_L1}}}},
          &changed);
    QCOMPARE(changed, 200);

    // The owner's yes: the revision grows one last time, and the answer says so.
    const qint64 before = server.machines.successorsRevision();
    QSignalSpy steppedDown(&server.stepDown, &StepDown::steppedDown);
    QCOMPARE(answer(server, 1, kSecondaryThen), 200);
    QCOMPARE(steppedDown.count(), 1);
    const qint64 last = server.machines.successorsRevision();
    QVERIFY(last > before);
    heard = withToken(server, laptop, "POST", u"/machines/this/primary"_s, asked());
    QCOMPARE(heard.status, 200);
    QCOMPARE(heard.json["state"_L1].toString(), u"stepped_down"_s);
    QCOMPARE(Successor::fromJson(heard.json["primary"_L1]), (Successor{u"Laptop"_s, kLaptopKey}));
    QCOMPARE(heard.json["revision"_L1].toInteger(), last);
    QVERIFY(server.stepDown.status().value("questions"_L1).isUndefined());
    QCOMPARE(server.stepDown.status()["then"_L1].toString(), u"secondary"_s);

    // In its config.json: who took its place, and that it is that one's secondary.
    const QJsonObject file = configOf(server);
    QCOMPARE(file["replaced_by"_L1]["name"_L1].toString(), u"Laptop"_s);
    QCOMPARE(file["replaced_by"_L1]["fingerprint"_L1].toString(), kLaptopKey.toString());
    QCOMPARE(timeFromText(file["replaced_by"_L1]["since"_L1].toString()), server.board.time());
    QCOMPARE(file["role"_L1].toString(), u"secondary"_s);
    QCOMPARE(file["primary"_L1]["fingerprint"_L1].toString(), kLaptopKey.toString());
    QString error;
    QVERIFY2(CollectorConfig::load(server.paths, error), qPrintable(error));

    // Its successor fetches the last list, and nothing else of it.
    heard = withToken(server, laptop, "GET", u"/successors/machines"_s);
    QCOMPARE(heard.status, 200);
    QCOMPARE(heard.json["revision"_L1].toInteger(), last);
    QCOMPARE(heard.json["machines"_L1].toArray().size(), 2);
    heard = withToken(server, laptop, "PUT", u"/machines/this/collector"_s,
                      {{"name"_L1, "Laptop 2"_L1}, {"fingerprint"_L1, kLaptopKey.toString()}});
    QCOMPARE(heard.status, 204);
    QCOMPARE(server.machines.successorsRevision(), last); // the last one
    for (const auto &[method, path] :
         {std::pair{"GET", u"/settings"_s}, std::pair{"GET", u"/marks"_s}}) {
        heard = withToken(server, laptop, method, path);
        QCOMPARE(heard.status, 409);
        QCOMPARE(heard.json["error"_L1].toString(), u"read_only"_s);
        QCOMPARE(heard.json["primary"_L1]["name"_L1].toString(), u"Laptop"_s);
    }

    // No setting changes any more, whoever asks.
    for (const auto &[method, path, body] :
         {std::tuple{"PUT", u"/settings"_s,
                     QJsonObject{{"rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}}}}},
          std::tuple{"PUT", u"/settings"_s,
                     QJsonObject{{"ntfy"_L1, QJsonObject{{"address"_L1, ""_L1}}}}},
          std::tuple{"POST", u"/categories"_s, QJsonObject{{"name"_L1, "Garden"_L1}}}}) {
        const QJsonObject refused = owner(server, method, path, body, &changed);
        QCOMPARE(changed, 409);
        QCOMPARE(refused["error"_L1].toString(), u"read_only"_s);
        QCOMPARE(refused["primary"_L1]["fingerprint"_L1].toString(), kLaptopKey.toString());
    }
    owner(server, "GET", u"/sessions"_s, {}, &changed);
    QCOMPARE(changed, 200);
    // And its owner answers no more.
    QCOMPARE(answer(server, 1, kOffThen), 409);
}

// docs/protocol.md, "Stepping down": 401 `moved` with the new primary, on every request and on
// /healthz, to every token of a machine but a secondary's, and the end of their streams.
void StepDownTest::tellsItsMachinesThatItMoved()
{
    TestServer server;
    addItsOwnComputer(server);
    const QByteArray laptop = secondary(server, 1, u"Laptop"_s, kLaptopKey);
    QCOMPARE(withToken(server, laptop, "POST", u"/machines/this/primary"_s, asked()).status, 200);
    QCOMPARE(answer(server, 1, kOffThen), 200);
    QCOMPARE(configOf(server)["role"_L1].toString(), u"off"_s);
    QVERIFY(!configOf(server).contains("primary"_L1));

    for (const QByteArray &token : {kToken.toUtf8(), kReporterToken.toUtf8(),
                                    QByteArray("hrr_home"), QByteArray("hru_home")}) {
        for (const auto &[method, path] :
             {std::pair{"GET", u"/sessions"_s}, std::pair{"GET", u"/healthz"_s},
              std::pair{"POST", u"/events"_s}, std::pair{"GET", u"/notices"_s},
              std::pair{"GET", u"/stream"_s}, std::pair{"GET", u"/successors"_s}}) {
            const auto heard = withToken(
                server, token, method, path,
                method == "POST"_L1 ? QJsonObject{{"events"_L1, QJsonArray()}} : QJsonObject());
            const QString what = QString::fromLatin1(token) + u' ' + path;
            QVERIFY2(heard.status == 401, qPrintable(what));
            QCOMPARE(heard.json["error"_L1].toString(), u"moved"_s);
            QCOMPARE(Successor::fromJson(heard.json["primary"_L1]),
                     (Successor{u"Laptop"_s, kLaptopKey}));
        }
    }
    // Without a token, /healthz answers as ever.
    QCOMPARE(withToken(server, {}, "GET", u"/healthz"_s).status, 200);
    // A machine paired since, as its own computer pairing again, is not told.
    server.board.setTime(server.board.time() + 1min);
    server.machines.add({u"home"_s, TokenHash::of("hrr_again"), TokenHash::of("hru_again"), true});
    QCOMPARE(withToken(server, "hru_again", "GET", u"/sessions"_s).status, 200);
    // Nor the one that it took the place of, which is told that it was removed.
    QCOMPARE(withToken(server, "hru_home", "GET", u"/sessions"_s).json["error"_L1].toString(),
             u"removed"_s);
}

void StepDownTest::countsTheFirstYes()
{
    TestServer server;
    addItsOwnComputer(server);
    server.machines.add({u"desk"_s, TokenHash::of("hrr_desk"), TokenHash::of("hru_desk"), false});
    const QByteArray laptop = secondary(server, 1, u"Laptop"_s, kLaptopKey);
    const QByteArray desk = secondary(server, 3, u"Desk"_s, kDeskKey);
    QVERIFY(!laptop.isEmpty() && !desk.isEmpty());
    QCOMPARE(withToken(server, laptop, "POST", u"/machines/this/primary"_s, asked())
                 .json["state"_L1]
                 .toString(),
             u"asked"_s);
    QCOMPARE(withToken(server, desk, "POST", u"/machines/this/primary"_s, asked())
                 .json["state"_L1]
                 .toString(),
             u"asked"_s);
    QCOMPARE(server.stepDown.status()["questions"_L1].toArray().size(), 2);

    QCOMPARE(answer(server, 3, kSecondaryThen), 200);
    QCOMPARE(answer(server, 1, kSecondaryThen), 409);
    for (const QByteArray &token : {laptop, desk}) {
        const auto heard = withToken(server, token, "POST", u"/machines/this/primary"_s, asked());
        QCOMPARE(heard.json["state"_L1].toString(), u"stepped_down"_s);
        QCOMPARE(heard.json["primary"_L1]["name"_L1].toString(), u"Desk"_s);
    }
}

void StepDownTest::staysWhenItsOwnerSaysNo()
{
    TestServer server;
    addItsOwnComputer(server);
    const QByteArray laptop = secondary(server, 1, u"Laptop"_s, kLaptopKey);
    QCOMPARE(withToken(server, laptop, "POST", u"/machines/this/primary"_s, asked()).status, 200);
    QCOMPARE(answer(server, 1, {{"allow"_L1, false}}), 200);
    QCOMPARE(stepDownOf(server, 1), QString());
    // Told once; asking again is a new question.
    QCOMPARE(withToken(server, laptop, "POST", u"/machines/this/primary"_s, asked())
                 .json["state"_L1]
                 .toString(),
             u"refused"_s);
    QCOMPARE(withToken(server, laptop, "POST", u"/machines/this/primary"_s, asked())
                 .json["state"_L1]
                 .toString(),
             u"asked"_s);
    QVERIFY(!server.stepDown.isSteppedDown());
    QVERIFY(!configOf(server).contains("replaced_by"_L1));
    QCOMPARE(withToken(server, kToken.toUtf8(), "GET", u"/sessions"_s).status, 200);
}

// A secondary that stopped waiting asks no more: a yes then would leave no primary.
void StepDownTest::forgetsAQuestionThatIsNotAskedAgain()
{
    TestServer server;
    addItsOwnComputer(server);
    const QByteArray laptop = secondary(server, 1, u"Laptop"_s, kLaptopKey);
    QCOMPARE(withToken(server, laptop, "POST", u"/machines/this/primary"_s, asked()).status, 200);
    server.board.setTime(server.board.time() + 29s);
    QCOMPARE(stepDownOf(server, 1), u"asked"_s);
    server.board.setTime(server.board.time() + 2s);
    QCOMPARE(stepDownOf(server, 1), QString());
    QVERIFY(server.stepDown.status().isEmpty());
    QCOMPARE(answer(server, 1, kSecondaryThen), 404);
    // Nor does one that is taken back.
    QCOMPARE(withToken(server, laptop, "POST", u"/machines/this/primary"_s, asked()).status, 200);
    QVERIFY(server.machines.allowSecondary(1, false));
    QCOMPARE(stepDownOf(server, 1), QString());
}

void StepDownTest::isOnlyTurnedOffWithoutItsOwnComputer()
{
    TestServer server;
    const QByteArray laptop = secondary(server, 1, u"Laptop"_s, kLaptopKey);
    QCOMPARE(withToken(server, laptop, "POST", u"/machines/this/primary"_s, asked()).status, 200);
    QVERIFY(!server.stepDown.status()["may_be_secondary"_L1].toBool());
    QCOMPARE(answer(server, 1, kSecondaryThen), 409);
    QVERIFY(!configOf(server).contains("replaced_by"_L1));
    QCOMPARE(answer(server, 1, kOffThen), 200);
    QCOMPARE(configOf(server)["role"_L1].toString(), u"off"_s);
    QCOMPARE(server.stepDown.status()["then"_L1].toString(), u"off"_s);
}

// docs/protocol.md, "Stepping down": the old primary, back, takes no change of its settings, and
// still takes the events of the computers that have not moved, until its owner answers.
void StepDownTest::isToldThatAnotherTookItsPlace()
{
    TestServer server;
    addItsOwnComputer(server);
    const QByteArray laptop = secondary(server, 1, u"Laptop"_s, kLaptopKey);
    const Time since = server.board.time() - std::chrono::days(3);
    auto heard =
        withToken(server, laptop, "POST", u"/machines/this/primary"_s, asked(timeToText(since)));
    QCOMPARE(heard.json["state"_L1].toString(), u"asked"_s);
    QCOMPARE(stepDownOf(server, 1), u"took_place"_s);
    const QJsonArray machines = owner(server, "GET", u"/machines"_s)["machines"_L1].toArray();
    QCOMPARE(timeAt(machines.first().toObject(), "took_place_at"_L1), since);
    QCOMPARE(server.stepDown.status()["questions"_L1][0]["since"_L1].toString(), timeToText(since));

    int status = 0;
    const QJsonObject refused = owner(server, "PUT", u"/settings"_s,
                                      {{"rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}}}}, &status);
    QCOMPARE(status, 409);
    QCOMPARE(refused["error"_L1].toString(), u"read_only"_s);
    QCOMPARE(refused["primary"_L1]["name"_L1].toString(), u"Laptop"_s);
    QCOMPARE(
        withToken(server, kToken.toUtf8(), "POST", u"/categories"_s, {{"name"_L1, "Garden"_L1}})
            .status,
        409);
    QCOMPARE(withToken(server, kReporterToken.toUtf8(), "POST", u"/events"_s,
                       {{"events"_L1, QJsonArray()}})
                 .status,
             200);
    // Even after the time a question lasts.
    server.board.setTime(server.board.time() + 1h);
    QCOMPARE(stepDownOf(server, 1), u"took_place"_s);

    // There is no third answer.
    QCOMPARE(answer(server, 1, {{"allow"_L1, false}}), 409);
    QCOMPARE(answer(server, 1, kSecondaryThen), 200);
    QCOMPARE(timeFromText(configOf(server)["replaced_by"_L1]["since"_L1].toString()), since);
    QCOMPARE(withToken(server, kReporterToken.toUtf8(), "GET", u"/notices"_s).status, 401);
}

// docs/protocol.md, "Two secondaries that both became the primary": the earlier `since`, and for
// the same `since` the smaller fingerprint.
void StepDownTest::namesTheFirstOfTwoThatTookItsPlace()
{
    TestServer server;
    addItsOwnComputer(server);
    server.machines.add({u"desk"_s, TokenHash::of("hrr_desk"), TokenHash::of("hru_desk"), false});
    const QByteArray laptop = secondary(server, 1, u"Laptop"_s, kLaptopKey);
    const QByteArray desk = secondary(server, 3, u"Desk"_s, kDeskKey);
    const Time early = server.board.time() - 2h;
    const Time late = server.board.time() - 1h;
    const auto claim = [&server](const QByteArray &token, Time since) {
        return withToken(server, token, "POST", u"/machines/this/primary"_s,
                         asked(timeToText(since)))
            .json;
    };
    // The live question of another one is told so too.
    QCOMPARE(withToken(server, desk, "POST", u"/machines/this/primary"_s, asked())
                 .json["state"_L1]
                 .toString(),
             u"asked"_s);
    QCOMPARE(claim(laptop, late)["state"_L1].toString(), u"asked"_s);
    QJsonObject heard = withToken(server, desk, "POST", u"/machines/this/primary"_s, asked()).json;
    QCOMPARE(heard["state"_L1].toString(), u"stepped_down"_s);
    QCOMPARE(heard["primary"_L1]["name"_L1].toString(), u"Laptop"_s);

    // Desk took its place earlier.
    QCOMPARE(claim(desk, early)["state"_L1].toString(), u"asked"_s);
    heard = claim(laptop, late);
    QCOMPARE(heard["state"_L1].toString(), u"stepped_down"_s);
    QCOMPARE(heard["primary"_L1]["name"_L1].toString(), u"Desk"_s);
    QCOMPARE(stepDownOf(server, 3), u"took_place"_s);
    QCOMPARE(stepDownOf(server, 1), QString());
    QCOMPARE(server.stepDown.status()["questions"_L1].toArray().size(), 1);
    QCOMPARE(answer(server, 1, kSecondaryThen), 409);

    // At the same time, the smaller fingerprint.
    QCOMPARE(claim(laptop, early)["state"_L1].toString(),
             kLaptopKey.toString() < kDeskKey.toString() ? u"asked"_s : u"stepped_down"_s);
    const QString first = kLaptopKey.toString() < kDeskKey.toString() ? u"Laptop"_s : u"Desk"_s;
    QCOMPARE(server.stepDown.takesItsPlace()->name, first);
    QCOMPARE(answer(server, first == "Laptop"_L1 ? 1 : 3, kOffThen), 200);
    QCOMPARE(configOf(server)["replaced_by"_L1]["name"_L1].toString(), first);
}

// After a restart, what config.json says.
void StepDownTest::remembersThatItSteppedDown()
{
    const Time at = kNoon + 1min; // after the machine of the tests was paired
    const QByteArray replaced = R"("replaced_by": {"name": "Laptop", "fingerprint": ")" +
                                kLaptopKey.toString().toLatin1() + R"(", "since": ")" +
                                timeToText(at).toLatin1() + R"(", "at": ")" +
                                timeToText(at).toLatin1() + R"("})";
    TestServer server(TestServer::Config{R"({"role": "secondary", "primary": {"name": "Laptop", )"
                                         R"("fingerprint": ")" +
                                         kLaptopKey.toString().toLatin1() + R"("}, )" + replaced +
                                         "}"});
    QVERIFY(server.stepDown.isSteppedDown());
    QCOMPARE(withToken(server, kToken.toUtf8(), "GET", u"/sessions"_s).json["error"_L1].toString(),
             u"moved"_s);
    // The secondary that took its place still learns it, at a secondary that takes no other
    // computers.
    server.board.setTime(at + 1min);
    server.machines.add({u"desk"_s, TokenHash::of("hrr_desk"), TokenHash::of("hru_desk"), false});
    const QByteArray desk = secondary(server, 2, u"Desk"_s, kDeskKey);
    QVERIFY(!desk.isEmpty());
    const auto heard = withToken(server, desk, "POST", u"/machines/this/primary"_s, asked());
    QCOMPARE(heard.status, 200);
    QCOMPARE(heard.json["state"_L1].toString(), u"stepped_down"_s);
    QCOMPARE(heard.json["primary"_L1]["name"_L1].toString(), u"Laptop"_s);
    QCOMPARE(withToken(server, desk, "GET", u"/successors/machines"_s).status, 200);
    QCOMPARE(withToken(server, desk, "GET", u"/settings"_s).json["error"_L1].toString(),
             u"read_only"_s);
    // As the secondary it is, it refuses other computers that were paired since.
    QCOMPARE(withToken(server, "hru_desk", "GET", u"/sessions"_s).status, 503);
}

void StepDownTest::refusesOddQuestionsAndAnswers()
{
    TestServer server;
    addItsOwnComputer(server);
    // A collector that has not named itself is asked to first.
    QVERIFY(server.machines.allowSecondary(1, true));
    const QByteArray unnamed = server.machines.askSecondary(1)->token;
    QCOMPARE(withToken(server, unnamed, "POST", u"/machines/this/primary"_s, asked()).status, 409);

    const QByteArray laptop = secondary(server, 1, u"Laptop"_s, kLaptopKey);
    for (const QJsonObject &odd :
         {QJsonObject(), QJsonObject{{"since"_L1, 3}}, QJsonObject{{"since"_L1, "soon"_L1}}}) {
        QCOMPARE(withToken(server, laptop, "POST", u"/machines/this/primary"_s, odd).status, 400);
    }
    QVERIFY(server.stepDown.status().isEmpty());
    QCOMPARE(answer(server, 1, kSecondaryThen), 404); // it does not ask
    QCOMPARE(answer(server, 99, kSecondaryThen), 404);
    QCOMPARE(withToken(server, laptop, "POST", u"/machines/this/primary"_s, asked()).status, 200);
    QCOMPARE(answer(server, 1, {{"then"_L1, "off"_L1}}), 400);
    QCOMPARE(answer(server, 1, {{"allow"_L1, true}}), 400);
    QCOMPARE(answer(server, 1, {{"allow"_L1, true}, {"then"_L1, "maybe"_L1}}), 400);
    QVERIFY(!server.stepDown.isSteppedDown());
    // Only its owner answers.
    QCOMPARE(withToken(server, kToken.toUtf8(), "PUT", u"/machines/1/primary"_s, kOffThen).status,
             403);
}

QTEST_GUILESS_MAIN(StepDownTest)
#include "tst_stepdown.moc"
