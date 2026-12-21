// A primary that took the place of another one while that one was away tells it when it is back
// (docs/protocol.md, "Stepping down"): the old primary is the collector's API in this process.
#include "TestServer.h"
#include "collector/ReplacedPrimary.h"
#include "paired/PairedList.h"
#include "platform/core/PrivateFiles.h"
#include "support/TestFolder.h"
#include "support/Wait.h"

#include <QJsonArray>

#include <chrono>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

constexpr int kLongMs = 30000;

const Fingerprint kLaptopKey = Fingerprint::ofPublicKey("laptop's collector");

ReplacedPrimary::Timing quick()
{
    ReplacedPrimary::Timing timing;
    timing.link.lookEvery = 2s;
    timing.link.firstPause = 100ms;
    timing.link.lastPause = 300ms;
    timing.link.searchFor = 100ms;
    timing.link.lookAtFiles = 100ms;
    timing.askEvery = 100ms;
    timing.answerLimit = 10s;
    return timing;
}

// Makes the machine of the tests a secondary of `home` whose collector has named itself, and gives
// its token.
QByteArray secondaryToken(TestServer &home, const QString &name = u"Laptop"_s,
                          const Fingerprint &key = kLaptopKey)
{
    if (!home.machines.allowSecondary(1, true))
        return {};
    const QByteArray token = home.machines.askSecondary(1)->token;
    QNetworkRequest request = home.request(u"/machines/this/collector"_s);
    request.setRawHeader("Authorization", "Bearer " + token);
    const auto named = home.send(
        "PUT", request,
        QJsonDocument(QJsonObject{{"name"_L1, name}, {"fingerprint"_L1, key.toString()}}).toJson());
    return named.status == 204 ? token : QByteArray();
}

// The laptop's computer, whose list of collectors has the old primary.
class Laptop
{
public:
    Laptop(const TestServer &home, const QByteArray &token)
    {
        QString error;
        if (!ensurePrivateFolder(m_paths.dataFolder(App::Reporter), &error))
            qFatal("%s", qPrintable(error));
        KnownCollector known;
        known.id = TestServer::identity().fingerprint();
        known.name = u"Home"_s;
        known.reporterToken = "reporter-token";
        known.uiToken = "ui-token";
        known.collectorToken = token;
        known.last = HostPort{u"127.0.0.1"_s, home.server.port()};
        if (!PairedList(m_paths).change([&known](PairedList::Content &list) { list.add(known); },
                                        &error))
            qFatal("cannot write the list: %s", qPrintable(error));
    }

    bool giveToken(const QByteArray &token) const
    {
        QString error;
        return PairedList(m_paths).change(
            [&token](PairedList::Content &list) {
                for (KnownCollector &known : list.collectors)
                    known.collectorToken = token;
            },
            &error);
    }

    // It took the place of Home then.
    std::unique_ptr<ReplacedPrimary> replacing(Time since, Time now)
    {
        CollectorConfig::Replacement replaces;
        replaces.name = u"Home"_s;
        replaces.fingerprint = TestServer::identity().fingerprint();
        replaces.since = since;
        return std::make_unique<ReplacedPrimary>(
            m_paths, replaces, kLaptopKey, [now] { return now; }, quick());
    }

private:
    const TestFolder m_folder;
    const AppPaths m_paths{m_folder.path()};
};

QString stepDownOf(TestServer &home, qint64 machine)
{
    QNetworkRequest request = home.request(u"/machines"_s);
    request.setRawHeader("Authorization", "Bearer " + kOwnerToken.toUtf8());
    const QJsonArray machines = home.send("GET", request, {}).json["machines"_L1].toArray();
    for (const QJsonValue &one : machines) {
        if (one["id"_L1].toInteger() == machine)
            return one["step_down"_L1].toString();
    }
    return u"no such machine"_s;
}

} // namespace

class ReplacedPrimaryTest : public QObject
{
    Q_OBJECT

private slots:
    void tellsTheOldPrimaryWhenItIsBack();
    void waitsForAToken();
    void hearsThatAnotherOneIsFirst();
    void endsWhenItsTokenIsTakenBack();
    void looksNoMoreAfterThirtyDays();
};

