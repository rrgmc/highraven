#include "protocol/NoticeText.h"
#include "protocol/Session.h"

#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

using Status = SessionStatus::Kind;
using Kind = WorkStatus::Kind;
using Reason = WorkStatus::Reason;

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

// It pushed a tag an hour after the prompt, whose checks passed.
Session withTag()
{
    Session session = stopped();
    session.tags = {{kShop, u"v1.2.0"_s, kPrompt + 1h}};
    TagStatus tag;
    tag.name = u"v1.2.0"_s;
    tag.checks.emplace();
    tag.checks->passed = 2;
    tag.checks->skipped = 1;
    session.forge = {{u"."_s, kShop, {}, {}, {}, {tag}}};
    return session;
}

// It pushed to the default branch.
Session withPush()
{
    Session session = stopped();
    RepoStatus shop{u"."_s, kShop, {}, {}, {}, {}};
    shop.pushed = BranchPush{kShop, u"main"_s, u"99d072e"_s, kPrompt + 1h};
    session.forge = {shop};
    return session;
}

// Long after it stopped.
std::optional<WorkStatus> workOf(const Session &session)
{
    return workOf(session, kPrompt + 24h, 1min);
}

Kind kindOf(const Session &session)
{
    return workOf(session).value_or(WorkStatus()).kind;
}

// With how its work stands in no way.
constexpr Kind kNothing = Kind::Unknown;

} // namespace

class SessionStatusTest : public QObject
{
    Q_OBJECT

private slots:
    void namesGoBothWays();
    void comesFromTheState_data();
    void comesFromTheState();
    void waitsOnlyForCi();
    void workComesFromAPull_data();
    void workComesFromAPull();
    void takesWhatIsMineToDo();
    void needsAllToBeMerged();
    void knowsATagThatPassed();
    void knowsAPushToTheDefaultBranch();
    void takesWhatLandedLast();
    void knowsWorkWithoutAPull();
    void aWaitOnCiHidesOnlyWhatIsReady();
    void isLeftOnceItStopped_data();
    void isLeftOnceItStopped();
    void goesOverTheWire();
    void dependsOnMeOrNot();
    void saysWhy_data();
    void saysWhy();
};

void SessionStatusTest::namesGoBothWays()
{
    for (int i = 0; i <= int(Status::Unknown); ++i) {
        QVERIFY(!toText(Status(i)).isEmpty());
        QCOMPARE(statusKindFromText(toText(Status(i))), Status(i));
    }
    QCOMPARE(SessionStatus::fromJson({{"kind"_L1, "dreaming"_L1}}).kind, Status::Unknown);
    for (int i = 0; i <= int(Kind::Pushed); ++i) {
        const WorkStatus work{Kind(i), Reason::None, {}, {}};
        QVERIFY(!toText(Kind(i)).isEmpty());
        QCOMPARE(WorkStatus::fromJson(work.toJson()), work);
    }
    for (int i = int(Reason::None) + 1; i <= int(Reason::NotPushed); ++i) {
        const WorkStatus work{Kind::PullBlocked, Reason(i), u"https://x/pull/1"_s, {}, true};
        QVERIFY(!toText(Reason(i)).isEmpty());
        QCOMPARE(WorkStatus::fromJson(work.toJson()), work);
    }
    QCOMPARE(WorkStatus::fromJson({{"kind"_L1, "dreaming"_L1}}).kind, Kind::Unknown);
    const WorkStatus tag{Kind::TagPassed, Reason::None, {}, {}, true, u"v1.2.0"_s};
    QCOMPARE(WorkStatus::fromJson(tag.toJson()), tag);
}

void SessionStatusTest::comesFromTheState_data()
{
    QTest::addColumn<SessionState>("state");
    QTest::addColumn<Status>("kind");
    QTest::newRow("needs input") << SessionState::NeedsInput << Status::NeedsYou;
    QTest::newRow("error") << SessionState::Error << Status::Failed;
    QTest::newRow("working") << SessionState::Working << Status::Working;
    QTest::newRow("background") << SessionState::Background << Status::Background;
    QTest::newRow("finished") << SessionState::Finished << Status::Finished;
    QTest::newRow("idle") << SessionState::Idle << Status::Idle;
    QTest::newRow("ended") << SessionState::Ended << Status::Ended;
    QTest::newRow("unknown") << SessionState::Unknown << Status::Unknown;
}

