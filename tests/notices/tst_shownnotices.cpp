// The notifications of one computer, over the streams of one or two real collectors that it is
// paired with, with a fake in the place of the system that shows them. Every computer shows them
// here; for the one in use see tst_noticeclaims.
#include "../collector/TestServer.h"
#include "../watcher/FakeCollector.h"
#include "FakeNotifier.h"
#include "notices/Notices.h"
#include "paired/CollectorWatch.h"
#include "protocol/Session.h"
#include "secure/TestTls.h"
#include "support/AwayPort.h"
#include "support/Wait.h"

#include <QSignalSpy>
#include <QTemporaryDir>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

NoticeStream::Timing quick()
{
    NoticeStream::Timing timing;
    timing.firstPause = 20ms;
    timing.longestPause = 50ms;
    return timing;
}

Notice notice(const QString &title, const QString &wait, const QString &machine = u"laptop"_s)
{
    Notice notice;
    notice.kind = u"needs_input"_s;
    notice.time = kNoon;
    notice.sessionId = u"claude:"_s + title;
    notice.title = title;
    notice.machine = machine;
    notice.waitEventId = wait;
    return notice;
}

} // namespace

class ShownNoticesTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();
    void showsWhatComes();
    void aRestartLosesAndRepeatsNothing();
    void eachWaitOnce();
    void onlySomeMachines();
    void makesTheSoundOfItsKind();
    void leavesOutWhatIsOld();
    void isTurnedOff();
    void worksAtOnceAfterAMove();
    void movesAtTheEndOfTheStream();
    void movesBackAfterASteadyMinute();
    void saysOnceThatTheMainOneIsAway();
    void tellsOfAClick();
    void takesAwayWhatIsSettled();
    void keepsWhatTheSessionsAreTooOldFor();
    void aNewerOneTakesTheOldOneAway();
    void failedChecksThatNoStatusTellsOf();
    void takesAwayWhatWasHandledElsewhere();
    void saysWhatWasClosedHere();
    void takesAwayThoseOfARemovedCollector();
    void saysWhatIsWrong();
    void aWrongTokenGetsNothing();
    void noticesOneThatNeverAnswers();
    void hearsOfThoseThatArePairedLater();
    void goesOnWhenItIsPairedAgain();
    void oneNotificationForAQuestion();
    void isSilentWhilePaused();
    void withoutANotifier();

private:
    using Clock = CollectorRanking::Time;

    std::unique_ptr<TestServer> serve(const QString &name, quint16 port = 0)
    {
        if (port > 0)
            m_away.leave();
        NoticeRules rules;
        rules.computers = NoticeRules::Computers::All;
        return std::make_unique<TestServer>(LiveStream::Timing{}, QTimeZone::UTC,
                                            QtHttpServer::Limits{}, port, testIdentity(name),
                                            rules);
    }
    void stopTheMainOne()
    {
        const quint16 port = m_collectors[0]->server.port();
        m_collectors[0].reset();
        m_away.take(port);
    }
    void addCollector(const QString &name);
    void pair(); // with those that were added, in that order
    void start(std::chrono::milliseconds lookEvery = 1s);
    void startAndWait(); // until it follows the best
    // The one at home goes, and the user agrees to the spare one.
    void goToTheSpare()
    {
        stopTheMainOne();
        QTRY_VERIFY_WITH_TIMEOUT(!m_watch->main()->isAnswering(), 30000);
        QCOMPARE(from(), QString());
        QString error;
        QVERIFY2(m_watch->useInstead(m_watch->links().back()->id(), &error), qPrintable(error));
        QTRY_COMPARE(from(), u"spare"_s);
    }
    QString from() const { return m_notices->from(); }

    std::unique_ptr<QTemporaryDir> m_folder;
    std::unique_ptr<AppPaths> m_paths;
    std::vector<std::unique_ptr<TestServer>> m_collectors;
    AwayPort m_away; // at the port of the main one, while that is stopped
    QList<KnownCollector> m_known;
    Shown m_shown;
    std::shared_ptr<Clock> m_clock = std::make_shared<Clock>(1000s);
    std::unique_ptr<CollectorWatch> m_watch;
    std::unique_ptr<Notices> m_notices;
};

