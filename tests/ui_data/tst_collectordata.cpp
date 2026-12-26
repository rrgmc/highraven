// The copy of the sessions and the models of the feed and the hours, against the collector's own
// library.
#include "../collector/FakeForges.h"
#include "Fakes.h"
#include "support/Wait.h"
#include "ui/data/ActivityModel.h"
#include "ui/data/HoursModel.h"
#include "ui/data/SessionListModel.h"
#include "ui/data/Texts.h"
#include "ui/data/TimelineModel.h"

#include <QHttpServerResponder>
#include <QSignalSpy>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using State = CollectorClient::State;

namespace
{

// A collector that only takes streams and PUT /following, which it answers when the test says so.
class FollowedServer
{
public:
    ~FollowedServer() // the answers go before their server
    {
        m_streams.clear();
        m_unanswered.clear();
    }

    QString place() const { return QStringLiteral("127.0.0.1:%1").arg(m_server.port()); }
    // Answers the oldest request that has no answer yet.
    void answer(int status)
    {
        m_unanswered.front().write(QHttpServerResponder::StatusCode(status));
        m_unanswered.erase(m_unanswered.begin());
    }

    int streams = 0;       // so far
    QList<bool> following; // what it was told, in turn

private:
    void take(const QHttpServerRequest &request, QHttpServerResponder &&responder)
    {
        if (request.url().path() == QStringLiteral("/stream")) {
            ++streams;
            responder.writeBeginChunked("text/event-stream");
            responder.writeChunk("event: reset\ndata: {}\n\n");
            m_streams.push_back(std::move(responder));
            return;
        }
        following << QJsonDocument::fromJson(request.body())
                         .object()
                         .value(QStringLiteral("following"))
                         .toBool();
        m_unanswered.push_back(std::move(responder));
    }

    std::vector<QHttpServerResponder> m_streams;
    std::vector<QHttpServerResponder> m_unanswered;
    TlsTestServer m_server{TestServer::identity(),
                           [this](const QHttpServerRequest &request, auto &&responder) {
                               take(request, std::move(responder));
                           }};
};

} // namespace

class CollectorDataTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        server = std::make_unique<TestServer>(quickStream());
        choice = std::make_unique<FakeChoice>(server->place(), kToken,
                                              TestServer::identity().fingerprint());
        data = std::make_unique<CollectorData>(*choice, quickClient());
    }
    void cleanup()
    {
        data.reset();
        choice.reset();
        server.reset();
    }

    void loadsAndFollows()
    {
        Script shop("s1");
        apply({shop.start(kNoon - 5min), shop.turn(kNoon - 4min)});
        QVERIFY(!data->isLoaded());
        data->start();
        QTRY_VERIFY(data->isLive());
        QCOMPARE(data->client().state(), State::Connected);
        QCOMPARE(data->sessions().size(), 1);
        QCOMPARE(data->find(shop.key())->session.state, SessionState::Working);

        const QSignalSpy reloaded(data.get(), &CollectorData::reloaded);
        apply({shop.ask(kNoon - 1min, "Should I merge it?")});
        QTRY_COMPARE(data->find(shop.key())->session.state, SessionState::NeedsInput);
        Script site("s2", "example/site");
        apply({site.start(kNoon)});
        QTRY_COMPARE(data->sessions().size(), 2);
        QCOMPARE(reloaded.size(), 0);
    }

    // An ID and a project can hold anything.
    void changesWhatTheUserChanges()
    {
        Script odd("a b/c?d#e%2Fé", "group/sub/a project?");
        apply({odd.start(kNoon)});
        data->start();
        QTRY_VERIFY(data->isLive());
        const QSignalSpy failed(data.get(), &CollectorData::commandFailed);

        server->board->addCategory("Work", "#4a7bd0");
        QTRY_COMPARE(data->categories().categories.size(), 1);
        const qint64 work = data->categories().categories.at(0).id;
        data->setProjectCategory("group/sub/a project?", work);
        QTRY_COMPARE(categoryOf(odd.key()).source, SessionCategory::Source::Project);
        QCOMPARE(categoryOf(odd.key()).name, QStringLiteral("Work"));
        QCOMPARE(data->categories().projects.value("group/sub/a project?"), work);
        data->setCategory(odd.key(), 0);
        QTRY_COMPARE(categoryOf(odd.key()).source, SessionCategory::Source::Manual);
        QCOMPARE(categoryOf(odd.key()).id, 0);
        data->setCategory(odd.key(), std::nullopt);
        QTRY_COMPARE(categoryOf(odd.key()).name, QStringLiteral("Work"));
        data->setProjectCategory("group/sub/a project?", std::nullopt);
        QTRY_COMPARE(categoryOf(odd.key()).source, SessionCategory::Source::None);

        // The categories themselves are changed elsewhere, and the stream tells.
        server->board->addCategory("Home", {});
        QTRY_COMPARE(data->categories().categories.size(), 2);
        const qint64 home = data->categories().categories.at(1).id;
        server->board->orderCategories({home, work});
        QTRY_COMPARE(data->categories().categories.at(0).name, QStringLiteral("Home"));
        server->board->updateCategory(home, "House", "#22c55e");
        QTRY_COMPARE(data->categories().categories.at(0).name, QStringLiteral("House"));
        server->board->deleteCategory(home);
        QTRY_COMPARE(data->categories().categories.size(), 1);
        QCOMPARE(failed.size(), 0);

        data->setArchived("claude:nobody", true);
        QTRY_COMPARE(failed.size(), 1);
    }

    // docs/pills.md: loaded with the rest, and followed. The second is changed from here.
    void followsTheLooks()
    {
        const auto shown = [this](const QString &machine) {
            return data->looks().of("machine", machine).shows;
        };
        server->board->setLook({"machine", "laptop", {{}, PillLook::Shows::Icon, {}}});
        data->start();
        QTRY_VERIFY(data->hasLooks());
        QCOMPARE(shown("laptop"), PillLook::Shows::Icon);
        QSignalSpy told(data.get(), &CollectorData::looksChanged);
        data->setLook({"machine", "desk", {{}, PillLook::Shows::Text, "D"}});
        QTRY_COMPARE(shown("desk"), PillLook::Shows::Text);
        QCOMPARE(told.count(), 1);
        data->setLook({"machine", "desk", {}});
        QTRY_COMPARE(shown("desk"), PillLook::Shows::Name);
        QCOMPARE(shown("laptop"), PillLook::Shows::Icon);
    }

    // Loaded with the rest, and followed: a new one, and its name.
    void followsTheAccounts()
    {
        const auto names = [this] {
            QStringList names;
            for (const Account &account : data->accounts())
                names << account.id + "=" + account.name;
            names.sort();
            return names;
        };
        const auto start = [this](const QString &session, const QString &account) {
            Event event = Script(session).start(kNoon);
            event.accountId = account;
            apply({event});
        };
        start("s1", "0a1b");
        server->board->setAccountName("0a1b", "work");
        data->start();
        QTRY_COMPARE(names(), QStringList{"0a1b=work"});
        QTRY_VERIFY(data->isLive());
        QVERIFY(!areSeveral(data->accounts()));
        start("s2", "2c3d");
        QTRY_COMPARE(names(), (QStringList{"0a1b=work", "2c3d="}));
        QVERIFY(areSeveral(data->accounts()));
        server->board->setAccountName("2c3d", "work"); // then they show as one
        QTRY_COMPARE(names(), (QStringList{"0a1b=work", "2c3d=work"}));
        QVERIFY(!areSeveral(data->accounts()));

        // Another collector has its own.
        choice->known[0].id = "another";
        emit choice->currentChanged();
        QVERIFY(data->accounts().isEmpty());
    }

    // Archived sessions are asked for only while someone shows them.
    void followsTheUsage()
    {
        using UsageState = CollectorData::UsageState;
        UsageReading reading;
        reading.agent = "claude";
        reading.accountId = "0a1b";
        reading.takenAt = kNoon;
        reading.limits = {{.minutes = 300, .used = 24}};
        server->board->usage().take({reading}, 1, "laptop");
        QCOMPARE(data->usageState(), UsageState::Loading);
        data->start();
        QTRY_COMPARE(data->usageState(), UsageState::Loaded);
        QCOMPARE(data->usage().size(), 1);
        QCOMPARE(data->usage().first().machine, QStringLiteral("laptop"));
        QCOMPARE(data->usage().first().limits, reading.limits);

        reading.takenAt = kNoon + 1min;
        reading.limits.first().used = 30;
        server->board->usage().take({reading}, 1, "laptop");
        QTRY_COMPARE(data->usage().first().limits.first().used, std::optional(30));

        // Another collector has its own.
        choice->known[0].id = "another";
        emit choice->currentChanged();
        QVERIFY(data->usage().isEmpty());
    }

    void archived()
    {
        Script one("s1");
        Script two("s2");
        apply({one.start(kNoon), two.start(kNoon)});
        server->board->setArchived(one.key(), true);
        data->start();
        QTRY_VERIFY(data->isLive());
        QCOMPARE(data->sessions().size(), 1);

        SessionListModel list(*data);
        SessionListSettings settings;
        settings.archived = true;
        list.setSettings(settings);
        QTRY_COMPARE(list.sessionCount(), 2);
        data->setArchived(two.key(), true);
        QTRY_VERIFY(data->find(two.key())->session.archived);
        QCOMPARE(list.sessionCount(), 2);
        SessionListModel other(*data);
        QCOMPARE(other.sessionCount(), 0);
        data->setArchived(one.key(), false);
        QTRY_COMPARE(other.sessionCount(), 1);

        // Without that, one that is archived leaves.
        settings.archived = false;
        list.setSettings(settings);
        data->client().reconnect();
        QTRY_COMPARE(data->sessions().size(), 1);
        data->setArchived(one.key(), true);
        QTRY_COMPARE(data->sessions().size(), 0);
    }

    // What was there stays, with its time, and the connection comes back by itself.
    void keepsWhatItHadWhileNothingAnswers()
    {
        Script shop("s1");
        apply({shop.start(kNoon), shop.turn(kNoon)});
        data->start();
        QTRY_VERIFY(data->isLive());

        const Time before = currentTime();
        server.reset();
        QTRY_VERIFY(!data->isLive());
        QTRY_COMPARE(data->client().state(), State::Offline);
        QVERIFY(!data->client().problem().isEmpty());
        QVERIFY(data->isLoaded());
        QCOMPARE(data->sessions().size(), 1);
        const Time lost = data->asOf();
        QVERIFY(lost >= before);
        QTRY_VERIFY(currentTime() > lost + 5ms);
        QCOMPARE(data->asOf(), lost); // it does not go on

        server = std::make_unique<TestServer>(quickStream());
        Script later("s2");
        apply({later.start(kNoon)});
        choice->known[0].address = server->place(); // the same one, found at another address
        QTRY_VERIFY(data->isLive());
        QCOMPARE(data->sessions().keys(), QStringList{later.key()});
    }

    // Nothing comes and nothing is tried, whatever happens meanwhile.
    void pauses()
    {
        Script shop("s1");
        apply({shop.start(kNoon)});
        data->start();
        QTRY_VERIFY(data->isLive());
        QSignalSpy states(data.get(), &CollectorData::stateChanged);
        const QSignalSpy reset(&data->client(), &CollectorClient::reset);
        data->setPaused(true);
        QVERIFY(data->isPaused());
        QVERIFY(!data->isLive());
        QCOMPARE(data->client().state(), State::Paused);
        QVERIFY(data->client().problem().isEmpty());
        const Time paused = data->asOf();
        states.clear();

        Script later("s2");
        apply({later.start(kNoon)});
        data->client().reconnect();
        emit choice->currentAnswers();
        choice->known[0].address = "127.0.0.1:1";
        emit choice->currentChanged(); // the same one, elsewhere
        QTest::qWait(500);             // many times what passes between two attempts
        QCOMPARE(data->client().state(), State::Paused);
        QCOMPARE(states.size(), 0);
        QCOMPARE(reset.size(), 0);
        QCOMPARE(data->sessions().keys(), QStringList{shop.key()});
        QCOMPARE(data->asOf(), paused);
        QVERIFY(texts::notLive(*data, currentTime()).startsWith("Paused. This is from "));

        choice->known[0].address = server->place();
        data->setPaused(false);
        QCOMPARE(data->client().state(), State::Connecting);
        QVERIFY(texts::notLive(*data, currentTime()).startsWith("Connecting to Home."));
        QTRY_VERIFY(data->isLive());
        QCOMPARE(data->sessions().size(), 2);
    }

    void pausesWhileNothingAnswers()
    {
        choice->known[0].address = "127.0.0.1:1";
        data->start();
        QTRY_COMPARE(data->client().state(), State::Offline);
        data->setPaused(true);
        QTest::qWait(500);
        QCOMPARE(data->client().state(), State::Paused);
        choice->known[0].address = server->place();
        data->setPaused(false);
        QTRY_VERIFY(data->isLive());
    }

    void aSilentConnectionIsLost()
    {
        data.reset();
        CollectorClient::Timing timing = quickClient();
        timing.silence = 1s; // a new connection with its keys takes a while too
        data = std::make_unique<CollectorData>(*choice, timing);
        const QSignalSpy reset(&data->client(), &CollectorClient::reset);
        data->start();
        QTRY_VERIFY_WITH_TIMEOUT(reset.size() >= 2, 20000); // this collector says nothing for 25 s
    }

    void aWrongTokenIsRefused()
    {
        choice->setToken("wrong");
        data->start();
        QTRY_COMPARE(data->client().state(), State::Refused);
        QVERIFY(data->client().problem().contains("token"));
        QVERIFY(!data->isLoaded());
        choice->setToken(kToken);
        QTRY_VERIFY(data->isLive()); // it keeps trying
    }

    void noCollector()
    {
        choice->known.clear();
        data->start();
        const QSignalSpy told(data.get(), &CollectorData::stateChanged);
        QTRY_VERIFY(!told.isEmpty());
        QCOMPARE(data->client().state(), State::NoCollector);
        QCOMPARE(data->client().problem(), QStringLiteral("there is none"));
    }

    // Another collector has other sessions, and nothing of the first one stays.
    void anotherCollector()
    {
        Script shop("s1");
        apply({shop.start(kNoon)});
        TestServer second(quickStream());
        choice->known.append({"two", "Laptop", second.place(), true, {}});
        data->start();
        QTRY_VERIFY(data->isLive());
        ActivityModel feed(*data);
        QTRY_VERIFY(feed.rowCount() > 0);

        choice->choose("two");
        QVERIFY(!data->isLoaded());
        QCOMPARE(data->sessions().size(), 0);
        QCOMPARE(feed.rowCount(), 0);
        QTRY_VERIFY(data->isLive());
        QCOMPARE(data->collectorName(), QStringLiteral("Laptop"));
        QTRY_VERIFY(feed.isLoaded());
        QCOMPARE(feed.rowCount(), 0);
    }

    // It tells the one it shows that it follows it, and tells the last one that it no longer does
    // (docs/protocol.md, "Following"), though another stream of the same token is still open there.
    void followsTheOneItShows()
    {
        TestServer second(quickStream());
        choice->known.append({"two", "Laptop", second.place(), true, {}});
        QNetworkAccessManager network;
        network.setProxy(QNetworkProxy::NoProxy);
        std::unique_ptr<QNetworkReply> notices(network.get(server->request("/stream")));
        notices->ignoreSslErrors(); // as Notices has
        QTRY_COMPARE(server->stream.clientCount(), 1);
        data->start();
        QTRY_COMPARE(server->stream.followerCount(), 1);
        QCOMPARE(second.stream.followerCount(), 0);

        choice->choose("two");
        QTRY_COMPARE(second.stream.followerCount(), 1);
        QTRY_COMPARE(server->stream.followerCount(), 0);
        QCOMPARE(server->stream.clientCount(), 1);

        data->setPaused(true);
        QTRY_COMPARE(second.stream.followerCount(), 0);
        // A new stream says it again.
        data->setPaused(false);
        QTRY_COMPARE(second.stream.followerCount(), 1);
    }

    // Requests on several connections can overtake each other, and the collector keeps the last one
    // that it gets. So the next one waits for the answer to the one before.
    void saysOneThingAtATimeOfFollowing()
    {
        FollowedServer collector;
        FakeChoice one(collector.place(), kToken, TestServer::identity().fingerprint());
        CollectorClient client(one, quickClient());
        client.start();
        QTRY_COMPARE(collector.following, QList<bool>{true});
        collector.answer(204);

        client.setPaused(true);
        QTRY_COMPARE(collector.following, (QList<bool>{true, false}));
        client.setPaused(false);
        QTRY_COMPARE(client.state(), State::Connected);
        QCOMPARE(collector.streams, 2);
        QVERIFY(staysFalse([&] { return collector.following.size() > 2; }, 300ms));
        collector.answer(204);
        QTRY_COMPARE(collector.following, (QList<bool>{true, false, true}));

        // Of what is said meanwhile, only the last counts.
        client.setPaused(true);
        client.setPaused(false);
        QTRY_COMPARE(collector.streams, 3);
        QTRY_COMPARE(client.state(), State::Connected);
        client.setPaused(true);
        collector.answer(204);
        QTRY_COMPARE(collector.following, (QList<bool>{true, false, true, false}));
        collector.answer(204);
        QVERIFY(staysFalse([&] { return collector.following.size() > 4; }, 300ms));
    }

    // The stream stays open, so nothing else would say it again.
    void saysAgainThatItFollows()
    {
        FollowedServer collector;
        FakeChoice one(collector.place(), kToken, TestServer::identity().fingerprint());
        CollectorClient client(one, quickClient());
        client.start();
        QTRY_COMPARE(collector.following, QList<bool>{true});
        collector.answer(500);
        QTRY_COMPARE(collector.following, (QList<bool>{true, true}));
        // One that lost the stream meanwhile is not asked again.
        collector.answer(409);
        QVERIFY(staysFalse([&] { return collector.following.size() > 2; }, 300ms));
        QCOMPARE(collector.streams, 1);
    }

    void missingCategories()
    {
        server->board->addCategory("Work", {});
        SessionFilter filter;
        filter.category.include = {"work", "", "Play"};
        QCOMPARE(data->missingCategories(filter), QStringList()); // nobody knows yet
        data->start();
        QTRY_VERIFY(data->isLive());
        QCOMPARE(data->missingCategories(filter), QStringList{"Play"});
    }

    void feedInPages()
    {
        Script shop("s1");
        Script site("s2", "example/site");
        QList<Event> events{shop.start(kNoon - 10h), site.start(kNoon - 9h)};
        for (int i = 0; i < 130; ++i) {
            events << shop.turn(kNoon - 8h + i * 2min);
            events << shop.turnEnd(kNoon - 8h + i * 2min + 1min);
        }
        apply(events);
        data->start();
        ActivityModel feed(*data);
        QTRY_COMPARE(entriesOf(feed), 50); // of 100 entries: each turn is a line
        QVERIFY(!feed.isComplete());
        QVERIFY(feed.rows()[0].isDay());
        QVERIFY(feed.canFetchMore({}));
        feed.fetchMore({});
        QTRY_COMPARE(entriesOf(feed), 100);

        // Something new leaves what was loaded where it is.
        const QSignalSpy reset(&feed, &QAbstractItemModel::modelReset);
        apply({site.turn(kNoon - 1min)});
        QTRY_COMPARE(entriesOf(feed), 101);
        QCOMPARE(feed.rows()[1].entry.sessionId, site.key());
        QCOMPARE(reset.size(), 0);
        while (feed.canFetchMore({})) {
            const int before = entriesOf(feed);
            feed.fetchMore({});
            QTRY_VERIFY(entriesOf(feed) > before);
        }
        QCOMPARE(entriesOf(feed), 133);
        QVERIFY(feed.isComplete());

        SessionFilter filter;
        filter.project.include = {"example/site"};
        feed.setFilter(filter);
        QTRY_COMPARE(entriesOf(feed), 2);
    }

    // That a session began to work goes away when an entry says what became of it.
    void feedByTurns()
    {
        Script shop("s1");
        Script site("s2", "example/site");
        apply({shop.start(kNoon - 60min), shop.turn(kNoon - 50min), site.start(kNoon - 48min),
               site.turn(kNoon - 47min), shop.turnEnd(kNoon - 45min), shop.turn(kNoon - 40min),
               shop.question(kNoon - 38min, "Which?"), shop.turn(kNoon - 30min),
               shop.turnEnd(kNoon - 29min), shop.turn(kNoon - 2min)});
        data->start();
        const auto linesOf = [](const ActivityModel &model) {
            QStringList lines;
            for (const ActivityRow &row : model.rows()) {
                if (!row.isDay()) {
                    lines << QStringLiteral("%1 %2 %3 %4")
                                 .arg(row.entry.project.section('/', -1), toText(row.entry.kind),
                                      toText(row.entry.state))
                                 .arg(row.workedSeconds);
                }
            }
            return lines;
        };
        SessionFilter filter;
        filter.project.include = {"example/shop"};
        ActivityModel feed(*data);
        feed.setFilter(filter);
        const QStringList turns{"shop state working -1", "shop state finished 60",
                                "shop state needs_input 120", "shop state finished 300"};
        QTRY_COMPARE(linesOf(feed).first(std::min<qsizetype>(4, linesOf(feed).size())), turns);
        QCOMPARE(entriesOf(feed), 5); // and the start

        // Those that ended the spells are not there, so each spell stays.
        filter.state.include = {"working"};
        feed.setFilter(filter);
        QTRY_COMPARE(linesOf(feed), QStringList(4, "shop state working -1"));
    }

    // A timeline has a row for each turn. A page that brings only more of the oldest turn is
    // followed by the next one, or the view would never ask for it.
    void timelineInPages()
    {
        Script shop("s1");
        QList<Event> events{shop.start(kNoon - 10h), shop.turn(kNoon - 9h)};
        for (int i = 0; i < 150; ++i) {
            events << shop.ask(kNoon - 8h + i * 2min, "Go on?");
            events << shop.tool(kNoon - 8h + i * 2min + 1min);
        }
        events << shop.turnEnd(kNoon - 2h) << shop.turn(kNoon - 1min);
        apply(events);
        data->start();
        TimelineModel timeline(*data, shop.key());
        QTRY_VERIFY(timeline.rowCount() > 0);
        QVERIFY(!timeline.loader().isComplete());
        // Midnight can be among them where this runs.
        const auto isPartial = [&timeline] {
            return std::ranges::any_of(timeline.rows(), &TimelineRow::isPartial);
        };
        QVERIFY(isPartial());
        timeline.fetchMore({});
        QTRY_VERIFY(timeline.loader().isComplete());
        QTRY_VERIFY(!isPartial());
        int turns = 0;
        int turnsOfDays = 0;
        int waits = 0;
        for (const TimelineRow &row : timeline.rows()) {
            turns += row.kind == TimelineRow::Kind::Turn;
            turnsOfDays += row.kind == TimelineRow::Kind::Day ? row.turns : 0;
            waits += row.kind == TimelineRow::Kind::Day ? row.waits : 0;
        }
        QCOMPARE(turns, 2);
        QCOMPARE(turnsOfDays, 2);
        QCOMPARE(waits, 150);

        // It opens into its entries, and closes again.
        const auto worked = std::ranges::find_if(timeline.rows(), [](const TimelineRow &row) {
            return row.kind == TimelineRow::Kind::Turn && row.canOpen();
        });
        QVERIFY(worked != timeline.rows().end());
        const QModelIndex index = timeline.index(int(worked - timeline.rows().begin()));
        const int before = timeline.rowCount();
        timeline.setOpen(index, true);
        QVERIFY(timeline.at(index)->isOpen);
        // Its state changed at each question and after it, and each question is an entry.
        QVERIFY(timeline.rowCount() >= before + 1 + 150 * 3);
        timeline.setOpen(index, false);
        QCOMPARE(timeline.rowCount(), before);
    }

    // Silence is no work, and what went stuck stays in the feed.
    void stuckTurn()
    {
        Script shop("s1");
        apply({shop.start(kNoon - 3h), shop.turn(kNoon - 3h), shop.turnEnd(kNoon - 1h)});
        data->start();
        ActivityModel feed(*data);
        QTRY_VERIFY(feed.rowCount() > 0);
        const ActivityRow *stuck = nullptr;
        for (const ActivityRow &row : feed.rows()) {
            if (row.entry.kind == ActivityKind::Stuck)
                stuck = &row;
        }
        QVERIFY(stuck);
        QCOMPARE(feed.rows()[1].entry.state, SessionState::Finished);
        const auto worked = stuck->entry.time - (kNoon - 3h);
        QCOMPARE(std::chrono::seconds(feed.rows()[1].workedSeconds), worked);
        QVERIFY(worked < 2h);
    }

    // Only the notices, which come again after a restart of the collector with what was asked.
    void noticesOfTheFeed()
    {
        Script shop("s1");
        Script site("s2", "example/site");
        apply({shop.start(kNoon - 10min), shop.ask(kNoon - 5min, "Merge?"),
               site.start(kNoon - 10min)});
        data->start();
        ActivityModel notices(*data, ActivityModel::Shows::Notices);
        QTRY_VERIFY(notices.isLoaded());
        QCOMPARE(notices.rowCount(), 0);

        server->board->tick();
        QTRY_COMPARE(entriesOf(notices), 1);
        const Activity &entry = notices.rows()[1].entry;
        QCOMPARE(entry.kind, ActivityKind::Notice);
        QCOMPARE(entry.sessionId, shop.key());
        QCOMPARE(entry.detail, QStringLiteral("needs_input"));
        QCOMPARE(entry.question, QStringLiteral("Merge?"));

        SessionFilter filter;
        filter.project.include = {"example/site"};
        notices.setFilter(filter);
        QTRY_COMPARE(entriesOf(notices), 0);
    }

    void timelineOfOne()
    {
        Script shop("a/b?c");
        Script site("s2");
        apply({shop.start(kNoon - 30min), shop.turn(kNoon - 15min), site.start(kNoon)});
        data->start();
        TimelineModel timeline(*data, shop.key());
        QTRY_COMPARE(timeline.rowCount(), 3); // the day, the turn and the start
        QCOMPARE(timeline.loader().days().size(), 1);
        QCOMPARE(timeline.loader().days().at(0).times.worked, 15 * 60);
        TimelineModel nobody(*data, "claude:nobody");
        QTRY_VERIFY(!nobody.loader().error().isEmpty());
    }

    void hours()
    {
        Script shop("s1");
        Script site("s2", "example/site");
        apply({shop.start(kNoon - 2h), shop.turn(kNoon - 2h), shop.tool(kNoon - 105min),
               shop.turnEnd(kNoon - 90min), shop.summary(kNoon - 80min, "Icon fixed"),
               site.start(kNoon - 2h), site.turn(kNoon - 2h), site.turnEnd(kNoon - 110min),
               shop.turn(kNoon - 26h), shop.turnEnd(kNoon - 26h + 10min)});
        data->start();
        HoursModel model(*data);
        QTRY_VERIFY(model.isLoaded());
        QCOMPARE(model.today(), QDate(2026, 12, 18));
        QCOMPARE(model.firstDay(), QDate(2026, 12, 17));
        QVERIFY(model.isToday());

        // The one with a summary first, then who only worked.
        QStringList lines;
        for (const HourRow &row : model.rows()) {
            if (!row.isHeading)
                lines << QStringLiteral("%1: %2, %3 min")
                             .arg(row.sessionId, row.summary)
                             .arg(row.workedSeconds / 60);
        }
        QCOMPARE(lines, (QStringList{"claude:s1: Icon fixed, 30 min", "claude:s2: , 10 min"}));
        QCOMPARE(model.countedSeconds(), 40 * 60);

        model.setDay(QDate(2026, 12, 17));
        QTRY_COMPARE(model.day(), QDate(2026, 12, 17));
        QCOMPARE(model.countedSeconds(), 10 * 60);
        QVERIFY(!model.isToday());
    }

    // Taken off the collector's list, also in the middle of a stream.
    void removedFromTheCollector()
    {
        data->start();
        QTRY_VERIFY(data->isLive());
        server->machines.remove(1);
        QTRY_COMPARE(data->client().state(), State::Refused);
        QVERIFY(data->client().problem().contains("removed"));
        QVERIFY(data->isLoaded()); // what was shown stays, with its time
        QTest::qWait(250);         // and the next attempts say the same
        QCOMPARE(data->client().state(), State::Refused);
        QVERIFY(data->client().problem().contains("removed"));
    }

    void anotherKeyGetsNothing()
    {
        ListeningServer other(serverTls(testIdentity("other")));
        choice->known[0].address = QStringLiteral("127.0.0.1:%1").arg(other.port());
        data->start();
        QTRY_COMPARE(data->client().state(), State::Offline);
        QVERIFY(data->client().problem().contains("Something else"));
        QCOMPARE(other.received(), QByteArray());
    }

    void streamInPieces()
    {
        const QByteArray text = ": still here\n\nevent: session\ndata: {\"a\":\"é\"}\n\n"
                                "event: notice\r\nid: 7\r\ndata: one\r\ndata:two\r\n\r\n"
                                "event: nothing\n\ndata: last\r\r";
        for (int size = 1; size <= text.size(); ++size) {
            EventStreamParser parser;
            QByteArrayList got;
            for (qsizetype at = 0; at < text.size(); at += size) {
                QVERIFY(parser.add(text.mid(at, size), [&got](const auto &message) {
                    got << message.event + '|' + message.data + '|' + message.id.value_or("-");
                }));
            }
            QCOMPARE(got,
                     (QByteArrayList{"session|{\"a\":\"é\"}|-", "notice|one\ntwo|7", "|last|-"}));
        }
    }

    // Whatever the message is made of, also when one piece has all of it.
    void refusesAMessageThatIsTooLarge()
    {
        const auto takes = [](const QByteArrayList &pieces) {
            EventStreamParser parser;
            return std::ranges::all_of(pieces, [&parser](const QByteArray &piece) {
                return parser.add(piece, [](const auto &) {});
            });
        };
        const QByteArray half(EventStreamParser::kMaxSize / 2, 'x');
        QVERIFY(takes({"data: " + half + "\n\n", "data: " + half + "\n\n"}));
        QVERIFY(takes({"data: " + half + "\n\ndata: " + half + "\n\n"}));
        QVERIFY(!takes({"data: " + half + "\ndata: " + half + "\n\n"}));
        QVERIFY(!takes({"event: " + half + "\n", "data: " + half}));
        QVERIFY(!takes({"id: " + half + "\n", "data: " + half + "\n"}));
        QVERIFY(!takes({half, half + "x"}));
    }

    // It loads what was there before, follows the stream, and knows nothing of another collector's.
    void troublesOfTheTokens()
    {
        FakeForges forges;
        forges.trouble = {{"github.com", "github", {"example"}, "rejected", currentTime() + 1h}};
        server->board->setForges(&forges);
        data->start();
        QTRY_COMPARE(data->forgeTroubles(), forges.trouble);

        QSignalSpy changed(data.get(), &CollectorData::forgeTroublesChanged);
        forges.trouble.append({"gitlab.example", "gitlab", {}, "rate_limited", currentTime()});
        server->board->tellForgeTroubles();
        QTRY_COMPARE(data->forgeTroubles(), forges.trouble);
        QCOMPARE(changed.size(), 1);
        QSignalSpy again(&data->client(), &CollectorClient::reset);
        data->client().reconnect(); // the same again is no news
        QTRY_COMPARE(again.size(), 1);
        QTRY_VERIFY(data->isLive());
        QCOMPARE(data->forgeTroubles(), forges.trouble);
        QCOMPARE(changed.size(), 1);

        TestServer other;
        choice->known.append({"two", "The office", other.place(), true, {}});
        choice->choose("two");
        QVERIFY(data->forgeTroubles().isEmpty());
        server->board->setForges(nullptr);
    }

    void words()
    {
        const Time now = currentTime();
        QCOMPARE(texts::age(now + 10s, now), QStringLiteral("now"));
        QCOMPARE(texts::age(now - 59min, now), QStringLiteral("59 min"));
        QCOMPARE(texts::age(now - 47h, now), QStringLiteral("47 h"));
        QCOMPARE(texts::age(now - 49h, now), QStringLiteral("2 d"));
        QCOMPARE(texts::age(kNoTime, now), QString());
        QCOMPARE(texts::duration(3600 * 2 + 300), QStringLiteral("2 h 5 min"));
        QCOMPARE(texts::silence(20), QStringLiteral("20 s"));
        QCOMPARE(texts::silence(150), QStringLiteral("2 min"));
        Session session = madeSession("a", SessionState::NeedsInput);
        QCOMPARE(texts::state(session), QStringLiteral("Needs input"));
        session.stateConfidence = Confidence::Inferred;
        QCOMPARE(texts::state(session), QStringLiteral("May need you"));
        session.state = SessionState::Finished;                  // only a wait is put otherwise
        QCOMPARE(texts::state(session), QStringLiteral("Idle")); // a finished turn asked nothing
        // The status says more than "Idle", but less than a state that waits or works.
        session.status.kind = SessionStatus::Kind::Merged;
        QCOMPARE(texts::status(session), QStringLiteral("Merged"));
        session.state = SessionState::NeedsInput;
        session.status.kind = SessionStatus::Kind::NeedsYou;
        QCOMPARE(texts::status(session), texts::state(session));
        QCOMPARE(texts::agent("antigravity"), QStringLiteral("Antigravity"));
        QCOMPARE(texts::count(870), QStringLiteral("870"));
        QCOMPARE(texts::count(9599), QStringLiteral("9.5k"));
        QCOMPARE(texts::count(252999), QStringLiteral("252k"));
        QCOMPARE(texts::count(1300000), QStringLiteral("1.3M"));
        QCOMPARE(texts::count(26000000), QStringLiteral("26M"));
        QCOMPARE(texts::timeLeft(-5), QStringLiteral("<1 min"));
        QCOMPARE(texts::timeLeft(121), QStringLiteral("~3 min"));
        QCOMPARE(texts::background(2, "https://github.com/example/shop/pull/12", false),
                 QStringLiteral("2 subagents, waits on CI of #12"));
        QCOMPARE(texts::background(0, "ci", false), QStringLiteral("waits on CI"));
        QCOMPARE(texts::background(0, {}, true), QStringLiteral("a background task"));
        QCOMPARE(texts::background(1, {}, true), QStringLiteral("1 subagent, a background task"));

        const Time soon = now + 1min;
        const QString then = texts::moment(soon, now);
        QCOMPARE(texts::forgeTrouble({"github.com", "github", {}, "rejected", soon}, now),
                 "github.com rejects the collector's token. Its pull requests and checks are out "
                 "of date. Next try: " +
                     then + '.');
        QCOMPARE(
            texts::forgeTrouble({"gitlab.example", "gitlab", {"a", "b/c"}, "rejected", now}, now),
            QStringLiteral("gitlab.example rejects the collector's token for a, b/c. Its pull "
                           "requests and checks are out of date."));
        QCOMPARE(texts::forgeTrouble({"github.com", "github", {"a"}, "rate_limited", soon}, now),
                 "github.com takes no more questions about a for now. Its pull requests and checks "
                 "can be out of date until " +
                     then + '.');
        QVERIFY(texts::forgeTrouble({"github.com", "github", {}, "something", now}, now)
                    .contains("does not work"));

        SessionFilter filter;
        filter.state = {{"working"}, {"ended"}};
        filter.category.include = {"Work", ""};
        filter.maxAge = 24h;
        QCOMPARE(texts::filter(filter, {}),
                 QStringLiteral("working, not ended, Work, uncategorized, last 24 h"));

        // By the names of the collector's list, or by the ID for what that does not have.
        AttentionChoices choices;
        choices.levels = {{.id = "usual", .name = "As Usual", .isDefault = true},
                          {.id = "away", .name = "Away"}};
        choices.switches = {{.id = "starred", .name = "Starred"}};
        filter = {};
        filter.attention = {{"", "not_there"}, {"away"}};
        filter.switches.include = {"starred"};
        QCOMPARE(texts::filter(filter, choices),
                 QStringLiteral("As Usual, Not there, not Away, Starred"));

        HoursCount count;
        QCOMPARE(texts::counted(count), QStringLiteral("Working,"));
        count.waiting = true;
        count.background = false;
        QCOMPARE(texts::counted(count),
                 QStringLiteral("Working and waiting for my answer, a wait for 30 min at most, "
                                "not while only subagents or its own tasks run,"));
    }

    // A session that works goes on working after the collector last told of it.
    void timesGoOn()
    {
        Session session = madeSession("a", SessionState::Working);
        session.times = {60, 30, 10};
        const Time then = currentTime();
        const auto at = [&] { return timesAt({session, then}, then + 60s); };
        QCOMPARE(at().worked, 120);
        session.stuck = true;
        QCOMPARE(at().worked, 60);
        QCOMPARE(at().idle, 70);
        session.state = SessionState::NeedsInput;
        QCOMPARE(at().waiting, 90);
        session.state = SessionState::Finished; // a finished turn is idle
        QCOMPARE(at().waiting, 30);
        QCOMPARE(at().idle, 70);
        session.state = SessionState::Background;
        session.stuck = false;
        session.subagents = 1;
        QCOMPARE(at().worked, 120);
        QCOMPARE(at().background, 60);
        session.state = SessionState::Ended;
        QVERIFY(at() == session.times);
    }

private:
    void apply(const QList<Event> &events) { server->board->apply(events); }
    SessionCategory categoryOf(const QString &id) const { return data->find(id)->session.category; }
    static int entriesOf(const ActivityModel &model)
    {
        return int(std::ranges::count_if(model.rows(),
                                         [](const ActivityRow &row) { return !row.isDay(); }));
    }

    std::unique_ptr<TestServer> server;
    std::unique_ptr<FakeChoice> choice;
    std::unique_ptr<CollectorData> data;
};

QTEST_GUILESS_MAIN(CollectorDataTest)
#include "tst_collectordata.moc"
