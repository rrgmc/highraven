// Several computers that are paired with the same collector, of which the one in use shows a
// notice. The collectors are real, or answer what they should not. Nothing here asks the system how
// long nobody has used it.
#include "../collector/TestServer.h"
#include "../watcher/FakeCollector.h"
#include "FakeNotifier.h"
#include "notices/Notices.h"
#include "paired/CollectorWatch.h"
#include "secure/TestTls.h"
#include "support/AwayPort.h"
#include "support/Wait.h"

#include <QTemporaryDir>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// For a collector that has gone: Windows takes 2 s to say that a port was closed.
constexpr int kLong = 30000;

const QString kDesktopToken = u"another-token-for-tests"_s;

using Idle = std::optional<std::chrono::milliseconds>;

Notice notice(const QString &title, const QString &wait)
{
    Notice notice;
    notice.kind = u"needs_input"_s;
    notice.time = kNoon;
    notice.sessionId = u"claude:"_s + title;
    notice.title = title;
    notice.machine = u"laptop"_s;
    notice.waitEventId = wait;
    return notice;
}

NoticeRules rulesFor(NoticeRules::Computers computers)
{
    NoticeRules rules;
    rules.computers = computers;
    return rules;
}

// A collector that knows a laptop and a desktop.
class Server : public TestServer
{
public:
    explicit Server(const QString &name,
                    NoticeRules::Computers computers = NoticeRules::Computers::InUse)
        : TestServer({}, QTimeZone::UTC, {}, 0, testIdentity(name), rulesFor(computers)),
          m_name(name)
    {
        machines.add({u"desktop"_s, TokenHash::of("for its Watcher"),
                      TokenHash::of(kDesktopToken.toUtf8()), false});
    }

    KnownCollector known() const
    {
        KnownCollector known;
        known.id = testIdentity(m_name).fingerprint();
        known.name = m_name;
        known.last = HostPort{u"127.0.0.1"_s, server.port()};
        return known;
    }

    // No verdict before pass().
    void stopTheClock() { claimTime = ClaimDesk::Time(1000h); }
    void pass() { *claimTime += 50ms; } // what TestServer gathers the claims for
    qint64 tell(const QString &title, const QString &wait)
    {
        return board->addNotice(notice(title, wait)).id;
    }

private:
    const QString m_name;
};

// The notifications of one computer.
class Computer
{
public:
    Computer(const QString &token, Idle howIdle) : idle(howIdle), m_token(token) {}

    // Until it hears the collector.
    void start(const QList<KnownCollector> &collectors)
    {
        begin(collectors);
        QTRY_VERIFY(!from().isEmpty());
    }
    void begin(const QList<KnownCollector> &collectors)
    {
        pair(collectors);
        m_watch = std::make_unique<CollectorWatch>(
            m_paths, TokenKind::Ui,
            CollectorLink::Timing{
                .lookEvery = 1s, .firstPause = 20ms, .lastPause = 50ms, .searchFor = 50ms},
            [] { return CollectorRanking::Time(1000s); });
        QVERIFY(m_watch->start());
        startNotices();
    }
    void pair(QList<KnownCollector> collectors)
    {
        for (KnownCollector &known : collectors) {
            known.watcherToken = "for its Watcher";
            known.uiToken = m_token.toUtf8();
        }
        QString error;
        QVERIFY2(
            PairedList(m_paths).change(
                [&collectors](PairedList::Content &list) { list.collectors = collectors; }, &error),
            qPrintable(error));
        if (m_watch)
            m_watch->lookNow();
    }
    // Also again, as after a restart.
    void startNotices()
    {
        m_notices.reset();
        Notices::Options options;
        options.timing.firstPause = 20ms;
        options.timing.longestPause = 50ms;
        options.now = [] { return kNoon; };
        options.idle = [this] { return idle; };
        options.claimLimit = claimLimit;
        m_notices = std::make_unique<Notices>(
            m_paths, *m_watch, std::make_unique<FakeNotifier>(shown), QString(), options);
        QVERIFY(m_notices->setMachines(machines));
        m_notices->start();
    }
    void stop()
    {
        m_notices.reset();
        m_watch.reset();
    }

