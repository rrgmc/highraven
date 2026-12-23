// A secondary takes its primary's settings whole, or nothing of them (docs/one-app.md, "Copying").
#include "Events.h"
#include "TestServer.h"
#include "collector/SettingsCopy.h"
#include "protocol/SessionMark.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>
#include <optional>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

const QJsonObject kGitHub{
    {"host"_L1, "github.com"_L1}, {"kind"_L1, "github"_L1}, {"token"_L1, "SECRET-1"_L1}};

QJsonObject category(qint64 id, const QString &name, const QString &colour = u"#0d6efd"_s)
{
    return {{"id"_L1, id}, {"name"_L1, name}, {"colour"_L1, colour}};
}

// What a primary gives a secondary: two categories, of which "work" has the name of one here.
QJsonObject primarySet()
{
    return {
        {"revision"_L1, 7},
        {"role"_L1, "primary"_L1},
        {"categories"_L1, QJsonObject{{"categories"_L1, QJsonArray{category(7, u"Personal"_s),
                                                                   category(9, u"work"_s)}},
                                      {"projects"_L1, QJsonObject{{"example/shop"_L1, 7}}}}},
        {"accounts"_L1, QJsonArray{QJsonObject{{"id"_L1, "0a1b"_L1}, {"name"_L1, "job"_L1}}}},
        {"looks"_L1, QJsonArray{QJsonObject{{"field"_L1, "machine"_L1},
                                            {"value"_L1, "laptop"_L1},
                                            {"icon"_L1, "lucide:laptop"_L1},
                                            {"shows"_L1, "icon"_L1}}}},
        // Each with one that this collector is too old to know.
        {"rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}, {"wander_off"_L1, "3m"_L1}}},
        {"notify"_L1, QJsonObject{{"error"_L1, false},
                                  {"rain"_L1, true},
                                  {"phones"_L1, "away"_L1},
                                  {"away_after"_L1, "10m"_L1}}},
        {"ntfy"_L1,
         QJsonObject{{"address"_L1, "https://ntfy.example/home"_L1}, {"has_token"_L1, true}}},
        {"forges"_L1, QJsonArray{kGitHub}},
        {"some_day"_L1, "what a newer primary adds"_L1},
    };
}

QJsonObject fileOf(const TestServer &server)
{
    QFile file(server.paths.configFile(App::Collector));
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()
                                          : QJsonObject();
}

// `json` with `value` at `path`, such as {"categories", "projects"}.
QJsonObject with(QJsonObject json, const QStringList &path, const QJsonValue &value)
{
    if (path.size() == 1) {
        json.insert(path.first(), value);
        return json;
    }
    json.insert(path.first(), with(json.value(path.first()).toObject(), path.sliced(1), value));
    return json;
}

const Fingerprint kPrimary = *Fingerprint::fromString(kPrimaryFingerprint);

} // namespace

class SettingsCopyTest : public QObject
{
    Q_OBJECT

private slots:
    void takesTheWholeSet();
    void keepsCategoriesByIdOnceCopied();
    void changesNothingWithAMistake_data();
    void changesNothingWithAMistake();
    void keepsWhatItIsTooOldToKnow();
    void dropsTheForges();
    void knowsWhoseForgesTheyAre();
};

