#include "Events.h"
#include "collector/ForgeStore.h"
#include "collector/MachineStore.h"
#include "collector/Migrations.h"
#include "collector/Store.h"

#include <QDir>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTest>

#include <chrono>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

class StoreTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void leavesNoWalFile();
    void keepsEverything();
    void knowsAnEventAgain();
    void undoesAnUnfinishedTransaction();
    void refusesANewerDatabase();
    void refusesAFileThatIsNoDatabase();
    void neverUsesANoticesIdAgain();
    void upgradesAnOlderDatabase_data();
    void upgradesAnOlderDatabase();
    void givesOldMarksATime();
    void makesMarksOfTheLevels();
    void renamesTheStateOfAFinishedTurn();
    void takesOldMachinesForMachines();
    void sendsOldNoticesToPhones();
    void remembersWhatWasHandled();
    void givesOldSessionsNoOwner();
    void keepsWhatTheForgesSaid();

private:
    QString file() const { return m_folder->filePath(u"collector.db"_s); }
    // Runs a statement beside the store.
    void run(const QString &statement);

    std::unique_ptr<QTemporaryDir> m_folder;
};

void StoreTest::init()
{
    m_folder = std::make_unique<QTemporaryDir>();
}

void StoreTest::run(const QString &statement)
{
    {
        QSqlDatabase database = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"beside"_s);
        database.setDatabaseName(file());
        QVERIFY(database.open());
        QSqlQuery query(database);
        QVERIFY(query.exec(u"PRAGMA synchronous = OFF"_s)); // each would wait for the disk
        QVERIFY2(query.exec(statement), qPrintable(query.lastError().text()));
    }
    QSqlDatabase::removeDatabase(u"beside"_s);
}

void StoreTest::leavesNoWalFile()
{
    Script s(u"s1"_s);
    {
        Store store(file());
        store.addSession(s.key(), false);
        QVERIFY(store.addEvent(s.start(kNoon)));
        QVERIFY(QFile::exists(file() + u"-wal"_s));
    }
    QCOMPARE(QDir(m_folder->path()).entryList(QDir::Files), QStringList{u"collector.db"_s});
}

void StoreTest::keepsEverything()
{
    Script s(u"s1"_s);
    Event event = s.question(kNoon, u"Which one?"_s);
    const Store::Attention held{u"on_hold"_s, u"The vendor"_s, kNoon, kNoon + 1h, u"e1"_s};
    const Store::Attention pinned{Store::Attention::kOn, {}, kNoon + 1h, kNoon + 1h, {}};
    qint64 work = 0;
    qint64 home = 0;
    {
        Store store(file());
        QCOMPARE(store.newestNoticeId(), 0);
        QVERIFY(!isSet(store.logStart()));
        work = store.addCategory(u"Work"_s, u"#0d6efd"_s);
        home = store.addCategory(u"Home"_s, u"#198754"_s);
        store.orderCategories({home, work});
        store.setProjectCategory(u"example/shop"_s, work);
        store.addSession(s.key(), false);
        QVERIFY(store.addEvent(event));
        store.setArchived(s.key(), true, kNoon + 1h);
        store.setSessionCategory(s.key(), true, home);
        QCOMPARE(store.nextMarkNumber(), 1);
        QCOMPARE(store.nextMarkNumber(), 2);
        store.setMarks(s.key(), {true, kNoon + 1h, kNoon + 2h, 2, Store::Marks::Category});
        store.setMarksFetched(12);
        store.setBase(s.key(), {{"x"_L1, 1}});
        store.setAside(s.key(), u"e1"_s);
        store.setAttention(s.key(), Store::Attention::kLevel,
                           {u"muted"_s, {}, kNoon, kNoon, u"e1"_s});
        store.setAttention(s.key(), Store::Attention::kLevel, held);
        store.setAttention(s.key(), u"pinned"_s, pinned);
        store.setLogStart(kNoon - 1h);
    }
    const Store store(file());
    const QList<Store::StoredSession> sessions = store.sessions();
    QCOMPARE(sessions.size(), 1);
    QCOMPARE(sessions.first().id, s.key());
    QVERIFY(sessions.first().archived);
    QVERIFY(sessions.first().unarchivedAt == kNoon + 1h);
    QCOMPARE(sessions.first().asideWait, u"e1"_s);
    QCOMPARE(
        sessions.first().attention,
        (QMap<QString, Store::Attention>{{Store::Attention::kLevel, held}, {u"pinned"_s, pinned}}));
    QVERIFY(sessions.first().isCategoryManual);
    QCOMPARE(sessions.first().categoryId, home);
    QCOMPARE(sessions.first().base, (QJsonObject{{"x"_L1, 1}}));
    QCOMPARE(sessions.first().marks,
             (Store::Marks{true, kNoon + 1h, kNoon + 2h, 2, Store::Marks::Category}));
    QCOMPARE(store.newestMarkNumber(), 2);
    QCOMPARE(store.marksFetched(), 12);
    QCOMPARE(store.base(s.key()), (QJsonObject{{"x"_L1, 1}}));
    QCOMPARE(store.categories().categories.size(), 2);
    QCOMPARE(store.categories().categories.first().name, u"Home"_s);
    QCOMPARE(store.categories().projects.value(u"example/shop"_s), work);
    QVERIFY(store.logStart() == kNoon - 1h);
    QList<QJsonObject> events;
    store.readEvents({}, [&events](Event &&read) { events.append(read.toJson()); });
    QCOMPARE(events, QList{event.toJson()});
}

