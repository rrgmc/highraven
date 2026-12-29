#include "protocol/NoticeText.h"
#include "protocol/Session.h"

#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

using Kind = SessionStatus::Kind;
using Reason = SessionStatus::Reason;

namespace
{

const QString kShop = u"github.com/example/shop"_s;
const Time kPrompt = timeFromText(u"2026-12-18T12:00:00Z");

PullStatus pull(int number, const QString &state = u"open"_s)
{
    PullStatus pull;
    pull.number = number;
    pull.url = u"https://github.com/example/shop/pull/%1"_s.arg(number);
    pull.state = state;
    pull.mergeable = u"mergeable"_s;
    pull.checks.emplace();
    pull.checks->passed = 3;
    return pull;
}

// It stopped, in a worktree of its own.
Session stopped(const QList<PullStatus> &pulls = {})
{
    Session session;
    session.state = SessionState::Finished;
    session.lastPromptAt = kPrompt;
    session.repos = {{u"."_s, kShop, u"cart"_s, u"b1"_s, kPrompt, {}, true, u"a1"_s}};
    if (!pulls.isEmpty())
        session.forge = {{u"."_s, kShop, {}, pulls, {}, {}}};
    return session;
}

// The same, whose commit no pull request has.
Session withoutPull(const QString &why = {})
{
    Session session = stopped();
    CommitStatus commit;
    commit.sha = u"b1"_s;
    commit.status = why;
    session.forge = {{u"."_s, kShop, why, {}, commit, {}}};
    return session;
}

} // namespace

class SessionStatusTest : public QObject
{
    Q_OBJECT

private slots:
    void namesGoBothWays();
    void comesFromTheState_data();
    void comesFromTheState();
    void comesFromAPull_data();
    void comesFromAPull();
    void takesWhatIsMineToDo();
    void needsAllToBeMerged();
    void offersToBeArchived();
    void knowsWorkWithoutAPull();
    void waitsOnWhatItArmed();
    void waitsBesideTheWork_data();
    void waitsBesideTheWork();
    void aMergeItArmedHidesNothing();
    void goesOverTheWire();
    void dependsOnMeOrNot();
    void saysWhy_data();
    void saysWhy();
};

void SessionStatusTest::namesGoBothWays()
{
    for (int i = 0; i <= int(Kind::Unknown); ++i) {
        QVERIFY(!toText(Kind(i)).isEmpty());
        QCOMPARE(statusKindFromText(toText(Kind(i))), Kind(i));
    }
    for (int i = int(Reason::None) + 1; i <= int(Reason::NotPushed); ++i) {
        QVERIFY(!toText(Reason(i)).isEmpty());
        QCOMPARE(statusReasonFromText(toText(Reason(i))), Reason(i));
    }
    const SessionStatus status{Kind::PullBlocked, Reason::Conflict, u"https://x/pull/1"_s, {}};
    QCOMPARE(SessionStatus::fromJson(status.toJson()), status);
    QCOMPARE(SessionStatus::fromJson({{"kind"_L1, "dreaming"_L1}}).kind, Kind::Unknown);
}

void SessionStatusTest::comesFromTheState_data()
{
    QTest::addColumn<SessionState>("state");
    QTest::addColumn<Kind>("kind");
    QTest::newRow("needs input") << SessionState::NeedsInput << Kind::NeedsYou;
    QTest::newRow("error") << SessionState::Error << Kind::NeedsYou;
    QTest::newRow("working") << SessionState::Working << Kind::Working;
    QTest::newRow("background") << SessionState::Background << Kind::Working;
    // A finished turn asked nothing (M19).
    QTest::newRow("finished") << SessionState::Finished << Kind::Idle;
    QTest::newRow("idle") << SessionState::Idle << Kind::Idle;
    QTest::newRow("ended") << SessionState::Ended << Kind::Ended;
    QTest::newRow("unknown") << SessionState::Unknown << Kind::Unknown;
}

void SessionStatusTest::comesFromTheState()
{
    QFETCH(const SessionState, state);
    QFETCH(const Kind, kind);
    Session session = stopped();
    session.state = state;
    QCOMPARE(statusOf(session).kind, kind);

    // Merged work says more than that it stopped, but not than that it is at work again.
    session = stopped({pull(8, u"merged"_s)});
    session.state = state;
    const bool isOver = state == SessionState::Finished || state == SessionState::Idle ||
                        state == SessionState::Ended;
    QCOMPARE(statusOf(session).kind, isOver ? Kind::Merged : kind);
}

