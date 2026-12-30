// The session list without a widget: what changes it, its settings, and the texts that the shared
// cases do not have. Its filter, groups and order are in those cases, which tst_viewcases runs.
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

    // What the groups name is not said again in each line.
    void saysWhereItRuns()
    {
        using Field = SessionLook::Field;
        SessionLayoutSet layouts;
        layouts.setLook(SessionLayoutSet::kFull, {.account = Field::Icon});
        data->layouts().change(layouts);
        // Of one account alone there is no pill.
        data->setAccounts({{.id = "1", .agent = "claude", .name = "work", .places = {}},
                           {.id = "2", .agent = "claude", .name = "home", .places = {}}});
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
        layouts.setLook(SessionLayoutSet::kFull, {.account = Field::Hidden, .agent = Field::Icon});
        data->layouts().change(layouts);
        QCOMPARE(model->rows()[2].fields, (Fields{{GroupLevel::Machine, "laptop"}}));
    }

    // The picture is there besides the pill, and the name in its place.
    void hasTheProjectAtTheTitle()
    {
        using Field = SessionLook::Field;
        using Place = SessionLook::ProjectPlace;
        put(madeSession("a"));
        const auto look = [this](Field project, Place place) {
            SessionLayoutSet layouts;
            layouts.setLook(SessionLayoutSet::kFull, {.project = project, .projectPlace = place});
            data->layouts().change(layouts);
        };
        const auto hasPill = [this](int row) {
            const std::vector<SessionField> &fields = model->rows()[size_t(row)].fields;
            return std::ranges::find(fields, GroupLevel::Project, &SessionField::level) !=
                   fields.end();
        };
        const auto atTitle = [this](int row) {
            return model->rows()[size_t(row)].projectAtTitle;
        };
        const SessionField shop{GroupLevel::Project, "example/shop"};
        const SessionField icon{GroupLevel::Project, "example/shop", {}, true};
        show(groupedBy({GroupLevel::Machine}));
        look(Field::Name, Place::Pills);
        QVERIFY(hasPill(1) && !atTitle(1));
        look(Field::Name, Place::Picture);
        QVERIFY(hasPill(1));
        QCOMPARE(atTitle(1), shop);
        look(Field::Hidden, Place::Picture);
        QVERIFY(!hasPill(1));
        QCOMPARE(atTitle(1), shop);
        look(Field::Name, Place::AfterTitle);
        QVERIFY(!hasPill(1));
        QCOMPARE(atTitle(1), shop);
        look(Field::Icon, Place::AfterTitle);
        QCOMPARE(atTitle(1), icon);
        look(Field::Hidden, Place::AfterTitle);
        QVERIFY(!hasPill(1) && !atTitle(1));

        // The heading says it already.
        show(groupedBy({GroupLevel::Project}));
        for (const Place place : {Place::Picture, Place::AfterTitle}) {
            look(Field::Name, place);
            QVERIFY(!hasPill(1) && !atTitle(1));
        }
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
        QCOMPARE(linesOf(*model), (QStringList{"[Work 1]", " [shop 1]", "  a", "[Uncategorized 1]",
                                               " [shop 1]", "  b"}));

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
                                   {"status", QJsonObject{{"exclude", QJsonArray{"ended"}}}}}},
            {"group", QJsonArray{"account", "planet", "account", "status"}},
            {"order", "title"},
            {"layout", "calm"},
            {"later", 1}};
        SessionListSettings settings = SessionListSettings::fromJson(json);
        QCOMPARE(settings.group, (QList{GroupLevel::Account, GroupLevel::Status}));
        QCOMPARE(settings.order, SessionOrder::Title);
        QCOMPARE(settings.filter.status.exclude, QStringList{"ended"});
        QCOMPARE(settings.layout, "calm");

        settings.filter.status = {};
        const QJsonObject written = settings.toJson();
        QCOMPARE(written.value("later").toInt(), 1);
        QCOMPARE(written.value("layout").toString(), "calm");
        QCOMPARE(written.value("filter").toObject(), (QJsonObject{{"colour", "red"}}));
        QCOMPARE(SessionListSettings::fromJson(written).toJson(), written);

        // The defaults are not written.
        settings.layout.clear();
        QVERIFY(!settings.toJson().contains("layout"));
        QVERIFY(!settings.toJson().contains("reversed"));
        for (const char *key : {"then_by", "then_reversed", "finished"})
            QVERIFY2(!settings.toJson().contains(QLatin1StringView(key)), key);

        // No groups is not the same as nothing said about them.
        QVERIFY(SessionListSettings::fromJson({{"group", QJsonArray()}}).group.isEmpty());
        QCOMPARE(SessionListSettings::fromJson({}).group, QList{GroupLevel::Project});
    }

    void wordsOfATrouble()
    {
        const Time now = currentTime();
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
    }

    void wordsOfAFilter()
    {
        SessionFilter filter;
        filter.status = {{"working"}, {"ended"}};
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

        filter = {};
        filter.active.include = {"now"};
        QCOMPARE(texts::filter(filter, {}), QStringLiteral("active now"));
        filter.active = {{}, {"now"}};
        QCOMPARE(texts::filter(filter, {}), QStringLiteral("not active now"));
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
