#include "FakeForges.h"
#include "TestServer.h"
#include "collector/ApiRoutes.h"
#include "collector/MoveDesk.h"
#include "platform/core/PrivateFiles.h"
#include "protocol/CollectorSettings.h"
#include "protocol/Json.h"
#include "secure/MachinePairing.h"
#include "secure/PrivateStore.h"

#include <QFile>
#include <QJsonArray>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>

#include <limits>
#include <memory>
#include <tuple>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

QJsonObject batch(const QList<Event> &events)
{
    return {{"events"_L1, toJsonArray(events)}};
}

Notice question()
{
    Notice notice;
    notice.kind = u"needs_input"_s;
    notice.time = kNoon;
    notice.sessionId = u"claude:s1"_s;
    return notice;
}

QString claimPath(qint64 notice)
{
    return u"/notices/%1/claim"_s.arg(notice);
}

} // namespace

// Over a real connection, as Watcher and the UI speak to it.
class ApiTest : public QObject
{
    Q_OBJECT

private slots:
    void answersHealthzToAnyone();
    void letsNobodyElseIn_data();
    void letsNobodyElseIn();
    void wantsTheProtocolVersion();
    void takesEvents();
    void refusesOnlyWhatIsMalformed();
    void keepsASessionToItsMachine();
    void goesOnAfterPairingAgain();
    void keepsAnothersName();
    void takesAnyEventOfTheOwner();
    void refusesNothingOfANewerClient();
    void refusesOddBodies();
    void givesSessions();
    void pagesHistoryAndActivity();
    void filters();
    void givesHours();
    void countsHours();
    void archives();
    void editsCategories();
    void namesAccounts();
    void keepsTheLooksOfPills();
    void keepsTheUsageOfAccounts();
    void refusesWrongReadings_data();
    void refusesWrongReadings();
    void givesNotices();
    void letsOneMachineShowANotice();
    void refusesOddClaims();
    void asksNobodyWhenAllShowThem();
    void claimsSayWhetherPhonesGetIt();
    void takesWhatWasHandled();
    void givesAPhoneItsNotices();
    void setsASessionAside();
    void setsALevel();
    void setsSwitches();
    void aHandledNoticeIsNotClaimed();
    void givesWhatTheForgesSay();
    void givesTheStatusAfterWork();
    void changesTheTokens();
    void refusesWrongTokens();
    void keepsOthersFromItsOwnAddresses();
    void takesOnlySoManyTokens();
    void keepsItsOwnComputer();
    void keepsTheRestOfTheConfig();
    void givesAndChangesTheSettings();
    void refusesWrongSettings();
    void letsOnlyTheOwnerChangeNtfy();
    void countsEveryChangeOfTheSettings();
    void givesItsOwnSettingsToItsOwnerAlone();
    void saysThatItIsASecondary();
    void refusesChangesOfACopy_data();
    void refusesChangesOfACopy();
    void letsASecondaryMarkSessions();
    void knowsItsPathsAndMethods();
    void letsEachTokenDoItsPart();
    void pairsAViewer();
    void letsAViewerChangeOnlyMarks();
    void treatsAViewerAsAnotherComputer();
    void makesASecondaryWhenItsOwnerSaysSo();
    void movesAComputerOfTheOldPrimary();
    void givesTheSameMoveForTwoMinutes();
    void givesASecondaryItsTokenWhenPairing();
    void isNeverCopiedFromASecondary();
    void refusesOtherComputersWhileOff();
    void pairsOtherComputersWhileOn();
    void letsOtherComputersChangeOnlyMarks();
    void makesNoSecondaryOfASecondary();
    void keepsTheSwitchForASecondary();
    void tradesMarksWithASecondary();
    void givesASecondaryTheMarksThatItTakes();
    void preparesItsSuccessors();
    void hasNoSuccessorsAsASecondary();
    void survivesADatabaseError();
};

void ApiTest::answersHealthzToAnyone()
{
    TestServer server;
    const auto answer = server.send("GET", QNetworkRequest(server.url(u"/healthz"_s)), {});
    QCOMPARE(answer.status, 200);
    QCOMPARE(answer.json.value("app"_L1).toString(), u"highraven-collector"_s);
    QCOMPARE(answer.json.value("protocol"_L1).toInt(), 1);
}

void ApiTest::letsNobodyElseIn_data()
{
    QTest::addColumn<QByteArray>("authorization");
    QTest::newRow("nothing") << QByteArray();
    QTest::newRow("another token") << QByteArray("Bearer another");
    QTest::newRow("an empty token") << QByteArray("Bearer ");
    QTest::newRow("another scheme") << QByteArray("Basic " + kToken.toUtf8());
    QTest::newRow("more behind it") << QByteArray("Bearer " + kToken.toUtf8() + "x");
}

void ApiTest::letsNobodyElseIn()
{
    QFETCH(const QByteArray, authorization);
    TestServer server;
    for (const QString &path : {u"/sessions"_s, u"/stream"_s, u"/events"_s, u"/nowhere"_s}) {
        QNetworkRequest request = server.request(path);
        request.setRawHeader("Authorization", authorization);
        const auto answer = server.send("GET", request, {});
        QCOMPARE(answer.status, 401);
        QCOMPARE(answer.json.value("error"_L1).toString(), u"unauthorized"_s);
    }
}

void ApiTest::wantsTheProtocolVersion()
{
    TestServer server;
    QNetworkRequest request = server.request(u"/sessions"_s);
    request.setRawHeader("Highraven-Protocol", "");
    QCOMPARE(server.send("GET", request, {}).status, 400);
    request.setRawHeader("Highraven-Protocol", "2");
    const auto answer = server.send("GET", request, {});
    QCOMPARE(answer.status, 426);
    QCOMPARE(answer.json.value("error"_L1).toString(), u"protocol_version"_s);
    QCOMPARE(answer.json.value("version"_L1).toInt(), 1);
}

void ApiTest::takesEvents()
{
    Script s(u"s1"_s);
    TestServer server;
    const QJsonObject body = batch({s.start(kNoon), s.turn(kNoon + 1s)});
    for (int i = 0; i < 2; ++i) { // a retry is no mistake
        const auto answer = server.send("POST", u"/events"_s, body);
        QCOMPARE(answer.status, 200);
        QCOMPARE(answer.json, (QJsonObject{{"refused"_L1, QJsonArray()}}));
    }
    QCOMPARE(server.board.store().eventCount(), 2);
    QCOMPARE(server.board->session(s.key()).state, SessionState::Working);
}

void ApiTest::refusesOnlyWhatIsMalformed()
{
    Script s(u"s1"_s);
    TestServer server;
    QJsonArray events = toJsonArray(QList<Event>{s.start(kNoon), s.turn(kNoon + 1s)});
    QJsonObject odd = events.at(1).toObject();
    odd.insert("id"_L1, u"odd"_s);
    odd.insert("type"_L1, u"Stop"_s);
    events.insert(1, odd);
    events.append(5);
    events.append(s.event(EventType::CiWaitEnd, kNoon + 2s).toJson());
    const auto answer = server.send("POST", u"/events"_s, {{"events"_L1, events}});
    QCOMPARE(answer.status, 200);
    const QJsonArray refused = answer.json.value("refused"_L1).toArray();
    QCOMPARE(refused.size(), 3);
    QCOMPARE(refused.at(0)["index"_L1].toInt(), 1);
    QCOMPARE(refused.at(0)["id"_L1].toString(), u"odd"_s);
    QCOMPARE(refused.at(0)["error"_L1].toString(), u"unknown type \"Stop\""_s);
    QCOMPARE(refused.at(1)["index"_L1].toInt(), 3);
    QCOMPARE(refused.at(2)["error"_L1].toString(), u"only the collector ends a wait on CI"_s);
    QCOMPARE(server.board.store().eventCount(), 2);
}

namespace
{

const QByteArray kDesktopToken = "the desktop's";

PairedMachine desktop(const QString &name = u"desktop"_s, const QByteArray &token = kDesktopToken)
{
    return {name, TokenHash::of(token), TokenHash::of("the UI's of " + token), false};
}

// The places of the events that were refused.
QList<int> sendAs(TestServer &server, const QByteArray &token, const QList<Event> &events)
{
    QNetworkRequest request = server.request(u"/events"_s);
    request.setRawHeader("Authorization", "Bearer " + token);
    const auto answer = server.send("POST", request, QJsonDocument(batch(events)).toJson());
    QList<int> places;
    if (answer.status != 200)
        return {-answer.status};
    const QJsonArray refused = answer.json.value("refused"_L1).toArray();
    for (const QJsonValue &one : refused) {
        const int place = one["index"_L1].toInt(-1);
        // With all that a watcher logs.
        if (one["id"_L1].toString() != events.value(place).id ||
            one["error"_L1].toString().isEmpty())
            return {-1};
        places.append(place);
    }
    return places;
}

const QList<int> kAllTaken;

} // namespace

// docs/protocol.md, "Whose a session is".
void ApiTest::keepsASessionToItsMachine()
{
    Script s(u"s1"_s);
    Script own(u"s2"_s);
    Script noted(u"s3"_s);
    TestServer server;
    server.machines.add(desktop());
    const QByteArray laptop = kWatcherToken.toUtf8();
    QCOMPARE(sendAs(server, laptop, {s.turn(kNoon), noted.summary(kNoon, u"Adding a cart"_s)}),
             kAllTaken);

    // The rest of the batch counts. A session that is known only from a summary has an owner too.
    QCOMPARE(sendAs(server, kDesktopToken,
                    {s.end(kNoon + 1s), own.turn(kNoon), noted.summary(kNoon + 1s, u"Other"_s),
                     s.summary(kNoon + 1s, u"Other"_s), own.turnEnd(kNoon + 1s)}),
             (QList<int>{0, 2, 3}));
    QCOMPARE(server.board->session(s.key()).state, SessionState::Working);
    QVERIFY(server.board->session(s.key()).summary.isEmpty());
    QCOMPARE(server.board->session(noted.key()).summary, u"Adding a cart"_s);
    QCOMPARE(server.board->session(own.key()).state, SessionState::Finished);
    QCOMPARE(server.board.store().eventCount(), 4);

    // The UI's token of the same machine is that machine too.
    QCOMPARE(sendAs(server, kToken.toUtf8(), {s.turnEnd(kNoon + 2s)}), kAllTaken);
    QCOMPARE(server.board->session(s.key()).state, SessionState::Finished);
}

void ApiTest::goesOnAfterPairingAgain()
{
    Script s(u"s1"_s);
    Script open(u"s2"_s);
    TestServer server;
    server.machines.add(desktop());
    QCOMPARE(sendAs(server, kDesktopToken, {s.turn(kNoon)}), kAllTaken);

    // Removed, and paired again under another name.
    QVERIFY(server.machines.remove(2));
    server.machines.add(desktop(u"work desktop"_s, "a second one"));
    QCOMPARE(sendAs(server, "a second one", {s.turnEnd(kNoon + 1s)}), kAllTaken);
    QCOMPARE(server.board->session(s.key()).state, SessionState::Finished);
    // It is its own from now on.
    QCOMPARE(sendAs(server, kWatcherToken.toUtf8(), {s.end(kNoon + 2s)}), QList<int>{0});

    // Paired again without having been removed, as after its files were lost: by its name.
    server.machines.add(desktop(u"Work desktop"_s, "a third one"));
    QCOMPARE(sendAs(server, "a third one", {s.turn(kNoon + 3s)}), kAllTaken);
    QCOMPARE(server.board->session(s.key()).state, SessionState::Working);

    // But not in place of the collector's own computer.
    server.machines.add({u"home"_s, TokenHash::of("hrr_home"), TokenHash::of("hru_home"), true});
    server.machines.add(desktop(u"home"_s, "a fourth one"));
    QCOMPARE(sendAs(server, "hrr_home", {open.turn(kNoon)}), kAllTaken);
    QCOMPARE(sendAs(server, "a fourth one", {open.end(kNoon + 1s)}), QList<int>{0});
    // Which has one entry: pairing again, it takes the place of the last.
    server.machines.add({u"house"_s, TokenHash::of("hrr_house"), TokenHash::of("hru_house"), true});
    QCOMPARE(sendAs(server, "hrr_house", {open.turnEnd(kNoon + 1s)}), kAllTaken);
    QCOMPARE(server.board->session(open.key()).state, SessionState::Finished);
}

// A machine can be called otherwise after it was paired, but not as another one.
void ApiTest::keepsAnothersName()
{
    Script s(u"s1"_s);
    TestServer server;
    server.machines.add(desktop());
    const auto named = [&s](const QString &name) {
        Event event = s.turn(kNoon);
        event.machine = name;
        return event;
    };
    const auto shownFor = [&](const QString &name) {
        s = Script(name);
        const QList<int> refused = sendAs(server, kDesktopToken, {named(name)});
        return refused.isEmpty() ? server.board->session(s.key()).machine : u"refused"_s;
    };
    QCOMPARE(shownFor(u"desktop"_s), u"desktop"_s);
    QCOMPARE(shownFor(u"attic"_s), u"attic"_s);
    QCOMPARE(shownFor(u"laptop"_s), u"desktop"_s);
    QCOMPARE(shownFor(u"LAPTOP"_s), u"desktop"_s);
    // Two that were paired under one name both have it.
    server.machines.add(desktop(u"laptop"_s, "another laptop's"));
    s = Script(u"s1"_s);
    QCOMPARE(sendAs(server, "another laptop's", {named(u"laptop"_s)}), kAllTaken);
    QCOMPARE(server.board->session(s.key()).machine, u"laptop"_s);
}

// The collector's own user, who is no machine: that belongs to nobody, and may send for all.
void ApiTest::takesAnyEventOfTheOwner()
{
    Script s(u"s1"_s);
    Script open(u"s2"_s);
    TestServer server;
    server.machines.add(desktop());
    const QByteArray owner = kOwnerToken.toUtf8();
    QCOMPARE(sendAs(server, kDesktopToken, {s.turn(kNoon)}), kAllTaken);
    QCOMPARE(sendAs(server, owner, {s.turnEnd(kNoon + 1s), open.turn(kNoon)}), kAllTaken);
    QCOMPARE(server.board->session(s.key()).state, SessionState::Finished);
    QCOMPARE(sendAs(server, kWatcherToken.toUtf8(), {s.end(kNoon + 2s), open.turnEnd(kNoon + 1s)}),
             QList<int>{0});
    QCOMPARE(sendAs(server, kDesktopToken, {open.end(kNoon + 2s)}), QList<int>{0});
}

// Its queue keeps them until this collector is upgraded too.
void ApiTest::refusesNothingOfANewerClient()
{
    Script s(u"s1"_s);
    TestServer server;
    QJsonArray events = toJsonArray(QList<Event>{s.start(kNoon), s.turn(kNoon + 1s)});
    QJsonObject newer = events.at(1).toObject();
    newer.insert("v"_L1, 2);
    events.replace(1, newer);
    QCOMPARE(server.send("POST", u"/events"_s, {{"events"_L1, events}}).status, 426);
    QCOMPARE(server.board.store().eventCount(), 0);
}

void ApiTest::refusesOddBodies()
{
    TestServer server;
    for (const QByteArray &body : {QByteArray(), QByteArray("{"), QByteArray("[]"),
                                   QByteArray("{}"), QByteArray(R"({"events":{}})")}) {
        const auto answer = server.send("POST", server.request(u"/events"_s), body);
        QCOMPARE(answer.status, 400);
        QCOMPARE(answer.json.value("error"_L1).toString(), u"bad_request"_s);
    }
    const auto answer =
        server.send("POST", server.request(u"/events"_s), QByteArray(16 * 1024 * 1024 + 1, ' '));
    QCOMPARE(answer.status, 413);
}

void ApiTest::givesSessions()
{
    Script s(u"s1"_s);
    Script old(u"s2"_s);
    TestServer server;
    server.board->apply({s.turn(kNoon), old.turn(kNoon)});
    server.board->setArchived(old.key(), true);
    const auto some = server.get(u"/sessions"_s);
    QCOMPARE(some.status, 200);
    QCOMPARE(some.json.value("sessions"_L1).toArray().size(), 1);
    const QJsonValue session = some.json.value("sessions"_L1).toArray().first();
    QCOMPARE(session.toObject(), server.board->session(s.key()).toJson());
    QCOMPARE(server.get(u"/sessions?archived=1"_s).json.value("sessions"_L1).toArray().size(), 2);

    QCOMPARE(server.get(u"/sessions/claude:s1"_s).json, session.toObject());
    QCOMPARE(server.get(u"/sessions/claude%3As1"_s).json, session.toObject());
    QCOMPARE(server.get(u"/sessions/claude:none"_s).status, 404);

    // How old its list of tasks is, and when its context was compacted.
    Event listed = s.tool(kNoon + 1min);
    listed.tasks = QList<Task>{{u"Build"_s, Task::Status::InProgress, kNoon + 1min}};
    server.board->apply({listed, s.event(EventType::ContextCompact, kNoon + 2min)});
    const QJsonObject listing = server.get(u"/sessions/claude:s1"_s).json;
    QCOMPARE(listing.value("tasks_at"_L1).toString(), u"2026-12-18T12:01:00.000Z"_s);
    QCOMPARE(listing.value("compacted_at"_L1).toString(), u"2026-12-18T12:02:00.000Z"_s);
    QVERIFY(Session::fromJson(listing).tasksMayBeOutOfDate());
}

void ApiTest::pagesHistoryAndActivity()
{
    Script s(u"s1"_s);
    TestServer server;
    server.board->apply({s.start(kNoon - 3min), s.turn(kNoon - 2min), s.turnEnd(kNoon - 1min)});
    for (const QString &path : {u"/activity"_s, u"/sessions/claude:s1/history"_s}) {
        const auto first = server.get(path + u"?limit=2"_s);
        QCOMPARE(first.status, 200);
        QCOMPARE(first.json.value("entries"_L1).toArray().size(), 2);
        const QString more = first.json.value("more"_L1).toString();
        QVERIFY(!more.isEmpty());
        const auto second = server.get(path + u"?limit=2&before="_s + more);
        QCOMPARE(second.json.value("entries"_L1).toArray().size(), 1);
        QVERIFY(!second.json.contains("more"_L1));
        QCOMPARE(server.get(path + u"?before=x"_s).status, 400);
        QCOMPARE(server.get(path + u"?limit=0"_s).status, 400);
    }
    QCOMPARE(server.get(u"/sessions/claude:s1/history"_s).json.value("days"_L1).toArray().size(),
             1);

    // The details are only for who asks for them, and never in the feed.
    server.board->apply({s.ask(kNoon - 30s, u"Merge?"_s)});
    const auto needs = [&server](const QString &path) {
        const QJsonArray entries = server.get(path).json.value("entries"_L1).toArray();
        return std::count_if(entries.begin(), entries.end(), [](const QJsonValue &entry) {
            return entry.toObject().value("question"_L1) == "Merge?"_L1 &&
                   entry.toObject().value("kind"_L1) == "need"_L1;
        });
    };
    QCOMPARE(needs(u"/sessions/claude:s1/history?details=1"_s), 1);
    QCOMPARE(needs(u"/sessions/claude:s1/history"_s), 0);
    QCOMPARE(needs(u"/activity"_s), 0);
}

void ApiTest::filters()
{
    Script shop(u"s1"_s);
    Script tools(u"s2"_s, u"example/tools"_s);
    TestServer server;
    server.board->apply({shop.turn(kNoon - 1min), tools.turn(kNoon - 1min)});
    const QString filter = QString::fromLatin1(
        QUrl::toPercentEncoding(uR"({"project":{"include":["example/tools"]}})"_s));
    const auto activity = server.get(u"/activity?filter="_s + filter);
    QCOMPARE(activity.json.value("entries"_L1).toArray().size(), 1);
    const auto hours = server.get(u"/hours?filter="_s + filter);
    const QJsonArray sessions = hours.json.value("hours"_L1)[1]["sessions"_L1].toArray();
    QCOMPARE(sessions.size(), 1);
    QCOMPARE(sessions.at(0)["project"_L1].toString(), u"example/tools"_s);
    QCOMPARE(server.get(u"/activity?filter=x"_s).status, 400);

    Notice notice = question();
    notice.question = u"Which one?"_s;
    server.board->addNotice(notice);
    QCOMPARE(server.get(u"/activity"_s).json.value("entries"_L1).toArray().size(), 3);
    const auto notices = server.get(u"/activity?kind=notice"_s);
    const QJsonArray entries = notices.json.value("entries"_L1).toArray();
    QCOMPARE(entries.size(), 1);
    QCOMPARE(entries.at(0)["kind"_L1].toString(), u"notice"_s);
    QCOMPARE(entries.at(0)["question"_L1].toString(), u"Which one?"_s);
    QCOMPARE(server.get(u"/activity?kind=x"_s).status, 400);
}