    // Once the main one is gone, the user agrees to this one.
    bool goesTo(const Server &server) const
    {
        QString error;
        return waitUntil([this] { return !m_watch->main()->isAnswering(); }) &&
               m_watch->useInstead(server.known().id, &error);
    }
    // Follows it, and is on its stream.
    bool hears(const Server &server) const
    {
        const CollectorLink *link = m_watch->current();
        return link && link->id() == server.known().id && !from().isEmpty();
    }
    QString from() const { return m_notices->from(); }
    Notifier::Setting system() const { return m_notices->system(); }
    bool setOnlyInUse(bool only) { return m_notices->setOnlyInUse(only); }
    bool isDeciding() const { return m_notices->isDeciding(); }
    QStringList titles() const { return shown.titles(); }

    Idle idle;
    std::chrono::milliseconds claimLimit = 60s; // so that only a test of its own gets there
    QStringList machines;                       // whose notices show there
    Shown shown;

private:
    const QString m_token;
    const QTemporaryDir m_folder;
    const AppPaths m_paths{m_folder.path()};
    std::unique_ptr<CollectorWatch> m_watch;
    std::unique_ptr<Notices> m_notices;
};

// One notice on a stream that then stays silent, and that answer to its claim.
FakeCollector::Answers tells(const FakeCollector::Answers &claim)
{
    return [claim](const FakeCollector::Request &request) -> std::optional<FakeCollector::Answer> {
        if (request.path != "/stream")
            return claim(request);
        if (request.headers.contains("last-event-id"))
            return std::nullopt;
        Notice one = notice(u"one"_s, u"e1"_s);
        one.id = 7;
        one.mustClaim = true;
        const QByteArray data = QJsonDocument(one.toJson()).toJson(QJsonDocument::Compact);
        return FakeCollector::Answer{.body = "event: reset\nid: 6\ndata: {}\n\n"
                                             "event: notice\nid: 7\ndata: " +
                                             data + "\n\n"};
    };
}

} // namespace

class NoticeClaimsTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void onlyTheOneInUse();
    void aloneItShowsThemAll();
    void whoCannotTellShowsItToo();
    void everyComputerWhenSetSo();
    void alwaysOnAComputerThatIsSetSo();
    void leavesItToAnotherWhenItWouldNotShow();
    void showsItWithoutAVerdict_data();
    void showsItWithoutAVerdict();
    void showsItWhenTheCollectorGoesAway();
    void handledInTheMiddle();
    void aRestartInTheMiddle();
    void aMoveInTheMiddle();
    void staysQuietAfterAMove();
    void whenTheCollectorIsTakenOffTheList();

private:
    void stop(std::unique_ptr<Server> &server)
    {
        const quint16 port = server->server.port();
        server.reset();
        m_away.take(port);
    }

    AwayPort m_away;
    std::unique_ptr<Computer> m_laptop;
    std::unique_ptr<Computer> m_desktop;
};

void NoticeClaimsTest::init()
{
    m_laptop = std::make_unique<Computer>(kToken, 2s);
    m_desktop = std::make_unique<Computer>(kDesktopToken, 60s);
}

void NoticeClaimsTest::onlyTheOneInUse()
{
    Server home(u"home"_s);
    home.stopTheClock();
    m_laptop->start({home.known()});
    m_desktop->start({home.known()});
    const auto decide = [&](const QString &title) {
        const qint64 id = home.tell(title, title);
        QTRY_COMPARE(home.claims.claimants(id), 2);
        QVERIFY(m_laptop->isDeciding());
        QVERIFY(m_desktop->isDeciding());
        home.pass();
        QTRY_VERIFY(!m_laptop->isDeciding() && !m_desktop->isDeciding());
    };
    decide(u"one"_s);
    QTRY_COMPARE(m_laptop->titles(), QStringList{u"one"_s});
    // I sit down at the other one.
    m_desktop->idle = 0s;
    decide(u"two"_s);
    QTRY_COMPARE(m_desktop->titles(), QStringList{u"two"_s});
    QCOMPARE(m_laptop->titles(), QStringList{u"one"_s});
}

void NoticeClaimsTest::aloneItShowsThemAll()
{
    Server home(u"home"_s); // with its clock
    m_laptop->idle = 10h;
    m_laptop->start({home.known()});
    home.tell(u"one"_s, u"e1"_s);
    home.tell(u"one again"_s, u"e1"_s);
    QTRY_COMPARE(m_laptop->titles(), QStringList{u"one"_s});
    home.tell(u"two"_s, u"e2"_s);
    QTRY_COMPARE(m_laptop->titles(), (QStringList{u"one"_s, u"two"_s}));
}