void SessionStatusTest::comesFromAPull_data()
{
    QTest::addColumn<PullStatus>("pull");
    QTest::addColumn<Kind>("kind");
    QTest::addColumn<Reason>("reason");
    const auto add = [](const char *name, Kind kind, Reason reason, auto change) {
        PullStatus of = pull(8);
        change(of);
        QTest::newRow(name) << of << kind << reason;
    };
    add("ready", Kind::ReadyToMerge, Reason::None, [](PullStatus &) {});
    add("approved", Kind::ReadyToMerge, Reason::None,
        [](PullStatus &of) { of.review = u"approved"_s; });
    add("failed", Kind::PullBlocked, Reason::ChecksFailed, [](PullStatus &of) {
        of.checks->failed = 1;
        of.checks->running = 1;
    });
    add("conflict", Kind::PullBlocked, Reason::Conflict, [](PullStatus &of) {
        of.mergeable = u"conflicting"_s;
        of.checks->running = 1;
    });
    add("changes requested", Kind::PullBlocked, Reason::ChangesRequested,
        [](PullStatus &of) { of.review = u"changes_requested"_s; });
    add("in the queue", Kind::Waiting, Reason::Queue, [](PullStatus &of) {
        of.mergeQueue = 1;
        of.checks->failed = 1; // not a required one
    });
    add("running", Kind::Waiting, Reason::Checks, [](PullStatus &of) {
        of.checks->running = 1;
        of.review = u"review_required"_s;
    });
    add("queued", Kind::Waiting, Reason::Checks, [](PullStatus &of) { of.checks->queued = 1; });
    add("needs a review", Kind::Waiting, Reason::Review,
        [](PullStatus &of) { of.review = u"review_required"_s; });
    add("not worked out yet", Kind::Waiting, Reason::Forge,
        [](PullStatus &of) { of.mergeable = u"unknown"_s; });
    add("a draft", Kind::YourTurn, Reason::Draft, [](PullStatus &of) { of.draft = true; });
    add("a draft whose checks run", Kind::Waiting, Reason::Checks, [](PullStatus &of) {
        of.draft = true;
        of.checks->running = 1;
    });
    add("a draft with a conflict", Kind::YourTurn, Reason::Draft, [](PullStatus &of) {
        of.draft = true;
        of.mergeable = u"conflicting"_s;
    });
    add("a draft with a conflict and a failed check", Kind::PullBlocked, Reason::ChecksFailed,
        [](PullStatus &of) {
            of.draft = true;
            of.mergeable = u"conflicting"_s;
            of.checks->failed = 1;
        });
    add("not said whether it can be merged", Kind::Waiting, Reason::Forge,
        [](PullStatus &of) { of.mergeable.clear(); });
    add("no checks", Kind::YourTurn, Reason::Open, [](PullStatus &of) { of.checks.reset(); });
    add("all checks skipped", Kind::YourTurn, Reason::Open,
        [](PullStatus &of) { of.checks->passed = 0; });
    add("no checks yet", Kind::Waiting, Reason::Checks, [](PullStatus &of) {
        of.checks.reset();
        of.headSince = kPrompt;
        of.polledAt = kPrompt + 1min;
    });
    add("no checks for long", Kind::YourTurn, Reason::Open, [](PullStatus &of) {
        of.checks.reset();
        of.headSince = kPrompt;
        of.polledAt = kPrompt + 2min;
    });
}

void SessionStatusTest::comesFromAPull()
{
    QFETCH(const PullStatus, pull);
    QFETCH(const Kind, kind);
    QFETCH(const Reason, reason);
    const SessionStatus status = statusOf(stopped({pull}));
    QCOMPARE(status.kind, kind);
    QCOMPARE(status.reason, reason);
    QCOMPARE(status.pull, pull.url);
}

void SessionStatusTest::takesWhatIsMineToDo()
{
    PullStatus waits = pull(8);
    waits.mergeQueue = 1;
    PullStatus blocked = pull(6);
    blocked.mergeable = u"conflicting"_s;
    const SessionStatus status = statusOf(stopped({waits, pull(7), blocked}));
    QCOMPARE(status.kind, Kind::PullBlocked);
    QCOMPARE(status.pull, blocked.url);
    QCOMPARE(statusOf(stopped({waits, pull(7)})).kind, Kind::ReadyToMerge);
    QCOMPARE(statusOf(stopped({pull(7), pull(8)})).pull, pull(7).url); // of two alike the first
}

