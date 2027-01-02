#include "Events.h"
#include "collector/ForgeStore.h"
#include "collector/MachineStore.h"
#include "collector/Schema.h"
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
    void refusesADatabaseOfAnotherVersion();
    void upgradesTheVersionBefore();
    void refusesAFileThatIsNoDatabase();
    void neverUsesANoticesIdAgain();
    void givesViewersATokenOfTheirOwn();
    void keepsWhatIsDecidedForPhones();
    void remembersWhatWasHandled();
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
    const Store::Seen looked{kNoon + 3h, kNoon + 4h, 2, true};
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
        store.setOwner(s.key(), 3);
        store.setSeen(s.key(), looked);
        store.addSession(u"claude:s2"_s, false);
    }
    const Store store(file());
    const QList<Store::StoredSession> sessions = store.sessions();
    QCOMPARE(sessions.size(), 2);
    QCOMPARE(sessions.first().id, s.key());
    QCOMPARE(sessions.first().owner, 3);
    QCOMPARE(sessions.last().owner, 0);
    QCOMPARE(sessions.first().seen, looked);
    QCOMPARE(sessions.last().seen, Store::Seen()); // never, and not "from before"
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

void StoreTest::refusesADatabaseOfAnotherVersion()
{
    {
        Store store(file());
    }
    for (const int version : {kSchemaVersion + 1, kOldestSchemaVersion - 1}) {
        run(u"PRAGMA user_version = %1"_s.arg(version));
        try {
            Store store(file());
            QFAIL("it was opened");
        } catch (const StoreError &error) {
            QVERIFY2(error.message().contains("another version"_L1), qPrintable(error.message()));
        }
    }
}