void ShownNoticesTest::init()
{
    m_folder = std::make_unique<QTemporaryDir>();
    m_paths = std::make_unique<AppPaths>(m_folder->path());
    m_known.clear();
    m_shown.list.clear();
    m_shown.names.clear();
    m_shown.sounds.clear();
    m_shown.withdrawn.clear();
    m_shown.setting = Notifier::Setting::On;
    m_shown.fails = false;
}

void ShownNoticesTest::cleanup()
{
    m_notices.reset();
    m_watch.reset();
    m_collectors.clear();
    m_away.leave();
}

void ShownNoticesTest::addCollector(const QString &name)
{
    m_collectors.push_back(serve(name));
    KnownCollector known;
    known.id = testIdentity(name).fingerprint();
    known.name = name;
    known.watcherToken = kWatcherToken.toUtf8();
    known.uiToken = kToken.toUtf8();
    known.last = HostPort{u"127.0.0.1"_s, m_collectors.back()->server.port()};
    m_known.append(known);
}

void ShownNoticesTest::pair()
{
    QString error;
    const bool done = PairedList(*m_paths).change(
        [this](PairedList::Content &list) { list.collectors = m_known; }, &error);
    QVERIFY2(done, qPrintable(error));
    if (m_watch)
        m_watch->lookNow();
}

void ShownNoticesTest::start(std::chrono::milliseconds lookEvery)
{
    const auto clock = [clock = m_clock] { return *clock; };
    m_notices.reset();
    m_watch.reset();
    pair();
    m_watch = std::make_unique<CollectorWatch>(
        *m_paths, TokenKind::Ui,
        CollectorLink::Timing{
            .lookEvery = lookEvery, .firstPause = 20ms, .lastPause = 50ms, .searchFor = 50ms},
        clock);
    QString error;
    QVERIFY2(m_watch->start(&error), qPrintable(error));
    Notices::Options options;
    options.timing = quick();
    options.clock = clock;
    options.now = [] { return kNoon; };
    options.tellOfferAfter = 50ms;
    m_notices = std::make_unique<Notices>(
        *m_paths, *m_watch, std::make_unique<FakeNotifier>(m_shown), QString(), options);
    m_notices->start();
}

void ShownNoticesTest::startAndWait()
{
    start();
    QTRY_COMPARE(from(), m_known.first().name);
}

void ShownNoticesTest::showsWhatComes()
{
    addCollector(u"home"_s);
    m_collectors[0]->board->addNotice(notice(u"from before"_s, u"e0"_s));
    startAndWait();
    m_collectors[0]->board->addNotice(notice(u"one"_s, u"e1"_s));
    m_collectors[0]->board->addNotice(notice(u"two"_s, u"e2"_s));
    QTRY_COMPARE(m_shown.titles(), (QStringList{u"one"_s, u"two"_s}));
    // As data, for a later look of its own.
    QCOMPARE(m_shown.notices().first().sessionId, u"claude:one"_s);
    QCOMPARE(m_shown.notices().first().kind, u"needs_input"_s);
}

void ShownNoticesTest::aRestartLosesAndRepeatsNothing()
{
    addCollector(u"home"_s);
    startAndWait();
    m_collectors[0]->board->addNotice(notice(u"one"_s, u"e1"_s));
    QTRY_COMPARE(m_shown.titles().size(), 1);
    m_notices.reset();
    m_collectors[0]->board->addNotice(notice(u"meanwhile"_s, u"e2"_s));
    startAndWait();
    QTRY_COMPARE(m_shown.titles(), (QStringList{u"one"_s, u"meanwhile"_s}));
}

void ShownNoticesTest::eachWaitOnce()
{
    addCollector(u"home"_s);
    startAndWait();
    Board &board = *m_collectors[0]->board;
    board.addNotice(notice(u"one"_s, u"e1"_s));
    board.addNotice(notice(u"one again"_s, u"e1"_s));
    // Without the event's ID, each is of its own.
    board.addNotice(notice(u"two"_s, {}));
    board.addNotice(notice(u"three"_s, {}));
    QTRY_COMPARE(m_shown.titles(), (QStringList{u"one"_s, u"two"_s, u"three"_s}));
}