void SessionStatusTest::needsAllToBeMerged()
{
    const PullStatus merged = pull(8, u"merged"_s);
    QCOMPARE(statusOf(stopped({merged, pull(6, u"closed"_s)})).kind, Kind::Merged);
    QCOMPARE(statusOf(stopped({pull(6, u"closed"_s)})).kind, Kind::Idle);
    QCOMPARE(statusOf(stopped({pull(9), merged})).kind, Kind::ReadyToMerge);

    // Nobody knows about a linked one that was never asked for, or that cannot be read.
    Session session = stopped({merged});
    PullLink link;
    link.url = pull(5).url;
    session.pulls = {link};
    QCOMPARE(statusOf(session).kind, Kind::Idle);
    PullStatus unread = pull(5, {});
    unread.status = u"no_access"_s;
    session.forge.append({{}, kShop, {}, {unread}, {}, {}});
    QCOMPARE(statusOf(session).kind, Kind::Idle);

    // More work after the merge.
    session = withoutPull(u"not_pushed"_s);
    session.forge.first().pulls = {merged};
    QCOMPARE(statusOf(session).kind, Kind::NotLanded);
}

void SessionStatusTest::offersToBeArchived()
{
    const auto offered = [](Session session) {
        session.offersArchive = true;
        return session;
    };
    QCOMPARE(statusOf(offered(stopped({}))).kind, Kind::ReadyToArchive);
    QVERIFY(!dependsOnMe(offered(stopped({}))));
    const PullStatus merged = pull(8, u"merged"_s);
    QCOMPARE(statusOf(offered(stopped({merged}))),
             (SessionStatus{Kind::ReadyToArchive, Reason::None, merged.url, {}}));

    // What the forges say is still open comes first.
    PullStatus blocked = pull(6);
    blocked.mergeable = u"conflicting"_s;
    QCOMPARE(statusOf(offered(stopped({blocked}))).kind, Kind::PullBlocked);
    QCOMPARE(statusOf(offered(stopped({merged, pull(9)}))).kind, Kind::ReadyToMerge);
    QCOMPARE(statusOf(offered(withoutPull())).kind, Kind::NotLanded);

    // Only a session that stopped offers it.
    for (const SessionState state :
         {SessionState::NeedsInput, SessionState::Error, SessionState::Working,
          SessionState::Background, SessionState::Idle, SessionState::Ended,
          SessionState::Unknown}) {
        Session session = offered(stopped({}));
        session.state = state;
        QVERIFY2(statusOf(session).kind != Kind::ReadyToArchive, qPrintable(toText(state)));
    }
}

void SessionStatusTest::knowsWorkWithoutAPull()
{
    SessionStatus status = statusOf(withoutPull());
    QCOMPARE(status.kind, Kind::NotLanded);
    QCOMPARE(status.reason, Reason::NoPull);
    QCOMPARE(status.branch, u"cart"_s);
    QCOMPARE(statusOf(withoutPull(u"not_pushed"_s)).reason, Reason::NotPushed);
    QCOMPARE(statusOf(withoutPull(u"no_access"_s)).kind, Kind::Idle);

    // Nothing was committed since the branch was made.
    Session session = withoutPull();
    session.repos.first().firstSha = session.repos.first().headSha;
    QCOMPARE(statusOf(session).kind, Kind::Idle);

    session = withoutPull();
    session.repos.first().branch.clear(); // a detached head
    QCOMPARE(statusOf(session).kind, Kind::Idle);

    session = withoutPull();
    session.forge.first().commit->isOnDefaultBranch = true;
    QCOMPARE(statusOf(session).kind, Kind::Idle);

    // A checkout that it only read in, before its last prompt.
    session = withoutPull();
    session.repos.first().isWorktree = false;
    session.repos.first().touchedAt = kPrompt - 1h;
    session.repos.prepend({u"other"_s, kShop, u"main"_s, u"a1"_s, kPrompt, {}, false, {}});
    QCOMPARE(statusOf(session).kind, Kind::Idle);
    session.repos.last().touchedAt = kPrompt - 10min; // a touch is told again only after that
    QCOMPARE(statusOf(session).kind, Kind::Idle);
    session.repos.last().touchedAt = kPrompt - 9min;
    QCOMPARE(statusOf(session).kind, Kind::NotLanded);
}

void SessionStatusTest::waitsOnWhatItArmed()
{
    Session session = stopped({pull(8)});
    session.state = SessionState::Background;
    session.waitPr = pull(8).url;
    SessionStatus status = statusOf(session);
    QCOMPARE(status.kind, Kind::Waiting);
    QCOMPARE(status.reason, Reason::Checks);
    QCOMPARE(status.pull, pull(8).url);

    // A trouble waits beside the wait, which it ends at the next poll (M20).
    session.forge.first().pulls.first().mergeable = u"conflicting"_s;
    SessionStatuses statuses = statusesOf(session, kPrompt, 1min);
    QCOMPARE(statuses.status.kind, Kind::Waiting);
    QCOMPARE(statuses.afterWork->kind, Kind::PullBlocked);
    session.subagents = 1;
    statuses = statusesOf(session, kPrompt, 1min);
    QCOMPARE(statuses.status.kind, Kind::Working);
    QCOMPARE(statuses.afterWork->kind, Kind::PullBlocked);
}