// However its pull requests and its branch stand.
void SessionStatusTest::comesFromTheState()
{
    QFETCH(const SessionState, state);
    QFETCH(const Status, kind);
    PullStatus blocked = pull(8);
    blocked.mergeable = u"conflicting"_s;
    PullStatus draft = pull(8);
    draft.draft = true;
    for (Session session : {stopped(), stopped({pull(8)}), stopped({blocked}), stopped({draft}),
                            stopped({pull(8, u"merged"_s)}), withoutPull()}) {
        session.state = state;
        session.offersArchive = true;
        QCOMPARE(statusOf(session).kind, kind);
    }
}

void SessionStatusTest::waitsOnlyForCi()
{
    Session session = stopped({pull(8)});
    session.state = SessionState::Background;
    session.waitPr = pull(8).url;
    QVERIFY(isAtWork(session));
    QCOMPARE(statusOf(session).kind, Status::Waiting);
    // Its own work goes on too.
    session.subagents = 1;
    QCOMPARE(statusOf(session).kind, Status::Background);
    session.subagents = 0;
    session.background = true;
    QCOMPARE(statusOf(session).kind, Status::Background);
    // It asks something meanwhile.
    session.state = SessionState::NeedsInput;
    QCOMPARE(statusOf(session).kind, Status::NeedsYou);
}

void SessionStatusTest::workComesFromAPull_data()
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
    add("in the queue", kNothing, Reason::None, [](PullStatus &of) {
        of.mergeQueue = 1;
        of.checks->failed = 1; // not a required one
    });
    add("running", kNothing, Reason::None, [](PullStatus &of) {
        of.checks->running = 1;
        of.review = u"review_required"_s;
    });
    add("queued", kNothing, Reason::None, [](PullStatus &of) { of.checks->queued = 1; });
    add("needs a review", kNothing, Reason::None,
        [](PullStatus &of) { of.review = u"review_required"_s; });
    add("not worked out yet", kNothing, Reason::None,
        [](PullStatus &of) { of.mergeable = u"unknown"_s; });
    add("a draft", kNothing, Reason::None, [](PullStatus &of) { of.draft = true; });
    add("a draft whose checks run", kNothing, Reason::None, [](PullStatus &of) {
        of.draft = true;
        of.checks->running = 1;
    });
    add("a draft with a conflict", kNothing, Reason::None, [](PullStatus &of) {
        of.draft = true;
        of.mergeable = u"conflicting"_s;
    });
    add("a draft with a conflict and a failed check", Kind::PullBlocked, Reason::ChecksFailed,
        [](PullStatus &of) {
            of.draft = true;
            of.mergeable = u"conflicting"_s;
            of.checks->failed = 1;
        });
    add("not said whether it can be merged", kNothing, Reason::None,
        [](PullStatus &of) { of.mergeable.clear(); });
    add("no checks", kNothing, Reason::None, [](PullStatus &of) { of.checks.reset(); });
    add("all checks skipped", kNothing, Reason::None,
        [](PullStatus &of) { of.checks->passed = 0; });
    add("no checks yet", kNothing, Reason::None, [](PullStatus &of) {
        of.checks.reset();
        of.headSince = kPrompt;
        of.polledAt = kPrompt + 1min;
    });
    add("no checks for long", kNothing, Reason::None, [](PullStatus &of) {
        of.checks.reset();
        of.headSince = kPrompt;
        of.polledAt = kPrompt + 2min;
    });
}

void SessionStatusTest::workComesFromAPull()
{
    QFETCH(const PullStatus, pull);
    QFETCH(const Kind, kind);
    QFETCH(const Reason, reason);
    const std::optional<WorkStatus> work = workOf(stopped({pull}));
    QCOMPARE(work.has_value(), kind != kNothing);
    if (!work)
        return;
    QCOMPARE(work->kind, kind);
    QCOMPARE(work->reason, reason);
    QCOMPARE(work->pull, pull.url);
}

void SessionStatusTest::takesWhatIsMineToDo()
{
    PullStatus waits = pull(8);
    waits.mergeQueue = 1;
    PullStatus blocked = pull(6);
    blocked.mergeable = u"conflicting"_s;
    const WorkStatus work = *workOf(stopped({waits, pull(7), blocked}));
    QCOMPARE(work.kind, Kind::PullBlocked);
    QCOMPARE(work.pull, blocked.url);
    QCOMPARE(kindOf(stopped({waits, pull(7)})), Kind::ReadyToMerge);
    QCOMPARE(workOf(stopped({pull(7), pull(8)}))->pull, pull(7).url); // of two alike the first
}