void ShownNoticesTest::onlySomeMachines()
{
    addCollector(u"home"_s);
    startAndWait();
    QVERIFY(m_notices->setMachines({u"Laptop"_s}));
    Board &board = *m_collectors[0]->board;
    board.addNotice(notice(u"elsewhere"_s, u"e1"_s, u"server"_s));
    board.addNotice(notice(u"here"_s, u"e2"_s, u"laptop"_s));
    QTRY_COMPARE(m_shown.titles(), QStringList{u"here"_s});
    startAndWait(); // it is remembered
    QCOMPARE(m_notices->machines(), QStringList{u"Laptop"_s});
}

void ShownNoticesTest::makesTheSoundOfItsKind()
{
    addCollector(u"home"_s);
    startAndWait();
    int count = 0;
    // The sound of the next one of this kind.
    const auto soundOf = [&](const QString &kind) {
        const QString name = u"n%1"_s.arg(++count);
        Notice next = notice(name, name);
        next.kind = kind;
        m_collectors[0]->board->addNotice(next);
        const auto isThere = [&] { return m_shown.titles().contains(name); };
        if (!waitUntil(isThere))
            return u"it did not show"_s;
        const QMutexLocker lock(&m_shown.mutex);
        return m_shown.sounds.last();
    };
    // At first, those that need the user.
    for (const QString &kind : {u"needs_input"_s, u"may_need_input"_s, u"error"_s, u"stuck"_s})
        QCOMPARE(soundOf(kind), kDefaultSound);
    for (const QString &kind : {u"pr_merged"_s, u"ci_failed"_s, u"turn_finished"_s})
        QCOMPARE(soundOf(kind), QString());
    const NoticeSounds chosen{.questions = u"one"_s, .failures = {}, .others = u"two"_s};
    QVERIFY(m_notices->setSounds(chosen));
    QCOMPARE(soundOf(u"needs_input"_s), u"one"_s);
    QCOMPARE(soundOf(u"may_need_input"_s), u"one"_s);
    QCOMPARE(soundOf(u"error"_s), QString());
    QCOMPARE(soundOf(u"pr_merged"_s), u"two"_s);
    startAndWait(); // they are remembered
    QCOMPARE(m_notices->sounds(), chosen);
}

// After a sleep, the collector tells of the last hour.
void ShownNoticesTest::leavesOutWhatIsOld()
{
    addCollector(u"home"_s);
    startAndWait();
    Notice old = notice(u"old"_s, u"e1"_s);
    old.time = kNoon - 11min;
    m_collectors[0]->board->addNotice(old);
    m_collectors[0]->board->addNotice(notice(u"new"_s, u"e2"_s));
    QTRY_COMPARE(m_shown.titles(), QStringList{u"new"_s});
}

void ShownNoticesTest::isTurnedOff()
{
    addCollector(u"home"_s);
    startAndWait();
    QVERIFY(m_notices->isOn());
    QVERIFY(m_notices->setOn(false));
    m_collectors[0]->board->addNotice(notice(u"while off"_s, u"e1"_s));
    // It stays off after a restart.
    m_notices.reset();
    start();
    QVERIFY(!m_notices->isOn());
    QVERIFY(m_notices->setOn(true));
    QTRY_COMPARE(from(), u"home"_s);
    m_collectors[0]->board->addNotice(notice(u"on again"_s, u"e2"_s));
    QTRY_COMPARE(m_shown.titles(), QStringList{u"on again"_s});
}