void StoreTest::knowsAnEventAgain()
{
    Script s(u"s1"_s);
    const Event event = s.start(kNoon);
    Store store(file());
    store.addSession(s.key(), false);
    QVERIFY(store.addEvent(event));
    QVERIFY(!store.addEvent(event));
    QCOMPARE(store.eventCount(), 1);
}

void StoreTest::undoesAnUnfinishedTransaction()
{
    Script s(u"s1"_s);
    Store store(file());
    {
        const Store::Transaction transaction(store);
        store.addSession(s.key(), false);
    }
    QVERIFY(store.sessions().isEmpty());
    // An event of a session that is not there breaks a foreign key, not the store.
    QVERIFY_THROWS_EXCEPTION(StoreError, store.addEvent(s.start(kNoon)));
    store.addSession(s.key(), false);
    QVERIFY(store.addEvent(s.start(kNoon)));
}

void StoreTest::refusesANewerDatabase()
{
    {
        Store store(file());
    }
    run(u"PRAGMA user_version = %1"_s.arg(migrations().size() + 1));
    try {
        Store store(file());
        QFAIL("it was opened");
    } catch (const StoreError &error) {
        QVERIFY2(error.message().contains("newer High Raven"_L1), qPrintable(error.message()));
    }
}

void StoreTest::refusesAFileThatIsNoDatabase()
{
    QFile broken(file());
    QVERIFY(broken.open(QIODevice::WriteOnly));
    broken.write(QByteArray(5000, 'x'));
    broken.close();
    QVERIFY_THROWS_EXCEPTION(StoreError, Store{file()});
}

void StoreTest::neverUsesANoticesIdAgain()
{
    Notice notice;
    notice.kind = u"needs_input"_s;
    notice.time = kNoon;
    Store store(file());
    QCOMPARE(store.addNotice(notice), 1);
    QCOMPARE(store.addNotice(notice), 2);
    QCOMPARE(store.noticesAfter(1, kNoon).size(), 1);
    QCOMPARE(store.noticesAfter(1, kNoon).first().id, 2);
    QVERIFY(store.noticesAfter(1, kNoon + 1s).isEmpty());
    store.deleteNotices(kNoon + 1s);
    QCOMPARE(store.newestNoticeId(), 2);
    QCOMPARE(store.addNotice(notice), 3);
}

void StoreTest::upgradesAnOlderDatabase_data()
{
    QTest::addColumn<qsizetype>("version");
    for (qsizetype version = 1; version < migrations().size(); ++version)
        QTest::addRow("version %lld", qlonglong(version)) << version;
}