void SessionStatusTest::needsAllToBeMerged()
{
    const PullStatus merged = pull(8, u"merged"_s);
    QCOMPARE(kindOf(stopped({merged, pull(6, u"closed"_s)})), Kind::Merged);
    QCOMPARE(kindOf(stopped({pull(6, u"closed"_s)})), kNothing);
    QCOMPARE(kindOf(stopped({pull(9), merged})), Kind::ReadyToMerge);

    // Nobody knows about a linked one that was never asked for, or that cannot be read.
    Session session = stopped({merged});
    PullLink link;
    link.url = pull(5).url;
    session.pulls = {link};
    QCOMPARE(kindOf(session), kNothing);
    PullStatus unread = pull(5, {});
    unread.status = u"no_access"_s;
    session.forge.append({{}, kShop, {}, {unread}, {}, {}});
    QCOMPARE(kindOf(session), kNothing);

    // More work after the merge.
    session = withoutPull(u"not_pushed"_s);
    session.forge.first().pulls = {merged};
    QCOMPARE(kindOf(session), Kind::NotLanded);
}

void SessionStatusTest::knowsATagThatPassed()
{
    const WorkStatus work = *workOf(withTag());
    QCOMPARE(work.kind, Kind::TagPassed);
    QCOMPARE(work.tag, u"v1.2.0"_s);
    QVERIFY(work.isLeft);

    const auto kindWith = [](auto change) {
        Session session = withTag();
        change(session);
        return kindOf(session);
    };
    const auto checks = [](Session &of) -> Checks & {
        return *of.forge.first().tags.first().checks;
    };
    QCOMPARE(kindWith([&](Session &of) { checks(of).running = 1; }), kNothing);
    QCOMPARE(kindWith([&](Session &of) { checks(of).queued = 1; }), kNothing);
    QCOMPARE(kindWith([&](Session &of) { checks(of).failed = 1; }), kNothing);
    QCOMPARE(kindWith([&](Session &of) { checks(of).passed = 0; }), kNothing);
    QCOMPARE(kindWith([](Session &of) { of.forge.first().tags.first().checks.reset(); }), kNothing);
    // A newer one that nobody knows of yet.
    QCOMPARE(kindWith([](Session &of) { of.tags.prepend({kShop, u"v1.2.1"_s, kPrompt + 2h}); }),
             kNothing);
    // What is left open comes first, and a session that goes on has nothing to tell yet.
    QCOMPARE(kindWith([](Session &of) { of.forge.first().pulls = {pull(8)}; }), Kind::ReadyToMerge);
    QCOMPARE(kindWith([](Session &of) { of.waitPr = QString(kWaitOnRun); }), kNothing);
    QCOMPARE(kindWith([](Session &of) { of.state = SessionState::Working; }), kNothing);
}

void SessionStatusTest::knowsAPushToTheDefaultBranch()
{
    const WorkStatus work = *workOf(withPush());
    QCOMPARE(work.kind, Kind::Pushed);
    QCOMPARE(work.branch, u"main"_s);
    QVERIFY(work.isLeft);
    Session session = withPush();
    session.forge.first().pushed.reset(); // the forge calls another branch the default one
    QCOMPARE(kindOf(session), kNothing);

    // The checks of what it pushed, while they run.
    session = withPush();
    CommitStatus commit;
    commit.sha = u"99d072e1"_s;
    commit.isOnDefaultBranch = true;
    commit.checks.emplace();
    commit.checks->running = 1;
    session.forge.first().commit = commit;
    QCOMPARE(kindOf(session), kNothing);
    session.forge.first().commit->sha = u"1234567"_s;
    QCOMPARE(kindOf(session), Kind::Pushed);

    // It merged its branch on this computer, so the forge has the commit from that push alone.
    session = withoutPull();
    session.forge.first().pushed = withPush().forge.first().pushed;
    session.pushes = {*session.forge.first().pushed};
    QCOMPARE(kindOf(session), Kind::Pushed);
    session.pushes.append({kShop, u"cart"_s, {}, kPrompt});
    QCOMPARE(kindOf(session), Kind::NotLanded);
    session.pushes.removeLast();
    session.forge.first().commit->status = u"not_pushed"_s;
    QCOMPARE(kindOf(session), Kind::NotLanded);
}