// Both collectors have every event, so both tell of every wait, each with numbers of its own.
void ShownNoticesTest::worksAtOnceAfterAMove()
{
    addCollector(u"home"_s);
    addCollector(u"spare"_s);
    m_collectors[1]->board->addNotice(notice(u"long ago"_s, u"e0"_s)); // other numbers there
    startAndWait();
    QTRY_COMPARE(m_collectors[1]->stream.clientCount(), 1);
    for (const auto &collector : m_collectors)
        collector->board->addNotice(notice(u"one"_s, u"e1"_s));
    QTRY_COMPARE(m_shown.titles(), QStringList{u"one"_s});

    // The spare one is first with this, and the one at home goes before it says it.
    m_collectors[1]->board->addNotice(notice(u"two"_s, u"e2"_s));
    goToTheSpare(); // no time has passed on the clock
    QTRY_COMPARE(m_shown.titles(), (QStringList{u"one"_s, u"two"_s}));
    m_collectors[1]->board->addNotice(notice(u"three"_s, u"e3"_s));
    QTRY_COMPARE(m_shown.titles(), (QStringList{u"one"_s, u"two"_s, u"three"_s}));
}

// Not at the next regular look, which here is an hour away.
void ShownNoticesTest::movesAtTheEndOfTheStream()
{
    addCollector(u"home"_s);
    addCollector(u"spare"_s);
    start(1h);
    QTRY_COMPARE(from(), u"home"_s);
    QTRY_COMPARE(m_collectors[1]->stream.clientCount(), 1);
    goToTheSpare();
}

void ShownNoticesTest::movesBackAfterASteadyMinute()
{
    addCollector(u"home"_s);
    addCollector(u"spare"_s);
    const quint16 port = m_collectors[0]->server.port();
    startAndWait();
    QTRY_COMPARE(m_collectors[1]->stream.clientCount(), 1);
    goToTheSpare();
    m_collectors[0] = serve(u"home"_s, port);
    QTRY_COMPARE_WITH_TIMEOUT(m_collectors[0]->stream.clientCount(), 1, 30000);
    // Its stream can be there first.
    QTRY_VERIFY_WITH_TIMEOUT(m_watch->main()->isAnswering(), 30000);
    for (const auto &collector : m_collectors)
        collector->board->addNotice(notice(u"one"_s, u"e1"_s));
    QTRY_COMPARE(m_shown.titles(), QStringList{u"one"_s});
    m_watch->decide();
    QCOMPARE(from(), u"spare"_s);
    *m_clock += 61s;
    m_watch->decide();
    QTRY_COMPARE(from(), u"home"_s); // once its stream has said the first word
    m_collectors[0]->board->addNotice(notice(u"two"_s, u"e2"_s));
    QTRY_COMPARE(m_shown.titles(), (QStringList{u"one"_s, u"two"_s}));
}

// Nothing comes from the other one before the user agrees, so this one must not go unnoticed.
void ShownNoticesTest::saysOnceThatTheMainOneIsAway()
{
    addCollector(u"home"_s);
    addCollector(u"spare"_s);
    const quint16 port = m_collectors[0]->server.port();
    startAndWait();
    QTRY_COMPARE(m_collectors[1]->stream.clientCount(), 1);
    const auto goes = [this] {
        stopTheMainOne();
        return waitUntil(
            [this] { return m_watch->main()->state() == CollectorLink::State::Silent; });
    };
    QVERIFY(goes());
    m_collectors[1]->board->addNotice(notice(u"one"_s, u"e1"_s));
    QTest::qWait(200);
    QCOMPARE(m_shown.titles(), QStringList());
    *m_clock += 11s;
    m_watch->decide();
    const QString home = m_watch->main()->name();
    QTRY_COMPARE(m_shown.titles(), QStringList{home});
    const Notice told = m_shown.notices().first();
    QCOMPARE(told.kind, u"main_away"_s);
    QVERIFY(told.question.contains(m_watch->links().back()->name()));
    QSignalSpy clicked(m_notices.get(), &Notices::clicked);
    m_shown.click(told.sessionId);
    QTRY_COMPARE(clicked.size(), 1); // opens the UI
    m_watch->decide();
    QTest::qWait(200);
    QCOMPARE(m_shown.titles().size(), 1);

    // Again only after it has been back, which settles it.
    QCOMPARE(m_shown.stillThere(), QStringList{home});
    m_collectors[0] = serve(u"home"_s, port);
    QTRY_VERIFY_WITH_TIMEOUT(m_watch->main()->isAnswering(), 30000);
    QTRY_COMPARE(m_shown.stillThere(), QStringList());
    QVERIFY(goes());
    *m_clock += 11s;
    m_watch->decide();
    QTRY_COMPARE(m_shown.titles(), (QStringList{home, home}));
}

