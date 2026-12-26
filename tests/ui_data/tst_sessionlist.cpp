// The session list without a widget: the filter, the groups, the order, and what changes it.
#include "Fakes.h"
#include "support/Wait.h"
#include "ui/data/SessionListModel.h"
#include "ui/data/Texts.h"

#include <QAbstractItemModelTester>
#include <QJsonArray>
#include <QMimeData>
#include <QSignalSpy>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// "[shop 2]" for a group, the ID for a session, both after a space for each group they are in.
QStringList linesOf(const SessionListModel &model)
{
    QStringList lines;
    for (const SessionRow &row : model.rows()) {
        const QString text =
            row.isGroup ? QStringLiteral("[%1 %2]").arg(row.label).arg(row.count) : row.key;
        lines << QString(row.depth, u' ') + text;
    }
    return lines;
}

SessionListSettings groupedBy(const QList<GroupLevel> &group)
{
    SessionListSettings settings;
    settings.group = group;
    return settings;
}

} // namespace

class SessionListTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        choice = std::make_unique<FakeChoice>();
        data = std::make_unique<CollectorData>(*choice);
        model = std::make_unique<SessionListModel>(*data);
        tester = std::make_unique<QAbstractItemModelTester>(
            model.get(), QAbstractItemModelTester::FailureReportingMode::QtTest);
    }
    void cleanup()
    {
        tester.reset();
        model.reset();
        data.reset();
        choice.reset();
    }

    // Projects with a session that needs input come first, then by name, and none last.
    void groupsByDefault()
    {
        put(madeSession("a", SessionState::Working, "zoo"));
        put(madeSession("b", SessionState::Working, "Apple"));
        put(madeSession("c", SessionState::NeedsInput, "melon", "desktop"));
        put(madeSession("d", SessionState::Finished, "melon"));
        put(madeSession("e", SessionState::Finished, ""));
        show({});
        QCOMPARE(linesOf(*model), (QStringList{"[melon 2]", " c", " d", "[Apple 1]", " b",
                                               "[zoo 1]", " a", "[(no project) 1]", " e"}));
        QCOMPARE(model->sessionCount(), 5);
        QCOMPARE(model->needsInputCount(), 1);
        QCOMPARE(model->rows()[0].needsInput, 1);
    }

    void stateGroupsHaveTheirOrder()
    {
        using enum SessionState;
        // In a group the newest goes first, and a tie goes by id. They all have one time, so
        // that "idle" and "finished", both Idle since M19, do not go by when each was made.
        const Time at = currentTime() - 5min;
        for (const SessionState state :
             {Ended, Idle, Unknown, Finished, Background, Working, Error, NeedsInput}) {
            Session session = madeSession(toText(state), state);
            session.lastEventAt = session.stateSince = at;
            put(session);
        }
        show(groupedBy({GroupLevel::State}));
        QCOMPARE(
            linesOf(*model),
            (QStringList{"[Needs input 1]", " needs_input", "[Error 1]", " error", "[Working 1]",
                         " working", "[Background 1]", " background", "[Idle 2]", " finished",
                         " idle", "[Ended 1]", " ended", "[Unknown 1]", " unknown"}));
    }

    // A finished turn asked nothing: it reads "Idle", as one with no prompt yet (M19).
    void aFinishedTurnIsIdle()
    {
        // As the collector gives them.
        const auto putWithStatus = [this](const char *id, SessionState state) {
            Session session = madeSession(id, state);
            session.status = statusOf(session);
            put(session);
        };
        putWithStatus("finished", SessionState::Finished);
        putWithStatus("opened", SessionState::Idle);
        putWithStatus("working", SessionState::Working);
        putWithStatus("asks", SessionState::NeedsInput);
        const SessionPointer finished = data->find(u"finished"_s);
        QCOMPARE(finished->session.status.kind, SessionStatus::Kind::Idle);
        QCOMPARE(texts::status(finished->session), u"Idle"_s);
        QCOMPARE(texts::state(finished->session), u"Idle"_s);

        SessionListSettings settings = groupedBy({});
        settings.order = SessionOrder::Title;
        settings.needsInputFirst = false;
        settings.filter.state.include = {u"idle"_s};
        show(settings);
        QCOMPARE(linesOf(*model), (QStringList{"finished", "opened"}));
        settings.filter.state = {{}, {u"idle"_s}};
        show(settings);
        QCOMPARE(linesOf(*model), (QStringList{"asks", "working"}));
        // A filter saved before, with the state of a finished turn, takes both too.
        settings.filter.state = {{u"finished"_s}, {}};
        show(settings);
        QCOMPARE(linesOf(*model), (QStringList{"finished", "opened"}));
        settings.filter.state = {};
        settings.filter.status.include = {u"idle"_s};
        show(settings);
        QCOMPARE(linesOf(*model), (QStringList{"finished", "opened"}));
        settings.filter.status.include = {u"your_turn"_s};
        show(settings);
        QCOMPARE(linesOf(*model), QStringList());
    }

    void statusGroupsHaveTheirOrder()
    {
        using enum SessionStatus::Kind;
        for (const SessionStatus::Kind kind :
             {Unknown, Ended, Idle, Working, Waiting, Merged, NotLanded, YourTurn, ReadyToMerge,
              PullBlocked, NeedsYou}) {
            Session session = madeSession(toText(kind), SessionState::Finished);
            session.status.kind = kind;
            put(session);
        }
        const QStringList ids{"needs_you",  "pr_blocked", "ready_to_merge", "your_turn",
                              "not_landed", "merged",     "waiting",        "working",
                              "idle",       "ended",      "unknown"};
        QStringList grouped;
        for (const QString &id : ids)
            grouped << QStringLiteral("[%1 1]").arg(texts::status(*statusKindFromText(id)))
                    << u' ' + id;
        show(groupedBy({GroupLevel::Status}));
        QCOMPARE(linesOf(*model), grouped);

        SessionListSettings ordered = groupedBy({});
        ordered.order = SessionOrder::Status;
        ordered.needsInputFirst = false;
        show(ordered);
        QCOMPARE(linesOf(*model), ids);

        ordered.filter.status.include = {"merged", "pr_blocked"};
        show(ordered);
        QCOMPARE(linesOf(*model), (QStringList{"pr_blocked", "merged"}));
    }

    // M20: the filter, the groups and the order go by the status, not by the trouble beside the
    // work, since they say whose move it is.
    void goByTheStatusAlone()
    {
        using Kind = SessionStatus::Kind;
        using Reason = SessionStatus::Reason;
        const QString url = u"https://github.com/example/shop/pull/8"_s;
        Session working = madeSession("working", SessionState::Working);
        working.status = {Kind::Working, Reason::None, {}, {}};
        working.statusAfterWork = SessionStatus{Kind::PullBlocked, Reason::Conflict, url, {}};
        put(working);
        Session left = madeSession("left", SessionState::Finished);
        left.status = {Kind::PullBlocked, Reason::Conflict, url, {}};
        put(left);
        Session idle = madeSession("idle", SessionState::Finished);
        idle.status = {Kind::Idle, Reason::None, {}, {}};
        idle.statusAfterWork = SessionStatus{Kind::ReadyToMerge, Reason::None, url, {}};
        put(idle);

        show(groupedBy({GroupLevel::Status}));
        QCOMPARE(linesOf(*model), (QStringList{"[PR blocked 1]", " left", "[Working 1]", " working",
                                               "[Idle 1]", " idle"}));
        SessionListSettings settings = groupedBy({});
        settings.order = SessionOrder::Status;
        settings.needsInputFirst = false;
        show(settings);
        QCOMPARE(linesOf(*model), (QStringList{"left", "working", "idle"}));
        settings.filter.status.include = {u"pr_blocked"_s, u"ready_to_merge"_s};
        show(settings);
        QCOMPARE(linesOf(*model), QStringList{"left"});
        settings.filter.status = {{}, {u"pr_blocked"_s}};
        show(settings);
        QCOMPARE(linesOf(*model), (QStringList{"working", "idle"}));
    }

    void orders_data()
    {
        QTest::addColumn<bool>("needsInputFirst");
        QTest::addColumn<int>("order");
        QTest::addColumn<bool>("reversed");
        QTest::addColumn<QStringList>("lines");
        QTest::newRow("needs input")
            << true << int(SessionOrder::LastActivity) << false
            << QStringList{"asks", "guess", "meanwhile", "new", "old", "ended"};
        // The other way round holds within each part: what needs me never goes last.
        QTest::newRow("needs input, oldest first")
            << true << int(SessionOrder::LastActivity) << true
            << QStringList{"asks", "guess", "meanwhile", "old", "new", "ended"};
        QTest::newRow("needs input, title")
            << true << int(SessionOrder::Title) << false
            << QStringList{"asks", "guess", "meanwhile", "old", "new", "ended"};
        QTest::newRow("last activity")
            << false << int(SessionOrder::LastActivity) << false
            << QStringList{"ended", "new", "asks", "guess", "old", "meanwhile"};
        QTest::newRow("last activity, oldest first")
            << false << int(SessionOrder::LastActivity) << true
            << QStringList{"meanwhile", "old", "guess", "asks", "new", "ended"};
        QTest::newRow("start") << false << int(SessionOrder::Start) << false
                               << QStringList{"guess", "old", "asks", "new", "ended", "meanwhile"};
        QTest::newRow("start, oldest first")
            << false << int(SessionOrder::Start) << true
            << QStringList{"meanwhile", "ended", "new", "asks", "old", "guess"};
        QTest::newRow("title") << false << int(SessionOrder::Title) << false
                               << QStringList{"old", "ended", "new", "asks", "guess", "meanwhile"};
        QTest::newRow("title, Z to A")
            << false << int(SessionOrder::Title) << true
            << QStringList{"meanwhile", "guess", "asks", "new", "ended", "old"};
    }
    void orders()
    {
        QFETCH(bool, needsInputFirst);
        QFETCH(int, order);
        QFETCH(bool, reversed);
        QFETCH(QStringList, lines);
        const Time now = currentTime();
        const auto add = [&](const char *id, SessionState state, const char *title,
                             std::chrono::minutes start, std::chrono::minutes last) {
            Session session = madeSession(id, state);
            session.title = title;
            session.startedAt = now - start;
            session.lastEventAt = now - last;
            put(session);
        };
        add("old", SessionState::Working, "alpha", 10min, 9min);
        add("asks", SessionState::NeedsInput, "delta", 20min, 5min);
        // One that may wait comes after those that do.
        add("guess", SessionState::NeedsInput, "echo", 5min, 7min);
        Session guess = data->find("guess")->session;
        guess.stateConfidence = Confidence::Inferred;
        put(guess);
        // And one that asks something that can wait after both.
        add("meanwhile", SessionState::Background, "foxtrot", 50min, 10min);
        Session meanwhile = data->find("meanwhile")->session;
        meanwhile.needs.emplace().canWait = true;
        put(meanwhile);
        add("new", SessionState::Finished, "Charlie", 30min, 2min);
        add("ended", SessionState::Ended, "bravo", 40min, 1min);
        SessionListSettings settings = groupedBy({});
        settings.needsInputFirst = needsInputFirst;
        settings.order = SessionOrder(order);
        settings.reversed = reversed;
        show(settings);
        QCOMPARE(linesOf(*model), lines);
    }

    // Only when it is the other way, so that the settings of before stay as they were.
    void reversedIsSavedOnlyWhenSet()
    {
        SessionListSettings settings;
        settings.order = SessionOrder::Title;
        QVERIFY(!settings.toJson().contains("reversed"));
        settings.reversed = true;
        const QJsonObject json = settings.toJson();
        QCOMPARE(json.value("reversed"), QJsonValue(true));
        QVERIFY(SessionListSettings::fromJson(json).reversed);
        // With an order that has no other way it changes nothing.
        SessionListSettings other = settings;
        other.reversed = false;
        QVERIFY(settings.isReversed() && !other.isReversed());
        settings.order = SessionOrder::Status;
        QVERIFY(!settings.isReversed());
    }

    // "needs_input" was an order of its own once. Each list keeps the order that it had.
    void readsTheOldOrder()
    {
        const auto read = [](const QJsonObject &json) {
            const SessionListSettings settings = SessionListSettings::fromJson(json);
            return std::tuple(settings.needsInputFirst, settings.order, settings.isReversed());
        };
        const std::tuple first(true, SessionOrder::LastActivity, false);
        QCOMPARE(read({}), first);
        QCOMPARE(read({{"order", "needs_input"}}), first);
        // A direction kept beside it did not count.
        QCOMPARE(read({{"order", "needs_input"}, {"reversed", true}}), first);
        QCOMPARE(read({{"order", "title"}, {"reversed", true}}),
                 std::tuple(false, SessionOrder::Title, true));

        SessionListSettings settings = SessionListSettings::fromJson({{"order", "needs_input"}});
        settings.reversed = true;
        const QJsonObject json = settings.toJson();
        QCOMPARE(json.value("order"), QJsonValue("last_activity"));
        QCOMPARE(json.value("needs_input_first"), QJsonValue(true));
        QCOMPARE(read(json), std::tuple(true, SessionOrder::LastActivity, true));
        settings.needsInputFirst = false;
        QCOMPARE(read(settings.toJson()), std::tuple(false, SessionOrder::LastActivity, true));
    }

    void searchNarrowsEveryList()
    {
        Session shop = madeSession("shop", SessionState::Working, "shop");
        shop.title = u"Fix the login"_s;
        shop.pulls = {PullLink{
            u"https://github.com/example/shop/pull/123"_s, u"github.com/example/shop"_s, 123, {}}};
        put(shop);
        Session site = madeSession("site", SessionState::Finished, "site");
        site.title = u"Write the docs"_s;
        Repo repo;
        repo.repo = u"gitlab.com/example/site"_s;
        repo.branch = u"docs-1234"_s;
        site.repos = {repo};
        RepoStatus forge;
        forge.repo = repo.repo;
        PullStatus merge;
        merge.number = 45;
        merge.title = u"Pages for the API"_s;
        forge.pulls = {merge};
        site.forge = {forge};
        put(site);
        put(madeSession("other", SessionState::Idle, "other"));
        show(groupedBy({}));
        QCOMPARE(model->sessionCount(), 3);

        const auto found = [this](const QString &text) {
            data->setSearch(text);
            QStringList lines = linesOf(*model);
            lines.sort();
            return lines;
        };
        QCOMPARE(found(u"LOGIN"_s), QStringList{"shop"});
        QCOMPARE(found(u"#123"_s), QStringList{"shop"});
        QCOMPARE(found(u"!45"_s), QStringList{"site"});
        QCOMPARE(found(u"api"_s), QStringList{"site"});           // a pull request's title
        QCOMPARE(found(u"#12"_s), QStringList{});                 // the number, not a part of it
        QCOMPARE(found(u"123"_s), (QStringList{"shop", "site"})); // also in a branch's name
        QCOMPARE(found(u"example docs"_s), QStringList{"site"});  // every word
        QCOMPARE(found(u"nothing like it"_s), QStringList{});
        QCOMPARE(model->sessionCount(), 0);
        QCOMPARE(found(u"  "_s), (QStringList{"other", "shop", "site"}));
        QVERIFY(data->search().isEmpty());
    }

    // What the groups name is not said again in each line.
    void saysWhereItRuns()
    {
        using Field = SessionLook::Field;
        SessionLayoutSet layouts;
        layouts.setLook(SessionLayoutSet::kFull, {.account = Field::Icon});
        data->layouts().change(layouts);
        put(madeSession("a"));
        show(groupedBy({GroupLevel::Machine}));
        using Fields = std::vector<SessionField>;
        QCOMPARE(model->rows()[1].fields, (Fields{{GroupLevel::Project, "example/shop"},
                                                  {GroupLevel::Account, "work", {}, true},
                                                  {GroupLevel::Agent, "claude"}}));
        QVERIFY(model->rows()[1].showsCategory);
        show(groupedBy({GroupLevel::Category, GroupLevel::Project, GroupLevel::Account}));
        QCOMPARE(model->rows()[3].fields,
                 (Fields{{GroupLevel::Agent, "claude"}, {GroupLevel::Machine, "laptop"}}));
        QVERIFY(!model->rows()[3].showsCategory);
        show(groupedBy({GroupLevel::Agent, GroupLevel::Project}));
        QCOMPARE(model->rows()[2].fields, (Fields{{GroupLevel::Account, "work", {}, true},
                                                  {GroupLevel::Machine, "laptop"}}));
        layouts.setLook(SessionLayoutSet::kFull,
                        {.account = Field::Hidden, .agent = Field::Always});
        data->layouts().change(layouts);
        QCOMPARE(model->rows()[2].fields,
                 (Fields{{GroupLevel::Agent, "claude"}, {GroupLevel::Machine, "laptop"}}));
    }

    void filters()
    {
        put(madeSession("a", SessionState::Working, "shop"));
        put(madeSession("b", SessionState::Working, "site"));
        put(madeSession("c", SessionState::Ended, "shop"));
        Session old = madeSession("d", SessionState::Finished, "shop");
        old.lastEventAt = currentTime() - 3h;
        put(old);

        SessionListSettings settings = groupedBy({});
        settings.filter.project.include = {"shop"};
        show(settings);
        QCOMPARE(linesOf(*model), (QStringList{"a", "d", "c"}));
        settings.filter.state.exclude = {"ended"};
        show(settings);
        QCOMPARE(linesOf(*model), (QStringList{"a", "d"}));
        settings.filter.maxAge = 1h;
        show(settings);
        QCOMPARE(linesOf(*model), QStringList{"a"});
        settings.filter.project.exclude = {"shop"}; // it always wins
        show(settings);
        QCOMPARE(linesOf(*model), QStringList());
    }

    void collapses()
    {
        put(madeSession("a", SessionState::Working, "shop"));
        put(madeSession("b", SessionState::Working, "site"));
        show(groupedBy({GroupLevel::Project, GroupLevel::Machine}));
        model->setCollapsed("project=shop", true);
        QCOMPARE(linesOf(*model), (QStringList{"[shop 1]", "[site 1]", " [laptop 1]", "  b"}));
        QVERIFY(model->rows()[0].isCollapsed);
        QCOMPARE(model->sessionCount(), 2);

        // It comes back collapsed, also after a start of the program.
        const QJsonObject saved = model->settings().toJson();
        show(SessionListSettings::fromJson(saved));
        QCOMPARE(linesOf(*model).size(), 4);

        model->setAllCollapsed(true);
        QCOMPARE(linesOf(*model), (QStringList{"[shop 1]", "[site 1]"}));
        model->setCollapsed("project=site", false);
        QCOMPARE(linesOf(*model), (QStringList{"[shop 1]", "[site 1]", " [laptop 1]"}));
        model->setAllCollapsed(false);
        QCOMPARE(linesOf(*model).size(), 6);
    }

    // A pinned group goes before the others at its level, whatever their own order.
    void pinsGroups()
    {
        put(madeSession("a", SessionState::NeedsInput, "shop"));
        put(madeSession("b", SessionState::Working, "site", "desktop"));
        put(madeSession("c", SessionState::Working, "site"));
        show(groupedBy({GroupLevel::Project, GroupLevel::Machine}));
        QCOMPARE(linesOf(*model), (QStringList{"[shop 1]", " [laptop 1]", "  a", "[site 2]",
                                               " [desktop 1]", "  b", " [laptop 1]", "  c"}));
        model->setPinned("project=site", true);
        model->setPinned("project=site/machine=laptop", true);
        QCOMPARE(linesOf(*model), (QStringList{"[site 2]", " [laptop 1]", "  c", " [desktop 1]",
                                               "  b", "[shop 1]", " [laptop 1]", "  a"}));
        QVERIFY(model->rows()[0].isPinned);
        QVERIFY(!model->rows()[5].isPinned);

        // It stays pinned after a start of the program.
        const SessionListSettings pinned =
            SessionListSettings::fromJson(model->settings().toJson());
        QCOMPARE(pinned.pinned, (QStringList{"project=site", "project=site/machine=laptop"}));
        model->setPinned("project=site", false);
        QCOMPARE(linesOf(*model).first(), u"[shop 1]"_s);
        QVERIFY(!model->settings().toJson().value("pinned").toArray().contains("project=site"));
    }

    // What may end soonest first, by the pace of its list, then the others by their last activity.
    void ordersByWhatMayFinishFirst()
    {
        const Time now = currentTime();
        const auto add = [&](const char *id, std::chrono::minutes since, std::chrono::minutes step,
                             std::chrono::minutes last) {
            Session session = madeSession(id, SessionState::Working);
            session.lastEventAt = now - last;
            if (since.count() > 0) {
                // One step done, one going on since `step` ago, one to come.
                session.tasks = {{u"Look"_s, Task::Status::Completed, {}},
                                 {u"Build"_s, Task::Status::InProgress, now - step},
                                 {u"Test"_s, Task::Status::Pending, {}}};
                session.tasksSince = now - since;
                session.tasksAt = now - step;
            }
            put(session);
        };
        add("slow", 120min, 60min, 3min);   // an hour a step: 1 h left
        add("fast", 15min, 5min, 4min);     // 10 min a step: 15 min left
        add("halfway", 70min, 40min, 5min); // 30 min a step: 20 min left
        add("none", 0min, 0min, 1min);
        add("older", 0min, 0min, 2min);
        SessionListSettings settings = groupedBy({});
        settings.order = SessionOrder::Finish;
        settings.needsInputFirst = false;
        show(settings);
        QCOMPARE(linesOf(*model), (QStringList{"fast", "halfway", "slow", "none", "older"}));
        QVERIFY(!canReverse(SessionOrder::Finish));
        QCOMPARE(SessionListSettings::fromJson(settings.toJson()).order, SessionOrder::Finish);
    }

    // A change of one session tells the view about that one only.
    void followsChanges()
    {
        for (int i = 0; i < 20; ++i)
            put(madeSession(QString::number(i), SessionState::Working,
                            QStringLiteral("p%1").arg(i % 4)));
        show({});
        const QSignalSpy reset(model.get(), &QAbstractItemModel::modelReset);
        const QSignalSpy changed(model.get(), &QAbstractItemModel::dataChanged);
        const QSignalSpy inserted(model.get(), &QAbstractItemModel::rowsInserted);

        Session session = data->find("7")->session;
        session.title = "Another title";
        data->put(session);
        QTRY_COMPARE(changed.size(), 1);
        QCOMPARE(model->at(model->rowOf("7"))->session->session.title,
                 QStringLiteral("Another title"));

        data->put(madeSession("new", SessionState::Working, "p1"));
        QTRY_COMPARE(inserted.size(), 1);
        QCOMPARE(reset.size(), 0);
    }

    void doesNothingWhileHidden()
    {
        show({});
        model->setActive(false);
        const QSignalSpy told(data.get(), &CollectorData::sessionsChanged);
        data->put(madeSession("a"));
        QTRY_COMPARE(told.size(), 1);
        QCOMPARE(model->rowCount(), 0);
        model->setActive(true);
        QCOMPARE(model->rowCount(), 2);
    }

    void dragsToAnotherCategory()
    {
        Session work = madeSession("a");
        work.category = {7, "Work", "#4a7bd0", SessionCategory::Source::Manual};
        put(work);
        put(madeSession("b"));
        show(groupedBy({GroupLevel::Category, GroupLevel::Project}));
        QCOMPARE(linesOf(*model), (QStringList{"[Work 1]", " [example/shop 1]", "  a",
                                               "[Uncategorized 1]", " [example/shop 1]", "  b"}));

        const std::unique_ptr<QMimeData> mime(model->mimeData({model->index(5)}));
        QVERIFY(mime);
        const auto canDrop = [&](int row) {
            return model->canDropMimeData(mime.get(), Qt::MoveAction, -1, -1, model->index(row));
        };
        QVERIFY(canDrop(0));
        QVERIFY(canDrop(1)); // anything in the group stands for it
        QVERIFY(canDrop(2));
        QVERIFY(!canDrop(3));                         // it is there already
        QVERIFY(!model->mimeData({model->index(0)})); // a group stays

        // Without groups of categories there is nowhere to drop it.
        show(groupedBy({GroupLevel::Project}));
        QVERIFY(!canDrop(0));
    }

    void settingsKeepWhatTheyDoNotKnow()
    {
        const QJsonObject json{
            {"filter", QJsonObject{{"colour", "red"},
                                   {"state", QJsonObject{{"exclude", QJsonArray{"ended"}}}}}},
            {"group", QJsonArray{"account", "planet", "account", "state"}},
            {"order", "title"},
            {"layout", "calm"},
            {"summaries", false}, // of a version without layouts
            {"later", 1}};
        SessionListSettings settings = SessionListSettings::fromJson(json);
        QCOMPARE(settings.group, (QList{GroupLevel::Account, GroupLevel::State}));
        QCOMPARE(settings.order, SessionOrder::Title);
        QCOMPARE(settings.filter.state.exclude, QStringList{"ended"});
        QCOMPARE(settings.layout, "calm");

        settings.filter.state = {};
        const QJsonObject written = settings.toJson();
        QCOMPARE(written.value("later").toInt(), 1);
        QCOMPARE(written.value("layout").toString(), "calm");
        QCOMPARE(written.value("summaries"), QJsonValue(false));
        QCOMPARE(written.value("filter").toObject(), (QJsonObject{{"colour", "red"}}));
        QCOMPARE(SessionListSettings::fromJson(written).toJson(), written);

        // The default is not written.
        settings.layout.clear();
        QVERIFY(!settings.toJson().contains("layout"));

        // A switch hid the ended ones before the filter alone did.
        const SessionListSettings hidden = SessionListSettings::fromJson(
            {{"ended", false}, {"filter", QJsonObject{{"max_age_seconds", 60}}}});
        QCOMPARE(hidden.filter.state.exclude, QStringList{"ended"});
        QCOMPARE(hidden.filter.maxAge, 60s);
        QVERIFY(!hidden.toJson().contains("ended"));
        QCOMPARE(SessionListSettings::fromJson(hidden.toJson()).toJson(), hidden.toJson());
        QCOMPARE(
            SessionListSettings::fromJson(
                {{"ended", false},
                 {"filter", QJsonObject{{"state", QJsonObject{{"exclude", QJsonArray{"ended"}}}}}}})
                .filter.state.exclude,
            QStringList{"ended"});
        QVERIFY(SessionListSettings::fromJson({{"ended", true}}).filter.isEmpty());

        // No groups is not the same as nothing said about them.
        QVERIFY(SessionListSettings::fromJson({{"group", QJsonArray()}}).group.isEmpty());
        QCOMPARE(SessionListSettings::fromJson({}).group, QList{GroupLevel::Project});
    }

private:
    void put(const Session &session) { data->put(session); }
    void show(const SessionListSettings &settings) { model->setSettings(settings); }

    std::unique_ptr<FakeChoice> choice;
    std::unique_ptr<CollectorData> data;
    std::unique_ptr<SessionListModel> model;
    std::unique_ptr<QAbstractItemModelTester> tester;
};

QTEST_GUILESS_MAIN(SessionListTest)
#include "tst_sessionlist.moc"