void StoreTest::upgradesAnOlderDatabase()
{
    QFETCH(const qsizetype, version);
    for (const QStringList &step : migrations().first(version)) {
        for (const QString &statement : step)
            run(statement);
    }
    run(u"PRAGMA user_version = %1"_s.arg(version));
    run(u"INSERT INTO categories (name, colour, position) VALUES ('Work', '#0d6efd', 0)"_s);
    run(u"INSERT INTO sessions (id) VALUES ('claude:s1')"_s);
    if (version >= 3)
        run(u"INSERT INTO told_waits VALUES ('claude:s1', 'needs_input', '%1')"_s.arg(
            timeToText(kNoon)));
    for (int opened = 0; opened < 2; ++opened) {
        Store store(file());
        QCOMPARE(store.categories().categories.size(), 1);
        QCOMPARE(store.sessions().size(), 1);
        QVERIFY(store.sessions().first().attention.isEmpty());
        QVERIFY(ForgeStore(store).load().pulls.isEmpty());
        QVERIFY(MachineStore(store).load().isEmpty());
    }
}

// The migration to version 7 gives the categories set by hand before a time, and the archives none.
void StoreTest::givesOldMarksATime()
{
    for (const QStringList &step : migrations().first(6)) {
        for (const QString &statement : step)
            run(statement);
    }
    run(u"PRAGMA user_version = 6"_s);
    run(u"INSERT INTO categories (name, colour, position) VALUES ('Work', '#0d6efd', 0)"_s);
    // With events, the time of the last; without, that in the base; with neither, now.
    run(u"INSERT INTO sessions (id, category_manual, category_id) VALUES ('claude:s1', 1, 1)"_s);
    run(u"INSERT INTO events (id, session_id, type, time, payload) VALUES "
        "('e1', 'claude:s1', 'turn.start', '%1', '{}'), "
        "('e2', 'claude:s1', 'turn.end', '%2', '{}')"_s.arg(timeToText(kNoon),
                                                            timeToText(kNoon + 1h)));
    run(u"INSERT INTO sessions (id, category_manual, base) VALUES ('claude:s2', 1, "
        "'{\"last_time\": \"%1\"}')"_s.arg(timeToText(kNoon - 1h)));
    run(u"INSERT INTO sessions (id, category_manual) VALUES ('claude:s3', 1)"_s);
    // Archived, by hand or by the clocks; and a category that is the project's.
    run(u"INSERT INTO sessions (id, archived, category_id) VALUES ('claude:s4', 1, 1)"_s);

    const Time before =
        std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
    const Store store(file());
    QHash<QString, Store::Marks> marks;
    for (const Store::StoredSession &session : store.sessions())
        marks.insert(session.id, session.marks);
    QCOMPARE(marks.size(), 4);
    QCOMPARE(marks.value(u"claude:s1"_s), (Store::Marks{false, kNoTime, kNoon + 1h, 1, 0}));
    QCOMPARE(marks.value(u"claude:s2"_s), (Store::Marks{false, kNoTime, kNoon - 1h, 1, 0}));
    const Store::Marks now = marks.value(u"claude:s3"_s);
    QVERIFY(now.categoryAt >= before && now.categoryAt <= before + std::chrono::minutes(1));
    QCOMPARE(now.changed, 1);
    QCOMPARE(marks.value(u"claude:s4"_s), Store::Marks());
    QCOMPARE(store.newestMarkNumber(), 1);
}

// The migration to version 19 makes marks of what I said of a session before, and a secondary asks
// for all of its primary's marks again.
void StoreTest::makesMarksOfTheLevels()
{
    for (const QStringList &step : migrations().first(18)) {
        for (const QString &statement : step)
            run(statement);
    }
    run(u"PRAGMA user_version = 18"_s);
    run(u"INSERT INTO sessions (id) VALUES ('claude:s1')"_s);
    run(u"INSERT INTO session_attention VALUES ('claude:s1', 'level', 'muted', '', '%1', '%2', '')"_s
            .arg(timeToText(kNoon), timeToText(kNoon + 1h)));
    run(u"INSERT INTO settings (name, value) VALUES ('marks_fetched', '7')"_s);
    const Store store(file());
    QCOMPARE(store.marksFetched(), 0);
    const Store::Attention level =
        store.sessions().first().attention.value(Store::Attention::kLevel);
    QCOMPARE(level, (Store::Attention{u"muted"_s, {}, kNoon, kNoon + 1h, {}, kNoon, 1, true}));
}