// The primary's IDs, and the sessions here keep what has a name there.
void SettingsCopyTest::takesTheWholeSet()
{
    TestServer server(
        TestServer::secondary(R"(, "ntfy": {"address": "https://ntfy.example/own"})"));
    Board &board = *server.board;
    const Category work = board.addCategory(u"Work"_s, {});
    const Category misc = board.addCategory(u"Misc"_s, {});
    board.setProjectCategory(u"example/other"_s, misc.id);
    Script byName(u"by-name"_s), lost(u"lost"_s), none(u"none"_s), byProject(u"by-project"_s);
    Event named = byName.turn(kNoon);
    named.account.clear();
    named.accountId = u"0a1b"_s;
    board.apply({named, lost.turn(kNoon), none.turn(kNoon), byProject.turn(kNoon)});
    board.setSessionCategory(byName.key(), work.id);
    board.setSessionCategory(lost.key(), misc.id);
    board.setSessionCategory(none.key(), 0); // Uncategorized by hand
    board.setAccountName(u"0a1b"_s, u"mine"_s);
    board.setLook({u"agent"_s, u"claude"_s, {{}, PillLook::Shows::Icon, {}}});
    const qint64 revision = server.settings.revision();
    const qint64 marked = server.board.store().newestMarkNumber();
    QSignalSpy told(&server.settings, &SettingsDesk::changed);

    SettingsCopy copy(server.paths, kPrimary, board, server.settings, server.forges);
    QString error;
    const Time at = timeFromText(u"2026-12-21T08:00:00Z");
    QVERIFY2(copy.take(primarySet(), at, error), qPrintable(error));

    const Categories categories = board.categories();
    QCOMPARE(categories.categories,
             (QList<Category>{{7, u"Personal"_s, u"#0d6efd"_s}, {9, u"work"_s, u"#0d6efd"_s}}));
    QCOMPARE(categories.projects, (QMap<QString, qint64>{{u"example/shop"_s, 7}}));
    QCOMPARE(board.accountNames(), (QHash<QString, QString>{{u"0a1b"_s, u"job"_s}}));
    PillLooks looks;
    looks.set(u"machine"_s, u"laptop"_s, {u"lucide:laptop"_s, PillLook::Shows::Icon, {}});
    QCOMPARE(board.looks(), looks); // in place of its own
    QCOMPARE(server.board.store().looks(), looks);
    QCOMPARE(server.board.store().categories(), categories); // stored, not only shown
    // Its own "Work" is the primary's "work", by name.
    QCOMPARE(board.session(byName.key()).category.id, qint64(9));
    QCOMPARE(board.session(byName.key()).category.source, SessionCategory::Source::Manual);
    QCOMPARE(board.session(byName.key()).account, u"job"_s);
    // "Misc" is gone there: the session follows its project's default, the primary's.
    QCOMPARE(board.session(lost.key()).category.id, qint64(7));
    QCOMPARE(board.session(lost.key()).category.source, SessionCategory::Source::Project);
    QCOMPARE(board.session(none.key()).category.id, qint64(0));
    QCOMPARE(board.session(none.key()).category.source, SessionCategory::Source::Manual);
    QCOMPARE(board.session(byProject.key()).category.id, qint64(7));
    // The copy makes no mark. The marks by hand go to the primary with its IDs, but not one of a
    // category that is gone.
    QCOMPARE(server.board.store().newestMarkNumber(), marked);
    QList<SessionMark> pending = board.pendingMarks(u"laptop"_s);
    std::ranges::sort(pending, {}, &SessionMark::session);
    QCOMPARE(pending.size(), 2);
    QCOMPARE(pending[0].session, byName.key());
    QCOMPARE(pending[0].category, std::optional<qint64>(9));
    QCOMPARE(pending[1].session, none.key());
    QCOMPARE(pending[1].category, std::optional<qint64>(0));
    // A new category takes no ID of the primary's.
    QVERIFY(server.board.store().addCategory(u"Later"_s, u"#123456"_s) > 9);

    // In config.json, readable by its owner only, with its own ntfy.
    const QJsonObject file = fileOf(server);
    QCOMPARE(file["forges"_L1].toArray(), QJsonArray{kGitHub});
    QCOMPARE(file["rules"_L1].toObject(), primarySet()["rules"_L1].toObject());
    QCOMPARE(file["notify"_L1].toObject(), primarySet()["notify"_L1].toObject());
    // And it runs with them, for the phones of its own.
    QVERIFY(server.settings.running().notices.phones == NoticeRules::Phones::Away);
    QVERIFY(server.settings.running().notices.awayAfter == 10min);
    QCOMPARE(file["ntfy"_L1]["address"_L1].toString(), u"https://ntfy.example/own"_s);
    QCOMPARE(file["primary"_L1]["copied_at"_L1].toString(), timeToText(at));
    QVERIFY(isPrivate(server.paths.configFile(App::Collector)));
    QVERIFY(!file.contains("some_day"_L1));

    // It counts at once.
    QCOMPARE(server.settings.running().rules.stuck, 1h);
    QVERIFY(!server.settings.running().notices.error);
    QCOMPARE(server.settings.running().primary->copiedAt, at);
    QCOMPARE(server.forges.tokens().size(), 1);
    QVERIFY(server.settings.revision() > revision);
    QVERIFY(!told.isEmpty());
    const QJsonObject shared = server.get(u"/settings"_s).json;
    QCOMPARE(shared["copied_at"_L1].toString(), timeToText(at));
    QCOMPARE(shared["rules"_L1]["stuck"_L1].toString(), u"1h"_s);
}

// Once they are the primary's, a category that it renames stays the session's.
void SettingsCopyTest::keepsCategoriesByIdOnceCopied()
{
    TestServer server(TestServer::secondary());
    Board &board = *server.board;
    Script s(u"s1"_s, u"example/none"_s);
    board.apply({s.turn(kNoon)});
    SettingsCopy copy(server.paths, kPrimary, board, server.settings, server.forges);
    QString error;
    QVERIFY2(copy.take(primarySet(), kNoon, error), qPrintable(error));
    board.setSessionCategory(s.key(), 9);

    const QJsonObject renamed =
        with(primarySet(), {u"categories"_s, u"categories"_s},
             QJsonArray{category(9, u"Job"_s, u"#198754"_s), category(7, u"Personal"_s)});
    QVERIFY2(copy.take(renamed, kNoon, error), qPrintable(error));
    QCOMPARE(board.session(s.key()).category.id, qint64(9));
    QCOMPARE(board.session(s.key()).category.name, u"Job"_s);
    QCOMPARE(board.categories().categories.first().id, qint64(9)); // in the primary's order

    // The database knows it, so a copy after a restart does too.
    QCOMPARE(server.board.store().categoriesFrom(), kPrimaryFingerprint);
    const QJsonObject other = with(renamed, {u"categories"_s, u"categories"_s},
                                   QJsonArray{category(9, u"Day job"_s), category(7, u"Job"_s)});
    SettingsCopy again(server.paths, kPrimary, board, server.settings, server.forges);
    QVERIFY2(again.take(other, kNoon, error), qPrintable(error));
    QCOMPARE(board.session(s.key()).category.id, qint64(9));
}

void SettingsCopyTest::changesNothingWithAMistake_data()
{
    QTest::addColumn<QJsonObject>("set");
    const QJsonObject set = primarySet();
    const QStringList list{u"categories"_s, u"categories"_s};
    QTest::newRow("two of one ID")
        << with(set, list, QJsonArray{category(7, u"A"_s), category(7, u"B"_s)});
    QTest::newRow("two of one name")
        << with(set, list, QJsonArray{category(7, u"Work"_s), category(8, u"work"_s)});
    QTest::newRow("no ID") << with(set, list, QJsonArray{category(0, u"A"_s)});
    QTest::newRow("no name") << with(set, list, QJsonArray{category(7, u" "_s)});
    QTest::newRow("a colour") << with(set, list, QJsonArray{category(7, u"A"_s, u"red"_s)});
    QTest::newRow("a project's default")
        << with(set, {u"categories"_s, u"projects"_s}, QJsonObject{{"example/shop"_L1, 3}});
    QTest::newRow("no categories") << with(set, {u"categories"_s}, QJsonArray());
    QTest::newRow("an account") << with(set, {u"accounts"_s},
                                        QJsonArray{QJsonObject{{"id"_L1, "0a1b"_L1}}});
    QTest::newRow("looks") << with(set, {u"looks"_s}, u"none"_s);
    QTest::newRow("a rule") << with(set, {u"rules"_s}, QJsonObject{{"stuck"_L1, "soon"_L1}});
    QTest::newRow("no rules") << with(set, {u"rules"_s}, QJsonValue());
    QTest::newRow("a notice") << with(set, {u"notify"_s}, QJsonObject{{"error"_L1, "yes"_L1}});
    QTest::newRow("phones that nobody can tell about") << with(
        set, {u"notify"_s}, QJsonObject{{"phones"_L1, "away"_L1}, {"computers"_L1, "all"_L1}});
    QTest::newRow("no tokens") << with(set, {u"forges"_s}, QJsonValue());
    QTest::newRow("a token") << with(set, {u"forges"_s},
                                     QJsonArray{QJsonObject{{"host"_L1, "github.com"_L1}}});
}

void SettingsCopyTest::changesNothingWithAMistake()
{
    QFETCH(const QJsonObject, set);
    TestServer server(TestServer::secondary(
        R"(, "rules": {"stuck": "5m"}, "forges": [{"host": "gitlab.com", "kind": "gitlab", )"
        R"("token": "SECRET-0"}])"));
    Board &board = *server.board;
    Script s(u"s1"_s);
    board.apply({s.turn(kNoon)});
    const Category own = board.addCategory(u"Own"_s, {});
    board.setSessionCategory(s.key(), own.id);
    const QJsonObject file = fileOf(server);
    const QJsonObject settings = server.get(u"/settings"_s).json;

    SettingsCopy copy(server.paths, kPrimary, board, server.settings, server.forges);
    QString error;
    QVERIFY(!copy.take(set, kNoon, error));
    QVERIFY(!error.isEmpty());
    QVERIFY2(!error.contains("SECRET"_L1), qPrintable(error));
    QCOMPARE(fileOf(server), file);
    QCOMPARE(server.get(u"/settings"_s).json, settings); // the revision too
    QCOMPARE(server.board.store().categories().categories, QList<Category>{own});
    QCOMPARE(board.session(s.key()).category.id, own.id);
    QCOMPARE(server.forges.tokens().size(), 0); // the test's poller started with none
}

// docs/one-app.md, "Copying": kept and not used, and the collector starts again with them.
void SettingsCopyTest::keepsWhatItIsTooOldToKnow()
{
    TestServer server(TestServer::secondary());
    SettingsCopy copy(server.paths, kPrimary, *server.board, server.settings, server.forges);
    QString error;
    QVERIFY2(copy.take(primarySet(), kNoon, error), qPrintable(error));
    const auto config = CollectorConfig::load(server.paths, error);
    QVERIFY2(config, qPrintable(error));
    QCOMPARE(config->rules.stuck, 1h);
    QCOMPARE(fileOf(server)["rules"_L1]["wander_off"_L1].toString(), u"3m"_s);
    QCOMPARE(CollectorConfig::warnings(fileOf(server)), QStringList());
    // A primary's own file says that it has them.
    QJsonObject primary = fileOf(server);
    primary.remove("role"_L1);
    primary.remove("primary"_L1);
    QVERIFY2(CollectorConfig::fromJson(server.paths, primary, error), qPrintable(error));
    const QString warnings = CollectorConfig::warnings(primary).join(u' ');
    QVERIFY2(warnings.contains("wander_off"_L1), qPrintable(warnings));
}

// An entry that another computer added on the primary is asked with the same care here.
void SettingsCopyTest::knowsWhoseForgesTheyAre()
{
    TestServer server(TestServer::secondary());
    SettingsCopy copy(server.paths, kPrimary, *server.board, server.settings, server.forges);
    QString error;
    QJsonObject set = primarySet();
    QVERIFY2(copy.take(set, kNoon, error), qPrintable(error)); // one that is older
    QVERIFY(server.forges.byOthers().isEmpty());
    set.insert("forges_of_others"_L1, QJsonArray{0});
    QVERIFY2(copy.take(set, kNoon, error), qPrintable(error));
    QCOMPARE(server.forges.byOthers().size(), 1);
    set.insert("forges_of_others"_L1, QJsonArray());
    QVERIFY2(copy.take(set, kNoon, error), qPrintable(error));
    QVERIFY(server.forges.byOthers().isEmpty());
    set.insert("forges_of_others"_L1, QJsonArray{1});
    QVERIFY(!copy.take(set, kNoon, error));
}

// docs/one-app.md, "Becoming a secondary": taken back, it deletes the copied tokens, and keeps the
// rest.
void SettingsCopyTest::dropsTheForges()
{
    TestServer server(TestServer::secondary());
    SettingsCopy copy(server.paths, kPrimary, *server.board, server.settings, server.forges);
    QString error;
    QVERIFY2(copy.take(primarySet(), kNoon, error), qPrintable(error));
    const qint64 revision = server.settings.revision();
    QVERIFY2(copy.dropForges(error), qPrintable(error));
    const QJsonObject file = fileOf(server);
    QVERIFY(!file.contains("forges"_L1));
    QCOMPARE(file["rules"_L1].toObject(), primarySet()["rules"_L1].toObject());
    QCOMPARE(server.forges.tokens().size(), 0);
    QCOMPARE(server.board->categories().categories.size(), 2);
    QVERIFY(server.settings.revision() > revision);
    QVERIFY2(copy.dropForges(error), qPrintable(error)); // harmless again
}

QTEST_GUILESS_MAIN(SettingsCopyTest)
#include "tst_settingscopy.moc"