void ApiTest::givesHours()
{
    Script s(u"s1"_s);
    TestServer server;
    server.board->apply({s.turn(kNoon - 2h), s.end(kNoon - 2h + 5min)});
    const auto today = server.get(u"/hours"_s);
    QCOMPARE(today.json.value("day"_L1).toString(), u"2026-12-18"_s);
    QCOMPARE(today.json.value("hours"_L1).toArray().size(), 2);
    QCOMPARE(server.get(u"/hours?day=2026-12-18"_s).json, today.json);
    QCOMPARE(server.get(u"/hours?day=2026-12-17"_s).json.value("hours"_L1).toArray().size(), 0);
    QCOMPARE(server.get(u"/hours?day=today"_s).status, 400);
}

// What an Hours panel counts, and which sessions it lists (M19).
void ApiTest::countsHours()
{
    Script quick(u"s1"_s);
    Script asks(u"s2"_s);
    TestServer server;
    server.board->apply({quick.turn(kNoon - 2h), quick.turnEnd(kNoon - 2h + 30s),
                         quick.summary(kNoon - 2h + 1min, u"Renamed"_s), asks.turn(kNoon - 2h),
                         asks.question(kNoon - 2h + 10min, u"Which one?"_s)});
    const auto get = [&server](const QString &count) {
        const QString query =
            count.isEmpty() ? QString()
                            : u"?count="_s + QString::fromLatin1(QUrl::toPercentEncoding(count));
        return server.get(u"/hours"_s + query);
    };
    // Without it, as before: both are listed, and working time alone is counted.
    const QJsonObject before = get({}).json.value("hours"_L1).toArray().last().toObject();
    QCOMPARE(before["sessions"_L1].toArray().size(), 2);
    QCOMPARE(before["counted_seconds"_L1].toInteger(), 10 * 60 + 30);
    QCOMPARE(before["worked_seconds"_L1].toInteger(), 10 * 60 + 30);

    const auto hour = [&get](const QString &count) {
        return get(count).json.value("hours"_L1).toArray().last().toObject();
    };
    const QJsonObject waits = hour(
        uR"({"waiting": true, "background": false, "longest_wait_seconds": 1800, "least_seconds": 60, "list": "worked"})"_s);
    const QJsonArray listed = waits["sessions"_L1].toArray();
    QCOMPARE(listed.size(), 1); // the quick one is under the minute
    QCOMPARE(listed.at(0)["session"_L1].toString(), asks.key());
    QCOMPARE(listed.at(0)["counted_seconds"_L1].toInteger(), (10 + 30) * 60);
    QCOMPARE(listed.at(0)["waiting_seconds"_L1].toInteger(), 50 * 60);
    QCOMPARE(waits["counted_seconds"_L1].toInteger(), (10 + 30) * 60);
    QCOMPARE(waits["worked_seconds"_L1].toInteger(), 10 * 60);
    QVERIFY(waits["lines"_L1].toArray().isEmpty());
    // A field left out has its default, here the list of those that worked.
    QCOMPARE(hour(uR"({"least_seconds": 0})"_s)["lines"_L1].toArray().size(), 1);
    QCOMPARE(hour(uR"({"list": "summary"})"_s)["sessions"_L1].toArray().size(), 2);
    QCOMPARE(get(u"x"_s).status, 400);
}

void ApiTest::archives()
{
    Script s(u"s1"_s);
    TestServer server;
    server.board->apply({s.turn(kNoon)});
    const QString path = u"/sessions/claude:s1/archived"_s;
    QCOMPARE(server.send("PUT", path, {{"archived"_L1, true}}).status, 204);
    QVERIFY(server.board->session(s.key()).archived);
    QCOMPARE(server.send("PUT", path, {{"archived"_L1, false}}).status, 204);
    QVERIFY(!server.board->session(s.key()).archived);
    QCOMPARE(server.send("PUT", path, {{"archived"_L1, 1}}).status, 400);
    QCOMPARE(server.send("PUT", u"/sessions/claude:x/archived"_s, {{"archived"_L1, true}}).status,
             404);
}

void ApiTest::keepsTheLooksOfPills()
{
    TestServer server;
    const auto looks = [&server] { return server.get(u"/looks"_s).json["looks"_L1].toArray(); };
    QCOMPARE(looks().size(), 0);
    const QJsonObject laptop{{"field"_L1, "machine"_L1},
                             {"value"_L1, "laptop"_L1},
                             {"icon"_L1, "lucide:laptop"_L1},
                             {"shows"_L1, "text"_L1},
                             {"text"_L1, "Lap"_L1}};
    const qint64 revision = server.settings.revision();
    QCOMPARE(server.send("PUT", u"/looks"_s, laptop).status, 204);
    QCOMPARE(looks(), QJsonArray{laptop});
    QCOMPARE(server.settings.revision(), revision + 1);
    QCOMPARE(server.get(u"/settings"_s).json["looks"_L1].toArray(), looks());
    QCOMPARE(server.board.store().looks(), server.board->looks()); // stored, not only shown
    // The same again changes nothing.
    QCOMPARE(server.send("PUT", u"/looks"_s, laptop).status, 204);
    QCOMPARE(server.settings.revision(), revision + 1);
    // A project's name holds slashes.
    const QJsonObject shop{
        {"field"_L1, "project"_L1}, {"value"_L1, "example/shop"_L1}, {"shows"_L1, "icon"_L1}};
    QCOMPARE(server.send("PUT", u"/looks"_s, shop).status, 204);
    QCOMPARE(looks().size(), 2);

    QCOMPARE(server.send("PUT", u"/looks"_s, {{"field"_L1, "machine"_L1}}).status, 400);
    QCOMPARE(server.send("DELETE", u"/looks"_s).status, 405);
    // One that changes nothing takes it away.
    QCOMPARE(
        server.send("PUT", u"/looks"_s, {{"field"_L1, "machine"_L1}, {"value"_L1, "laptop"_L1}})
            .status,
        204);
    QCOMPARE(looks(), QJsonArray{shop});
}

void ApiTest::namesAccounts()
{
    Script s(u"s1"_s);
    Event event = s.turn(kNoon);
    event.account.clear();
    event.accountId = u"0a1b"_s;
    event.accountPlace = u"~/.claude-work"_s;
    TestServer server;
    QCOMPARE(server.get(u"/accounts"_s).json["accounts"_L1].toArray().size(), 0);
    server.board->apply({event});
    const QString path = u"/accounts/0a1b/name"_s;
    QCOMPARE(server.send("PUT", path, {{"name"_L1, "work"_L1}}).status, 204);
    const QJsonArray accounts = server.get(u"/accounts"_s).json["accounts"_L1].toArray();
    QCOMPARE(accounts.size(), 1);
    QCOMPARE(Account::fromJson(accounts[0].toObject()),
             (Account{u"0a1b"_s, u"claude"_s, u"work"_s, {{u"laptop"_s, u"~/.claude-work"_s}}}));
    const QJsonObject session = server.get(u"/sessions/claude:s1"_s).json;
    QCOMPARE(Session::fromJson(session).account, u"work"_s);
    QCOMPARE(Session::fromJson(session).accountId, u"0a1b"_s);

    QCOMPARE(server.send("PUT", path, {{"name"_L1, 5}}).status, 400);
    QCOMPARE(server.send("PUT", path, {{"name"_L1, QString(65, u'x')}}).status, 400);
    QCOMPARE(server.send("PUT", u"/accounts/none/name"_s, {{"name"_L1, "x"_L1}}).status, 404);
    QCOMPARE(server.send("DELETE", path).status, 405);
    QCOMPARE(server.send("PUT", path, {{"name"_L1, QString()}}).status, 204);
    QCOMPARE(server.board->session(s.key()).account, QString());
}

void ApiTest::editsCategories()
{
    Script s(u"s1"_s);
    TestServer server;
    server.board->apply({s.turn(kNoon)});
    const auto work = server.send("POST", u"/categories"_s, {{"name"_L1, "Work"_L1}});
    QCOMPARE(work.status, 201);
    const qint64 id = work.json.value("id"_L1).toInteger();
    const auto home = server.send("POST", u"/categories"_s,
                                  {{"name"_L1, "Home"_L1}, {"colour"_L1, "#123456"_L1}});
    QCOMPARE(home.json.value("colour"_L1).toString(), u"#123456"_s);
    const qint64 homeId = home.json.value("id"_L1).toInteger();
    QCOMPARE(server.send("POST", u"/categories"_s, {{"name"_L1, "work"_L1}}).status, 409);
    QCOMPARE(server.send("POST", u"/categories"_s, {{"name"_L1, 5}}).status, 400);

    QCOMPARE(
        server.send("PUT", u"/categories/order"_s, {{"ids"_L1, QJsonArray{homeId, id}}}).status,
        204);
    const QString path = u"/categories/%1"_s.arg(id);
    const auto renamed = server.send("PATCH", path, {{"name"_L1, "Job"_L1}});
    QCOMPARE(renamed.json.value("name"_L1).toString(), u"Job"_s);

    // A project's name holds a slash, however the client writes it.
    for (const QString &project : {u"example/shop"_s, u"example%2Fshop"_s}) {
        const QString projectPath = u"/projects/"_s + project + u"/category"_s;
        QCOMPARE(server.send("PUT", projectPath, {{"category"_L1, id}}).status, 204);
        QCOMPARE(server.board->session(s.key()).category.name, u"Job"_s);
        QCOMPARE(server.send("PUT", projectPath, {{"category"_L1, QJsonValue::Null}}).status, 204);
        QCOMPARE(server.board->session(s.key()).category.name, QString());
    }
    const QString own = u"/sessions/claude:s1/category"_s;
    QCOMPARE(server.send("PUT", own, {{"category"_L1, homeId}}).status, 204);
    QCOMPARE(server.board->session(s.key()).category.name, u"Home"_s);
    QCOMPARE(server.send("PUT", own, {{"category"_L1, 0}}).status, 204);
    QCOMPARE(server.board->session(s.key()).category.source, SessionCategory::Source::Manual);
    QCOMPARE(server.send("PUT", own, {{"category"_L1, QJsonValue::Null}}).status, 204);
    QCOMPARE(server.board->session(s.key()).category.source, SessionCategory::Source::None);
    QCOMPARE(server.send("PUT", own, {{"category"_L1, 99}}).status, 400);
    QCOMPARE(server.send("PUT", own, {{"category"_L1, "Home"_L1}}).status, 400);

    QCOMPARE(server.get(u"/categories"_s).json, server.board->categories().toJson());
    QCOMPARE(server.get(u"/categories"_s).json["categories"_L1][0]["name"_L1].toString(),
             u"Home"_s);
    QCOMPARE(server.send("DELETE", path).status, 204);
    QCOMPARE(server.send("DELETE", path).status, 404);
}

namespace
{

QJsonObject usageReading(const QString &account, int used)
{
    return {{"agent"_L1, "claude"_L1},
            {"account_id"_L1, account},
            {"taken_at"_L1, timeToText(kNoon)},
            {"limits"_L1, QJsonArray{QJsonObject{{"minutes"_L1, 300}, {"used"_L1, used}}}}};
}

} // namespace

// docs/protocol.md, "Account usage".
void ApiTest::keepsTheUsageOfAccounts()
{
    TestServer server;
    const auto post = [&server](const QByteArray &token, const QJsonArray &readings) {
        QNetworkRequest request = server.request(u"/usage"_s);
        request.setRawHeader("Authorization", "Bearer " + token);
        return server
            .send("POST", request, QJsonDocument(QJsonObject{{"readings"_L1, readings}}).toJson())
            .status;
    };
    const auto usage = [&server] { return server.get(u"/usage"_s).json["usage"_L1].toArray(); };
    QCOMPARE(usage().size(), 0);
    QCOMPARE(post(kWatcherToken.toUtf8(), {}), 204);
    // The machine is that of the token, whatever the reading says.
    QJsonObject sent = usageReading(u"0a1b"_s, 0);
    sent.insert("machine"_L1, u"attic"_s);
    QCOMPARE(post(kWatcherToken.toUtf8(), {sent, usageReading(u"2c3d"_s, 40)}), 204);
    sent.insert("machine"_L1, u"laptop"_s);
    QCOMPARE(usage().size(), 2);
    QCOMPARE(usage().first().toObject(), sent);

    server.machines.add(desktop());
    QJsonObject later = usageReading(u"0a1b"_s, 7);
    later.insert("taken_at"_L1, timeToText(kNoon + 1min));
    QCOMPARE(post(kDesktopToken, {later}), 204);
    QCOMPARE(usage().first()["machine"_L1].toString(), u"desktop"_s);
    QCOMPARE(server.send("DELETE", u"/machines/2"_s).status, 204);
    QCOMPARE(usage().first().toObject(), sent);
}

void ApiTest::refusesWrongReadings_data()
{
    QTest::addColumn<QJsonObject>("body");
    QJsonArray many;
    for (int i = 0; i <= UsageReading::kMostInRequest; ++i)
        many.append(usageReading(QString::number(i), 1));
    QTest::newRow("no readings") << QJsonObject{{"usage"_L1, QJsonArray()}};
    QTest::newRow("no list") << QJsonObject{{"readings"_L1, usageReading(u"0a1b"_s, 1)}};
    QTest::newRow("too many") << QJsonObject{{"readings"_L1, many}};
    QTest::newRow("one is wrong") << QJsonObject{
        {"readings"_L1, QJsonArray{usageReading(u"0a1b"_s, 1), usageReading(u"2c3d"_s, 101)}}};
    QTest::newRow("no reading") << QJsonObject{
        {"readings"_L1, QJsonArray{usageReading(u"0a1b"_s, 1), 5}}};
}

void ApiTest::refusesWrongReadings()
{
    QFETCH(const QJsonObject, body);
    TestServer server;
    const auto answer = server.send("POST", u"/usage"_s, body);
    QCOMPARE(answer.status, 400);
    QVERIFY(!answer.json["message"_L1].toString().isEmpty());
    QVERIFY(server.board->usage().current().isEmpty()); // nothing of it
}

void ApiTest::givesNotices()
{
    TestServer server;
    Notice notice;
    notice.kind = u"needs_input"_s;
    notice.time = kNoon;
    notice.sessionId = u"claude:s1"_s;
    server.board->addNotice(notice);
    notice = server.board->addNotice(notice);
    QCOMPARE(server.get(u"/notices"_s).json["notices"_L1].toArray().size(), 2);
    const auto answer = server.get(u"/notices?since=1"_s);
    QCOMPARE(answer.json["notices"_L1].toArray(), QJsonArray{notice.toJson()});
    QCOMPARE(answer.json["newest"_L1].toInteger(), 2);
}

// Two machines, each with its Watcher's token.
void ApiTest::letsOneMachineShowANotice()
{
    TestServer server;
    server.claimTime = ClaimDesk::Time(1000h);
    server.machines.add(
        {u"desktop"_s, TokenHash::of("the desktop's"), TokenHash::of("its UI's"), false});
    const auto claim = [&server](qint64 id, const QByteArray &token, const QJsonObject &body) {
        QNetworkRequest request = server.request(claimPath(id));
        request.setRawHeader("Authorization", "Bearer " + token);
        const auto answer = server.send("POST", request, QJsonDocument(body).toJson());
        return answer.status == 200 ? answer.json : QJsonObject{{"status"_L1, answer.status}};
    };
    const QByteArray laptop = kWatcherToken.toUtf8();
    const QByteArray desktop = "the desktop's";
    const QJsonObject yes{{"show"_L1, true}};
    const QJsonObject no{{"show"_L1, false}};
    const QJsonObject wait{{"wait_ms"_L1, 50}};

    const qint64 first = server.board->addNotice(question()).id;
    QCOMPARE(server.get(u"/notices"_s).json["notices"_L1][0]["claim"_L1], QJsonValue(true));
    QCOMPARE(claim(first, laptop, {{"idle_ms"_L1, 90000}}), wait);
    QCOMPARE(claim(first, desktop, {{"idle_ms"_L1, 1500}, {"shown"_L1, false}}), wait);
    *server.claimTime += 50ms;
    QCOMPARE(claim(first, laptop, {{"idle_ms"_L1, 0}}), (QJsonObject{{"wait_ms"_L1, 10}}));
    QCOMPARE(claim(first, desktop, {{"idle_ms"_L1, 1550}}), yes);
    QCOMPARE(claim(first, laptop, {{"idle_ms"_L1, 0}}), no);

    // The laptop has shown this one before it came here.
    const qint64 second = server.board->addNotice(question()).id;
    QCOMPARE(claim(second, desktop, {{"idle_ms"_L1, 0}}), wait);
    QCOMPARE(claim(second, laptop, {{"shown"_L1, true}}), no);
    QCOMPARE(claim(second, desktop, {{"idle_ms"_L1, 0}}), no);

    // Not for what is no machine, and nothing else is open to Watcher's token with it.
    QCOMPARE(claim(second, kOwnerToken.toUtf8(), {{"idle_ms"_L1, 0}}),
             (QJsonObject{{"status"_L1, 403}}));
    QNetworkRequest asWatcher = server.request(u"/sessions"_s);
    asWatcher.setRawHeader("Authorization", "Bearer " + laptop);
    QCOMPARE(server.send("GET", asWatcher, {}).status, 403);
}

void ApiTest::refusesOddClaims()
{
    TestServer server;
    const QString path = claimPath(server.board->addNotice(question()).id);
    for (const QJsonObject &body :
         {QJsonObject{{"idle_ms"_L1, -1}}, QJsonObject{{"idle_ms"_L1, u"1"_s}},
          QJsonObject{{"idle_ms"_L1, QJsonValue::Null}}, QJsonObject{{"shown"_L1, 1}}}) {
        QCOMPARE(server.send("POST", path, body).status, 400);
    }
    QCOMPARE(server.send("POST", server.request(path), "[]").status, 400);
    QCOMPARE(server.claims.claimants(1), 0);
    const QJsonObject good{{"idle_ms"_L1, std::numeric_limits<qint64>::max()}};
    QCOMPARE(server.send("POST", path, good).status, 200);
    QCOMPARE(server.claims.claimants(1), 1);

    QCOMPARE(server.get(path).status, 405);
    for (const QString &other :
         {claimPath(2), claimPath(0), claimPath(-1), claimPath(std::numeric_limits<qint64>::min()),
          u"/notices/x/claim"_s, u"/notices/1"_s, u"/notices/"_s, u"/notices//claim"_s}) {
        QCOMPARE(server.send("POST", other, good).status, 404);
    }
    // Over an hour later, nobody is told of it any more.
    server.board.setTime(kNoon + 61min);
    QCOMPARE(server.send("POST", path, good).status, 404);
}

// The collector was started with another setting after the machine got the notice.
void ApiTest::asksNobodyWhenAllShowThem()
{
    NoticeRules rules;
    rules.computers = NoticeRules::Computers::All;
    TestServer server({}, QTimeZone::UTC, {}, 0, TestServer::identity(), rules);
    const QString path = claimPath(server.board->addNotice(question()).id);
    QVERIFY(!server.get(u"/notices"_s).json["notices"_L1][0].toObject().contains("claim"_L1));
    QCOMPARE(server.send("POST", path, {{"idle_ms"_L1, 5000}}).json,
             (QJsonObject{{"show"_L1, true}}));
    QCOMPARE(server.send("POST", path, {{"shown"_L1, true}}).json,
             (QJsonObject{{"show"_L1, false}}));
}