void SessionStatusTest::takesWhatLandedLast()
{
    // The tag was pushed one hour after the prompt.
    Session session = withTag();
    BranchPush push{kShop, u"main"_s, u"99d072e"_s, kPrompt + 30min};
    session.forge.first().pushed = push;
    QCOMPARE(kindOf(session), Kind::TagPassed);
    session.forge.first().tags.first().checks->running = 1;
    QCOMPARE(kindOf(session), kNothing); // the release still goes on
    session.forge.first().tags.first().checks.reset();
    QCOMPARE(kindOf(session), Kind::Pushed); // it has none

    // The next version's number belongs to the release, but not what I asked for later.
    session = withTag();
    push.pushedAt = kPrompt + 2h;
    session.forge.first().pushed = push;
    session.myPromptAt = kPrompt;
    QCOMPARE(kindOf(session), Kind::TagPassed);
    session.myPromptAt = kPrompt + 90min;
    QCOMPARE(kindOf(session), Kind::Pushed);

    PullStatus merged = pull(8, u"merged"_s);
    merged.mergedAt = kPrompt + 30min;
    session = withTag();
    session.forge.first().pulls = {merged};
    QCOMPARE(kindOf(session), Kind::TagPassed);
    session.forge.first().tags.first().checks->running = 1;
    QCOMPARE(kindOf(session), Kind::Merged);
    session.forge.first().tags.first().checks->running = 0;
    session.forge.first().pulls.first().mergedAt = kPrompt + 2h;
    QCOMPARE(kindOf(session), Kind::Merged);
    session = withPush();
    session.forge.first().pulls = {merged};
    QCOMPARE(kindOf(session), Kind::Merged);
}

void SessionStatusTest::knowsWorkWithoutAPull()
{
    const WorkStatus work = *workOf(withoutPull());
    QCOMPARE(work.kind, Kind::NotLanded);
    QCOMPARE(work.reason, Reason::NoPull);
    QCOMPARE(work.branch, u"cart"_s);
    QCOMPARE(workOf(withoutPull(u"not_pushed"_s))->reason, Reason::NotPushed);
    QCOMPARE(kindOf(withoutPull(u"no_access"_s)), kNothing);

    // Nothing was committed since the branch was made.
    Session session = withoutPull();
    session.repos.first().firstSha = session.repos.first().headSha;
    QCOMPARE(kindOf(session), kNothing);

    session = withoutPull();
    session.repos.first().branch.clear(); // a detached head
    QCOMPARE(kindOf(session), kNothing);

    session = withoutPull();
    session.forge.first().commit->isOnDefaultBranch = true;
    QCOMPARE(kindOf(session), kNothing);

    // A checkout that it only read in, before its last prompt.
    session = withoutPull();
    session.repos.first().isWorktree = false;
    session.repos.first().touchedAt = kPrompt - 1h;
    session.repos.prepend({u"other"_s, kShop, u"main"_s, u"a1"_s, kPrompt, {}, false, {}});
    QCOMPARE(kindOf(session), kNothing);
    session.repos.last().touchedAt = kPrompt - 10min; // a touch is told again only after that
    QCOMPARE(kindOf(session), kNothing);
    session.repos.last().touchedAt = kPrompt - 9min;
    QCOMPARE(kindOf(session), Kind::NotLanded);
}

void SessionStatusTest::aWaitOnCiHidesOnlyWhatIsReady()
{
    // The forge merges it, and the session waits for that.
    Session session = stopped({pull(8)});
    session.state = SessionState::Background;
    session.waitPr = pull(8).url;
    QVERIFY(!workOf(session));
    // A trouble ends the wait at the next poll.
    session.forge.first().pulls.first().mergeable = u"conflicting"_s;
    QCOMPARE(kindOf(session), Kind::PullBlocked);
    QVERIFY(!workOf(session)->isLeft);
}