// docs/milestones.md, M20 "The second status": each row of its table, while the session is at work
// in each way, and after it.
void SessionStatusTest::waitsBesideTheWork_data()
{
    QTest::addColumn<PullStatus>("pull");
    QTest::addColumn<bool>("isPull"); // or else work on a branch with none
    QTest::addColumn<Kind>("kind");
    PullStatus blocked = pull(8);
    blocked.mergeable = u"conflicting"_s;
    PullStatus failed = pull(8);
    failed.checks->failed = 1;
    PullStatus draft = pull(8);
    draft.draft = true;
    PullStatus queued = pull(8);
    queued.mergeQueue = 1;
    QTest::newRow("blocked") << blocked << true << Kind::PullBlocked;
    QTest::newRow("a failed check") << failed << true << Kind::PullBlocked;
    QTest::newRow("ready to merge") << pull(8) << true << Kind::ReadyToMerge;
    QTest::newRow("a draft") << draft << true << Kind::YourTurn;
    QTest::newRow("not landed") << PullStatus() << false << Kind::NotLanded;
    QTest::newRow("waiting") << queued << true << Kind::Waiting;
    QTest::newRow("merged") << pull(8, u"merged"_s) << true << Kind::Merged;
}

void SessionStatusTest::waitsBesideTheWork()
{
    QFETCH(const PullStatus, pull);
    QFETCH(const bool, isPull);
    QFETCH(const Kind, kind);
    // A branch without a pull request is work under way: it is never beside the status.
    const bool isBranch = kind == Kind::NotLanded;
    const bool isTrouble = kind != Kind::Waiting && kind != Kind::Merged && !isBranch;
    const Session base = isPull ? stopped({pull}) : withoutPull();

    // At work: a turn, a subagent, a task of its own.
    const auto atWork = [&base](auto change) {
        Session session = base;
        change(session);
        return session;
    };
    const QList<Session> working{
        atWork([](Session &s) { s.state = SessionState::Working; }),
        atWork([](Session &s) {
            s.state = SessionState::Background;
            s.subagents = 2;
        }),
        atWork([](Session &s) {
            s.state = SessionState::Background;
            s.background = true;
        }),
    };
    for (Session session : working) {
        QVERIFY(isAtWork(session));
        const SessionStatuses statuses = statusesOf(session, kPrompt + 1h, 1min);
        QCOMPARE(statuses.status.kind, Kind::Working);
        QCOMPARE(statuses.afterWork.has_value(), isTrouble);
        if (isTrouble)
            QCOMPARE(statuses.afterWork->kind, kind);
        session.status = statuses.status;
        QVERIFY(!dependsOnMe(session)); // the tray does not count it
    }

    // Beside a question or an error, both show.
    Session asks = base;
    asks.state = SessionState::NeedsInput;
    const SessionStatuses besideAQuestion = statusesOf(asks, kPrompt + 1h, 1min);
    QCOMPARE(besideAQuestion.status.kind, Kind::NeedsYou);
    QCOMPARE(besideAQuestion.afterWork.has_value(), isTrouble);

    // Stopped: the trouble waits for a minute, then it is the status. It never depends on me.
    // A branch without a pull request waits for longer.
    const std::chrono::milliseconds wait = isBranch ? kNotLandedAfter : 1min;
    Session stops = base;
    stops.stateSince = kPrompt;
    const SessionStatuses inGrace = statusesOf(stops, kPrompt + wait - 1s, 1min);
    const SessionStatuses after = statusesOf(stops, kPrompt + wait, 1min);
    QCOMPARE(after.status.kind, kind);
    QVERIFY(!after.afterWork);
    QCOMPARE(inGrace.status.kind, isTrouble || isBranch ? Kind::Idle : kind);
    QCOMPARE(inGrace.afterWork.has_value(), isTrouble);
    stops.status = after.status;
    QVERIFY(!dependsOnMe(stops));
    stops.status = inGrace.status;
    QVERIFY(!dependsOnMe(stops));
    // With no grace it is the status at once, as before M20. The setting is not for a branch.
    QCOMPARE(statusesOf(stops, kPrompt, 0ms).status.kind, isBranch ? Kind::Idle : kind);
    QCOMPARE(statusOf(stops).kind, kind);

    // An ended session has no grace.
    Session ended = stops;
    ended.state = SessionState::Ended;
    QCOMPARE(statusesOf(ended, kPrompt, 1min).status.kind, kind);
}