void ReplacedPrimaryTest::tellsTheOldPrimaryWhenItIsBack()
{
    TestServer home;
    home.machines.add({u"home"_s, TokenHash::of("hrr_home"), TokenHash::of("hru_home"), true});
    const QByteArray token = secondaryToken(home);
    QVERIFY(!token.isEmpty());
    Laptop laptop(home, token);
    const Time since = home.board.time() - std::chrono::days(2);
    auto replaced = laptop.replacing(since, home.board.time());
    replaced->start();
    QTRY_COMPARE_WITH_TIMEOUT(replaced->state(), ReplacedPrimary::State::Asked, kLongMs);
    QCOMPARE(stepDownOf(home, 1), u"took_place"_s);
    QCOMPARE(home.stepDown.status()["questions"_L1][0]["since"_L1].toString(), timeToText(since));
    QCOMPARE(replaced->status()["state"_L1].toString(), u"asked"_s);

    // Its owner answers: it is told, and stops.
    home.stepDown.answer(1, true, StepDown::Then::Secondary);
    QTRY_COMPARE_WITH_TIMEOUT(replaced->state(), ReplacedPrimary::State::Told, kLongMs);
    QCOMPARE(replaced->status()["state"_L1].toString(), u"told"_s);
}

void ReplacedPrimaryTest::waitsForAToken()
{
    TestServer home;
    const QByteArray token = secondaryToken(home);
    Laptop laptop(home, {});
    auto replaced = laptop.replacing(home.board.time() - 1h, home.board.time());
    replaced->start();
    QTRY_COMPARE_WITH_TIMEOUT(replaced->state(), ReplacedPrimary::State::NoToken, kLongMs);
    QVERIFY(home.stepDown.status().isEmpty());
    QVERIFY(laptop.giveToken(token));
    QTRY_COMPARE_WITH_TIMEOUT(replaced->state(), ReplacedPrimary::State::Asked, kLongMs);
}

// docs/protocol.md, "Two secondaries that both became the primary".
void ReplacedPrimaryTest::hearsThatAnotherOneIsFirst()
{
    TestServer home;
    home.machines.add({u"desk"_s, TokenHash::of("hrr_desk"), TokenHash::of("hru_desk"), false});
    QVERIFY(home.machines.allowSecondary(2, true));
    QVERIFY(home.machines.askSecondary(2));
    const Successor desk{u"Desk"_s, Fingerprint::ofPublicKey("desk's collector")};
    QVERIFY(home.machines.nameCollector(2, desk));
    const Time earlier = home.board.time() - std::chrono::days(3);
    QCOMPARE(home.stepDown.ask(2, earlier).kind, StepDown::State::Kind::Asked);

    Laptop laptop(home, secondaryToken(home));
    auto replaced = laptop.replacing(home.board.time() - std::chrono::days(1), home.board.time());
    replaced->start();
    QTRY_COMPARE_WITH_TIMEOUT(replaced->state(), ReplacedPrimary::State::Other, kLongMs);
    QCOMPARE(replaced->status()["other"_L1].toString(), u"Desk"_s);
}

void ReplacedPrimaryTest::endsWhenItsTokenIsTakenBack()
{
    TestServer home;
    const QByteArray token = secondaryToken(home);
    QVERIFY(home.machines.allowSecondary(1, false));
    Laptop laptop(home, token);
    auto replaced = laptop.replacing(home.board.time() - 1h, home.board.time());
    replaced->start();
    QTRY_COMPARE_WITH_TIMEOUT(replaced->state(), ReplacedPrimary::State::Refused, kLongMs);
    QVERIFY(!replaced->status()["error"_L1].toString().isEmpty());
    QVERIFY(home.stepDown.status().isEmpty());
}

void ReplacedPrimaryTest::looksNoMoreAfterThirtyDays()
{
    TestServer home;
    Laptop laptop(home, secondaryToken(home));
    auto replaced = laptop.replacing(home.board.time() - std::chrono::days(31), home.board.time());
    replaced->start();
    QTRY_COMPARE_WITH_TIMEOUT(replaced->state(), ReplacedPrimary::State::Over, kLongMs);
    QVERIFY(home.stepDown.status().isEmpty());
}

QTEST_GUILESS_MAIN(ReplacedPrimaryTest)
#include "tst_replacedprimary.moc"