// The migration to version 20 has another name for the state.
void StoreTest::renamesTheStateOfAFinishedTurn()
{
    for (const QStringList &step : migrations().first(19)) {
        for (const QString &statement : step)
            run(statement);
    }
    run(u"PRAGMA user_version = 19"_s);
    run(u"INSERT INTO sessions (id, base) VALUES "
        "('claude:s1', "
        "'{\"session\":{\"id\":\"claude:s1\",\"state\":\"ready\"},\"last_id\":\"e1\"}'), "
        "('claude:s2', '{\"session\":{\"id\":\"claude:s2\",\"state\":\"working\"}}'), "
        "('claude:s3', '')"_s);
    const Store store(file());
    QHash<QString, QJsonObject> bases;
    for (const Store::StoredSession &session : store.sessions())
        bases.insert(session.id, session.base);
    QCOMPARE(bases.size(), 3);
    const QJsonObject finished = bases.value(u"claude:s1"_s);
    QCOMPARE(finished["session"_L1]["state"_L1].toString(), u"finished"_s);
    QCOMPARE(finished["last_id"_L1].toString(), u"e1"_s);
    QCOMPARE(bases.value(u"claude:s2"_s)["session"_L1]["state"_L1].toString(), u"working"_s);
    QVERIFY(bases.value(u"claude:s3"_s).isEmpty());
}

// The migration to version 12 makes the table of the machines anew, for the viewers beside them:
// whatever there was is a machine, with all that was known of it.
void StoreTest::takesOldMachinesForMachines()
{
    for (const QStringList &step : migrations().first(11)) {
        for (const QString &statement : step)
            run(statement);
    }
    run(u"PRAGMA user_version = 11"_s);
    const auto hash = [](const QByteArray &token) { return TokenHash::of(token).toString(); };
    const Successor desk{u"Desk"_s, Fingerprint::ofPublicKey("desk")};
    run(u"INSERT INTO machines (name, reporter_token, ui_token, local, paired_at, last_heard)"
        " VALUES ('tower', '%1', '%2', 1, '%3', '%4')"_s.arg(
            hash("r1"), hash("u1"), timeToText(kNoon), timeToText(kNoon + 1h)));
    run(u"INSERT INTO machines (name, reporter_token, ui_token, local, paired_at, secondary,"
        " collector_token, revoked_collector_token, collector_name, collector_fingerprint)"
        " VALUES ('desk', '%1', '%2', 0, '%3', 'allowed', '%4', '%5', 'Desk', '%6')"_s.arg(
            hash("r2"), hash("u2"), timeToText(kNoon), hash("c2"), hash("c1"), desk.id.toString()));
    run(u"INSERT INTO machines (name, reporter_token, ui_token, local, paired_at, removed_at)"
        " VALUES ('attic', '%1', '%2', 0, '%3', '%4')"_s.arg(
            hash("r3"), hash("u3"), timeToText(kNoon), timeToText(kNoon + 2h)));

    for (int opened = 0; opened < 2; ++opened) {
        Store store(file());
        const QList<MachineStore::Row> rows = MachineStore(store).load();
        QCOMPARE(rows.size(), 3);
        for (qsizetype i = 0; i < rows.size(); ++i) {
            const MachineStore::Row &row = rows.at(i);
            const QByteArray number = QByteArray::number(i + 1);
            QCOMPARE(row.id, i + 1);
            QVERIFY(!row.isViewer && row.viewerToken.isNull());
            QVERIFY(row.watcherToken.matches("r" + number) && row.uiToken.matches("u" + number));
            QCOMPARE(row.pairedAt, kNoon);
            QCOMPARE(row.isLocal, i == 0);
        }
        QCOMPARE(rows.at(0).name, u"tower"_s);
        QCOMPARE(rows.at(0).lastHeard, kNoon + 1h);
        QCOMPARE(rows.at(1).secondary, u"allowed"_s);
        QVERIFY(rows.at(1).collectorToken.matches("c2"));
        QVERIFY(rows.at(1).revokedCollectorToken.matches("c1"));
        QCOMPARE(rows.at(1).collector, desk);
        QCOMPARE(rows.at(2).removedAt, kNoon + 2h);
    }

    // The IDs go on, and there can be many viewers, none with a machine's token.
    Store store(file());
    MachineStore machines(store);
    MachineStore::Row phone;
    phone.name = u"phone"_s;
    phone.pairedAt = kNoon;
    phone.isViewer = true;
    phone.viewerToken = TokenHash::of("v1");
    QCOMPARE(machines.add(phone), 4);
    phone.viewerToken = TokenHash::of("v2");
    QCOMPARE(machines.add(phone), 5);
    QVERIFY(machines.load().last().isViewer);
    QVERIFY(machines.load().last().viewerToken.matches("v2"));
    QVERIFY(machines.load().last().watcherToken.isNull() &&
            machines.load().last().uiToken.isNull());
    phone.uiToken = TokenHash::of("u4");
    phone.viewerToken = TokenHash::of("v3");
    QVERIFY_THROWS_EXCEPTION(StoreError, machines.add(phone));
    QVERIFY_THROWS_EXCEPTION(StoreError, machines.add({0, u"no tokens"_s, {}, {}}));
}