void SessionStatusTest::aMergeItArmedHidesNothing()
{
    // The forge merges it, and the session waits for that.
    Session session = stopped({pull(8)});
    session.state = SessionState::Background;
    session.waitPr = pull(8).url;
    QVERIFY(isAtWork(session));
    const SessionStatuses statuses = statusesOf(session, kPrompt, 1min);
    QCOMPARE(statuses.status.kind, Kind::Waiting);
    QVERIFY(!statuses.afterWork);
}

void SessionStatusTest::goesOverTheWire()
{
    Session session = stopped();
    session.status = {Kind::Working, Reason::None, {}, {}};
    session.statusAfterWork = SessionStatus{Kind::PullBlocked, Reason::Conflict, pull(8).url, {}};
    const QJsonObject json = session.toJson();
    QCOMPARE(json["status_after_work"_L1]["kind"_L1].toString(), u"pr_blocked"_s);
    const Session read = Session::fromJson(json);
    QCOMPARE(read.statusAfterWork, session.statusAfterWork);

    // One that only a newer collector knows is none, and the rules here say the first one.
    QJsonObject newer = json;
    newer.insert("status_after_work"_L1, QJsonObject{{"kind"_L1, "dreaming"_L1}});
    QVERIFY(!Session::fromJson(newer).statusAfterWork);
    newer = stopped({pull(8)}).toJson();
    newer.insert("status"_L1, QJsonObject{{"kind"_L1, "dreaming"_L1}});
    QCOMPARE(Session::fromJson(newer).status.kind, Kind::ReadyToMerge);
}

// docs/milestones.md, "Depends on me, or not".
void SessionStatusTest::dependsOnMeOrNot()
{
    const auto depends = [](Session session) {
        session.status = statusOf(session);
        return dependsOnMe(session);
    };
    Session session = stopped();
    QVERIFY(!depends(session)); // a finished turn
    for (const SessionState state : {SessionState::NeedsInput, SessionState::Error}) {
        session.state = state;
        QVERIFY(depends(session));
    }
    for (const SessionState state : {SessionState::Working, SessionState::Background,
                                     SessionState::Idle, SessionState::Ended}) {
        session.state = state;
        QVERIFY(!depends(session));
    }
    session.state = SessionState::Working;
    session.stuck = true; // only I can look
    QVERIFY(depends(session));
    // Its level says whether that counts, whatever the level is.
    session.attention = SessionAttention{.level = u"of_a_newer_version"_s};
    QVERIFY(!depends(session));
    session.attention->counts = true;
    QVERIFY(depends(session));
    session.attention.reset();

    PullStatus draft = pull(7);
    draft.draft = true;
    PullStatus unchecked = pull(7);
    unchecked.checks.reset();
    PullStatus blocked = pull(7);
    blocked.mergeable = u"conflicting"_s;
    PullStatus reviewed = pull(7);
    reviewed.review = u"review_required"_s;
    PullStatus queued = pull(7);
    queued.mergeQueue = 1;
    // How a pull request stands asks for no decision, not even one that is ready to merge.
    for (const PullStatus &any :
         {pull(7), blocked, draft, unchecked, reviewed, queued, pull(7, u"merged"_s)})
        QVERIFY(!depends(stopped({any})));
    QVERIFY(!depends(withoutPull()));
}

void SessionStatusTest::saysWhy_data()
{
    QTest::addColumn<SessionStatus>("status");
    QTest::addColumn<QString>("text");
    const QString url = pull(8).url;
    QTest::newRow("a pull request")
        << SessionStatus{Kind::PullBlocked, Reason::Conflict, url, {}} << u"#8: conflict"_s;
    QTest::newRow("only which one")
        << SessionStatus{Kind::Merged, Reason::None, url, {}} << u"#8"_s;
    QTest::newRow("a branch") << SessionStatus{Kind::NotLanded, Reason::NotPushed, {}, u"cart"_s}
                              << u"cart: not pushed"_s;
    QTest::newRow("only why") << SessionStatus{Kind::Waiting, Reason::Checks, {}, {}}
                              << u"waits on its checks"_s;
    QTest::newRow("nothing") << SessionStatus{Kind::YourTurn, Reason::None, {}, {}} << QString();
}

void SessionStatusTest::saysWhy()
{
    QFETCH(const SessionStatus, status);
    QTEST(statusReason(status), "text");
}

QTEST_GUILESS_MAIN(SessionStatusTest)
#include "tst_sessionstatus.moc"