void ShownNoticesTest::tellsOfAClick()
{
    addCollector(u"home"_s);
    startAndWait();
    QSignalSpy clicked(m_notices.get(), &Notices::clicked);
    m_shown.click(u"claude:one"_s);
    QTRY_COMPARE(clicked.size(), 1);
    QCOMPARE(clicked.value(0).value(0).toString(), u"claude:one"_s);
}

// By what the collector of the notice says, and also after a restart.
void ShownNoticesTest::takesAwayWhatIsSettled()
{
    addCollector(u"home"_s);
    startAndWait();
    QVERIFY(!m_notices->mayShowAny());
    m_collectors[0]->board->addNotice(notice(u"one"_s, u"e1"_s));
    m_collectors[0]->board->addNotice(notice(u"two"_s, u"e2"_s));
    QTRY_COMPARE(m_shown.stillThere(), (QStringList{u"one"_s, u"two"_s}));
    QVERIFY(m_notices->mayShowAny());
    startAndWait();

    Session waits;
    waits.state = SessionState::NeedsInput;
    Session works;
    works.state = SessionState::Working;
    const auto find = [&](const QString &id) { return id == "claude:one"_L1 ? &works : &waits; };
    m_notices->settle(u"another collector"_s, 2, find);
    m_notices->settle(m_known[0].id.toString(), 2, find);
    QTRY_COMPARE(m_shown.stillThere(), QStringList{u"two"_s});
    QCOMPARE(m_shown.withdrawn, QStringList{u"e1"_s});
    // Archived, or gone.
    m_notices->settle(m_known[0].id.toString(), 2, [](const QString &) { return nullptr; });
    QTRY_COMPARE(m_shown.stillThere(), QStringList());
    QVERIFY(!m_notices->mayShowAny());
}

void ShownNoticesTest::keepsWhatTheSessionsAreTooOldFor()
{
    addCollector(u"home"_s);
    startAndWait();
    const qint64 one = m_collectors[0]->board->addNotice(notice(u"one"_s, u"e1"_s)).id;
    const qint64 two = m_collectors[0]->board->addNotice(notice(u"two"_s, u"e2"_s)).id;
    QTRY_COMPARE(m_shown.stillThere(), (QStringList{u"one"_s, u"two"_s}));
    const QString home = m_known[0].id.toString();
    const auto none = [](const QString &) { return nullptr; };
    m_notices->settle(home, one, none);
    QTRY_COMPARE(m_shown.stillThere(), QStringList{u"two"_s});

    // The collector has started with an empty database, whose notices begin again. So no session
    // can ever be as new as the notice.
    const quint16 port = m_collectors[0]->server.port();
    m_notices.reset();
    m_watch.reset();
    m_collectors[0].reset();
    m_collectors[0] = serve(u"home"_s, port);
    startAndWait();
    QVERIFY(m_collectors[0]->board->newestNoticeId() < two);
    m_notices->settle(home, 0, none);
    QTRY_COMPARE(m_shown.stillThere(), QStringList());
}

void ShownNoticesTest::aNewerOneTakesTheOldOneAway()
{
    addCollector(u"home"_s);
    startAndWait();
    Notice first = notice(u"one"_s, u"e1"_s);
    Notice second = first;
    second.title = u"one asks again"_s;
    second.waitEventId = u"e2"_s;
    Notice failed = first;
    failed.kind = u"error"_s;
    failed.title = u"one failed"_s;
    failed.waitEventId = u"e3"_s;
    for (const Notice &one : {first, notice(u"two"_s, u"e4"_s), second, failed})
        m_collectors[0]->board->addNotice(one);
    QTRY_COMPARE(m_shown.titles().size(), 4);
    QTRY_COMPARE(m_shown.stillThere(),
                 (QStringList{u"two"_s, u"one asks again"_s, u"one failed"_s}));
}