// The migration to version 14: the first machine that sends for an old session gets it.
void StoreTest::givesOldSessionsNoOwner()
{
    for (const QStringList &step : migrations().first(13)) {
        for (const QString &statement : step)
            run(statement);
    }
    run(u"PRAGMA user_version = 13"_s);
    run(u"INSERT INTO sessions (id, other_computer) VALUES ('claude:s1', 1)"_s);
    {
        Store store(file());
        QCOMPARE(store.sessions().size(), 1);
        QVERIFY(store.sessions().first().isOtherComputers);
        QCOMPARE(store.sessions().first().owner, 0);
        store.setOwner(u"claude:s1"_s, 3);
        store.addSession(u"claude:s2"_s, false);
    }
    const Store store(file());
    QCOMPARE(store.sessions().at(0).owner, 3);
    QCOMPARE(store.sessions().at(1).owner, 0);
}

// The migration to version 13: every notice of before went to the phones.
void StoreTest::sendsOldNoticesToPhones()
{
    for (const QStringList &step : migrations().first(12)) {
        for (const QString &statement : step)
            run(statement);
    }
    run(u"PRAGMA user_version = 12"_s);
    run(u"INSERT INTO notices (time, payload) VALUES ('%1', '{\"kind\": \"needs_input\"}')"_s.arg(
        timeToText(kNoon)));
    for (int opened = 0; opened < 2; ++opened) {
        const Store store(file());
        QCOMPARE(store.phoneNoticesAfter(0, kNoon).size(), 1);
        QCOMPARE(store.phoneNoticesAfter(0, kNoon), store.noticesAfter(0, kNoon));
        QVERIFY(store.undecidedForPhones().isEmpty());
    }
    // What is decided stays so.
    Notice notice;
    notice.kind = u"needs_input"_s;
    notice.time = kNoon;
    {
        Store store(file());
        QCOMPARE(store.addNotice(notice, true), 2);
        QCOMPARE(store.addNotice(notice, true), 3);
        store.decidePhones(1, false); // it was sent
        store.decidePhones(2, false);
        store.decidePhones(2, true);
    }
    const Store store(file());
    QCOMPARE(store.phoneNoticesAfter(0, kNoon).size(), 1);
    QCOMPARE(store.phoneNoticesAfter(0, kNoon).first().id, 1);
    QCOMPARE(store.undecidedForPhones(), QList<qint64>{3});
    QCOMPARE(store.noticesAfter(0, kNoon).size(), 3);
}