// The migration to version 21 leaves open what I have seen of the sessions from before. The one to
// 22 makes an empty table, without which no Store opens the forges.
void StoreTest::upgradesTheVersionBefore()
{
    const Store::Seen looked{kNoon, kNoon + 1h, 1, true};
    const Store::Title mine{u"The cart"_s, kNoon + 1h, 2, true};
    {
        Store store(file());
        store.addSession(u"claude:s1"_s, false);
        store.setAside(u"claude:s1"_s, u"e1"_s);
    }
    for (const QString &column : {u"until"_s, u"at"_s, u"changed"_s, u"unsent"_s})
        run(u"ALTER TABLE sessions DROP COLUMN seen_%1"_s.arg(column));
    for (const QString &column : {u"title"_s, u"title_at"_s, u"title_changed"_s, u"title_unsent"_s})
        run(u"ALTER TABLE sessions DROP COLUMN "_s + column);
    run(u"DROP TABLE check_runs"_s);
    run(u"PRAGMA user_version = 20"_s);
    {
        Store store(file());
        store.addSession(u"claude:s2"_s, false);
        const QList<Store::StoredSession> sessions = store.sessions();
        QCOMPARE(sessions.size(), 2);
        QCOMPARE(sessions.first().asideWait, u"e1"_s);
        QVERIFY(!sessions.first().seen);
        QCOMPARE(sessions.last().seen, Store::Seen());
        QCOMPARE(sessions.first().title, Store::Title());
        store.setSeen(u"claude:s1"_s, looked);
        store.setTitle(u"claude:s1"_s, mine);
    }
    const Store store(file()); // once
    QCOMPARE(store.sessions().first().seen, looked);
    QCOMPARE(store.sessions().first().title, mine);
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

// There can be many, and none has a machine's token.
void StoreTest::givesViewersATokenOfTheirOwn()
{
    Store store(file());
    MachineStore machines(store);
    MachineStore::Row phone;
    phone.name = u"phone"_s;
    phone.pairedAt = kNoon;
    phone.isViewer = true;
    phone.viewerToken = TokenHash::of("v1");
    QCOMPARE(machines.add(phone), 1);
    phone.viewerToken = TokenHash::of("v2");
    QCOMPARE(machines.add(phone), 2);
    const MachineStore::Row last = machines.load().last();
    QVERIFY(last.isViewer && last.viewerToken.matches("v2"));
    QVERIFY(last.watcherToken.isNull() && last.uiToken.isNull());
    phone.uiToken = TokenHash::of("u4");
    phone.viewerToken = TokenHash::of("v3");
    QVERIFY_THROWS_EXCEPTION(StoreError, machines.add(phone));
    QVERIFY_THROWS_EXCEPTION(StoreError, machines.add({0, u"no tokens"_s, {}, {}}));
}

void StoreTest::keepsWhatIsDecidedForPhones()
{
    Notice notice;
    notice.kind = u"needs_input"_s;
    notice.time = kNoon;
    {
        Store store(file());
        QCOMPARE(store.addNotice(notice), 1);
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

void StoreTest::remembersWhatWasHandled()
{
    Notice notice;
    notice.time = kNoon;
    notice.sessionId = u"claude:a"_s;
    {
        Store store(file());
        store.addNotice(notice);
        QVERIFY(!store.isNoticeHandled(1));
        for (const QString &session : {u"claude:b"_s, u"claude:a"_s, QString()}) {
            notice.sessionId = session;
            store.addNotice(notice);
        }
        QCOMPARE(store.handleNoticesOf(u"claude:a"_s), (QList<qint64>{1, 3}));
        QCOMPARE(store.handleNoticesOf(u"claude:a"_s), QList<qint64>());
        QCOMPARE(store.handleNoticesOf(QString()), QList<qint64>());
        QCOMPARE(store.handleNotices({3, 2, 77}), QList<qint64>{2});
    }
    const Store store(file());
    QVERIFY(store.isNoticeHandled(1) && !store.isNoticeHandled(4) && !store.isNoticeHandled(77));
    QCOMPARE(store.handledNotices(10), (QList<qint64>{1, 2, 3}));
    QCOMPARE(store.handledNotices(2), (QList<qint64>{2, 3}));
    // The feed still has them all.
    QCOMPARE(store.noticesAfter(0, kNoon).size(), 4);
    QCOMPARE(store.openNoticesAfter(0, kNoon).size(), 1);
    QCOMPARE(store.phoneNoticesAfter(0, kNoon).size(), 1);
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
    tables.runs[repo].insert(sha, {kNoon, {{u"test"_s, 0, 90}}, {u"deploy"_s}});
    ForgeTables goesOnAgain;
    goesOnAgain.runs[repo].insert(u"other"_s, {});
    {
        Store store(file());
        ForgeStore forges(store);
        forges.save(tables, kNoon);
        forges.save(tables, kNoon); // in place of itself
        ForgeTables other;
        other.runs[repo].insert(u"other"_s, {kNoon, {{u"test"_s, 0, 90}}, {}});
        forges.save(other, kNoon);
        QCOMPARE(forges.load().runs.value(repo).size(), 2);
        forges.save(goesOnAgain, kNoon);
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
    QCOMPARE(read.runs, tables.runs);
    QVERIFY(!forges.remember(u"claude:s1"_s, u"pr_merged"_s, u"x#1"_s, kNoon));
    QVERIFY(forges.remember(u"claude:s1"_s, u"ci_failed"_s, u"x#1"_s, kNoon));
    QVERIFY(forges.remember(u"claude:s2"_s, u"pr_merged"_s, u"x#1"_s, kNoon));

    forges.prune(kNoon);
    QCOMPARE(forges.load().pulls.size(), 1);
    forges.prune(kNoon + 1s);
    read = forges.load();
    QVERIFY(read.pulls.isEmpty() && read.commits.isEmpty() && read.branches.isEmpty() &&
            read.durations.isEmpty() && read.runs.isEmpty());
    QCOMPARE(read.repositories.size(), 1);
    QVERIFY(forges.remember(u"claude:s1"_s, u"pr_merged"_s, u"x#1"_s, kNoon));
}

QTEST_GUILESS_MAIN(StoreTest)
#include "tst_store.moc"