// Such as those of a tag: the status never says that they failed, so it cannot say that they pass.
void ShownNoticesTest::failedChecksThatNoStatusTellsOf()
{
    addCollector(u"home"_s);
    startAndWait();
    Notice failed = notice(u"one"_s, u"e1"_s);
    failed.kind = u"ci_failed"_s;
    const qint64 failedId = m_collectors[0]->board->addNotice(failed).id;
    QTRY_COMPARE(m_shown.stillThere(), QStringList{u"one"_s});

    Session session;
    session.status.kind = SessionStatus::Kind::Working;
    const QString home = m_known[0].id.toString();
    const auto find = [&session](const QString &) { return &session; };
    m_notices->settle(home, failedId, find);
    QVERIFY(m_notices->mayShowAny());
    session.status.kind = SessionStatus::Kind::PullBlocked;
    m_notices->settle(home, failedId, find);
    QVERIFY(m_notices->mayShowAny());
    session.status.kind = SessionStatus::Kind::Working;
    m_notices->settle(home, failedId, find);
    QTRY_COMPARE(m_shown.stillThere(), QStringList());
}

void ShownNoticesTest::takesAwayWhatWasHandledElsewhere()
{
    addCollector(u"home"_s);
    startAndWait();
    Board &board = *m_collectors[0]->board;
    const qint64 one = board.addNotice(notice(u"one"_s, u"e1"_s)).id;
    const qint64 two = board.addNotice(notice(u"two"_s, u"e2"_s)).id;
    board.addNotice(notice(u"three"_s, u"e3"_s));
    QTRY_COMPARE(m_shown.stillThere().size(), 3);
    board.handleNotices({one});
    QTRY_COMPARE(m_shown.stillThere(), (QStringList{u"two"_s, u"three"_s}));
    // Also while this program was closed, and then what it has not seen never shows.
    m_notices.reset();
    const qint64 four = board.addNotice(notice(u"four"_s, u"e4"_s)).id;
    board.handleNotices({two, four});
    board.addNotice(notice(u"five"_s, u"e5"_s));
    startAndWait();
    QTRY_COMPARE(m_shown.stillThere(), (QStringList{u"three"_s, u"five"_s}));
    QCOMPARE(m_shown.titles().count(u"four"_s), 0);
}

void ShownNoticesTest::saysWhatWasClosedHere()
{
    addCollector(u"home"_s);
    startAndWait();
    Board &board = *m_collectors[0]->board;
    const Notice first = notice(u"one"_s, u"e1"_s);
    Notice merged = notice(u"merged"_s, u"e2"_s);
    merged.kind = u"pr_merged"_s;
    merged.sessionId = first.sessionId;
    board.addNotice(first);
    const qint64 id = board.addNotice(merged).id;
    QTRY_COMPARE(m_shown.stillThere().size(), 2);
    // Closing one says nothing of the session's other one.
    m_shown.close(u"merged"_s);
    QTRY_COMPARE(board.handledNotices(), QList<qint64>{id});
    m_shown.close(u"merged"_s); // the system says it twice
    QVERIFY(m_notices->mayShowAny());
    // Opening the session is about all of them.
    m_notices->opened(QString(), first.sessionId);
    QTRY_COMPARE(board.handledNotices().size(), 2);
    QTRY_VERIFY(m_shown.stillThere().contains(u"merged"_s)); // the system had closed it
    QVERIFY(!m_shown.stillThere().contains(u"one"_s));
    QVERIFY(!m_notices->mayShowAny());
}

void ShownNoticesTest::takesAwayThoseOfARemovedCollector()
{
    addCollector(u"home"_s);
    addCollector(u"spare"_s);
    startAndWait();
    m_collectors[0]->board->addNotice(notice(u"one"_s, u"e1"_s));
    QTRY_COMPARE(m_shown.stillThere(), QStringList{u"one"_s});
    m_known.removeFirst();
    pair();
    QTRY_COMPARE(m_shown.stillThere(), QStringList());
}