void SessionStatusTest::isLeftOnceItStopped_data()
{
    QTest::addColumn<PullStatus>("pull");
    QTest::addColumn<bool>("isPull"); // or else work on a branch with none
    QTest::addColumn<Kind>("kind");
    QTest::addColumn<bool>("isToldAtWork");
    QTest::addColumn<std::chrono::milliseconds>("rest"); // until it is left
    PullStatus blocked = pull(8);
    blocked.mergeable = u"conflicting"_s;
    QTest::newRow("blocked") << blocked << true << Kind::PullBlocked << true
                             << std::chrono::milliseconds(1min);
    QTest::newRow("ready to merge")
        << pull(8) << true << Kind::ReadyToMerge << true << std::chrono::milliseconds(1min);
    // A branch without a pull request is work under way.
    QTest::newRow("not landed") << PullStatus() << false << Kind::NotLanded << false
                                << std::chrono::milliseconds(kNotLandedAfter);
    QTest::newRow("merged") << pull(8, u"merged"_s) << true << Kind::Merged << false
                            << std::chrono::milliseconds(0);
}

void SessionStatusTest::isLeftOnceItStopped()
{
    QFETCH(const PullStatus, pull);
    QFETCH(const bool, isPull);
    QFETCH(const Kind, kind);
    QFETCH(const bool, isToldAtWork);
    QFETCH(const std::chrono::milliseconds, rest);
    Session session = isPull ? stopped({pull}) : withoutPull();
    session.stateSince = kPrompt;

    // It may still see to it, or it waits for my answer.
    for (const SessionState state : {SessionState::Working, SessionState::Background,
                                     SessionState::NeedsInput, SessionState::Error}) {
        session.state = state;
        const std::optional<WorkStatus> work = workOf(session);
        QCOMPARE(work.has_value(), isToldAtWork);
        QVERIFY(!work || (work->kind == kind && !work->isLeft));
    }

    session.state = SessionState::Finished;
    if (rest > 0ms) {
        const std::optional<WorkStatus> early = workOf(session, kPrompt + rest - 1ms, 1min);
        QCOMPARE(early.has_value(), isToldAtWork);
        QVERIFY(!early || !early->isLeft);
    }
    const std::optional<WorkStatus> left = workOf(session, kPrompt + rest, 1min);
    QVERIFY(left && left->isLeft);
    QCOMPARE(left->kind, kind);

    // An ended session goes on with nothing.
    session.state = SessionState::Ended;
    const std::optional<WorkStatus> ended = workOf(session, kPrompt, 1min);
    QVERIFY(ended && ended->isLeft);
    QCOMPARE(ended->kind, kind);
}

void SessionStatusTest::goesOverTheWire()
{
    Session session = stopped();
    session.status = {Status::Working};
    session.work = WorkStatus{Kind::PullBlocked, Reason::Conflict, pull(8).url, {}};
    const QJsonObject json = session.toJson();
    QCOMPARE(json["work"_L1]["kind"_L1].toString(), u"pr_blocked"_s);
    const Session read = Session::fromJson(json);
    QCOMPARE(read.status, session.status);
    QCOMPARE(read.work, session.work);

    // One that only a newer collector knows is none, and the rules here say the status.
    QJsonObject newer = json;
    newer.insert("work"_L1, QJsonObject{{"kind"_L1, "dreaming"_L1}});
    QVERIFY(!Session::fromJson(newer).work);
    newer.insert("status"_L1, QJsonObject{{"kind"_L1, "dreaming"_L1}});
    QCOMPARE(Session::fromJson(newer).status.kind, Status::Finished);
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
    QTest::addColumn<WorkStatus>("work");
    QTest::addColumn<QString>("text");
    const QString url = pull(8).url;
    QTest::newRow("a pull request")
        << WorkStatus{Kind::PullBlocked, Reason::Conflict, url, {}} << u"#8: conflict"_s;
    QTest::newRow("only which one") << WorkStatus{Kind::Merged, Reason::None, url, {}} << u"#8"_s;
    QTest::newRow("a branch") << WorkStatus{Kind::NotLanded, Reason::NotPushed, {}, u"cart"_s}
                              << u"cart: not pushed"_s;
    QTest::newRow("a tag") << WorkStatus{Kind::TagPassed, Reason::None, {}, {}, true, u"v1.2.0"_s}
                           << u"v1.2.0"_s;
    QTest::newRow("only why") << WorkStatus{Kind::PullBlocked, Reason::ChecksFailed, {}, {}}
                              << u"a check failed"_s;
    QTest::newRow("nothing") << WorkStatus{Kind::Merged, Reason::None, {}, {}} << QString();
}

void SessionStatusTest::saysWhy()
{
    QFETCH(const WorkStatus, work);
    QTEST(statusReason(work), "text");
}

QTEST_GUILESS_MAIN(SessionStatusTest)
#include "tst_sessionstatus.moc"