void NoticeClaimsTest::whoCannotTellShowsItToo()
{
    Server home(u"home"_s);
    home.stopTheClock();
    m_desktop->idle = std::nullopt;
    m_laptop->start({home.known()});
    m_desktop->start({home.known()});
    const qint64 id = home.tell(u"one"_s, u"e1"_s);
    QTRY_COMPARE(home.claims.claimants(id), 2);
    home.pass();
    QTRY_COMPARE(m_laptop->titles(), QStringList{u"one"_s});
    QTRY_COMPARE(m_desktop->titles(), QStringList{u"one"_s});
}

void NoticeClaimsTest::everyComputerWhenSetSo()
{
    Server home(u"home"_s, NoticeRules::Computers::All);
    home.stopTheClock();
    m_laptop->start({home.known()});
    m_desktop->start({home.known()});
    const qint64 id = home.tell(u"one"_s, u"e1"_s);
    QTRY_COMPARE(m_laptop->titles(), QStringList{u"one"_s});
    QTRY_COMPARE(m_desktop->titles(), QStringList{u"one"_s});
    QCOMPARE(home.claims.claimants(id), 0);
}

// The switch in its menu. The others decide among themselves as before.
void NoticeClaimsTest::alwaysOnAComputerThatIsSetSo()
{
    Server home(u"home"_s);
    home.stopTheClock();
    m_desktop->idle = 10h;
    m_laptop->start({home.known()});
    m_desktop->start({home.known()});
    QVERIFY(m_desktop->setOnlyInUse(false));
    const qint64 first = home.tell(u"one"_s, u"e1"_s);
    QTRY_COMPARE(m_desktop->titles(), QStringList{u"one"_s}); // at once
    QTRY_COMPARE(home.claims.claimants(first), 1);
    QVERIFY(m_laptop->isDeciding());
    // Told again, it must not say that it has shown it: the one in use would stay quiet.
    home.tell(u"one again"_s, u"e1"_s);
    const qint64 second = home.tell(u"two"_s, u"e2"_s);
    QTRY_COMPARE(m_desktop->titles(), (QStringList{u"one"_s, u"two"_s}));
    QTRY_COMPARE(home.claims.claimants(second), 1);
    home.pass();
    QTRY_COMPARE(m_laptop->titles().size(), 2);
    QCOMPARE(m_desktop->titles().size(), 2);

    m_desktop->startNotices(); // it is remembered
    QTRY_VERIFY(m_desktop->hears(home));
    const qint64 third = home.tell(u"three"_s, u"e3"_s);
    QTRY_COMPARE(m_desktop->titles().size(), 3);
    QTRY_COMPARE(home.claims.claimants(third), 1);
    home.pass();
    QTRY_COMPARE(m_laptop->titles().size(), 3);

    QVERIFY(m_desktop->setOnlyInUse(true));
    const qint64 fourth = home.tell(u"four"_s, u"e4"_s);
    QTRY_COMPARE(home.claims.claimants(fourth), 2);
    home.pass();
    QTRY_COMPARE(m_laptop->titles().size(), 4);
    QTRY_VERIFY(!m_desktop->isDeciding());
    QCOMPARE(m_desktop->titles().size(), 3);
}

// Because of its settings, or because the user has turned ours off in the system.
void NoticeClaimsTest::leavesItToAnotherWhenItWouldNotShow()
{
    Server home(u"home"_s);
    home.stopTheClock();
    m_laptop->machines = {u"server"_s};
    m_laptop->start({home.known()});
    m_desktop->start({home.known()});
    const qint64 first = home.tell(u"one"_s, u"e1"_s);
    QTRY_COMPARE(home.claims.claimants(first), 1);
    home.pass();
    QTRY_COMPARE(m_desktop->titles(), QStringList{u"one"_s});
    QCOMPARE(m_laptop->titles(), QStringList());

    m_laptop->machines = {};
    m_laptop->shown.setting = Notifier::Setting::Off;
    m_laptop->startNotices();
    QTRY_VERIFY(m_laptop->hears(home));
    QTRY_COMPARE(m_laptop->system(), Notifier::Setting::Off);
    const qint64 second = home.tell(u"two"_s, u"e2"_s);
    QTRY_COMPARE(home.claims.claimants(second), 1);
    QTRY_VERIFY(m_laptop->titles().contains(u"two"_s)); // the system leaves it out
    QVERIFY(!m_laptop->isDeciding());
    home.pass();
    QTRY_COMPARE(m_desktop->titles(), (QStringList{u"one"_s, u"two"_s}));
}