void ShownNoticesTest::saysWhatIsWrong()
{
    addCollector(u"home"_s);
    startAndWait();
    m_shown.setting = Notifier::Setting::Off;
    QTRY_COMPARE(m_notices->system(), Notifier::Setting::Off);
    m_shown.fails = true;
    m_collectors[0]->board->addNotice(notice(u"one"_s, u"e1"_s));
    QTRY_COMPARE(m_notices->lastError(), u"the system said no"_s);
}

void ShownNoticesTest::aWrongTokenGetsNothing()
{
    addCollector(u"home"_s);
    m_known[0].uiToken = "wrong";
    start();
    QTRY_COMPARE(m_watch->links().front()->state(), CollectorLink::State::Refused);
    m_collectors[0]->board->addNotice(notice(u"one"_s, u"e1"_s));
    QCOMPARE(m_collectors[0]->stream.clientCount(), 0);
    QCOMPARE(from(), QString());
}

void ShownNoticesTest::noticesOneThatNeverAnswers()
{
    FakeCollector silent; // but says that it is well
    silent.events = [](const FakeCollector::Request &) { return std::nullopt; };
    silent.listen();
    m_known = {silent.known()};
    start();
    NoticeStream::Timing timing = quick();
    timing.firstAnswer = 100ms;
    NoticeStream stream(*m_watch->links().front(), timing);
    QSignalSpy failed(&stream, &NoticeStream::failed);
    stream.start({});
    QTRY_VERIFY(failed.size() >= 2);
    QVERIFY(!stream.isReached());
}

// Without a restart: the list is a file that the UI and the commands change too.
void ShownNoticesTest::hearsOfThoseThatArePairedLater()
{
    start();
    QCOMPARE(from(), QString());
    addCollector(u"home"_s);
    m_collectors[0]->board->addNotice(notice(u"from before"_s, u"e0"_s));
    pair();
    QTRY_COMPARE(from(), u"home"_s);
    m_collectors[0]->board->addNotice(notice(u"one"_s, u"e1"_s));
    QTRY_COMPARE(m_shown.titles(), QStringList{u"one"_s});

    addCollector(u"spare"_s);
    pair();
    QTRY_COMPARE(m_collectors[1]->stream.clientCount(), 1);
    QTRY_VERIFY(m_watch->links().back()->isAnswering());
    QCOMPARE(from(), u"home"_s);
    // Taken off the list.
    m_known.removeFirst();
    pair();
    QTRY_COMPARE(from(), u"spare"_s);
    QTRY_COMPARE(m_collectors[0]->stream.clientCount(), 0);
    m_collectors[0]->board->addNotice(notice(u"not ours any more"_s, u"e2"_s));
    m_collectors[1]->board->addNotice(notice(u"two"_s, u"e3"_s));
    QTRY_COMPARE(m_shown.titles(), (QStringList{u"one"_s, u"two"_s}));
}

// The collector's user removes this computer, and pairs it again.
void ShownNoticesTest::goesOnWhenItIsPairedAgain()
{
    addCollector(u"home"_s);
    startAndWait();
    Machines &machines = m_collectors[0]->machines;
    QVERIFY(machines.remove(machines.list().first().id));
    QTRY_COMPARE(m_watch->links().front()->state(), CollectorLink::State::Removed);
    QCOMPARE(m_collectors[0]->stream.clientCount(), 0);
    QCOMPARE(from(), QString());
    m_known[0].uiToken = "another";
    machines.add({u"laptop"_s, TokenHash::of("for Watcher"), TokenHash::of("another"), false});
    pair();
    QTRY_COMPARE(from(), u"home"_s);
    m_collectors[0]->board->addNotice(notice(u"one"_s, u"e1"_s));
    QTRY_COMPARE(m_shown.titles(), QStringList{u"one"_s});
}