// And the migration to version 16: nothing of before is handled, nor known by its session.
void StoreTest::remembersWhatWasHandled()
{
    for (const QStringList &step : migrations().first(15)) {
        for (const QString &statement : step)
            run(statement);
    }
    run(u"PRAGMA user_version = 15"_s);
    run(u"INSERT INTO notices (time, payload) VALUES ('%1', '{\"session\": \"claude:a\"}')"_s.arg(
        timeToText(kNoon)));
    Notice notice;
    notice.time = kNoon;
    {
        Store store(file());
        QVERIFY(!store.isNoticeHandled(1));
        for (const QString &session : {u"claude:a"_s, u"claude:b"_s, u"claude:a"_s, QString()}) {
            notice.sessionId = session;
            store.addNotice(notice);
        }
        QCOMPARE(store.handleNoticesOf(u"claude:a"_s), (QList<qint64>{2, 4}));
        QCOMPARE(store.handleNoticesOf(u"claude:a"_s), QList<qint64>());
        QCOMPARE(store.handleNoticesOf(QString()), QList<qint64>());
        QCOMPARE(store.handleNotices({4, 1, 77}), QList<qint64>{1});
    }
    const Store store(file());
    QVERIFY(store.isNoticeHandled(1) && !store.isNoticeHandled(3) && !store.isNoticeHandled(77));
    QCOMPARE(store.handledNotices(10), (QList<qint64>{1, 2, 4}));
    QCOMPARE(store.handledNotices(2), (QList<qint64>{2, 4}));
    // The feed still has them all.
    QCOMPARE(store.noticesAfter(0, kNoon).size(), 5);
    QCOMPARE(store.openNoticesAfter(0, kNoon).size(), 2);
    QCOMPARE(store.phoneNoticesAfter(0, kNoon).size(), 2);
}

void StoreTest::keepsWhatTheForgesSaid()
{
    const QString repo = u"github.com/example/shop"_s;
    const QString sha(40, u'a');
    ForgeTables tables;
    PullStatus pull;
    pull.number = 12;
    pull.title = u"Fix the login"_s;
    pull.mergedAt = kNoon - 5min;
    pull.mergeSeenAt = kNoon - 1min;
    pull.polledAt = kNoon;
    pull.checks = Checks();
    pull.checks->state = u"running"_s;
    pull.checks->etaSeconds = 0;
    tables.pulls.insert({repo, 12}, {pull, true});
    tables.commits.insert({repo, sha}, {sha, false, {}, u"not_pushed"_s, kNoon});
    tables.branches.insert({repo, u"fix-login"_s}, {sha, 12, kNoon});
    tables.repositories.insert(repo, {u"main"_s, kNoon, true, kNoon + 1s});
    tables.durations[repo].insert(u"test"_s, 90);
    {
        Store store(file());
        ForgeStore forges(store);
        forges.save(tables, kNoon);
        forges.save(tables, kNoon); // in place of itself
        QVERIFY(forges.remember(u"claude:s1"_s, u"pr_merged"_s, u"x#1"_s, kNoon));
    }
    Store store(file());
    ForgeStore forges(store);
    ForgeTables read = forges.load();
    QCOMPARE(read.pulls.size(), 1);
    QCOMPARE(read.pulls.value({repo, 12}).status, pull);
    QVERIFY(read.pulls.value({repo, 12}).isSettled);
    QCOMPARE(read.commits, tables.commits);
    QCOMPARE(read.branches.value({repo, u"fix-login"_s}).number, 12);
    QCOMPARE(read.branches.value({repo, u"fix-login"_s}).lookedAt, kNoon);
    QCOMPARE(read.repositories.value(repo).defaultBranch, u"main"_s);
    QVERIFY(read.repositories.value(repo).hasNoAccess);
    QCOMPARE(read.durations, tables.durations);
    QVERIFY(!forges.remember(u"claude:s1"_s, u"pr_merged"_s, u"x#1"_s, kNoon));
    QVERIFY(forges.remember(u"claude:s1"_s, u"ci_failed"_s, u"x#1"_s, kNoon));
    QVERIFY(forges.remember(u"claude:s2"_s, u"pr_merged"_s, u"x#1"_s, kNoon));

    forges.prune(kNoon);
    QCOMPARE(forges.load().pulls.size(), 1);
    forges.prune(kNoon + 1s);
    read = forges.load();
    QVERIFY(read.pulls.isEmpty() && read.commits.isEmpty() && read.branches.isEmpty() &&
            read.durations.isEmpty());
    QCOMPARE(read.repositories.size(), 1);
    QVERIFY(forges.remember(u"claude:s1"_s, u"pr_merged"_s, u"x#1"_s, kNoon));
}

QTEST_GUILESS_MAIN(StoreTest)
#include "tst_store.moc"