void NoticeClaimsTest::showsItWithoutAVerdict_data()
{
    QTest::addColumn<int>("status"); // 0: no answer at all
    QTest::addColumn<QByteArray>("body");
    QTest::newRow("no answer") << 0 << QByteArray();
    QTest::newRow("a notice that is gone") << 404 << QByteArray(R"({"error":"not_found"})");
    QTest::newRow("its database fails") << 500 << QByteArray(R"({"error":"store"})");
    QTest::newRow("another answer") << 200 << QByteArray(R"({"show":"yes"})");
    QTest::newRow("no JSON") << 200 << QByteArray("<html>");
    QTest::newRow("wait, for ever") << 200 << QByteArray(R"({"wait_ms":0})");
    QTest::newRow("wait too long") << 200 << QByteArray(R"({"wait_ms":86400000000000})");
}

void NoticeClaimsTest::showsItWithoutAVerdict()
{
    QFETCH(const int, status);
    QFETCH(const QByteArray, body);
    FakeCollector home;
    QList<FakeCollector::Request> claims;
    home.events = tells([&](const FakeCollector::Request &request) {
        claims.append(request);
        return status > 0 ? std::optional(FakeCollector::Answer{.status = status, .body = body})
                          : std::nullopt;
    });
    home.listen();
    m_laptop->claimLimit = 2s; // on a busy computer it takes a while until it has asked
    m_laptop->begin({home.known()});
    QTRY_COMPARE(m_laptop->titles(), QStringList{u"one"_s});
    QVERIFY(!m_laptop->isDeciding());
    QTRY_VERIFY(!claims.isEmpty());
    QCOMPARE(claims.first().method, "POST");
    QCOMPARE(claims.first().path, "/notices/7/claim");
    QCOMPARE(QJsonDocument::fromJson(claims.first().body).object(),
             (QJsonObject{{"idle_ms"_L1, 2000}, {"shown"_L1, false}}));
    // Not again by whatever could still be on its way.
    QTest::qWait(250);
    QCOMPARE(m_laptop->titles(), QStringList{u"one"_s});
}

// Between the two steps.
void NoticeClaimsTest::showsItWhenTheCollectorGoesAway()
{
    FakeCollector home;
    home.events = tells([&home](const FakeCollector::Request &) {
        QTimer::singleShot(20ms, &home, &FakeCollector::close);
        return FakeCollector::Answer{.body = R"({"wait_ms":100})"};
    });
    home.listen();
    m_laptop->claimLimit = 1s;
    m_laptop->begin({home.known()});
    QTRY_COMPARE(m_laptop->titles(), QStringList{u"one"_s});
    QVERIFY(!m_laptop->isDeciding());
}

// On the phone, before it was decided which computer shows it.
void NoticeClaimsTest::handledInTheMiddle()
{
    Server home(u"home"_s);
    home.stopTheClock();
    Computer laptop(kToken, 0ms);
    laptop.start({home.known()});
    const qint64 one = home.tell(u"one"_s, u"e1"_s);
    QTRY_VERIFY(laptop.isDeciding());
    home.board->handleNotices({one});
    QTRY_VERIFY(!laptop.isDeciding());
    home.tell(u"two"_s, u"e2"_s);
    QTRY_VERIFY(laptop.isDeciding());
    // The claim comes before the clock moves, or it would wait for the next move.
    QTRY_COMPARE(home.claims.claimants(one + 1), 1);
    home.pass();
    QTRY_COMPARE(laptop.titles(), QStringList{u"two"_s});
}