// docs/collector.md, "Phones only when away": the computers are answered as ever, and what they say
// decides about the phones.
void ApiTest::claimsSayWhetherPhonesGetIt()
{
    NoticeRules away;
    away.phones = NoticeRules::Phones::Away;
    for (const NoticeRules &rules : {NoticeRules(), away}) {
        TestServer server({}, QTimeZone::UTC, {}, 0, TestServer::identity(), rules);
        server.claimTime = ClaimDesk::Time(1000h);
        const bool isAlways = rules == NoticeRules();
        const auto claim = [&server](qint64 id, const QJsonObject &body) {
            return server.send("POST", claimPath(id), body).json;
        };
        const auto phonesGet = [&server](qint64 id) {
            const QList<Notice> notices = server.board->phoneNoticesAfter(id - 1);
            return !notices.isEmpty() && notices.first().id == id;
        };
        for (const auto &[body, goes] : {std::pair{QJsonObject{{"idle_ms"_L1, 1000}}, false},
                                         std::pair{QJsonObject{{"idle_ms"_L1, 600'000}}, true},
                                         std::pair{QJsonObject{{"shown"_L1, false}}, true}}) {
            const qint64 id = server.board->addNotice(question()).id;
            QCOMPARE(phonesGet(id), isAlways);
            QCOMPARE(claim(id, body), (QJsonObject{{"wait_ms"_L1, 50}}));
            *server.claimTime += 50ms;
            // Whether or not the desk of the phones has looked by then.
            QCOMPARE(claim(id, body), (QJsonObject{{"show"_L1, true}}));
            server.phones.look();
            QCOMPARE(phonesGet(id), isAlways || goes);
        }
        // A computer that showed the wait before cannot tell how long ago it was used.
        const qint64 id = server.board->addNotice(question()).id;
        QCOMPARE(claim(id, {{"shown"_L1, true}}), (QJsonObject{{"show"_L1, false}}));
        *server.claimTime += 50ms;
        server.phones.look();
        QVERIFY(phonesGet(id));
    }
}

void ApiTest::givesWhatTheForgesSay()
{
    FakeForges forges;
    TestServer server;
    Script s(u"s1"_s);
    server.board->apply({s.start(kNoon)});
    QCOMPARE(server.get(u"/forges"_s).json, (QJsonObject{{"troubles"_L1, QJsonArray()}}));
    QVERIFY(!server.get(u"/sessions/claude:s1"_s).json.contains("forge"_L1));

    RepoStatus status;
    status.dir = u"."_s;
    status.repo = u"github.com/example/shop"_s;
    status.status = u"token_failing"_s;
    forges.statuses.insert(s.key(), {status});
    forges.trouble = {{u"github.com"_s, u"github"_s, {u"example"_s}, u"rejected"_s, kNoon + 1h}};
    server.board->setForges(&forges);
    QCOMPARE(server.get(u"/forges"_s).json["troubles"_L1].toArray(),
             QJsonArray{forges.trouble.first().toJson()});
    QCOMPARE(server.get(u"/sessions/claude:s1"_s).json["forge"_L1].toArray(),
             QJsonArray{status.toJson()});
    QCOMPARE(server.get(u"/sessions"_s).json["sessions"_L1][0]["forge"_L1].toArray().size(), 1);
    QCOMPARE(server.send("POST", u"/forges"_s).status, 405);
    // Not for Watcher's token, which only sends events and reads notices.
    QNetworkRequest asWatcher = server.request(u"/forges"_s);
    asWatcher.setRawHeader("Authorization", "Bearer " + kWatcherToken.toUtf8());
    QCOMPARE(server.send("GET", asWatcher, {}).status, 403);
    server.board->setForges(nullptr);
}

// M20: the trouble that waits beside the work, as `status_after_work`.
void ApiTest::givesTheStatusAfterWork()
{
    FakeForges forges;
    TestServer server;
    Script s(u"s1"_s);
    PullStatus pull;
    pull.number = 8;
    pull.url = u"https://github.com/example/shop/pull/8"_s;
    pull.state = u"open"_s;
    pull.mergeable = u"conflicting"_s;
    RepoStatus repo;
    repo.dir = u"."_s;
    repo.repo = u"github.com/example/shop"_s;
    repo.pulls = {pull};
    forges.statuses.insert(s.key(), {repo});
    server.board->setForges(&forges);
    server.board->apply({s.turn(kNoon)});
    const QJsonObject session = server.get(u"/sessions/claude:s1"_s).json;
    QCOMPARE(session["status"_L1]["kind"_L1].toString(), u"working"_s);
    QCOMPARE(session["status_after_work"_L1].toObject(), (QJsonObject{{"kind"_L1, "pr_blocked"_L1},
                                                                      {"reason"_L1, "conflict"_L1},
                                                                      {"pull"_L1, pull.url}}));
    QCOMPARE(server.get(u"/sessions"_s).json["sessions"_L1][0]["status_after_work"_L1]["kind"_L1],
             u"pr_blocked"_s);
    forges.statuses.clear();
    QVERIFY(!server.get(u"/sessions/claude:s1"_s).json.contains("status_after_work"_L1));
    server.board->setForges(nullptr);
}

namespace
{

QJsonObject fileOf(const TestServer &server)
{
    QFile file(server.paths.configFile(App::Collector));
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()
                                          : QJsonObject();
}

void write(const TestServer &server, const QByteArray &json)
{
    QString error;
    if (!writePrivate(server.paths.configFile(App::Collector), json, &error))
        qFatal("cannot write the config: %s", qPrintable(error));
}

const QJsonObject kGitHub{
    {"host"_L1, "github.com"_L1}, {"kind"_L1, "github"_L1}, {"token"_L1, "SECRET-1"_L1}};

} // namespace

void ApiTest::changesTheTokens()
{
    TestServer server;
    write(server, "{}");
    const QString path = u"/forges/tokens"_s;
    QCOMPARE(server.get(path).json, (QJsonObject{{"tokens"_L1, QJsonArray()}}));

    auto answer = server.send("POST", path, kGitHub);
    QCOMPARE(answer.status, 201);
    QJsonObject shown = answer.json["tokens"_L1][0].toObject();
    const QString first = shown.take("id"_L1).toString();
    QVERIFY(!first.isEmpty());
    // Never with the token.
    QCOMPARE(shown,
             (QJsonObject{
                 {"host"_L1, "github.com"_L1}, {"kind"_L1, "github"_L1}, {"state"_L1, "new"_L1}}));
    QCOMPARE(fileOf(server)["forges"_L1].toArray(), QJsonArray{kGitHub});
    QVERIFY(isPrivate(server.paths.configFile(App::Collector)));

    // The token stays when only its owners change.
    answer = server.send("PUT", path + u'/' + first,
                         {{"host"_L1, "github.com"_L1},
                          {"kind"_L1, "github"_L1},
                          {"owners"_L1, QJsonArray{"example-org"_L1}}});
    QCOMPARE(answer.status, 200);
    const QString second = answer.json["tokens"_L1][0]["id"_L1].toString();
    QVERIFY(second != first);
    QCOMPARE(fileOf(server)["forges"_L1][0]["token"_L1].toString(), u"SECRET-1"_s);
    QCOMPARE(fileOf(server)["forges"_L1][0]["owners"_L1].toArray(), QJsonArray{"example-org"_L1});

    // A paired computer gets the token itself in one place, and Watcher's token does not open it.
    const QString access = u"/forges/access"_s;
    QCOMPARE(server.get(access).json["forges"_L1].toArray(), fileOf(server)["forges"_L1].toArray());
    QVERIFY(!QJsonDocument(server.get(path).json).toJson().contains("SECRET"));
    QNetworkRequest asWatcher = server.request(access);
    asWatcher.setRawHeader("Authorization", "Bearer " + kWatcherToken.toUtf8());
    QCOMPARE(server.send("GET", asWatcher, QByteArray()).status, 403);

    // The one that somebody else still sees is gone.
    QCOMPARE(server.send("DELETE", path + u'/' + first).status, 404);
    QCOMPARE(server.send("DELETE", path + u'/' + second).json,
             (QJsonObject{{"tokens"_L1, QJsonArray()}}));
    QVERIFY(!fileOf(server).contains("forges"_L1));
}

void ApiTest::refusesWrongTokens()
{
    TestServer server;
    write(server, "{}");
    const QString path = u"/forges/tokens"_s;
    auto answer = server.send("POST", path, {{"host"_L1, "github.com"_L1}, {"kind"_L1, "git"_L1}});
    QCOMPARE(answer.status, 400);
    QVERIFY(answer.json["message"_L1].toString().contains("kind"_L1));
    answer = server.send("POST", path, kGitHub);
    QCOMPARE(answer.status, 201);
    const QString id = answer.json["tokens"_L1][0]["id"_L1].toString();
    QCOMPARE(server.send("POST", path, kGitHub).status, 409); // two fallbacks

    // Whoever does not know the token must not have it sent somewhere else.
    for (const QJsonObject &elsewhere :
         {QJsonObject{{"host"_L1, "github.com"_L1},
                      {"kind"_L1, "github"_L1},
                      {"api"_L1, "https://forge.example"_L1}},
          QJsonObject{{"host"_L1, "forge.example"_L1}, {"kind"_L1, "github"_L1}},
          QJsonObject{{"host"_L1, "github.com"_L1}, {"kind"_L1, "gitlab"_L1}}}) {
        answer = server.send("PUT", path + u'/' + id, elsewhere);
        QCOMPARE(answer.status, 400);
        QVERIFY(answer.json["message"_L1].toString().contains("needs the \"token\""_L1));
    }
    QCOMPARE(fileOf(server)["forges"_L1].toArray(), QJsonArray{kGitHub});

    QNetworkRequest asWatcher = server.request(path);
    asWatcher.setRawHeader("Authorization", "Bearer " + kWatcherToken.toUtf8());
    QCOMPARE(server.send("GET", asWatcher, {}).status, 403);
    QCOMPARE(server.send("POST", asWatcher, QJsonDocument(kGitHub).toJson()).status, 403);
    QCOMPARE(server.send("DELETE", path).status, 405);
    QCOMPARE(server.get(u"/forges/other"_s).status, 404);
}

// docs/protocol.md, "The tokens for GitHub and GitLab".
void ApiTest::keepsOthersFromItsOwnAddresses()
{
    TestServer server;
    write(server, "{}");
    server.machines.add({u"home"_s, TokenHash::of("hrr_home"), TokenHash::of("hru_home"), true});
    const QString path = u"/forges/tokens"_s;
    const auto sendWith = [&](const QByteArray &method, const QString &to, const QByteArray &token,
                              const QJsonObject &body) {
        QNetworkRequest request = server.request(to);
        request.setRawHeader("Authorization", "Bearer " + token);
        return server.send(method, request, QJsonDocument(body).toJson());
    };
    const auto gitLab = [](const QString &host, const QString &api = {}) {
        QJsonObject entry{{"host"_L1, host}, {"kind"_L1, "gitlab"_L1}, {"token"_L1, "SECRET-3"_L1}};
        if (!api.isEmpty())
            entry.insert("api"_L1, api);
        return entry;
    };
    const QByteArray other = kToken.toUtf8();

    for (const QJsonObject &entry :
         {gitLab(u"localhost:3000"_s), gitLab(u"127.0.0.1"_s), gitLab(u"[::1]:8443"_s),
          gitLab(u"gitlab.example"_s, u"http://127.1:3000/api/v4"_s),
          gitLab(u"gitlab.example"_s, u"http://2130706433/api/v4"_s),
          gitLab(u"gitlab.example"_s, u"http://169.254.169.254/latest"_s),
          gitLab(u"localhost"_s, u"https://gitlab.example/api/v4"_s)}) {
        const auto answer = sendWith("POST", path, other, entry);
        QCOMPARE(answer.status, 400);
        QVERIFY(
            answer.json["message"_L1].toString().contains("can only be added on that computer"_L1));
    }
    QVERIFY(!fileOf(server).contains("forges"_L1));

    // The local network is no reason against one, nor is plain HTTP.
    auto answer =
        sendWith("POST", path, other, gitLab(u"gitlab.lan"_s, u"http://192.168.1.5:8080/api/v4"_s));
    QCOMPARE(answer.status, 201);
    const QString lan = answer.json["tokens"_L1][0]["id"_L1].toString();
    QCOMPARE(sendWith("PUT", path + u'/' + lan, other,
                      gitLab(u"gitlab.lan"_s, u"http://localhost:8080/api/v4"_s))
                 .status,
             400);
    QCOMPARE(server.forges.byOthers().size(), 1);

    // The collector's own computer may, by its own token and by its owner's.
    QCOMPARE(sendWith("DELETE", path + u'/' + lan, other, {}).status, 200);
    QCOMPARE(sendWith("POST", path, "hru_home", gitLab(u"127.0.0.1:1"_s)).status, 201);
    answer = sendWith("POST", path, kOwnerToken.toUtf8(), gitLab(u"localhost:1"_s));
    QCOMPARE(answer.status, 201);
    QVERIFY(server.forges.byOthers().isEmpty());
    // Another may change the token that goes there, but not let it go elsewhere on it.
    const QString own = answer.json["tokens"_L1][1]["id"_L1].toString();
    QJsonObject renewed = gitLab(u"localhost:1"_s);
    renewed.insert("token"_L1, "SECRET-4"_L1);
    QCOMPARE(sendWith("PUT", path + u'/' + own, other, renewed).status, 200);
    QVERIFY(server.forges.byOthers().isEmpty());
    QCOMPARE(sendWith("PUT", path + u'/' + own, other, gitLab(u"localhost:2"_s)).status, 400);
    QCOMPARE(fileOf(server)["forges"_L1][1].toObject(), renewed);
}

// More than anyone has. The file may have more, by hand.
void ApiTest::takesOnlySoManyTokens()
{
    TestServer server;
    QJsonArray forges;
    for (int i = 0; i < 99; ++i) {
        forges.append(QJsonObject{{"host"_L1, u"gitlab%1.example"_s.arg(i)},
                                  {"kind"_L1, "gitlab"_L1},
                                  {"token"_L1, "SECRET-2"_L1}});
    }
    write(server, QJsonDocument(QJsonObject{{"forges"_L1, forges}}).toJson());
    const QString path = u"/forges/tokens"_s;
    QJsonObject other = kGitHub;
    other.insert("owners"_L1, QJsonArray{QString(40'000, u'x')});
    QCOMPARE(server.send("POST", path, other).status, 400);
    QCOMPARE(server.send("POST", path, kGitHub).status, 201);
    other.insert("owners"_L1, QJsonArray{"example-org"_L1});
    QCOMPARE(server.send("POST", path, other).status, 409);
    QCOMPARE(fileOf(server)["forges"_L1].toArray().size(), 100);
}

void ApiTest::keepsTheRestOfTheConfig()
{
    TestServer server;
    const QString path = u"/forges/tokens"_s;
    // Also what was written by hand since the start.
    write(
        server,
        R"({"name": "Home", "rules": {"stuck": "20m"}, "forges": [{"host": "gitlab.example", "kind": "gitlab", "token": "SECRET-2"}]})");
    const auto answer = server.send("POST", path, kGitHub);
    QCOMPARE(answer.status, 201);
    QCOMPARE(answer.json["tokens"_L1].toArray().size(), 2);
    const QJsonObject file = fileOf(server);
    QCOMPARE(file["name"_L1].toString(), u"Home"_s);
    QCOMPARE(file["rules"_L1]["stuck"_L1].toString(), u"20m"_s);
    QCOMPARE(file["forges"_L1][0]["token"_L1].toString(), u"SECRET-2"_s);
    QCOMPARE(file["forges"_L1][1].toObject(), kGitHub);

    // One with a mistake is left for its author.
    write(server, "{\"name\": ");
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"cannot change the tokens"_s));
    const auto refused = server.send("POST", path, kGitHub);
    QCOMPARE(refused.status, 409);
    QVERIFY(!refused.json["message"_L1].toString().contains(server.folder.path()));
    QFile broken(server.paths.configFile(App::Collector));
    QVERIFY(broken.open(QIODevice::ReadOnly));
    QCOMPARE(broken.readAll(), QByteArray("{\"name\": "));
}

namespace
{

SharedSettings sharedOf(const QJsonObject &json)
{
    QString error;
    const auto settings = SharedSettings::fromJson(json, error);
    if (!settings)
        qFatal("wrong settings: %s", qPrintable(error));
    return *settings;
}

TestServer::Answer asOwner(TestServer &server, const QByteArray &method, const QString &path,
                           const QJsonObject &body = {})
{
    QNetworkRequest request = server.request(path);
    request.setRawHeader("Authorization", "Bearer " + kOwnerToken.toUtf8());
    return server.send(method, request,
                       body.isEmpty() ? QByteArray() : QJsonDocument(body).toJson());
}

} // namespace

void ApiTest::givesAndChangesTheSettings()
{
    TestServer server;
    auto answer = server.get(u"/settings"_s);
    QCOMPARE(answer.status, 200);
    SharedSettings settings = sharedOf(answer.json);
    QCOMPARE(settings.role, u"primary"_s);
    QCOMPARE(settings.rules, Rules());
    QCOMPARE(settings.notices, NoticeRules());
    QVERIFY(!settings.ntfy.isSet());
    QVERIFY(!settings.hasNtfyToken);
    QCOMPARE(answer.json["rules"_L1]["keep_events"_L1].toString(), u"35d"_s); // every one
    QCOMPARE(answer.json["rules"_L1]["keep_sessions"_L1].toString(), u"365d"_s);
    QCOMPARE(answer.json["notify"_L1]["computers"_L1].toString(), u"in_use"_s);
    const qint64 first = settings.revision;
    QVERIFY(first > 0);

    // What was written by hand since the start counts with it.
    write(
        server,
        R"({"name": "Attic", "ntfy": {"address": "https://ntfy.example/topic", "token": "tk_secret"}})");
    answer = server.send("PUT", u"/settings"_s,
                         {{"rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}}},
                          {"notify"_L1, QJsonObject{{"error"_L1, true}}}});
    QCOMPARE(answer.status, 200);
    settings = sharedOf(answer.json);
    QCOMPARE(settings.revision, first + 1);
    QCOMPARE(settings.rules.stuck, 1h);
    QCOMPARE(settings.rules.ciWait, Rules().ciWait);
    QVERIFY(settings.notices.error);
    QCOMPARE(settings.ntfy.address(), u"https://ntfy.example/topic"_s);
    QVERIFY(settings.hasNtfyToken);
    QVERIFY(!QJsonDocument(answer.json).toJson().contains("tk_secret"));
    QCOMPARE(server.settings.running().rules.stuck, 1h);
    QCOMPARE(server.settings.running().ntfy.token, u"tk_secret"_s);
    QCOMPARE(fileOf(server),
             (QJsonObject{{"name"_L1, "Attic"_L1},
                          {"ntfy"_L1, QJsonObject{{"address"_L1, "https://ntfy.example/topic"_L1},
                                                  {"token"_L1, "tk_secret"_L1}}},
                          {"rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}}},
                          {"notify"_L1, QJsonObject{{"error"_L1, true}}}}));
    QCOMPARE(server.get(u"/settings"_s).json, answer.json);

    // The same again changes nothing.
    answer =
        server.send("PUT", u"/settings"_s, {{"rules"_L1, QJsonObject{{"stuck"_L1, "60m"_L1}}}});
    QCOMPARE(answer.json["revision"_L1].toInteger(), first + 1);

    // When phones get it, and then not with every computer, as that change alone says too.
    answer =
        server.send("PUT", u"/settings"_s, {{"notify"_L1, QJsonObject{{"phones"_L1, "away"_L1}}}});
    QCOMPARE(answer.status, 200);
    QCOMPARE(answer.json["notify"_L1]["phones"_L1].toString(), u"away"_s);
    QCOMPARE(answer.json["notify"_L1]["away_after"_L1].toString(), u"5m"_s);
    const QJsonObject everywhere{{"notify"_L1, QJsonObject{{"computers"_L1, "all"_L1}}}};
    QCOMPARE(server.send("PUT", u"/settings"_s, everywhere).status, 400);
    answer = server.send("PUT", u"/settings"_s,
                         {{"notify"_L1, QJsonObject{{"phones"_L1, "always"_L1}}}});
    QCOMPARE(answer.json["revision"_L1].toInteger(), first + 3);
    QCOMPARE(server.send("PUT", u"/settings"_s, everywhere).status, 200);

    // The token stays on the same server.
    answer = asOwner(server, "PUT", u"/settings"_s,
                     {{"ntfy"_L1, QJsonObject{{"address"_L1, "https://ntfy.example/other"_L1}}}});
    QCOMPARE(answer.status, 200);
    QCOMPARE(fileOf(server)["ntfy"_L1]["token"_L1].toString(), u"tk_secret"_s);
    QCOMPARE(server.settings.running().ntfy.topic, u"other"_s);
    // Off, with the token kept for later.
    answer =
        asOwner(server, "PUT", u"/settings"_s, {{"ntfy"_L1, QJsonObject{{"address"_L1, ""_L1}}}});
    QCOMPARE(answer.status, 200);
    QVERIFY(!sharedOf(answer.json).ntfy.isSet());
    QVERIFY(sharedOf(answer.json).hasNtfyToken);
    answer = asOwner(server, "PUT", u"/settings"_s,
                     {{"ntfy"_L1, QJsonObject{{"address"_L1, "https://ntfy.example/topic"_L1},
                                              {"token"_L1, ""_L1}}}});
    QCOMPARE(answer.status, 200);
    QVERIFY(!sharedOf(answer.json).hasNtfyToken);
    QCOMPARE(answer.json["revision"_L1].toInteger(), first + 7);
}

void ApiTest::refusesWrongSettings()
{
    TestServer server;
    write(server, R"({"ntfy": {"address": "https://ntfy.example/topic", "token": "tk_secret"}})");
    const QByteArray before = QJsonDocument(fileOf(server)).toJson();
    const auto refused = [&server](const QJsonObject &body, QLatin1StringView says) {
        const auto answer = asOwner(server, "PUT", u"/settings"_s, body);
        if (answer.status != 400 || !answer.json["message"_L1].toString().contains(says))
            qWarning() << answer.status << answer.json;
        return answer.status == 400 && answer.json["message"_L1].toString().contains(says);
    };
    QVERIFY(refused({{"categories"_L1, QJsonObject()}}, "categories"_L1));
    QVERIFY(refused({{"rules"_L1, 5}}, "rules"_L1));
    QVERIFY(refused({{"rules"_L1, QJsonObject{{"stuck"_L1, "soon"_L1}}}}, "stuck"_L1));
    QVERIFY(refused({{"rules"_L1, QJsonObject{{"nothing"_L1, "1h"_L1}}}}, "nothing"_L1));
    QVERIFY(refused({{"notify"_L1, QJsonObject{{"error"_L1, "yes"_L1}}}}, "error"_L1));
    QVERIFY(refused({{"notify"_L1, QJsonObject{{"away_after"_L1, 5}}}}, "away_after"_L1));
    QVERIFY(
        refused({{"notify"_L1, QJsonObject{{"phones"_L1, "away"_L1}, {"computers"_L1, "all"_L1}}}},
                "only with \"in_use\""_L1));
    QVERIFY(refused({{"ntfy"_L1, QJsonObject{{"address"_L1, "no address"_L1}}}}, "ntfy"_L1));
    QVERIFY(refused({{"ntfy"_L1, QJsonObject{{"token"_L1, "tk\r\nX: 1"_L1}}}}, "token"_L1));
    QVERIFY(refused({{"ntfy"_L1, QJsonObject{{"token"_L1, 1}}}}, "token"_L1));
    // Whoever does not know the token must not have it sent somewhere else.
    QVERIFY(
        refused({{"ntfy"_L1, QJsonObject{{"address"_L1, "https://elsewhere.example/topic"_L1}}}},
                "token"_L1));
    // All or nothing.
    QVERIFY(refused({{"rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}}},
                     {"notify"_L1, QJsonObject{{"error"_L1, 1}}}},
                    "error"_L1));
    QCOMPARE(QJsonDocument(fileOf(server)).toJson(), before);
    QCOMPARE(server.settings.running().rules, Rules());

    QNetworkRequest asWatcher = server.request(u"/settings"_s);
    asWatcher.setRawHeader("Authorization", "Bearer " + kWatcherToken.toUtf8());
    QCOMPARE(server.send("GET", asWatcher, {}).status, 403);
    QCOMPARE(server.send("DELETE", u"/settings"_s).status, 405);

    // One with a mistake is left for its author.
    write(server, "{\"rules\": ");
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"cannot change the settings"_s));
    const auto broken = server.send("PUT", u"/settings"_s, {{"rules"_L1, QJsonObject()}});
    QCOMPARE(broken.status, 409);
    QVERIFY(!broken.json["message"_L1].toString().contains(server.folder.path()));
}

// Where ntfy sends is what leaves the network.
void ApiTest::letsOnlyTheOwnerChangeNtfy()
{
    TestServer server;
    write(server, R"({"ntfy": {"address": "https://ntfy.example/topic", "token": "tk_secret"}})");
    const QJsonObject before = fileOf(server);
    const qint64 revision = server.get(u"/settings"_s).json["revision"_L1].toInteger();
    for (const QJsonObject &ntfy :
         {QJsonObject{{"address"_L1, "https://ntfy.example/other"_L1}},
          QJsonObject{{"address"_L1, "https://elsewhere.example/topic"_L1},
                      {"token"_L1, "tk_other"_L1}},
          QJsonObject{{"token"_L1, "tk_other"_L1}}, QJsonObject{{"address"_L1, ""_L1}},
          QJsonObject()}) {
        // The whole request, so that it changes nothing else either.
        const auto answer =
            server.send("PUT", u"/settings"_s,
                        {{"rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}}}, {"ntfy"_L1, ntfy}});
        QCOMPARE(answer.status, 403);
        QCOMPARE(answer.json["error"_L1].toString(), u"forbidden"_s);
    }
    QCOMPARE(fileOf(server), before);
    QCOMPARE(server.settings.running().rules, Rules());
    QCOMPARE(server.get(u"/settings"_s).json["revision"_L1].toInteger(), revision);
    // The rest is for every machine's UI.
    QCOMPARE(server.send("PUT", u"/settings"_s, {{"rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}}}})
                 .status,
             200);
    const auto answer =
        asOwner(server, "PUT", u"/settings"_s,
                {{"ntfy"_L1, QJsonObject{{"address"_L1, "https://ntfy.example/other"_L1}}}});
    QCOMPARE(answer.status, 200);
    QCOMPARE(server.settings.running().ntfy.topic, u"other"_s);
}

void ApiTest::countsEveryChangeOfTheSettings()
{
    Script s(u"s1"_s);
    Event event = s.turn(kNoon);
    event.accountId = u"0a1b"_s;
    TestServer server;
    server.board->apply({event});
    QSignalSpy told(&server.settings, &SettingsDesk::changed);
    const auto revision = [&server] {
        return server.get(u"/settings"_s).json["revision"_L1].toInteger();
    };
    const qint64 first = revision();
    const qint64 id =
        server.send("POST", u"/categories"_s, {{"name"_L1, "Work"_L1}}).json["id"_L1].toInteger();
    QCOMPARE(revision(), first + 1);
    QCOMPARE(server.send("PUT", u"/projects/example/shop/category"_s, {{"category"_L1, id}}).status,
             204);
    QCOMPARE(revision(), first + 2);
    QCOMPARE(server.send("PUT", u"/accounts/0a1b/name"_s, {{"name"_L1, "work"_L1}}).status, 204);
    const SharedSettings settings = sharedOf(server.get(u"/settings"_s).json);
    QCOMPARE(settings.revision, first + 3);
    QCOMPARE(settings.accountNames, (QMap<QString, QString>{{u"0a1b"_s, u"work"_s}}));
    QCOMPARE(settings.categories, server.board->categories());
    write(server, "{}");
    QCOMPARE(server.send("POST", u"/forges/tokens"_s, kGitHub).status, 201);
    QCOMPARE(revision(), first + 4);
    QVERIFY(!QJsonDocument(server.get(u"/settings"_s).json).toJson().contains("SECRET"));
    QCOMPARE(told.count(), 4);
    // A session's own marks are no setting.
    QCOMPARE(server.send("PUT", u"/sessions/claude:s1/archived"_s, {{"archived"_L1, true}}).status,
             204);
    QCOMPARE(revision(), first + 4);

    // And what was written by hand, at the next start.
    const auto start = [&server] {
        return std::make_unique<SettingsDesk>(server.paths, *server.board, server.board.store(),
                                              TestServer::runningConfig(server.paths),
                                              SettingsDesk::Hooks());
    };
    QCOMPARE(start()->revision(), first + 4);
    QCOMPARE(start()->revision(), first + 4);
    QJsonObject file = fileOf(server);
    file.insert("name"_L1, "Attic"_L1); // not shared
    write(server, QJsonDocument(file).toJson());
    QCOMPARE(start()->revision(), first + 4);
    file.insert("rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}});
    write(server, QJsonDocument(file).toJson());
    const auto again = start();
    QCOMPARE(again->revision(), first + 5);
    QCOMPARE(again->shared().rules.stuck, 1h);
}

void ApiTest::givesItsOwnSettingsToItsOwnerAlone()
{
    TestServer server;
    const QString path = u"/settings/own"_s;
    QCOMPARE(server.get(path).status, 403); // the UI's token of a machine
    auto answer = asOwner(server, "GET", path);
    QCOMPARE(answer.status, 200);
    const quint16 port = server.paths.ports().collector;
    QCOMPARE(answer.json, (QJsonObject{{"name"_L1, server.settings.running().name},
                                       {"listen"_L1, "localhost"_L1}, // a test copy's
                                       {"port"_L1, port},
                                       {"role"_L1, "primary"_L1},
                                       {"restart"_L1, false}}));
    QCOMPARE(OwnSettings::fromJson(answer.json).listen, u"127.0.0.1"_s);
    QCOMPARE(asOwner(server, "GET", u"/settings"_s).status, 200);

    answer = asOwner(server, "PUT", path, {{"name"_L1, "Attic"_L1}, {"port"_L1, port}});
    QCOMPARE(answer.status, 200);
    QCOMPARE(answer.json["name"_L1].toString(), u"Attic"_s);
    QVERIFY(answer.json["restart"_L1].toBool());
    QCOMPARE(fileOf(server), (QJsonObject{{"name"_L1, "Attic"_L1}})); // the port as it was
    answer = asOwner(server, "PUT", path, {{"listen"_L1, "*"_L1}, {"port"_L1, 0}});
    QCOMPARE(answer.status, 200);
    QCOMPARE(fileOf(server),
             (QJsonObject{{"name"_L1, "Attic"_L1}, {"listen"_L1, "*"_L1}, {"port"_L1, 0}}));
    QCOMPARE(OwnSettings::fromJson(answer.json).listen, QString());
    QCOMPARE(asOwner(server, "GET", path).json, answer.json);
    // Back as it runs.
    answer = asOwner(server, "PUT", path,
                     {{"name"_L1, server.settings.running().name},
                      {"listen"_L1, "localhost"_L1},
                      {"port"_L1, port}});
    QCOMPARE(answer.status, 200);
    QVERIFY(answer.json["restart"_L1].toBool()); // the port is in the file now

    const QJsonObject file = fileOf(server);
    for (const QJsonObject &wrong :
         {QJsonObject{{"role"_L1, "secondary"_L1}}, QJsonObject{{"name"_L1, ""_L1}},
          QJsonObject{{"listen"_L1, "nowhere"_L1}}, QJsonObject{{"port"_L1, 70000}},
          QJsonObject{{"rules"_L1, QJsonObject()}}}) {
        QCOMPARE(asOwner(server, "PUT", path, wrong).status, 400);
    }
    QCOMPARE(fileOf(server), file);
    QCOMPARE(server.send("PUT", path, {{"name"_L1, "Attic"_L1}}).status, 403);
    QCOMPARE(fileOf(server), file);
}

// docs/one-app.md, "Primary and secondary".
void ApiTest::saysThatItIsASecondary()
{
    TestServer server(TestServer::secondary());
    QVERIFY(server.settings.running().isSecondary());
    auto answer = server.get(u"/settings"_s);
    QCOMPARE(answer.status, 200);
    QCOMPARE(answer.json["role"_L1].toString(), u"secondary"_s);
    QCOMPARE(answer.json["primary"_L1].toObject(),
             (QJsonObject{{"name"_L1, "Home"_L1}, {"fingerprint"_L1, kPrimaryFingerprint}}));
    QVERIFY(answer.json["copied_at"_L1].isNull()); // not yet
    const SharedSettings settings = sharedOf(answer.json);
    QVERIFY(settings.isSecondary());
    QCOMPARE(settings.primary, (SharedSettings::Primary{u"Home"_s, kPrimaryFingerprint}));
    QVERIFY(!isSet(settings.copiedAt));
    QCOMPARE(settings.toJson(), answer.json);

    answer = asOwner(server, "GET", u"/settings/own"_s);
    QCOMPARE(answer.json["role"_L1].toString(), u"secondary"_s);
    QVERIFY(!answer.json["restart"_L1].toBool());
    // It stays one: becoming the primary is no setting.
    QCOMPARE(asOwner(server, "PUT", u"/settings/own"_s, {{"role"_L1, "primary"_L1}}).status, 400);
    QCOMPARE(asOwner(server, "PUT", u"/settings/own"_s, {{"role"_L1, "secondary"_L1}}).status, 200);
    QCOMPARE(asOwner(server, "PUT", u"/settings/own"_s, {{"name"_L1, "Laptop"_L1}}).status, 200);
    QCOMPARE(fileOf(server)["role"_L1].toString(), u"secondary"_s);
    QCOMPARE(fileOf(server)["name"_L1].toString(), u"Laptop"_s);

    // Once copied.
    TestServer copied(TestServer::secondary(R"(, "rules": {"stuck": "1h"})"));
    QCOMPARE(sharedOf(copied.get(u"/settings"_s).json).rules.stuck, 1h);
    TestServer dated(TestServer::Config{
        R"({"role": "secondary", "other_computers": true, "primary": {"name": "Home",
            "fingerprint": ")" +
        kPrimaryFingerprint.toLatin1() + R"(", "copied_at": "2026-12-20T09:30:00Z"}})"});
    QCOMPARE(dated.get(u"/settings"_s).json["copied_at"_L1].toString(),
             u"2026-12-20T09:30:00.000Z"_s);

    // A primary says nothing of it.
    TestServer primary;
    answer = primary.get(u"/settings"_s);
    QCOMPARE(answer.json["role"_L1].toString(), u"primary"_s);
    QVERIFY(!answer.json.contains("primary"_L1));
    QVERIFY(!answer.json.contains("copied_at"_L1));
}

void ApiTest::refusesChangesOfACopy_data()
{
    QTest::addColumn<QByteArray>("method");
    QTest::addColumn<QString>("path");
    QTest::addColumn<QJsonObject>("body");
    QTest::newRow("a new category")
        << QByteArray("POST") << u"/categories"_s << QJsonObject{{"name"_L1, "Garden"_L1}};
    QTest::newRow("a category's name")
        << QByteArray("PATCH") << u"/categories/1"_s << QJsonObject{{"name"_L1, "Job"_L1}};
    QTest::newRow("a category's color")
        << QByteArray("PATCH") << u"/categories/1"_s << QJsonObject{{"colour"_L1, "#123456"_L1}};
    QTest::newRow("deleting a category")
        << QByteArray("DELETE") << u"/categories/1"_s << QJsonObject();
    QTest::newRow("their order") << QByteArray("PUT") << u"/categories/order"_s
                                 << QJsonObject{{"ids"_L1, QJsonArray{1}}};
    QTest::newRow("a project's default")
        << QByteArray("PUT") << u"/projects/example/shop/category"_s
        << QJsonObject{{"category"_L1, QJsonValue::Null}};
    QTest::newRow("an account's name")
        << QByteArray("PUT") << u"/accounts/0a1b/name"_s << QJsonObject{{"name"_L1, "home"_L1}};
    QTest::newRow("a pill's look")
        << QByteArray("PUT") << u"/looks"_s
        << QJsonObject{
               {"field"_L1, "machine"_L1}, {"value"_L1, "laptop"_L1}, {"shows"_L1, "icon"_L1}};
    QTest::newRow("a new token") << QByteArray("POST") << u"/forges/tokens"_s << kGitHub;
    QTest::newRow("a token") << QByteArray("PUT") << u"/forges/tokens/x"_s << kGitHub;
    QTest::newRow("removing a token")
        << QByteArray("DELETE") << u"/forges/tokens/x"_s << QJsonObject();
    QTest::newRow("rules") << QByteArray("PUT") << u"/settings"_s
                           << QJsonObject{{"rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}}}};
    QTest::newRow("notify") << QByteArray("PUT") << u"/settings"_s
                            << QJsonObject{{"notify"_L1, QJsonObject{{"error"_L1, true}}}};
    // ntfy is its own, but not when it comes with what is not.
    QTest::newRow("rules and ntfy")
        << QByteArray("PUT") << u"/settings"_s
        << QJsonObject{{"rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}}},
                       {"ntfy"_L1, QJsonObject{{"address"_L1, "https://ntfy.example/t"_L1}}}};
}

// docs/one-app.md, "What is copied": whoever asks.
void ApiTest::refusesChangesOfACopy()
{
    QFETCH(const QByteArray, method);
    QFETCH(const QString, path);
    QFETCH(const QJsonObject, body);
    Script s(u"s1"_s);
    Event event = s.turn(kNoon);
    event.account.clear();
    event.accountId = u"0a1b"_s;
    TestServer server(TestServer::secondary(
        R"(, "forges": [{"host": "github.com", "kind": "github", "token": "SECRET-0"}])"));
    server.board->apply({event});
    const Category work = server.board->addCategory(u"Work"_s, {});
    QCOMPARE(work.id, qint64(1));
    server.board->setProjectCategory(u"example/shop"_s, work.id);
    server.board->setAccountName(u"0a1b"_s, u"work"_s);
    const QJsonObject before = server.get(u"/settings"_s).json;
    const QJsonObject tokens = server.get(u"/forges/tokens"_s).json;
    const QJsonObject file = fileOf(server);

    QNetworkRequest asWatcher = server.request(path);
    asWatcher.setRawHeader("Authorization", "Bearer " + kWatcherToken.toUtf8());
    const QByteArray sent = body.isEmpty() ? QByteArray() : QJsonDocument(body).toJson();
    const QList<std::pair<QString, TestServer::Answer>> answers{
        {u"the UI"_s, server.send(method, path, body)},
        {u"the owner"_s, asOwner(server, method, path, body)}};
    for (const auto &[who, answer] : answers) {
        QVERIFY2(answer.status == 409, qPrintable(who));
        QCOMPARE(answer.json["error"_L1].toString(), u"read_only"_s);
        QVERIFY2(answer.json["message"_L1].toString().contains("\"Home\""_L1),
                 qPrintable(answer.json["message"_L1].toString()));
        QCOMPARE(answer.json["primary"_L1]["name"_L1].toString(), u"Home"_s);
        QCOMPARE(answer.json["primary"_L1]["fingerprint"_L1].toString(), kPrimaryFingerprint);
    }
    // Which may not even ask.
    QCOMPARE(server.send(method, asWatcher, sent).status, 403);

    QCOMPARE(server.get(u"/settings"_s).json, before); // the revision too
    QCOMPARE(server.get(u"/forges/tokens"_s).json, tokens);
    QCOMPARE(fileOf(server), file);
    QCOMPARE(server.board->session(s.key()).category.name, u"Work"_s);
    QCOMPARE(server.board->session(s.key()).account, u"work"_s);
}

// Another computer can remove any but the collector's own.
void ApiTest::keepsItsOwnComputer()
{
    TestServer server;
    const auto idOf = [&server](const QString &name) {
        const QList<Machine> list = server.machines.list();
        for (const Machine &machine : list) {
            if (machine.name == name)
                return QString::number(machine.id);
        }
        return u"none"_s;
    };
    const auto addOwn = [&server](const QByteArray &token) {
        server.machines.add({u"home"_s, TokenHash::of("hrr_" + token), TokenHash::of(token), true});
    };
    server.machines.add(
        {u"attic"_s, TokenHash::of("hrr_attic"), TokenHash::of("hru_attic"), false});
    addOwn("hru_1");
    const auto refused = server.send("DELETE", u"/machines/"_s + idOf(u"home"_s));
    QCOMPARE(refused.status, 403);
    QVERIFY(refused.json["message"_L1].toString().contains("own computer"_L1));
    QVERIFY(server.machines.hasLocal());
    QCOMPARE(server.send("DELETE", u"/machines/"_s + idOf(u"attic"_s)).status, 204);
    QCOMPARE(asOwner(server, "DELETE", u"/machines/"_s + idOf(u"home"_s), {}).status, 204);
    QVERIFY(!server.machines.hasLocal());
    for (const QString &name : {u"this"_s, QString()}) { // itself
        const QByteArray token = name.isEmpty() ? "hru_2" : "hru_3";
        addOwn(token);
        QNetworkRequest request =
            server.request(u"/machines/"_s + (name.isEmpty() ? idOf(u"home"_s) : name));
        request.setRawHeader("Authorization", "Bearer " + token);
        QCOMPARE(server.send("DELETE", request, {}).status, 204);
    }
}

// Marks are no settings (docs/one-app.md, "Sessions' marks"), nor is what is its own.
void ApiTest::letsASecondaryMarkSessions()
{
    Script s(u"s1"_s);
    TestServer server(TestServer::secondary());
    server.board->apply({s.turn(kNoon)});
    const Category work = server.board->addCategory(u"Work"_s, {});
    QCOMPARE(server.send("PUT", u"/sessions/claude:s1/archived"_s, {{"archived"_L1, true}}).status,
             204);
    QVERIFY(server.board->session(s.key()).archived);
    QCOMPARE(
        server.send("PUT", u"/sessions/claude:s1/category"_s, {{"category"_L1, work.id}}).status,
        204);
    QCOMPARE(server.board->session(s.key()).category.name, u"Work"_s);
    for (const QString &path :
         {u"/categories"_s, u"/accounts"_s, u"/forges/tokens"_s, u"/forges"_s, u"/settings"_s}) {
        QCOMPARE(server.get(path).status, 200);
    }

    // ntfy stays its own, and is kept unused: only the primary sends there.
    const auto answer =
        asOwner(server, "PUT", u"/settings"_s,
                {{"ntfy"_L1, QJsonObject{{"address"_L1, "https://ntfy.example/topic"_L1}}}});
    QCOMPARE(answer.status, 200);
    QCOMPARE(answer.json["ntfy"_L1]["address"_L1].toString(), u"https://ntfy.example/topic"_s);
    QCOMPARE(server.settings.running().ntfy.topic, u"topic"_s);
    // A body that is not JSON is refused as ever.
    QCOMPARE(server.send("PUT", u"/sessions/claude:s1/archived"_s, {}).status, 400);
}

void ApiTest::knowsItsPathsAndMethods()
{
    TestServer server;
    for (const QString &path : {u"/"_s, u"/nowhere"_s, u"/sessions/"_s, u"/projects/category"_s,
                                u"/machines/"_s, u"/pairs"_s}) {
        QCOMPARE(server.get(path).status, 404);
    }
    QCOMPARE(server.send("PATCH", u"/categories/x"_s, {{"name"_L1, "Job"_L1}}).status, 404);
    const auto answer = server.send("DELETE", u"/categories"_s);
    QCOMPARE(answer.status, 405);
    QCOMPARE(answer.reply->rawHeader("Allow"), QByteArray("GET, POST"));
}

void ApiTest::survivesADatabaseError()
{
    Script s(u"s1"_s);
    TestServer server;
    server.board.run(u"CREATE TRIGGER broken BEFORE INSERT ON sessions WHEN NEW.id = 'claude:s1' "
                     "BEGIN SELECT RAISE(ABORT, 'broken'); END"_s);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"^the database failed: "_s));
    const QJsonObject body = batch({s.turn(kNoon)});
    const auto answer = server.send("POST", u"/events"_s, body);
    QCOMPARE(answer.status, 500);
    QVERIFY(server.board->sessions(true).isEmpty());
    Script other(u"s2"_s);
    QCOMPARE(server.send("POST", u"/events"_s, batch({other.turn(kNoon)})).status, 200);
}

namespace
{

// Who asks, in the table of letsEachTokenDoItsPart().
enum Caller { Nobody = 1, Watcher = 2, Ui = 4, Owner = 8, Secondary = 16, Viewer = 32 };
constexpr int kEveryone = Nobody | Watcher | Ui | Owner | Secondary | Viewer;

// What each token may ask (docs/protocol.md, "A secondary's token" and "A viewer's token"). Every
// request of the router must be here: a new one fails the test until somebody has said who may make
// it.
const QMap<QString, int> &whoMayAsk()
{
    static const QMap<QString, int> table{
        {u"GET /healthz"_s, kEveryone},
        {u"POST /pair"_s, kEveryone},
        {u"POST /move"_s, kEveryone},
        {u"POST /events"_s, Watcher | Ui | Owner},
        {u"GET /stream"_s, Watcher | Ui | Owner | Secondary | Viewer},
        {u"PUT /following"_s, Ui | Owner | Viewer},
        {u"GET /notices"_s, Watcher | Ui | Owner | Viewer},
        {u"POST /notices/handled"_s, Ui | Owner | Viewer},
        {u"POST /notices/{id}/claim"_s, Watcher | Ui},
        {u"GET /activity"_s, Ui | Owner | Viewer},
        {u"GET /hours"_s, Ui | Owner | Viewer},
        {u"GET /sessions"_s, Ui | Owner | Viewer},
        {u"GET /sessions/{id}/history"_s, Ui | Owner | Viewer},
        {u"PUT /sessions/{id}/archived"_s, Ui | Owner | Viewer},
        {u"PUT /sessions/{id}/aside"_s, Ui | Owner | Viewer},
        {u"PUT /sessions/{id}/category"_s, Ui | Owner | Viewer},
        {u"GET /sessions/{id}"_s, Ui | Owner | Viewer},
        {u"GET /categories"_s, Ui | Owner | Viewer},
        {u"POST /categories"_s, Ui | Owner},
        {u"PUT /categories/order"_s, Ui | Owner},
        {u"PATCH /categories/{id}"_s, Ui | Owner},
        {u"DELETE /categories/{id}"_s, Ui | Owner},
        {u"GET /accounts"_s, Ui | Owner | Viewer},
        {u"PUT /accounts/{id}/name"_s, Ui | Owner},
        {u"GET /looks"_s, Ui | Owner | Viewer},
        {u"PUT /looks"_s, Ui | Owner | Viewer},
        {u"GET /usage"_s, Ui | Owner | Viewer},
        {u"POST /usage"_s, Watcher | Ui | Owner},
        {u"GET /attention"_s, Ui | Owner | Viewer},
        {u"PUT /sessions/{id}/attention"_s, Ui | Owner | Viewer},
        {u"PUT /sessions/{id}/switches"_s, Ui | Owner | Viewer},
        {u"PUT /projects/{project}/category"_s, Ui | Owner},
        {u"GET /machines"_s, Ui | Owner},
        {u"PUT /machines/this/collector"_s, Secondary},
        {u"POST /machines/this/secondary"_s, Ui},
        {u"DELETE /machines/this/secondary"_s, Ui},
        {u"PUT /machines/{id}/secondary"_s, Owner},
        {u"POST /machines/this/primary"_s, Secondary},
        {u"PUT /machines/{id}/primary"_s, Owner},
        {u"DELETE /machines/waiting/{id}"_s, Ui | Owner},
        {u"DELETE /machines/this"_s, Ui | Owner | Viewer},
        {u"DELETE /machines/{id}"_s, Ui | Owner},
        {u"GET /pairing"_s, Owner},
        {u"POST /pairing"_s, Owner},
        {u"DELETE /pairing"_s, Owner},
        {u"PUT /pairing/{id}"_s, Owner},
        {u"GET /forges"_s, Ui | Owner | Viewer},
        {u"GET /forges/access"_s, Ui | Owner | Viewer},
        {u"GET /forges/tokens"_s, Ui | Owner},
        {u"POST /forges/tokens"_s, Ui | Owner},
        {u"PUT /forges/tokens/{id}"_s, Ui | Owner},
        {u"DELETE /forges/tokens/{id}"_s, Ui | Owner},
        {u"GET /settings"_s, Ui | Owner | Secondary},
        {u"PUT /settings"_s, Ui | Owner},
        {u"GET /settings/own"_s, Owner},
        {u"PUT /settings/own"_s, Owner},
        {u"GET /marks"_s, Secondary},
        {u"POST /marks"_s, Secondary},
        {u"GET /successors"_s, Watcher | Ui | Owner},
        {u"GET /successors/machines"_s, Secondary},
    };
    return table;
}

// A path of the route that changes nothing that the others need: an ID that there is not.
QString samplePath(const QString &pattern)
{
    const qsizetype open = pattern.indexOf(u'{');
    if (open < 0)
        return pattern;
    const qsizetype close = pattern.indexOf(u'}', open);
    return pattern.first(open) + u"999/x"_s.first(pattern.sliced(open) == u"{id}"_s ? 3 : 5) +
           pattern.sliced(close + 1);
}

// Of the machine "desk", whose collector is a secondary of the test's collector.
const QByteArray kSecondaryToken = newToken(TokenKind::Collector);

// Of a phone.
const QByteArray kViewerToken = newToken(TokenKind::Viewer);

PairedMachine viewer(const QString &name, const QByteArray &token)
{
    PairedMachine viewer;
    viewer.name = name;
    viewer.viewerToken = TokenHash::of(token);
    return viewer;
}

// The answer, and for a stream what it said before it was closed.
struct Seen {
    int status = 0;
    QByteArray body;
    QString error; // the code
};

Seen ask(TestServer &server, const QByteArray &method, const QString &path, const QByteArray &token,
         const QByteArray &body)
{
    QNetworkRequest request = server.request(path);
    if (token.isEmpty())
        request.setRawHeader("Authorization", {});
    else
        request.setRawHeader("Authorization", "Bearer " + token);
    if (path != "/stream"_L1) {
        const TestServer::Answer answer = server.send(method, request, body);
        return {answer.status, QJsonDocument(answer.json).toJson(),
                answer.json.value("error"_L1).toString()};
    }
    // It never ends by itself: what counts is how it began.
    QNetworkAccessManager network;
    network.setProxy(QNetworkProxy::NoProxy);
    std::unique_ptr<QNetworkReply> reply(network.get(request));
    reply->ignoreSslErrors();
    QEventLoop loop;
    QByteArray read;
    QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(reply.get(), &QIODevice::readyRead, &loop, [&] {
        read += reply->readAll();
        if (read.contains("\n\n"))
            loop.quit();
    });
    QTimer::singleShot(30s, &loop, &QEventLoop::quit);
    loop.exec();
    read += reply->readAll();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    reply->abort();
    return {status, read, QJsonDocument::fromJson(read).object().value("error"_L1).toString()};
}

} // namespace

// Through every request of the router, with each kind of token (docs/protocol.md, "A secondary's
// token" and "A viewer's token").
void ApiTest::letsEachTokenDoItsPart()
{
    TestServer server;
    write(server, "{}");
    QCOMPARE(server.send("POST", u"/forges/tokens"_s, kGitHub).status, 201);
    server.machines.add({u"desk"_s, TokenHash::of("hrr_desk"), TokenHash::of("hru_desk"), false,
                         TokenHash::of(kSecondaryToken)});
    server.machines.add(viewer(u"phone"_s, kViewerToken));
    // Whoever says that it leaves is one more of its kind, as the others go on asking.
    server.machines.add(
        {u"attic"_s, TokenHash::of("hrr_attic"), TokenHash::of("hru_attic"), false});
    server.machines.add(viewer(u"tablet"_s, "hrv_tablet"));
    const QMap<int, QByteArray> leaving{{Ui, "hru_attic"}, {Viewer, "hrv_tablet"}};

    // The table here and the router's are the same.
    QSet<QString> routes;
    for (const ApiRoute &route : apiRoutes()) {
        const QString name = QString::fromLatin1(route.method) + u' ' + route.path;
        routes.insert(name);
        QVERIFY2(whoMayAsk().contains(name),
                 qPrintable(u"say in whoMayAsk() who may ask \"%1\""_s.arg(name)));
    }
    for (const QString &name : whoMayAsk().keys())
        QVERIFY2(routes.contains(name), qPrintable(u"the router has no \"%1\""_s.arg(name)));

    const QList<std::pair<Caller, QByteArray>> callers{{Nobody, {}},
                                                       {Watcher, kWatcherToken.toUtf8()},
                                                       {Ui, kToken.toUtf8()},
                                                       {Owner, kOwnerToken.toUtf8()},
                                                       {Secondary, kSecondaryToken},
                                                       {Viewer, kViewerToken}};
    int forgeTokensSeen = 0;
    int tokenHashesSeen = 0;
    for (const ApiRoute &route : apiRoutes()) {
        const QString name = QString::fromLatin1(route.method) + u' ' + route.path;
        const QString path = samplePath(route.path);
        const QByteArray body = route.path == "/events"_L1 ? QByteArray(R"({"events": []})")
                                : route.method == "GET" || route.method == "DELETE"
                                    ? QByteArray()
                                    : QByteArray("{}");
        for (const auto &[caller, token] : callers) {
            const bool leaves = name == "DELETE /machines/this"_L1 && leaving.contains(caller);
            const Seen seen =
                ask(server, route.method, path, leaves ? leaving.value(caller) : token, body);
            if (leaves)
                QCOMPARE(seen.status, 204);
            const QString what = u"%1 with the token of %2: %3 %4"_s.arg(name)
                                     .arg(caller)
                                     .arg(seen.status)
                                     .arg(QString::fromUtf8(seen.body.left(200)));
            if (whoMayAsk().value(name) & caller) {
                QVERIFY2(seen.status != 401 && seen.status != 403 && seen.status != 405 &&
                             seen.status != 0,
                         qPrintable(what));
            } else if (caller == Nobody) {
                QVERIFY2(seen.status == 401 && seen.error == "unauthorized"_L1, qPrintable(what));
            } else {
                QVERIFY2(seen.status == 403 && seen.error == "forbidden"_L1, qPrintable(what));
            }
            // No other token of a viewer's would do either: the router asks nothing else.
            QCOMPARE(mayCall(route.caller, {.view = true, .machine = 3}),
                     (whoMayAsk().value(name) & Viewer) != 0);
            // The tokens for GitHub and GitLab, in two answers alone.
            const bool hasForgeToken = seen.body.contains("SECRET-1");
            const bool mayHave =
                (name == "GET /settings"_L1 && caller == Secondary) ||
                (name == "GET /forges/access"_L1 && (caller & (Ui | Owner | Viewer)));
            QVERIFY2(hasForgeToken == mayHave, qPrintable(what));
            forgeTokensSeen += hasForgeToken ? 1 : 0;
            // The hashes of the machines' tokens, in one answer alone (docs/protocol.md, "Moving
            // to a new primary").
            const bool hasTokenHash = seen.body.contains("sha256:");
            const bool mayHaveHash = name == "GET /successors/machines"_L1 && caller == Secondary;
            QVERIFY2(hasTokenHash == mayHaveHash, qPrintable(what));
            tokenHashesSeen += hasTokenHash ? 1 : 0;
        }
    }
    QCOMPARE(forgeTokensSeen, 4);
    QCOMPARE(tokenHashesSeen, 1);
    // Nothing of it was changed by a viewer, but that one of them left.
    QCOMPARE(server.machines.list().size(), 3);
    QCOMPARE(ask(server, "GET", u"/sessions"_s, "hrv_tablet", {}).error, u"removed"_s);
}

// From "start" to "collect" (docs/protocol.md, "The messages"): a phone gets one token, of its own
// kind, by the same number and the same two yeses as a computer.
void ApiTest::pairsAViewer()
{
    TestServer server;
    const auto post = [&server](const QJsonObject &message) {
        return server.send("POST", QNetworkRequest(server.url(u"/pair"_s)),
                           QJsonDocument(message).toJson());
    };
    const qint64 revision = server.machines.successorsRevision();
    MachinePairing phone(u"phone"_s);
    QJsonObject start = phone.start();
    start.insert("secondary"_L1, true); // which is never offered
    QCOMPARE(asOwner(server, "POST", u"/pairing"_s).status, 200);
    for (const QJsonValue &kind : {QJsonValue("watch"_L1), QJsonValue("machine"_L1), QJsonValue(1),
                                   QJsonValue(""_L1), QJsonValue(QJsonValue::Null)}) {
        start.insert("kind"_L1, kind);
        const auto refused = post(start);
        QCOMPARE(refused.status, 400);
        QCOMPARE(refused.json["error"_L1].toString(), u"unknown_kind"_s);
    }
    QVERIFY(server.pairing.state().request.id.isEmpty());

    start.insert("kind"_L1, "viewer"_L1);
    const auto started = post(start);
    QCOMPARE(started.status, 200);
    const auto reveal = phone.reveal(started.json, TestServer::identity().fingerprint());
    QVERIFY(reveal);
    QCOMPARE(post(*reveal).status, 200);
    const QJsonValue request = asOwner(server, "GET", u"/pairing"_s).json["request"_L1];
    QCOMPARE(request["machine"_L1].toString(), u"phone"_s);
    QCOMPARE(request["kind"_L1].toString(), u"viewer"_s);
    QCOMPARE(request["number"_L1].toString(), phone.number()); // the digits stay
    QVERIFY(request["secondary"_L1].isUndefined());
    QCOMPARE(post(phone.collect()).status, 409); // and so does the owner's yes
    QCOMPARE(asOwner(server, "PUT", u"/pairing/"_s + request["id"_L1].toString(),
                     {{"allow"_L1, true}, {"secondary"_L1, true}})
                 .status,
             200);
    const QJsonObject collected = post(phone.collect()).json;
    QCOMPARE(collected.keys(), QStringList{u"viewer_token"_s});
    const QByteArray token = collected["viewer_token"_L1].toString().toLatin1();
    QCOMPARE(kindOfToken(token), TokenKind::Viewer);
    QCOMPARE(post(phone.collect()).json, collected); // a lost answer

    QCOMPARE(ask(server, "GET", u"/sessions"_s, token, {}).status, 200);
    QCOMPARE(ask(server, "GET", u"/healthz"_s, token, {}).status, 200);
    QVERIFY(!ask(server, "GET", u"/healthz"_s, token, {}).body.contains("successors"));
    const auto list =
        fromJsonArray<Machine>(server.get(u"/machines"_s).json["machines"_L1].toArray());
    QCOMPARE(list.size(), 2);
    QVERIFY(!list.first().isViewer);
    QVERIFY(list.last().isViewer && !list.last().isLocal && list.last().secondary.isEmpty());

    // It is in no list for a new primary, and changes none, and it cannot be made a secondary.
    QCOMPARE(server.machines.successorsRevision(), revision);
    server.machines.add({u"desk"_s, TokenHash::of("hrr_desk"), TokenHash::of("hru_desk"), false,
                         TokenHash::of(kSecondaryToken)});
    const Seen machines = ask(server, "GET", u"/successors/machines"_s, kSecondaryToken, {});
    QCOMPARE(machines.status, 200);
    QVERIFY(machines.body.contains("desk") && !machines.body.contains("phone"));
    const QString id = QString::number(list.last().id);
    for (const bool allow : {true, false}) {
        const auto made =
            asOwner(server, "PUT", u"/machines/"_s + id + u"/secondary"_s, {{"allow"_L1, allow}});
        QCOMPARE(made.status, 409);
        QVERIFY(made.json["message"_L1].toString().contains("viewer"_L1));
    }
    QCOMPARE(asOwner(server, "PUT", u"/machines/"_s + id + u"/primary"_s,
                     {{"allow"_L1, true}, {"then"_L1, "off"_L1}})
                 .status,
             404);

    // Removed as any other, and told so.
    QCOMPARE(server.send("DELETE", u"/machines/"_s + id).status, 204);
    QCOMPARE(ask(server, "GET", u"/healthz"_s, token, {}).error, u"removed"_s);
}

// What it may change, with bodies that would change something.
void ApiTest::letsAViewerChangeOnlyMarks()
{
    Script s(u"s1"_s);
    TestServer server;
    write(server, "{}");
    server.board->apply({s.turn(kNoon)});
    const Category work = server.board->addCategory(u"Work"_s, {});
    server.machines.add(viewer(u"phone"_s, kViewerToken));
    const qint64 notice = server.board->addNotice(question()).id;
    const auto send = [&server](const QByteArray &method, const QString &path,
                                const QJsonObject &body) {
        return ask(server, method, path, kViewerToken, QJsonDocument(body).toJson()).status;
    };
    QCOMPARE(send("PUT", u"/sessions/claude:s1/archived"_s, {{"archived"_L1, true}}), 204);
    QCOMPARE(send("PUT", u"/sessions/claude:s1/category"_s, {{"category"_L1, work.id}}), 204);
    QVERIFY(server.board->session(s.key()).archived);
    QCOMPARE(server.board->session(s.key()).category.name, u"Work"_s);

    Script other(u"s2"_s);
    QCOMPARE(send("POST", u"/events"_s, batch({other.turn(kNoon)})), 403);
    QCOMPARE(send("POST", claimPath(notice), {{"idle_ms"_L1, 0}}), 403);
    QCOMPARE(server.claims.claimants(notice), 0); // never the computer in use
    QCOMPARE(send("POST", u"/categories"_s, {{"name"_L1, "Home"_L1}}), 403);
    QCOMPARE(send("PUT", u"/projects/example/shop/category"_s, {{"category"_L1, work.id}}), 403);
    QCOMPARE(send("PUT", u"/settings"_s, {{"rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}}}}), 403);
    QCOMPARE(send("POST", u"/forges/tokens"_s, kGitHub), 403);
    QCOMPARE(send("DELETE", u"/machines/1"_s, {}), 403);
    QCOMPARE(send("DELETE", u"/machines/2"_s, {}), 403); // itself, but not by that name
    QCOMPARE(server.board->sessions(true).size(), 1);
    QCOMPARE(server.board->categories().categories.size(), 1);
    QCOMPARE(server.machines.list().size(), 2);
}

// docs/protocol.md, "A viewer's token": to a secondary it is another computer, and it hears of a
// new primary as any machine does.
void ApiTest::treatsAViewerAsAnotherComputer()
{
    const QByteArray forges =
        R"(, "forges": [{"host": "github.com", "kind": "github", "token": "SECRET-0"}])";
    {
        TestServer server(TestServer::secondary(forges, false));
        server.machines.add(viewer(u"phone"_s, kViewerToken));
        for (const QString &path :
             {u"/healthz"_s, u"/sessions"_s, u"/stream"_s, u"/forges/access"_s})
            QCOMPARE(ask(server, "GET", path, kViewerToken, {}).error, u"others_off"_s);
    }
    {
        TestServer server(TestServer::secondary(forges));
        server.machines.add(viewer(u"phone"_s, kViewerToken));
        QCOMPARE(ask(server, "GET", u"/sessions"_s, kViewerToken, {}).status, 200);
        const Seen seen = ask(server, "GET", u"/forges/access"_s, kViewerToken, {});
        QCOMPARE(seen.status, 403);
        QCOMPARE(seen.body, ask(server, "GET", u"/forges/access"_s, kToken.toUtf8(), {}).body);
        QVERIFY(!seen.body.contains("SECRET-0"));
    }
    TestServer server;
    server.machines.add(viewer(u"phone"_s, kViewerToken));
    server.machines.add({u"desk"_s, TokenHash::of("hrr_desk"), TokenHash::of("hru_desk"), false,
                         TokenHash::of(kSecondaryToken)});
    const Successor desk{u"Desk"_s, Fingerprint::ofPublicKey("desk")};
    QVERIFY(server.machines.nameCollector(3, desk));
    server.stepDown.ask(3, std::nullopt);
    server.stepDown.answer(3, true, StepDown::Then::Off);
    for (const QString &path : {u"/healthz"_s, u"/sessions"_s, u"/stream"_s, u"/forges/access"_s}) {
        const Seen seen = ask(server, "GET", path, kViewerToken, {});
        QCOMPARE(seen.status, 401);
        QCOMPARE(seen.error, u"moved"_s);
        QCOMPARE(Successor::fromJson(QJsonDocument::fromJson(seen.body)["primary"_L1]), desk);
    }
    // Removed counts more than moved.
    QVERIFY(server.machines.remove(2));
    QCOMPARE(ask(server, "GET", u"/sessions"_s, kViewerToken, {}).error, u"removed"_s);
}

// docs/protocol.md, "Handling a notice".
void ApiTest::takesWhatWasHandled()
{
    TestServer server;
    server.machines.add(viewer(u"phone"_s, kViewerToken));
    QList<qint64> ids;
    for (const QString &session : {u"claude:a"_s, u"claude:b"_s, u"claude:a"_s, u"claude:c"_s}) {
        Notice notice = question();
        notice.sessionId = session;
        ids.append(server.board->addNotice(notice).id);
    }
    QSignalSpy handled(&*server.board, &Board::noticesHandled);
    const auto post = [&server](const QJsonObject &body) {
        return server.send("POST", u"/notices/handled"_s, body).status;
    };
    QCOMPARE(post({{"notices"_L1, QJsonArray{ids[1]}}}), 204);
    QCOMPARE(handled.takeFirst().first().value<QList<qint64>>(), QList<qint64>{ids[1]});
    // The phone, with a session that was opened there.
    QCOMPARE(ask(server, "POST", u"/notices/handled"_s, kViewerToken, R"({"session": "claude:a"})")
                 .status,
             204);
    QCOMPARE(handled.takeFirst().first().value<QList<qint64>>(), (QList<qint64>{ids[0], ids[2]}));
    // What is handled, or gone, changes nothing.
    QCOMPARE(post({{"notices"_L1, QJsonArray{ids[1], 999}}}), 204);
    QCOMPARE(post({{"session"_L1, "claude:unknown"_L1}}), 204);
    QCOMPARE(handled.count(), 0);
    // Nobody gets them any more, and the newest ID stays.
    const QJsonObject left = server.get(u"/notices"_s).json;
    QCOMPARE(left["notices"_L1].toArray().size(), 1);
    QCOMPARE(left["notices"_L1][0]["id"_L1].toInteger(), ids[3]);
    QCOMPARE(left["newest"_L1].toInteger(), ids[3]);

    for (const QJsonObject &wrong :
         {QJsonObject{}, QJsonObject{{"notices"_L1, 1}},
          QJsonObject{{"notices"_L1, QJsonArray{"one"_L1}}},
          QJsonObject{{"notices"_L1, QJsonArray{0}}}, QJsonObject{{"session"_L1, 1}},
          QJsonObject{{"session"_L1, ""_L1}},
          QJsonObject{{"session"_L1, "claude:c"_L1}, {"notices"_L1, QJsonArray{ids[3]}}}})
        QCOMPARE(post(wrong), 400);
    QJsonArray many;
    for (int id = 1; id <= 201; ++id)
        many.append(id);
    QCOMPARE(post({{"notices"_L1, many}}), 400);
    QCOMPARE(handled.count(), 0);
}

// Those that its stream has (docs/collector.md, "Phones only when away"), and a computer all.
void ApiTest::givesAPhoneItsNotices()
{
    NoticeRules away;
    away.phones = NoticeRules::Phones::Away;
    TestServer server({}, QTimeZone::UTC, {}, 0, TestServer::identity(), away);
    server.machines.add(viewer(u"phone"_s, kViewerToken));
    QList<qint64> ids;
    for (int i = 0; i < 3; ++i)
        ids.append(server.board->addNotice(question()).id);
    server.board->decidePhones({{ids[0], true}, {ids[1], false}}); // and the last one not yet
    const auto asked = [&server](const QByteArray &token) {
        const QByteArray body = ask(server, "GET", u"/notices"_s, token, {}).body;
        const QJsonObject answer = QJsonDocument::fromJson(body).object();
        QList<qint64> notices;
        for (const QJsonValue &notice : answer["notices"_L1].toArray())
            notices.append(notice["id"_L1].toInteger());
        return std::pair{notices, answer["newest"_L1].toInteger()};
    };
    QCOMPARE(asked(kViewerToken), std::pair(QList{ids[0]}, ids[1]));
    QCOMPARE(asked(kToken.toUtf8()), std::pair(ids, ids[2]));
}

// docs/protocol.md, "Setting a session aside".
void ApiTest::setsASessionAside()
{
    TestServer server;
    server.machines.add(viewer(u"phone"_s, kViewerToken));
    Script s(u"s1"_s);
    server.board->apply({s.turn(kNoon), s.ask(kNoon + 1s, u"May I?"_s)});
    const QString path = u"/sessions/claude:s1/aside"_s;
    const auto session = [&server] { return server.get(u"/sessions/claude:s1"_s).json; };
    const auto put = [&](const QJsonObject &body) {
        return ask(server, "PUT", path, kViewerToken, QJsonDocument(body).toJson()).status;
    };
    const QString first = session()["wait"_L1].toString();
    QVERIFY(!first.isEmpty());
    QCOMPARE(session()["status"_L1]["kind"_L1].toString(), u"needs_you"_s);
    QCOMPARE(put({{"wait"_L1, first}}), 204);
    QCOMPARE(session()["status"_L1]["kind"_L1].toString(), u"set_aside"_s);
    QCOMPARE(session()["state"_L1].toString(), u"needs_input"_s);
    QCOMPARE(put({{"wait"_L1, QJsonValue::Null}}), 204);
    QCOMPARE(session()["status"_L1]["kind"_L1].toString(), u"needs_you"_s);

    // It asked something else before my click arrived.
    server.board->apply({s.tool(kNoon + 2s), s.ask(kNoon + 3s, u"And this?"_s)});
    const auto late = server.send("PUT", path, {{"wait"_L1, first}});
    QCOMPARE(late.status, 409);
    QCOMPARE(late.json["error"_L1].toString(), u"conflict"_s);
    QCOMPARE(session()["status"_L1]["kind"_L1].toString(), u"needs_you"_s);

    for (const QJsonObject &wrong : {QJsonObject{}, QJsonObject{{"wait"_L1, ""_L1}},
                                     QJsonObject{{"wait"_L1, 1}}, QJsonObject{{"wait"_L1, true}}})
        QCOMPARE(put(wrong), 400);
    QCOMPARE(server.send("PUT", u"/sessions/claude:x/aside"_s, {{"wait"_L1, first}}).status, 404);
}

// All of it from a phone, whose token may only do a few things.
void ApiTest::setsALevel()
{
    TestServer server;
    server.machines.add(viewer(u"phone"_s, kViewerToken));
    Script s(u"s1"_s);
    server.board->apply({s.turn(kNoon), s.ask(kNoon + 1s, u"May I?"_s)});
    const QString path = u"/sessions/claude:s1/attention"_s;
    const auto session = [&server] { return server.get(u"/sessions/claude:s1"_s).json; };
    const auto put = [&](const QJsonObject &body) {
        return ask(server, "PUT", path, kViewerToken, QJsonDocument(body).toJson()).status;
    };
    const Seen table = ask(server, "GET", u"/attention"_s, kViewerToken, {});
    QCOMPARE(table.status, 200);
    const QJsonObject choices = QJsonDocument::fromJson(table.body).object();
    QCOMPARE(choices["levels"_L1].toArray().size(), 4);
    QCOMPARE(choices["levels"_L1][0]["id"_L1].toString(), u"priority"_s);
    QCOMPARE(choices["levels"_L1][2].toObject().keys(),
             (QStringList{u"about"_s, u"icon"_s, u"id"_s, u"name"_s}));
    QCOMPARE(choices["levels"_L1][1]["default"_L1].toBool(), true);
    QCOMPARE(choices["switches"_L1].toArray().size(), 1);
    QCOMPARE(choices["switches"_L1][0]["id"_L1].toString(), u"ongoing"_s);
    QCOMPARE(choices["switches"_L1][0]["name"_L1].toString(), u"Ongoing"_s);

    QVERIFY(!session().contains("attention"_L1) && !session().contains("switches"_L1));
    QCOMPARE(put({{"level"_L1, "muted"_L1}, {"note"_L1, "The vendor"_L1}}), 204);
    QCOMPARE(session()["attention"_L1].toObject(),
             (QJsonObject{{"level"_L1, "muted"_L1},
                          {"note"_L1, "The vendor"_L1},
                          {"since"_L1, timeToText(server.board.time())},
                          {"counts"_L1, false},
                          {"dimmed"_L1, true}}));
    QCOMPARE(put({{"level"_L1, "on_hold"_L1}}), 204);
    QCOMPARE(session()["status"_L1]["kind"_L1].toString(), u"set_aside"_s);
    QCOMPARE(put({{"level"_L1, "normal"_L1}}), 204);
    QVERIFY(!session().contains("attention"_L1));

    for (const QJsonObject &wrong :
         {QJsonObject{}, QJsonObject{{"level"_L1, "loud"_L1}}, QJsonObject{{"level"_L1, 1}},
          QJsonObject{{"level"_L1, "muted"_L1}, {"note"_L1, 1}},
          QJsonObject{{"level"_L1, "muted"_L1}, {"note"_L1, QString(201, u'x')}},
          QJsonObject{{"level"_L1, "normal"_L1}, {"note"_L1, "Why"_L1}}})
        QCOMPARE(put(wrong), 400);
    QVERIFY(!session().contains("attention"_L1));
    QCOMPARE(
        server.send("PUT", u"/sessions/claude:x/attention"_s, {{"level"_L1, "muted"_L1}}).status,
        404);
}

void ApiTest::setsSwitches()
{
    TestServer server;
    server.machines.add(viewer(u"phone"_s, kViewerToken));
    Script s(u"s1"_s);
    server.board->apply({s.turn(kNoon)});
    const QString path = u"/sessions/claude:s1/switches"_s;
    const auto put = [&](const QJsonObject &body) {
        return ask(server, "PUT", path, kViewerToken, QJsonDocument(body).toJson()).status;
    };
    const auto switches = [&server] {
        return server.get(u"/sessions/claude:s1"_s).json.value("switches"_L1);
    };
    QCOMPARE(put({}), 204);
    QVERIFY(switches().isUndefined());
    QCOMPARE(put({{"ongoing"_L1, true}}), 204);
    QCOMPARE(switches(), QJsonValue(QJsonArray{u"ongoing"_s}));
    QCOMPARE(put({{"ongoing"_L1, false}, {"loud"_L1, true}}), 400); // none of them
    QCOMPARE(switches(), QJsonValue(QJsonArray{u"ongoing"_s}));
    QCOMPARE(put({{"ongoing"_L1, false}}), 204);
    QVERIFY(switches().isUndefined());
    QCOMPARE(put({{"loud"_L1, true}}), 400);
    QCOMPARE(put({{"loud"_L1, 1}}), 400);
    QCOMPARE(ask(server, "PUT", u"/sessions/claude:x/switches"_s, kViewerToken, "{}").status, 404);
}

// I have tapped it on the phone while the computers were still asking which of them shows it.
void ApiTest::aHandledNoticeIsNotClaimed()
{
    TestServer server;
    const qint64 id = server.board->addNotice(question()).id;
    QVERIFY(server.send("POST", claimPath(id), {{"idle_ms"_L1, 0}}).json.contains("wait_ms"_L1));
    server.board->handleNotices({id});
    QCOMPARE(server.send("POST", claimPath(id), {{"idle_ms"_L1, 0}}).json,
             (QJsonObject{{"show"_L1, false}}));
}

namespace
{

// The computers of "Home", which a collector that took its place copied while it was a secondary.
const SuccessorMachines::Machine kDesk{u"desk"_s, TokenHash::of("hrr_desk"),
                                       TokenHash::of("hru_desk"), false, true};
const SuccessorMachines::Machine kAttic{u"attic"_s, TokenHash::of("hrr_attic"),
                                        TokenHash::of("hru_attic")};
const SuccessorMachines::Machine kHome{u"home"_s, TokenHash::of("hrr_home"),
                                       TokenHash::of("hru_home"), true};
const SuccessorMachines::Machine kLaptop{u"laptop"_s, TokenHash::of("hrr_laptop"),
                                         TokenHash::of("hru_laptop")};

Fingerprint homeId()
{
    return *Fingerprint::fromString(kPrimaryFingerprint);
}

// A collector that took the place of "Home".
TestServer::Config replacingHome()
{
    return {R"({"replaces": {"name": "Home", "fingerprint": ")" + kPrimaryFingerprint.toLatin1() +
            R"(", "since": "2026-03-01T10:00:00.000Z"}})"};
}

void keepHomesMachines(Machines &machines)
{
    if (!machines.keepPrimaryMachines({7, {u"Home"_s, homeId()}, {kDesk, kAttic, kHome, kLaptop}}))
        qFatal("cannot keep the machines of Home");
}

QJsonObject move(const QByteArray &watcher, const QByteArray &ui, QChar key = u'1')
{
    return {{"version"_L1, 1},
            {"replaces"_L1, kPrimaryFingerprint},
            {"name"_L1, "my own name"_L1},
            {"reporter_token"_L1, QString::fromLatin1(watcher)},
            {"ui_token"_L1, QString::fromLatin1(ui)},
            {"key"_L1, QString(64, key)}};
}

// With no token: the old ones are the proof.
TestServer::Answer askToMove(TestServer &server, const QJsonObject &body)
{
    QNetworkRequest request = server.request(u"/move"_s);
    request.setRawHeader("Authorization", {});
    return server.send("POST", request, QJsonDocument(body).toJson());
}

QList<Machine> waitingIn(TestServer &server)
{
    return fromJsonArray<Machine>(server.get(u"/machines"_s).json["waiting"_L1].toArray());
}

} // namespace

// docs/protocol.md, "A computer moving".
void ApiTest::movesAComputerOfTheOldPrimary()
{
    // One that took no other's place says so, and moves nobody.
    {
        TestServer server;
        keepHomesMachines(server.machines);
        QVERIFY(!server.get(u"/healthz"_s).json.contains("replaces"_L1));
        const auto answer = askToMove(server, move("hrr_desk", "hru_desk"));
        QCOMPARE(answer.status, 404);
        QCOMPARE(answer.json["error"_L1].toString(), u"not_replacing"_s);
    }

    TestServer server(replacingHome());
    QCOMPARE(server.get(u"/healthz"_s).json["replaces"_L1].toObject(),
             (QJsonObject{{"name"_L1, "Home"_L1},
                          {"fingerprint"_L1, kPrimaryFingerprint},
                          {"since"_L1, "2026-03-01T10:00:00.000Z"_L1}}));
    // Before it has the list, nobody is known.
    auto answer = askToMove(server, move("hrr_desk", "hru_desk"));
    QCOMPARE(answer.status, 403);
    QCOMPARE(answer.json["error"_L1].toString(), u"not_known"_s);
    keepHomesMachines(server.machines);

    // Those that have not moved yet, with where they come from.
    QList<Machine> waiting = waitingIn(server);
    QCOMPARE(waiting.size(), 4);
    QCOMPARE(waiting.first().name, u"desk"_s);
    QCOMPARE(waiting.first().from, u"Home"_s);
    const auto paired =
        fromJsonArray<Machine>(server.get(u"/machines"_s).json["machines"_L1].toArray());
    QCOMPARE(paired.size(), 1); // only the machine of the tests

    // What is wrong with a move.
    QJsonObject body = move("hrr_desk", "hru_desk");
    body.remove("version"_L1);
    QCOMPARE(askToMove(server, body).status, 400);
    body.insert("version"_L1, 2);
    answer = askToMove(server, body);
    QCOMPARE(answer.status, 426);
    QCOMPARE(answer.json["error"_L1].toString(), u"protocol_version"_s);
    QCOMPARE(answer.json["version"_L1].toInt(), 1);
    body = move("hrr_desk", "hru_desk");
    body.insert("key"_L1, u"short"_s);
    QCOMPARE(askToMove(server, body).status, 400);
    body = move("hrr_desk", "hru_desk");
    body.insert("replaces"_L1, QString(64, u'b'));
    answer = askToMove(server, body);
    QCOMPARE(answer.status, 404);
    QCOMPARE(answer.json["error"_L1].toString(), u"not_replacing"_s);
    // Both tokens, of one machine.
    for (const auto &[watcher, ui] :
         {std::pair("hrr_desk", "hru_attic"), std::pair("hrr_desk", "hru_wrong"),
          std::pair("hrr_wrong", "hru_desk")}) {
        answer = askToMove(server, move(watcher, ui));
        QCOMPARE(answer.status, 403);
        QCOMPARE(answer.json["error"_L1].toString(), u"not_known"_s);
    }
    QCOMPARE(waitingIn(server).size(), 4);

    // A move: new tokens, under the name that Home knew it by.
    answer = askToMove(server, move("hrr_desk", "hru_desk"));
    QCOMPARE(answer.status, 200);
    const QByteArray watcher = answer.json["reporter_token"_L1].toString().toLatin1();
    const QByteArray ui = answer.json["ui_token"_L1].toString().toLatin1();
    QCOMPARE(kindOfToken(watcher), TokenKind::Watcher);
    QCOMPARE(kindOfToken(ui), TokenKind::Ui);
    QVERIFY(!answer.json.contains("collector_token"_L1)); // it did not ask
    const QJsonObject first = answer.json;
    QNetworkRequest asDesk = server.request(u"/machines"_s);
    asDesk.setRawHeader("Authorization", "Bearer " + ui);
    const auto list = server.send("GET", asDesk, {});
    QCOMPARE(list.status, 200);
    const QList<Machine> machines = fromJsonArray<Machine>(list.json["machines"_L1].toArray());
    const auto desk = std::ranges::find(machines, true, &Machine::isAsking);
    QVERIFY(desk != machines.end());
    QCOMPARE(desk->name, u"desk"_s);
    QNetworkRequest asDeskWatcher = server.request(u"/notices"_s);
    asDeskWatcher.setRawHeader("Authorization", "Bearer " + watcher);
    QCOMPARE(server.send("GET", asDeskWatcher, {}).status, 200);
    QCOMPARE(waitingIn(server).size(), 3);
    // The same key again: the answer may have been lost. Any other: once only.
    answer = askToMove(server, move("hrr_desk", "hru_desk"));
    QCOMPARE(answer.status, 200);
    QCOMPARE(answer.json, first);
    answer = askToMove(server, move("hrr_desk", "hru_desk", u'2'));
    QCOMPARE(answer.status, 409);
    QCOMPARE(answer.json["error"_L1].toString(), u"moved_already"_s);
    // A key of one machine is no key of another.
    answer = askToMove(server, move("hrr_attic", "hru_attic"));
    QCOMPARE(answer.status, 200);
    QVERIFY(answer.json != first);

    // A secondary only where Home's list says that it may be.
    body = move("hrr_laptop", "hru_laptop", u'3');
    body.insert("secondary"_L1, true);
    answer = askToMove(server, body);
    QCOMPARE(answer.status, 200);
    QVERIFY(!answer.json.contains("collector_token"_L1));

    // Home's own computer, which is paired here already as this collector's own.
    body = move("hrr_home", "hru_home", u'4');
    body.insert("secondary"_L1, true);
    body.insert("paired_ui_token"_L1, u"hru_wrong"_s);
    answer = askToMove(server, body);
    QCOMPARE(answer.status, 403);
    QCOMPARE(answer.json["error"_L1].toString(), u"not_known"_s);
    const qsizetype count = server.get(u"/machines"_s).json["machines"_L1].toArray().size();
    body.insert("paired_ui_token"_L1, kToken);
    answer = askToMove(server, body);
    QCOMPARE(answer.status, 200);
    QVERIFY(answer.json["paired_already"_L1].toBool());
    QVERIFY(!answer.json.contains("reporter_token"_L1));
    QCOMPARE(kindOfToken(answer.json["collector_token"_L1].toString().toLatin1()),
             TokenKind::Collector);
    QCOMPARE(server.get(u"/machines"_s).json["machines"_L1].toArray().size(), count);
    QVERIFY(waitingIn(server).isEmpty());
    QVERIFY(!server.get(u"/machines"_s).json.contains("waiting"_L1));
}

void ApiTest::givesTheSameMoveForTwoMinutes()
{
    TestServer server(replacingHome());
    keepHomesMachines(server.machines);
    auto now = std::chrono::steady_clock::now();
    MoveDesk desk(server.machines, [&now] { return now; });
    const auto replaces = CollectorConfig::Replaces{u"Home"_s, homeId(), {}};
    const auto first = desk.answer(move("hrr_desk", "hru_desk"), replaces);
    QCOMPARE(first.status, 200);
    now += MoveDesk::kSameAnswer;
    QCOMPARE(desk.answer(move("hrr_desk", "hru_desk"), replaces).body, first.body);
    now += std::chrono::seconds(1);
    QCOMPARE(desk.answer(move("hrr_desk", "hru_desk"), replaces).status, 409);
    // The owner removes one that has not moved; it cannot move then.
    const QList<Machine> waiting = waitingIn(server);
    const auto attic = std::ranges::find(waiting, u"attic"_s, &Machine::name);
    QVERIFY(attic != waiting.end());
    QCOMPARE(server.send("DELETE", u"/machines/waiting/%1"_s.arg(attic->id)).status, 204);
    QCOMPARE(server.send("DELETE", u"/machines/waiting/%1"_s.arg(attic->id)).status, 404);
    QCOMPARE(desk.answer(move("hrr_attic", "hru_attic"), replaces).status, 403);
}

void ApiTest::makesASecondaryWhenItsOwnerSaysSo()
{
    TestServer server;
    write(server, "{}");
    QCOMPARE(server.send("POST", u"/forges/tokens"_s, kGitHub).status, 201);
    const auto asSecondary = [&server](const QByteArray &token, const QString &path) {
        QNetworkRequest request = server.request(path);
        request.setRawHeader("Authorization", "Bearer " + token);
        return server.send("GET", request, {});
    };
    const auto secondaryOf = [&server] {
        return server.get(u"/machines"_s).json["machines"_L1][0]["secondary"_L1].toString();
    };

    // The machine asks, and asking again changes nothing.
    auto answer = server.send("POST", u"/machines/this/secondary"_s);
    QCOMPARE(answer.status, 200);
    QCOMPARE(answer.json, (QJsonObject{{"state"_L1, "asked"_L1}}));
    QCOMPARE(server.send("POST", u"/machines/this/secondary"_s).json, answer.json);
    QCOMPARE(secondaryOf(), u"asked"_s);
    // Nobody but the owner says yes.
    QCOMPARE(server.send("PUT", u"/machines/1/secondary"_s, {{"allow"_L1, true}}).status, 403);
    QCOMPARE(asOwner(server, "PUT", u"/machines/1/secondary"_s, {{"allow"_L1, 1}}).status, 400);
    QCOMPARE(asOwner(server, "PUT", u"/machines/9/secondary"_s, {{"allow"_L1, true}}).status, 404);
    answer = asOwner(server, "PUT", u"/machines/1/secondary"_s, {{"allow"_L1, true}});
    QCOMPARE(answer.status, 200);
    QCOMPARE(answer.json["name"_L1].toString(), u"laptop"_s);
    QCOMPARE(answer.json["secondary"_L1].toString(), u"allowed"_s);
    QCOMPARE(secondaryOf(), u"allowed"_s);

    // Its token, which reads the settings with the tokens for GitHub and GitLab.
    answer = server.send("POST", u"/machines/this/secondary"_s);
    QCOMPARE(answer.json["state"_L1].toString(), u"allowed"_s);
    const QByteArray first = answer.json["collector_token"_L1].toString().toLatin1();
    QCOMPARE(kindOfToken(first), TokenKind::Collector);
    answer = asSecondary(first, u"/settings"_s);
    QCOMPARE(answer.status, 200);
    QCOMPARE(answer.json["forges"_L1].toArray(), QJsonArray{kGitHub});
    QCOMPARE(answer.json["revision"_L1], server.get(u"/settings"_s).json["revision"_L1]);
    QVERIFY(!server.get(u"/settings"_s).json.contains("forges"_L1));
    QCOMPARE(asSecondary(first, u"/sessions"_s).status, 403);
    QCOMPARE(asSecondary(first, u"/healthz"_s).status, 200);

    // A new one in its place.
    const QByteArray second = server.send("POST", u"/machines/this/secondary"_s)
                                  .json["collector_token"_L1]
                                  .toString()
                                  .toLatin1();
    QVERIFY(second != first);
    QCOMPARE(asSecondary(first, u"/settings"_s).json["error"_L1].toString(), u"unauthorized"_s);
    QCOMPARE(asSecondary(second, u"/settings"_s).status, 200);

    // Taken back: it is told, and the machine's other tokens go on.
    answer = asOwner(server, "PUT", u"/machines/1/secondary"_s, {{"allow"_L1, false}});
    QCOMPARE(answer.status, 200);
    QVERIFY(!answer.json.contains("secondary"_L1));
    answer = asSecondary(second, u"/settings"_s);
    QCOMPARE(answer.status, 401);
    QCOMPARE(answer.json["error"_L1].toString(), u"revoked"_s);
    QCOMPARE(asSecondary(second, u"/healthz"_s).status, 401);
    QCOMPARE(server.get(u"/sessions"_s).status, 200);
    // A yes later does not make it work again.
    QCOMPARE(asOwner(server, "PUT", u"/machines/1/secondary"_s, {{"allow"_L1, true}}).status, 200);
    QCOMPARE(asSecondary(second, u"/settings"_s).json["error"_L1].toString(), u"revoked"_s);

    // Given up by the machine.
    const QByteArray third = server.send("POST", u"/machines/this/secondary"_s)
                                 .json["collector_token"_L1]
                                 .toString()
                                 .toLatin1();
    QCOMPARE(asSecondary(third, u"/settings"_s).status, 200);
    QCOMPARE(server.send("DELETE", u"/machines/this/secondary"_s).status, 204);
    QCOMPARE(asSecondary(third, u"/settings"_s).json["error"_L1].toString(), u"revoked"_s);
    QVERIFY(secondaryOf().isEmpty());
    QCOMPARE(server.send("POST", u"/machines/this/secondary"_s).json["state"_L1].toString(),
             u"asked"_s);

    // Removing the machine ends it too.
    QCOMPARE(asOwner(server, "PUT", u"/machines/1/secondary"_s, {{"allow"_L1, true}}).status, 200);
    const QByteArray fourth = server.send("POST", u"/machines/this/secondary"_s)
                                  .json["collector_token"_L1]
                                  .toString()
                                  .toLatin1();
    QVERIFY(server.machines.remove(1));
    answer = asSecondary(fourth, u"/settings"_s);
    QCOMPARE(answer.status, 401);
    QCOMPARE(answer.json["error"_L1].toString(), u"removed"_s);
    QCOMPARE(asSecondary(third, u"/settings"_s).json["error"_L1].toString(), u"removed"_s);
}

void ApiTest::givesASecondaryItsTokenWhenPairing()
{
    TestServer server;
    MachinePairing laptop(u"laptop"_s);
    laptop.setAsksSecondary(true);
    MachinePairing desk(u"desk"_s);
    const auto pair = [&server](MachinePairing &machine, bool secondary) {
        QCOMPARE(asOwner(server, "POST", u"/pairing"_s).status, 200);
        const auto started = server.send("POST", QNetworkRequest(server.url(u"/pair"_s)),
                                         QJsonDocument(machine.start()).toJson());
        QCOMPARE(started.status, 200);
        const auto reveal = machine.reveal(started.json, TestServer::identity().fingerprint());
        QVERIFY(reveal);
        QCOMPARE(server
                     .send("POST", QNetworkRequest(server.url(u"/pair"_s)),
                           QJsonDocument(*reveal).toJson())
                     .status,
                 200);
        const QJsonObject state = asOwner(server, "GET", u"/pairing"_s).json;
        const QString id = state["request"_L1]["id"_L1].toString();
        QCOMPARE(state["request"_L1]["secondary"_L1].toBool(), secondary);
        QCOMPARE(asOwner(server, "PUT", u"/pairing/"_s + id,
                         {{"allow"_L1, true}, {"secondary"_L1, "yes"_L1}})
                     .status,
                 400);
        QCOMPARE(asOwner(server, "PUT", u"/pairing/"_s + id,
                         {{"allow"_L1, true}, {"secondary"_L1, true}})
                     .status,
                 200);
    };
    const auto collect = [&server](const MachinePairing &machine) {
        return server
            .send("POST", QNetworkRequest(server.url(u"/pair"_s)),
                  QJsonDocument(machine.collect()).toJson())
            .json;
    };

    pair(laptop, true);
    const auto tokens = MachinePairing::tokensIn(collect(laptop));
    QVERIFY(tokens);
    QCOMPARE(kindOfToken(tokens->collector), TokenKind::Collector);
    QNetworkRequest request = server.request(u"/settings"_s);
    request.setRawHeader("Authorization", "Bearer " + tokens->collector);
    QCOMPARE(server.send("GET", request, {}).status, 200);
    QCOMPARE(server.machines.list().last().secondary, u"allowed"_s);

    // A tick for one that did not ask gives nothing.
    pair(desk, false);
    const auto other = MachinePairing::tokensIn(collect(desk));
    QVERIFY(other);
    QVERIFY(other->collector.isEmpty());
    QVERIFY(server.machines.list().last().secondary.isEmpty());
}

void ApiTest::isNeverCopiedFromASecondary()
{
    TestServer server(TestServer::secondary());
    server.machines.add({u"desk"_s, TokenHash::of("hrr_desk"), TokenHash::of("hru_desk"), false,
                         TokenHash::of(kSecondaryToken)});
    for (const QString &path :
         {u"/settings"_s, u"/stream"_s, u"/marks"_s, u"/successors/machines"_s}) {
        const Seen seen = ask(server, "GET", path, kSecondaryToken, {});
        QCOMPARE(seen.status, 409);
        QCOMPARE(seen.error, u"read_only"_s);
    }
    const Seen seen = ask(server, "POST", u"/marks"_s, kSecondaryToken, R"({"marks": []})");
    QCOMPARE(seen.status, 409);
    QCOMPARE(seen.error, u"read_only"_s);
    QCOMPARE(server.get(u"/settings"_s).status, 200);
}

// docs/one-app.md, "A secondary for other computers": the switch is off at first. The secondary
// listens on loopback alone then, so this stands for a way that still reaches it, such as a
// forwarded port.
void ApiTest::refusesOtherComputersWhileOff()
{
    TestServer server(TestServer::secondary({}, false));
    QVERIFY(!server.settings.running().takesOthers());

    // Its own computer, as ever.
    server.machines.add({u"this"_s, TokenHash::of("hrr_this"), TokenHash::of("hru_this"), true});
    QCOMPARE(ask(server, "GET", u"/sessions"_s, "hru_this", {}).status, 200);
    QCOMPARE(ask(server, "GET", u"/notices"_s, "hrr_this", {}).status, 200);
    QCOMPARE(asOwner(server, "GET", u"/sessions"_s).status, 200);
    QCOMPARE(server.send("GET", QNetworkRequest(server.url(u"/healthz"_s)), {}).status, 200);

    // Another computer finds nobody, and is not told that it was removed: its events wait.
    Script s(u"s1"_s);
    const QList<std::tuple<QByteArray, QString, QString, QByteArray>> asked{
        {"GET", u"/healthz"_s, kToken, {}},
        {"GET", u"/sessions"_s, kToken, {}},
        {"GET", u"/stream"_s, kToken, {}},
        {"GET", u"/notices"_s, kWatcherToken, {}},
        {"POST", u"/events"_s, kWatcherToken, QJsonDocument(batch({s.turn(kNoon)})).toJson()}};
    for (const auto &[method, path, token, body] : asked) {
        const Seen seen = ask(server, method, path, token.toUtf8(), body);
        QVERIFY2(seen.status == 503, qPrintable(path));
        QCOMPARE(seen.error, u"others_off"_s);
    }
    QVERIFY(server.board->sessions(true).isEmpty());
    QCOMPARE(server.machines.list().size(), 2); // the list stays

    // Nobody else pairs.
    const auto opened = asOwner(server, "POST", u"/pairing"_s);
    QCOMPARE(opened.status, 409);
    QVERIFY2(opened.json["message"_L1].toString().contains("other computers"_L1),
             qPrintable(opened.json["message"_L1].toString()));
    QVERIFY(!server.pairing.isOpen());
    MachinePairing desk(u"desk"_s);
    const auto started = server.send("POST", QNetworkRequest(server.url(u"/pair"_s)),
                                     QJsonDocument(desk.start()).toJson());
    QCOMPARE(started.status, 403);
    QCOMPARE(started.json["error"_L1].toString(), u"pairing_closed"_s);

    // The owner turns it on, which counts after a restart.
    auto own = asOwner(server, "GET", u"/settings/own"_s);
    QCOMPARE(own.json["other_computers"_L1], QJsonValue(false));
    QVERIFY(!own.json["restart"_L1].toBool());
    QVERIFY(!OwnSettings::fromJson(own.json).otherComputers);
    QCOMPARE(asOwner(server, "PUT", u"/settings/own"_s, {{"other_computers"_L1, "yes"_L1}}).status,
             400);
    QCOMPARE(server.send("PUT", u"/settings/own"_s, {{"other_computers"_L1, true}}).status, 503);
    own = asOwner(server, "PUT", u"/settings/own"_s, {{"other_computers"_L1, true}});
    QCOMPARE(own.status, 200);
    QVERIFY(OwnSettings::fromJson(own.json).otherComputers);
    QVERIFY(own.json["restart"_L1].toBool());
    QCOMPARE(fileOf(server)["other_computers"_L1], QJsonValue(true));
    QCOMPARE(fileOf(server)["role"_L1].toString(), u"secondary"_s);
    QCOMPARE(server.get(u"/sessions"_s).status, 503); // until then
}

// docs/one-app.md, "A secondary for other computers": while on, as a primary does.
void ApiTest::pairsOtherComputersWhileOn()
{
    TestServer server(TestServer::secondary());
    QVERIFY(server.settings.running().takesOthers());
    QCOMPARE(server.get(u"/sessions"_s).status, 200);
    QCOMPARE(ask(server, "GET", u"/notices"_s, kWatcherToken.toUtf8(), {}).status, 200);

    // With the number, as on a primary.
    QCOMPARE(asOwner(server, "POST", u"/pairing"_s).status, 200);
    MachinePairing desk(u"desk"_s);
    const auto started = server.send("POST", QNetworkRequest(server.url(u"/pair"_s)),
                                     QJsonDocument(desk.start()).toJson());
    QCOMPARE(started.status, 200);
    const auto reveal = desk.reveal(started.json, TestServer::identity().fingerprint());
    QVERIFY(reveal);
    QCOMPARE(
        server
            .send("POST", QNetworkRequest(server.url(u"/pair"_s)), QJsonDocument(*reveal).toJson())
            .status,
        200);
    const QJsonObject state = asOwner(server, "GET", u"/pairing"_s).json;
    QVERIFY(!state["request"_L1]["number"_L1].toString().isEmpty());
    const QString id = state["request"_L1]["id"_L1].toString();
    QCOMPARE(asOwner(server, "PUT", u"/pairing/"_s + id, {{"allow"_L1, true}}).status, 200);
    const auto tokens =
        MachinePairing::tokensIn(server
                                     .send("POST", QNetworkRequest(server.url(u"/pair"_s)),
                                           QJsonDocument(desk.collect()).toJson())
                                     .json);
    QVERIFY(tokens);
    QCOMPARE(server.machines.list().last().name, u"desk"_s);
    QCOMPARE(ask(server, "GET", u"/sessions"_s, tokens->ui, {}).status, 200);
    // Its settings stay read-only for them too.
    const Seen refused = ask(server, "POST", u"/categories"_s, tokens->ui,
                             QJsonDocument(QJsonObject{{"name"_L1, "Garden"_L1}}).toJson());
    QCOMPARE(refused.status, 409);
    QCOMPARE(refused.error, u"read_only"_s);

    // Turned off, the list stays.
    const auto own = asOwner(server, "PUT", u"/settings/own"_s, {{"other_computers"_L1, false}});
    QCOMPARE(own.status, 200);
    QVERIFY(own.json["restart"_L1].toBool());
    QCOMPARE(fileOf(server)["other_computers"_L1], QJsonValue(false));
    QCOMPARE(server.machines.list().size(), 2);
}

// docs/one-app.md, "A secondary for other computers": another computer sees and marks sessions on
// a secondary, but changes none of its settings. The copied ones nobody changes there, and its own
// and ntfy only its owner, as on any collector. This computer's UI is no different.
void ApiTest::letsOtherComputersChangeOnlyMarks()
{
    Script s(u"s1"_s);
    TestServer server(TestServer::secondary(
        R"(, "forges": [{"host": "github.com", "kind": "github", "token": "SECRET-0"}])"));
    server.board->apply({s.turn(kNoon)});
    const Category work = server.board->addCategory(u"Work"_s, {});
    QVERIFY(!server.machines.list().first().isLocal); // the test's machine
    server.machines.add({u"this"_s, TokenHash::of("hrr_this"), TokenHash::of("hru_this"), true});
    const QJsonObject rules{{"rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}}}};
    const QJsonObject ntfy{
        {"ntfy"_L1, QJsonObject{{"address"_L1, "https://ntfy.example/topic"_L1}}}};
    const auto bodyOf = [](const QJsonObject &json) { return QJsonDocument(json).toJson(); };

    for (const auto &caller : {std::pair{u"another computer's UI"_s, kToken.toUtf8()},
                               std::pair{u"this computer's UI"_s, QByteArray("hru_this")},
                               std::pair{u"the owner"_s, kOwnerToken.toUtf8()}}) {
        const QString who = caller.first;
        const QByteArray token = caller.second;
        const bool isOwner = token == kOwnerToken.toUtf8();
        const auto check = [who](const Seen &seen, int status, const QString &error = {}) {
            const QString what = u"%1: %2 %3"_s.arg(who)
                                     .arg(seen.status)
                                     .arg(QString::fromUtf8(seen.body.left(200)));
            QVERIFY2(seen.status == status, qPrintable(what));
            if (!error.isEmpty())
                QVERIFY2(seen.error == error, qPrintable(what));
        };

        // It reads them, with whose copy they are, and no token for GitHub or GitLab.
        Seen seen = ask(server, "GET", u"/settings"_s, token, {});
        check(seen, 200);
        const QJsonObject settings = QJsonDocument::fromJson(seen.body).object();
        QCOMPARE(settings["primary"_L1]["name"_L1].toString(), u"Home"_s);
        QVERIFY(!seen.body.contains("SECRET-0"));
        QVERIFY(!settings.contains("forges"_L1));
        check(ask(server, "GET", u"/forges/tokens"_s, token, {}), 200);

        // The copied ones: nobody.
        check(ask(server, "PUT", u"/settings"_s, token, bodyOf(rules)), 409, u"read_only"_s);
        check(ask(server, "POST", u"/categories"_s, token,
                  bodyOf(QJsonObject{{"name"_L1, "Garden"_L1}})),
              409, u"read_only"_s);
        check(ask(server, "DELETE", u"/forges/tokens/x"_s, token, {}), 409, u"read_only"_s);

        // ntfy and its own: its owner alone.
        const int ownerOnly = isOwner ? 200 : 403;
        check(ask(server, "PUT", u"/settings"_s, token, bodyOf(ntfy)), ownerOnly);
        check(ask(server, "GET", u"/settings/own"_s, token, {}), ownerOnly);
        check(ask(server, "PUT", u"/settings/own"_s, token,
                  bodyOf(QJsonObject{{"other_computers"_L1, true}})),
              ownerOnly);
        check(ask(server, "GET", u"/pairing"_s, token, {}), ownerOnly);

        // Marks: everybody.
        check(ask(server, "PUT", u"/sessions/claude:s1/archived"_s, token,
                  bodyOf(QJsonObject{{"archived"_L1, !isOwner}})),
              204);
        check(ask(server, "PUT", u"/sessions/claude:s1/category"_s, token,
                  bodyOf(QJsonObject{{"category"_L1, work.id}})),
              204);
        QCOMPARE(server.board->session(s.key()).archived, !isOwner);
    }
    QCOMPARE(server.board->session(s.key()).category.name, u"Work"_s);
    QCOMPARE(sharedOf(server.get(u"/settings"_s).json).rules.stuck, Rules().stuck);
    QCOMPARE(server.board->categories().categories.size(), 1);
}

// A secondary is never copied from (docs/one-app.md, "Primary and secondary"): none of its
// machines gets the token of a secondary from it, however it asks.
void ApiTest::makesNoSecondaryOfASecondary()
{
    TestServer server(TestServer::secondary());
    server.machines.add({u"this"_s, TokenHash::of("hrr_this"), TokenHash::of("hru_this"), true});
    for (const QByteArray &token : {kToken.toUtf8(), QByteArray("hru_this")}) {
        const Seen seen = ask(server, "POST", u"/machines/this/secondary"_s, token, {});
        QCOMPARE(seen.status, 409);
        QCOMPARE(seen.error, u"read_only"_s);
        QVERIFY2(seen.body.contains("never copied from"), seen.body.constData());
        QVERIFY2(seen.body.contains("\"Home\""), seen.body.constData());
        // Giving it up is harmless.
        QCOMPARE(ask(server, "DELETE", u"/machines/this/secondary"_s, token, {}).status, 204);
    }
    const auto secondaryOf = [&server] { return server.machines.list().first().secondary; };
    QVERIFY(secondaryOf().isEmpty());
    const auto refused = asOwner(server, "PUT", u"/machines/1/secondary"_s, {{"allow"_L1, true}});
    QCOMPARE(refused.status, 409);
    QCOMPARE(refused.json["error"_L1].toString(), u"read_only"_s);
    QCOMPARE(refused.json["primary"_L1]["name"_L1].toString(), u"Home"_s);
    QVERIFY(secondaryOf().isEmpty());
    QCOMPARE(asOwner(server, "PUT", u"/machines/1/secondary"_s, {{"allow"_L1, false}}).status, 200);

    // A machine that asks when pairing is paired as any other, and its owner sees no tick.
    QCOMPARE(asOwner(server, "POST", u"/pairing"_s).status, 200);
    MachinePairing desk(u"desk"_s);
    desk.setAsksSecondary(true);
    const auto started = server.send("POST", QNetworkRequest(server.url(u"/pair"_s)),
                                     QJsonDocument(desk.start()).toJson());
    QCOMPARE(started.status, 200);
    const auto reveal = desk.reveal(started.json, TestServer::identity().fingerprint());
    QVERIFY(reveal);
    QCOMPARE(
        server
            .send("POST", QNetworkRequest(server.url(u"/pair"_s)), QJsonDocument(*reveal).toJson())
            .status,
        200);
    QVERIFY(server.pairing.state().request.asksSecondary); // it did ask
    const QJsonObject state = asOwner(server, "GET", u"/pairing"_s).json;
    QVERIFY(!state["request"_L1]["secondary"_L1].toBool());
    const QString id = state["request"_L1]["id"_L1].toString();
    QCOMPARE(
        asOwner(server, "PUT", u"/pairing/"_s + id, {{"allow"_L1, true}, {"secondary"_L1, true}})
            .status,
        200);
    const auto tokens =
        MachinePairing::tokensIn(server
                                     .send("POST", QNetworkRequest(server.url(u"/pair"_s)),
                                           QJsonDocument(desk.collect()).toJson())
                                     .json);
    QVERIFY(tokens);
    QVERIFY(!tokens->ui.isEmpty());
    QVERIFY(tokens->collector.isEmpty());
    QCOMPARE(server.machines.list().last().name, u"desk"_s);
    QVERIFY(server.machines.list().last().secondary.isEmpty());
}

// A primary takes other computers wherever it listens: the switch is a secondary's alone.
void ApiTest::keepsTheSwitchForASecondary()
{
    TestServer primary;
    QVERIFY(primary.settings.running().takesOthers());
    QVERIFY(!asOwner(primary, "GET", u"/settings/own"_s).json.contains("other_computers"_L1));
    const auto refused =
        asOwner(primary, "PUT", u"/settings/own"_s, {{"other_computers"_L1, true}});
    QCOMPARE(refused.status, 409);
    QVERIFY2(refused.json["message"_L1].toString().contains("secondary"_L1),
             qPrintable(refused.json["message"_L1].toString()));
    QVERIFY(!fileOf(primary).contains("other_computers"_L1));
    QCOMPARE(asOwner(primary, "PUT", u"/settings/own"_s, {{"other_computers"_L1, false}}).status,
             200);
    QVERIFY(!fileOf(primary).contains("other_computers"_L1));
}

// GET and POST /marks (docs/protocol.md, "Marks"), for the sessions of the secondary's computer.
void ApiTest::tradesMarksWithASecondary()
{
    TestServer server;
    server.machines.add({u"desk"_s, TokenHash::of("hrr_desk"), TokenHash::of("hru_desk"), false,
                         TokenHash::of(kSecondaryToken)});
    Script laptop(u"s1"_s);
    Script desk(u"s2"_s);
    Event onDesk = desk.turn(kNoon);
    onDesk.machine = u"desk"_s;
    server.board->apply({laptop.turn(kNoon), onDesk});
    server.board.setTime(kNoon + 1min);
    QCOMPARE(server.send("PUT", u"/sessions/claude:s1/archived"_s, {{"archived"_L1, true}}).status,
             204);
    QCOMPARE(server.send("PUT", u"/sessions/claude:s2/category"_s, {{"category"_L1, 0}}).status,
             204);
    const auto asSecondary = [&server](const QByteArray &method, const QString &path,
                                       const QJsonObject &body) {
        QNetworkRequest request = server.request(path);
        request.setRawHeader("Authorization", "Bearer " + kSecondaryToken);
        return server.send(method, request,
                           body.isEmpty() ? QByteArray() : QJsonDocument(body).toJson());
    };

    // Only the desk's own.
    auto answer = asSecondary("GET", u"/marks"_s, {});
    QCOMPARE(answer.status, 200);
    const QJsonObject mark{
        {"session"_L1, "claude:s2"_L1}, {"category"_L1, 0}, {"at"_L1, timeToText(kNoon + 1min)}};
    const QJsonArray kinds{"archived"_L1, "category"_L1, "attention"_L1, "switch"_L1};
    QCOMPARE(answer.json,
             (QJsonObject{{"marks"_L1, QJsonArray{mark}}, {"newest"_L1, 2}, {"kinds"_L1, kinds}}));
    answer = asSecondary("GET", u"/marks?since=2"_s, {});
    QCOMPARE(answer.json,
             (QJsonObject{{"marks"_L1, QJsonArray()}, {"newest"_L1, 2}, {"kinds"_L1, kinds}}));
    QCOMPARE(asSecondary("GET", u"/marks?since=x"_s, {}).status, 400);

    // A later one counts, in one entry with both kinds; the laptop's are not the desk's to change.
    const QJsonArray marks{QJsonObject{{"session"_L1, "claude:s2"_L1},
                                       {"archived"_L1, true},
                                       {"category"_L1, QJsonValue()},
                                       {"at"_L1, timeToText(kNoon + 2min)}},
                           QJsonObject{{"session"_L1, "claude:s1"_L1},
                                       {"archived"_L1, false},
                                       {"at"_L1, timeToText(kNoon + 2min)}},
                           QJsonObject{{"session"_L1, "claude:s9"_L1},
                                       {"archived"_L1, true},
                                       {"at"_L1, timeToText(kNoon + 2min)}}};
    answer = asSecondary("POST", u"/marks"_s, {{"marks"_L1, marks}});
    QCOMPARE(answer.status, 200);
    QCOMPARE(answer.json, (QJsonObject{{"unknown"_L1, QJsonArray{"claude:s9"_L1}}}));
    QVERIFY(server.board->session(desk.key()).archived);
    QCOMPARE(server.board->session(desk.key()).category.source, SessionCategory::Source::None);
    QVERIFY(server.board->session(laptop.key()).archived);
    answer = asSecondary("GET", u"/marks?since=2"_s, {});
    QCOMPARE(answer.json["newest"_L1].toInteger(), 3);
    QCOMPARE(answer.json["marks"_L1].toArray().size(), 2);

    // A malformed one changes nothing.
    for (const QJsonValue &wrong :
         {QJsonValue(QJsonObject{{"session"_L1, "claude:s2"_L1}, {"archived"_L1, false}}),
          QJsonValue(QJsonObject{{"session"_L1, "claude:s2"_L1}, {"at"_L1, timeToText(kNoon)}}),
          QJsonValue(QJsonObject{{"session"_L1, "claude:s2"_L1},
                                 {"category"_L1, "Work"_L1},
                                 {"at"_L1, timeToText(kNoon)}}),
          QJsonValue(QJsonObject{{"archived"_L1, false}, {"at"_L1, timeToText(kNoon)}}),
          QJsonValue(QJsonObject{{"session"_L1, "claude:s2"_L1},
                                 {"attention"_L1, QJsonObject{{"level"_L1, "muted"_L1}}},
                                 {"at"_L1, timeToText(kNoon)}}),
          QJsonValue(QJsonObject{{"session"_L1, "claude:s2"_L1},
                                 {"attention"_L1, QJsonObject{{"since"_L1, timeToText(kNoon)}}},
                                 {"at"_L1, timeToText(kNoon)}}),
          QJsonValue(QJsonObject{{"session"_L1, "claude:s2"_L1},
                                 {"switch"_L1, QJsonObject{{"id"_L1, "ongoing"_L1}}},
                                 {"at"_L1, timeToText(kNoon)}})}) {
        answer = asSecondary("POST", u"/marks"_s, {{"marks"_L1, QJsonArray{marks.at(0), wrong}}});
        QCOMPARE(answer.status, 400);
    }
    QCOMPARE(asSecondary("POST", u"/marks"_s, {{"marks"_L1, 1}}).status, 400);
    QCOMPARE(asSecondary("GET", u"/marks?since=0"_s, {}).json["newest"_L1].toInteger(), 3);
}

// An older secondary refuses a kind that it does not know, and with it all the others: so it gets
// only those that it names, or that there were when none named any.
void ApiTest::givesASecondaryTheMarksThatItTakes()
{
    TestServer server;
    server.machines.add({u"laptop"_s, TokenHash::of("hrr_laptop"), TokenHash::of("hru_laptop"),
                         false, TokenHash::of(kSecondaryToken)});
    Script s(u"s1"_s);
    server.board->apply({s.turn(kNoon)});
    const auto asSecondary = [&server](const QByteArray &method, const QString &path,
                                       const QByteArray &body = {}) {
        QNetworkRequest request = server.request(path);
        request.setRawHeader("Authorization", "Bearer " + kSecondaryToken);
        return server.send(method, request, body);
    };
    const QByteArray body =
        QJsonDocument(
            QJsonObject{{"marks"_L1,
                         QJsonArray{QJsonObject{
                             {"session"_L1, "claude:s1"_L1},
                             {"at"_L1, timeToText(kNoon + 1min)},
                             {"archived"_L1, true},
                             {"attention"_L1, QJsonObject{{"level"_L1, "on_hold"_L1},
                                                          {"note"_L1, "The vendor"_L1},
                                                          {"since"_L1, timeToText(kNoon + 1min)}}},
                             {"switch"_L1,
                              QJsonObject{{"id"_L1, "of_a_newer_one"_L1}, {"on"_L1, true}}}}}}})
            .toJson();
    const auto answer = asSecondary("POST", u"/marks"_s, body);
    QCOMPARE(answer.status, 200);
    QCOMPARE(answer.json, (QJsonObject{{"unknown"_L1, QJsonArray()}}));
    const Session session = server.board->session(s.key());
    QVERIFY(session.archived && session.switches.isEmpty());
    QCOMPARE(session.attention->level, u"on_hold"_s);
    QCOMPARE(session.attention->note, u"The vendor"_s);

    const auto kindsIn = [&](const QString &path) {
        QStringList kinds;
        for (const QJsonValue &mark : asSecondary("GET", path).json["marks"_L1].toArray()) {
            for (const QString &key : mark.toObject().keys()) {
                if (key != "session"_L1 && key != "at"_L1)
                    kinds.append(key);
            }
        }
        return kinds;
    };
    QCOMPARE(kindsIn(u"/marks"_s), QStringList{u"archived"_s});
    QCOMPARE(kindsIn(u"/marks?since=0&kinds=switch,of_a_newer_one"_s), QStringList{u"switch"_s});
    QCOMPARE(kindsIn(u"/marks?kinds=archived,category,attention,switch"_s),
             (QStringList{u"archived"_s, u"attention"_s, u"switch"_s}));
}

namespace
{

TestServer::Answer withToken(TestServer &server, const QByteArray &token, const QByteArray &method,
                             const QString &path, const QJsonObject &body = {})
{
    QNetworkRequest request = server.request(path);
    request.setRawHeader("Authorization", "Bearer " + token);
    return server.send(method, request,
                       body.isEmpty() ? QByteArray() : QJsonDocument(body).toJson());
}

const Fingerprint kLaptopKey = Fingerprint::ofPublicKey("laptop's collector");

QJsonObject laptopCollector()
{
    return {{"name"_L1, "Laptop"_L1}, {"fingerprint"_L1, kLaptopKey.toString()}};
}

} // namespace

// docs/protocol.md, "Moving to a new primary": the secondaries for every computer, the machines for
// the secondaries, and one revision of both that grows with each change.
void ApiTest::preparesItsSuccessors()
{
    TestServer server;
    const auto revision = [&server] {
        return server.get(u"/successors"_s).json["revision"_L1].toInteger();
    };
    const auto health = [&server](const QByteArray &token) {
        return withToken(server, token, "GET", u"/healthz"_s).json;
    };
    const auto successors = [&server] {
        return Successors::fromJson(server.get(u"/successors"_s).json).value_or(Successors());
    };
    // The machine of the tests was paired.
    const qint64 first = revision();
    QVERIFY(first > 0);
    QVERIFY(successors().successors.isEmpty());
    QCOMPARE(health(kToken.toUtf8())["successors"_L1].toInteger(), first);
    QCOMPARE(health(kWatcherToken.toUtf8())["successors"_L1].toInteger(), first);
    QVERIFY(!server.send("GET", QNetworkRequest(server.url(u"/healthz"_s)), {})
                 .json.contains("successors"_L1));

    // It may be a secondary: the machines say so, the successors not yet.
    QVERIFY(server.machines.allowSecondary(1, true));
    const QByteArray token = server.machines.askSecondary(1)->token;
    const qint64 allowed = revision();
    QVERIFY(allowed > first);
    QVERIFY(successors().successors.isEmpty());
    QVERIFY(!health(token).contains("successors"_L1)); // its token asks nothing of them

    // Its collector names itself: now it is one.
    QCOMPARE(
        withToken(server, token, "PUT", u"/machines/this/collector"_s, laptopCollector()).status,
        204);
    const qint64 named = revision();
    QVERIFY(named > allowed);
    QCOMPARE(successors().successors, (QList<Successor>{{u"Laptop"_s, kLaptopKey}}));
    QCOMPARE(health(kWatcherToken.toUtf8())["successors"_L1].toInteger(), named);
    // Again the same changes nothing.
    QCOMPARE(
        withToken(server, token, "PUT", u"/machines/this/collector"_s, laptopCollector()).status,
        204);
    QCOMPARE(revision(), named);
    for (const QJsonObject &wrong :
         {QJsonObject{{"name"_L1, "Laptop"_L1}},
          QJsonObject{{"name"_L1, "Lap\ntop"_L1}, {"fingerprint"_L1, kLaptopKey.toString()}},
          QJsonObject{{"name"_L1, "Laptop"_L1}, {"fingerprint"_L1, "AB"_L1}}}) {
        QCOMPARE(withToken(server, token, "PUT", u"/machines/this/collector"_s, wrong).status, 400);
    }
    QCOMPARE(revision(), named);

    // The machines, with the hashes of their tokens, but not of a secondary's own.
    auto answer = withToken(server, token, "GET", u"/successors/machines"_s);
    QCOMPARE(answer.status, 200);
    auto machines = SuccessorMachines::fromJson(answer.json);
    QVERIFY(machines);
    QCOMPARE(machines->revision, named);
    QCOMPARE(machines->primary, (Successor{u"Home"_s, TestServer::identity().fingerprint()}));
    QCOMPARE(machines->machines,
             (QList<SuccessorMachines::Machine>{{u"laptop"_s, TokenHash::of(kWatcherToken.toUtf8()),
                                                 TokenHash::of(kToken.toUtf8()), false, true,
                                                 Successor{u"Laptop"_s, kLaptopKey}}}));
    QVERIFY(
        !QJsonDocument(answer.json).toJson().contains(TokenHash::of(token).toString().toLatin1()));

    // A new token in place of its own changes neither list.
    const QByteArray newer = server.machines.askSecondary(1)->token;
    QCOMPARE(revision(), named);
    QCOMPARE(successors().successors.size(), 1);

    // Another machine paired.
    server.machines.add({u"desk"_s, TokenHash::of("hrr_desk"), TokenHash::of("hru_desk"), false});
    const qint64 paired = revision();
    QVERIFY(paired > named);
    answer = withToken(server, newer, "GET", u"/successors/machines"_s);
    QCOMPARE(answer.json["machines"_L1].toArray().size(), 2);
    QCOMPARE(answer.json["machines"_L1][1]["name"_L1].toString(), u"desk"_s);
    QVERIFY(!answer.json["machines"_L1][1].toObject().contains("collector"_L1));

    // A last-heard time changes nothing.
    QCOMPARE(withToken(server, "hrr_desk", "GET", u"/notices"_s).status, 200);
    QCOMPARE(revision(), paired);

    // Taken back: it leaves the successors at once, and its collector is forgotten.
    QVERIFY(server.machines.allowSecondary(1, false));
    const qint64 takenBack = revision();
    QVERIFY(takenBack > paired);
    QVERIFY(successors().successors.isEmpty());
    QCOMPARE(withToken(server, newer, "GET", u"/successors/machines"_s).json["error"_L1].toString(),
             u"revoked"_s);
    QVERIFY(server.machines.allowSecondary(1, true));
    const QByteArray again = server.machines.askSecondary(1)->token;
    answer = withToken(server, again, "GET", u"/successors/machines"_s);
    QVERIFY(!answer.json["machines"_L1][0].toObject().contains("collector"_L1));
    QVERIFY(successors().successors.isEmpty());

    // A removed machine leaves the list.
    QVERIFY(server.machines.remove(2));
    QVERIFY(revision() > takenBack);
    answer = withToken(server, again, "GET", u"/successors/machines"_s);
    QCOMPARE(answer.json["machines"_L1].toArray().size(), 1);
}

// Only a primary has successors (docs/protocol.md, "Moving to a new primary").
void ApiTest::hasNoSuccessorsAsASecondary()
{
    TestServer server(TestServer::secondary());
    server.machines.add({u"desk"_s, TokenHash::of("hrr_desk"), TokenHash::of("hru_desk"), false,
                         TokenHash::of(kSecondaryToken)});
    QVERIFY(server.machines.nameCollector(2, {u"Desk"_s, kLaptopKey}));
    QCOMPARE(server.machines.successors().successors.size(), 1);
    const auto answer = server.get(u"/successors"_s);
    QCOMPARE(answer.status, 200);
    QCOMPARE(answer.json["revision"_L1].toInteger(), server.machines.successorsRevision());
    QCOMPARE(answer.json["successors"_L1].toArray(), QJsonArray());
    const Seen seen = ask(server, "PUT", u"/machines/this/collector"_s, kSecondaryToken,
                          QJsonDocument(laptopCollector()).toJson());
    QCOMPARE(seen.status, 409);
    QCOMPARE(seen.error, u"read_only"_s);
}

QTEST_GUILESS_MAIN(ApiTest)
#include "tst_api.moc"