// The whole way: both collectors have the events of a session, and each decides by its own clock
// that the question was left alone for long enough.
void ShownNoticesTest::oneNotificationForAQuestion()
{
    addCollector(u"home"_s);
    addCollector(u"spare"_s);
    startAndWait();
    QTRY_COMPARE(m_collectors[1]->stream.clientCount(), 1);
    const auto happens = [this](const QList<Event> &events) {
        for (const auto &collector : m_collectors) {
            if (collector)
                collector->board->apply(events);
        }
    };
    const auto tick = [](TestServer &collector, Time time) {
        collector.board.setTime(time);
        collector.board->tick();
    };
    // Something that comes after all that the collector has said: then all of it was seen.
    const auto settle = [this](int collector, const QString &mark) {
        m_collectors[std::size_t(collector)]->board->addNotice(notice(mark, mark));
        QTRY_COMPARE(m_shown.titles().value(m_shown.titles().size() - 1), mark);
    };
    const auto questions = [this] {
        QStringList all;
        for (const Notice &one : m_shown.notices()) {
            if (!one.question.isEmpty())
                all.append(one.question);
        }
        return all;
    };

    Script s(u"s1"_s);
    happens({s.turn(kNoon), s.question(kNoon + 10s, u"First?"_s)});
    for (const auto &collector : m_collectors)
        tick(*collector, kNoon + 14s);
    settle(0, u"not yet"_s);
    QCOMPARE(questions(), QStringList());
    for (const auto &collector : m_collectors)
        tick(*collector, kNoon + 15s);
    settle(0, u"after the first"_s);
    QCOMPARE(questions(), QStringList{u"First?"_s});

    // The one at home tells of this one and goes. The other one tells of it after the move.
    happens({s.turn(kNoon + 2min), s.question(kNoon + 2min, u"Second?"_s)});
    tick(*m_collectors[0], kNoon + 3min);
    QTRY_COMPARE(questions().size(), 2);
    // And this one is only asked: the wait gets old enough after the move.
    Script other(u"s2"_s);
    happens({other.turn(kNoon + 3min), other.question(kNoon + 3min, u"Third?"_s)});
    goToTheSpare();
    tick(*m_collectors[1], kNoon + 3min + 4s);
    settle(1, u"after the move"_s);
    QCOMPARE(questions(), (QStringList{u"First?"_s, u"Second?"_s}));
    tick(*m_collectors[1], kNoon + 3min + 5s);
    tick(*m_collectors[1], kNoon + 10min);
    settle(1, u"at the end"_s);
    QCOMPARE(questions(), (QStringList{u"First?"_s, u"Second?"_s, u"Third?"_s}));
}

// "Pause Updates" of the UI, for a time without a network.
void ShownNoticesTest::isSilentWhilePaused()
{
    addCollector(u"home"_s);
    addCollector(u"spare"_s);
    startAndWait();
    QTRY_COMPARE(m_collectors[1]->stream.clientCount(), 1);
    m_watch->setPaused(true);
    for (const auto &collector : m_collectors)
        QTRY_COMPARE(collector->stream.clientCount(), 0);
    QCOMPARE(from(), QString());
    m_collectors[0]->board->addNotice(notice(u"meanwhile"_s, u"e1"_s));
    QVERIFY(m_notices->setOn(true)); // changes nothing
    m_watch->lookNow();
    QTest::qWait(100);
    QCOMPARE(m_collectors[0]->stream.clientCount(), 0);
    QCOMPARE(m_shown.titles(), QStringList());

    m_watch->setPaused(false);
    QTRY_COMPARE(m_shown.titles(), QStringList{u"meanwhile"_s});
    QCOMPARE(from(), u"Home"_s);
}

void ShownNoticesTest::withoutANotifier()
{
    addCollector(u"home"_s);
    start();
    QTRY_COMPARE(m_collectors[0]->stream.clientCount(), 1);
    m_notices =
        std::make_unique<Notices>(*m_paths, *m_watch, nullptr, u"a test"_s, Notices::Options());
    m_notices->start();
    QTRY_COMPARE(m_collectors[0]->stream.clientCount(), 0);
    QVERIFY(!m_notices->canShow());
    QCOMPARE(m_notices->whyNone(), u"a test"_s);
    QCOMPARE(m_collectors[0]->stream.clientCount(), 0);
}

HIGHRAVEN_TLS_TEST_MAIN(ShownNoticesTest)
#include "tst_shownnotices.moc"