void NoticeClaimsTest::aRestartInTheMiddle()
{
    Server home(u"home"_s);
    home.stopTheClock();
    m_laptop->start({home.known()});
    const qint64 first = home.tell(u"one"_s, u"e1"_s);
    const qint64 second = home.tell(u"two"_s, u"e2"_s);
    QTRY_COMPARE(home.claims.claimants(first), 1);
    QTRY_COMPARE(home.claims.claimants(second), 1);
    m_laptop->startNotices();
    QTRY_VERIFY(m_laptop->isDeciding());
    home.pass();
    QTRY_COMPARE(m_laptop->titles().size(), 2);
    QTRY_VERIFY(!m_laptop->isDeciding());
    // Now they are read.
    m_laptop->startNotices();
    QTRY_VERIFY(m_laptop->hears(home));
    const qint64 third = home.tell(u"three"_s, u"e3"_s);
    QTRY_COMPARE(home.claims.claimants(third), 1);
    home.pass();
    QTRY_COMPARE(m_laptop->titles().size(), 3);
    QCOMPARE(m_laptop->titles().last(), u"three"_s);
}

void NoticeClaimsTest::aMoveInTheMiddle()
{
    auto home = std::make_unique<Server>(u"home"_s);
    Server spare(u"spare"_s);
    home->stopTheClock();
    spare.stopTheClock();
    m_laptop->start({home->known(), spare.known()});
    QTRY_COMPARE_WITH_TIMEOUT(spare.stream.clientCount(), 1, kLong);
    // This one follows the other collector from the start.
    m_desktop->idle = 0s;
    m_desktop->start({spare.known()});
    const qint64 id = home->tell(u"one"_s, u"e1"_s);
    QTRY_COMPARE_WITH_TIMEOUT(home->claims.claimants(id), 1, kLong);
    const qint64 there = spare.tell(u"one"_s, u"e1"_s);
    QTRY_COMPARE_WITH_TIMEOUT(spare.claims.claimants(there), 1, kLong);
    stop(home);
    QTRY_COMPARE_WITH_TIMEOUT(m_laptop->titles(), QStringList{u"one"_s}, kLong);
    QVERIFY(m_laptop->goesTo(spare));
    QTRY_VERIFY_WITH_TIMEOUT(m_laptop->hears(spare), kLong);
    // The same wait again. It says there that it has shown it.
    spare.tell(u"one again"_s, u"e1"_s);
    QTRY_VERIFY_WITH_TIMEOUT(!m_desktop->isDeciding(), kLong);
    QCOMPARE(m_desktop->titles(), QStringList());
    const qint64 next = spare.tell(u"two"_s, u"e2"_s);
    QTRY_COMPARE_WITH_TIMEOUT(spare.claims.claimants(next), 2, kLong);
    spare.pass();
    QTRY_COMPARE_WITH_TIMEOUT(m_desktop->titles(), QStringList{u"two"_s}, kLong);
    QTRY_VERIFY_WITH_TIMEOUT(!m_laptop->isDeciding(), kLong);
    QCOMPARE(m_laptop->titles(), QStringList{u"one"_s});
}

// The computer that showed it is off by then.
void NoticeClaimsTest::staysQuietAfterAMove()
{
    auto home = std::make_unique<Server>(u"home"_s);
    Server spare(u"spare"_s);
    home->stopTheClock();
    m_laptop->start({home->known()});
    m_desktop->start({home->known(), spare.known()});
    QTRY_COMPARE(spare.stream.clientCount(), 1);
    const qint64 id = home->tell(u"one"_s, u"e1"_s);
    QTRY_COMPARE(home->claims.claimants(id), 2);
    home->pass();
    QTRY_COMPARE(m_laptop->titles(), QStringList{u"one"_s});
    QTRY_VERIFY(!m_desktop->isDeciding());
    m_laptop->stop();
    spare.tell(u"one"_s, u"e1"_s);
    stop(home);
    QVERIFY(m_desktop->goesTo(spare));
    QTRY_VERIFY_WITH_TIMEOUT(m_desktop->hears(spare), kLong);
    spare.tell(u"two"_s, u"e2"_s);
    QTRY_COMPARE(m_desktop->titles(), QStringList{u"two"_s});
}

void NoticeClaimsTest::whenTheCollectorIsTakenOffTheList()
{
    Server home(u"home"_s);
    home.stopTheClock();
    m_laptop->start({home.known()});
    const qint64 id = home.tell(u"one"_s, u"e1"_s);
    QTRY_COMPARE(home.claims.claimants(id), 1);
    m_laptop->pair({});
    QTRY_COMPARE(m_laptop->titles(), QStringList{u"one"_s});
    QVERIFY(!m_laptop->isDeciding());
}

HIGHRAVEN_TLS_TEST_MAIN(NoticeClaimsTest)
#include "tst_noticeclaims.moc"
