#include "FakeGitHub.h"
#include "forge/ForgeClient.h"

#include <QJsonDocument>
#include <QTest>

#include <algorithm>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

using Kind = ForgeResult::Kind;
using Outcome = ForgeAnswer::Outcome;
using State = ForgeCheck::State;

const QString kSha = QString(40, u'a');
const QString kOther = QString(40, u'b');
const Time kNoon = timeFromText(u"2026-12-18T12:00:00Z");

ForgeItem pullItem(const QString &path, int number)
{
    ForgeItem item;
    item.path = path;
    item.number = number;
    return item;
}

ForgeItem branchItem(const QString &path, const QString &branch, const QString &sha)
{
    ForgeItem item;
    item.path = path;
    item.wantsDefaultBranch = item.wantsPull = item.wantsCommit = true;
    item.branch = branch;
    item.headSha = sha;
    return item;
}

} // namespace

class GitHubClientTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void readsAPull();
    void readsWhenItWasMerged();
    void readsTheStatesOfChecks_data();
    void readsTheStatesOfChecks();
    void readsTheCommitStatuses();
    void readsTheStepsWhenAsked();
    void asksForManyAtOnce();
    void sendsTheNamesAsVariables();
    void findsThePullOfABranch();
    void leavesOutTheForksBranches();
    void tellsWhatIsNotPushed();
    void readsATag();
    void tellsWhatTheTokenCannotSee();
    void keepsWhatTheTokenMayRead();
    void asksAgainAfterOtherErrors();
    void doesNotHideAFailureBehindManyChecks();
    void countsOnlyTheNewestRun();
    void countsRunsThatReplaceNothing_data();
    void countsRunsThatReplaceNothing();
    void doesNotInventAFailureOfAReplacedRun();
    void saysWhenTheTokenIsRefused();
    void saysWhenTheQuotaIsSpent_data();
    void saysWhenTheQuotaIsSpent();
    void readsTheQuota();
    void refusesAWholeAnswerOf403();
    void survivesOddAnswers_data();
    void survivesOddAnswers();
    void cleansWhatItShows();
    void checksAToken();

private:
    ForgeAnswer ask(const QList<ForgeItem> &items);
    ForgeResult askOne(const ForgeItem &item);

    std::unique_ptr<FakeGitHub> m_forge;
    ForgeEntry m_entry;
};

void GitHubClientTest::init()
{
    m_forge = std::make_unique<FakeGitHub>();
    m_forge->tokens.insert("SECRET", {});
    m_entry.host = u"github.com"_s;
    m_entry.api = m_forge->address();
    m_entry.token = "SECRET";
    FakeGitHub::Repository shop;
    shop.pulls.insert(7, {u"Add a cart"_s, u"OPEN"_s, u"cart"_s, kSha, true, u"REVIEW_REQUIRED"_s,
                          u"CONFLICTING"_s, 3, 480, false, kNoon});
    shop.commits.insert(kSha, {FakeGitHub::passed(u"lint"_s), FakeGitHub::failed(u"test"_s)});
    m_forge->repositories.insert(u"example/shop"_s, shop);
}

ForgeAnswer GitHubClientTest::ask(const QList<ForgeItem> &items)
{
    ForgeHttp http;
    return askGitHub(m_entry, items, http);
}

ForgeResult GitHubClientTest::askOne(const ForgeItem &item)
{
    const ForgeAnswer answer = ask({item});
    return answer.outcome == Outcome::Answered ? answer.results.value(0) : ForgeResult{};
}

void GitHubClientTest::readsAPull()
{
    const ForgeResult result = askOne(pullItem(u"example/shop"_s, 7));
    QCOMPARE(result.kind, Kind::Answered);
    QVERIFY(result.pull);
    QCOMPARE(result.pull->number, 7);
    QCOMPARE(result.pull->url, u"https://github.com/example/shop/pull/7"_s);
    QCOMPARE(result.pull->title, u"Add a cart"_s);
    QCOMPARE(result.pull->state, u"open"_s);
    QVERIFY(result.pull->draft);
    QCOMPARE(result.pull->headBranch, u"cart"_s);
    QCOMPARE(result.pull->headSha, kSha);
    QCOMPARE(result.pull->review, u"review_required"_s);
    QCOMPARE(result.pull->mergeable, u"conflicting"_s);
    QCOMPARE(result.pull->mergeQueue, 3);
    QCOMPARE(result.pull->mergeQueueSeconds, 480);
    QCOMPARE(result.pull->checks.size(), 2);
    QCOMPARE(result.pull->checks.at(1).name, u"test"_s);
    QCOMPARE(result.pull->checks.at(1).url, u"https://ci.example/test"_s);
    QCOMPARE(result.pull->checks.at(1).state, State::Failed);
}

// By its number and by its branch, in the one request that asks for the rest.
void GitHubClientTest::readsWhenItWasMerged()
{
    const QList<ForgeItem> items{pullItem(u"example/shop"_s, 7),
                                 branchItem(u"example/shop"_s, u"cart"_s, kSha)};
    const auto timesOf = [&] {
        QList<Time> times;
        const ForgeAnswer answer = ask(items);
        for (const ForgeResult &result : answer.results)
            times.append(result.pull ? result.pull->mergedAt : kNoon);
        return times;
    };
    const QList<Time> none{kNoTime, kNoTime};
    QCOMPARE(timesOf(), none); // still open

    FakeGitHub::Pull &pull = m_forge->repositories[u"example/shop"_s].pulls[7];
    pull.state = u"MERGED"_s;
    QCOMPARE(timesOf(), none); // merged, and GitHub does not say when
    m_forge->takeCalls();
    pull.mergedAt = kNoon + 5min;
    QCOMPARE(timesOf(), (QList<Time>{kNoon + 5min, kNoon + 5min}));
    const QList<FakeGitHub::Call> calls = m_forge->takeCalls();
    QCOMPARE(calls.size(), 1);
    QVERIFY(calls.first().query.contains(" mergedAt "_L1));
}

void GitHubClientTest::readsTheStatesOfChecks_data()
{
    QTest::addColumn<QString>("status");
    QTest::addColumn<QString>("conclusion");
    QTest::addColumn<State>("state");
    const auto row = [](const char *status, const char *conclusion, State state) {
        QTest::addRow("%s %s", status, conclusion)
            << QString::fromLatin1(status) << QString::fromLatin1(conclusion) << state;
    };
    row("COMPLETED", "SUCCESS", State::Passed);
    row("COMPLETED", "NEUTRAL", State::Passed);
    row("COMPLETED", "SKIPPED", State::Skipped);
    row("COMPLETED", "STALE", State::Skipped);
    row("COMPLETED", "FAILURE", State::Failed);
    row("COMPLETED", "TIMED_OUT", State::Failed);
    row("COMPLETED", "CANCELLED", State::Failed);
    row("COMPLETED", "ACTION_REQUIRED", State::Failed);
    row("COMPLETED", "STARTUP_FAILURE", State::Failed);
    row("IN_PROGRESS", "", State::Running);
    row("QUEUED", "", State::Queued);
    row("WAITING", "", State::Queued);
    row("PENDING", "", State::Queued);
    row("REQUESTED", "", State::Queued);
}

void GitHubClientTest::readsTheStatesOfChecks()
{
    QFETCH(const QString, status);
    QFETCH(const QString, conclusion);
    m_forge->repositories[u"example/shop"_s].commits[kSha] = {
        {u"one"_s, status, conclusion, kNoon, kNoon + 1min, {}, false}};
    const ForgeResult result = askOne(pullItem(u"example/shop"_s, 7));
    QVERIFY(result.pull);
    QCOMPARE(result.pull->checks.size(), 1);
    QTEST(result.pull->checks.first().state, "state");
    QCOMPARE(result.pull->checks.first().startedAt, kNoon);
    QCOMPARE(result.pull->checks.first().completedAt, kNoon + 1min);
}

void GitHubClientTest::readsTheStepsWhenAsked()
{
    FakeGitHub::Check build = FakeGitHub::running(u"build"_s, kNoon);
    build.steps = {{u"Set up job"_s, u"COMPLETED"_s},
                   {u"Build"_s, u"IN_PROGRESS"_s},
                   {u"Test"_s, u"PENDING"_s}};
    m_forge->repositories[u"example/shop"_s].commits[kSha] = {build};
    ForgeItem pull = pullItem(u"example/shop"_s, 7);
    ForgeItem commit = branchItem(u"example/shop"_s, u"cart"_s, kSha);
    const auto stepsOf = [](const QList<ForgeCheck> &checks) {
        const ForgeCheck check = checks.value(0);
        return u"%1/%2 %3"_s.arg(check.stepsDone).arg(check.steps).arg(check.step);
    };
    // They cost more of the quota, so not without a wish for them.
    QCOMPARE(stepsOf(askOne(pull).pull.value_or(ForgePull{}).checks), u"0/0 "_s);
    QCOMPARE(m_forge->takeCalls().first().query.count("steps("_L1), 0);

    pull.wantsSteps = commit.wantsSteps = true;
    QCOMPARE(stepsOf(askOne(pull).pull.value_or(ForgePull{}).checks), u"1/3 Build"_s);
    // GitHub refuses a query with a fragment that it does not use.
    const QString alone = m_forge->takeCalls().first().query;
    QCOMPARE(alone.count("fragment "_L1), 2);
    QVERIFY(alone.contains("fragment PullSteps on"_L1));
    // Of a branch, only its commit has them: its pull requests can be several.
    const ForgeResult both = askOne(commit);
    QCOMPARE(stepsOf(both.commit.value_or(ForgeCommit{}).checks), u"1/3 Build"_s);
    QCOMPARE(stepsOf(both.pull.value_or(ForgePull{}).checks), u"0/0 "_s);
    QCOMPARE(m_forge->takeCalls().first().query.count("fragment "_L1), 3);
}

void GitHubClientTest::readsTheCommitStatuses()
{
    const auto status = [](const QString &state) {
        return FakeGitHub::Check{state, state, {}, kNoon, {}, {}, true};
    };
    m_forge->repositories[u"example/shop"_s].commits[kSha] = {
        status(u"SUCCESS"_s), status(u"FAILURE"_s), status(u"ERROR"_s), status(u"PENDING"_s),
        status(u"EXPECTED"_s)};
    const ForgeResult result = askOne(pullItem(u"example/shop"_s, 7));
    QVERIFY(result.pull);
    QList<State> states;
    for (const ForgeCheck &check : result.pull->checks)
        states.append(check.state);
    QCOMPARE(states, (QList<State>{State::Passed, State::Failed, State::Failed, State::Running,
                                   State::Queued}));
    // A status says when it was made, which is not when its work ended.
    QVERIFY(!isSet(result.pull->checks.first().completedAt));
}

void GitHubClientTest::asksForManyAtOnce()
{
    QList<ForgeItem> items;
    for (int i = 0; i < maxItems(ForgeKind::GitHub); ++i) {
        FakeGitHub::Repository repository;
        FakeGitHub::Pull pull;
        pull.title = u"Pull %1"_s.arg(i);
        repository.pulls.insert(i + 1, pull);
        const QString path = u"example/r%1"_s.arg(i);
        m_forge->repositories.insert(path, repository);
        items.append(pullItem(path, i + 1));
    }
    const ForgeAnswer answer = ask(items);
    QCOMPARE(answer.outcome, Outcome::Answered);
    QCOMPARE(answer.results.size(), 20);
    for (int i = 0; i < 20; ++i)
        QCOMPARE(answer.results.at(i).pull.value_or(ForgePull{}).title, u"Pull %1"_s.arg(i));
    const QList<FakeGitHub::Call> calls = m_forge->takeCalls();
    QCOMPARE(calls.size(), 1);
    QCOMPARE(calls.first().aliases, 20);
    QCOMPARE(calls.first().token, "SECRET"_ba);
}

void GitHubClientTest::sendsTheNamesAsVariables()
{
    const QString branch = u"x\") { viewer { login } } #"_s;
    const ForgeAnswer answer = ask({branchItem(u"example/shop"_s, branch, kSha)});
    QCOMPARE(answer.outcome, Outcome::Answered);
    const FakeGitHub::Call call = m_forge->takeCalls().first();
    QVERIFY(!call.query.contains("viewer"_L1));
    QVERIFY(!call.query.contains("example"_L1));
    QVERIFY(!call.query.contains(kSha));
    QCOMPARE(call.variables.value("b0"_L1).toString(), branch);
}

void GitHubClientTest::findsThePullOfABranch()
{
    auto &shop = m_forge->repositories[u"example/shop"_s];
    shop.pulls.insert(
        5, {u"Older"_s, u"MERGED"_s, u"cart"_s, kOther, false, {}, {}, 0, 0, false, kNoon - 1h});
    const ForgeResult result = askOne(branchItem(u"example/shop"_s, u"cart"_s, kSha));
    QCOMPARE(result.kind, Kind::Answered);
    QCOMPARE(result.defaultBranch, u"main"_s);
    QCOMPARE(result.pull.value_or(ForgePull{}).number, 7);
    QVERIFY(result.commit);
    QCOMPARE(result.commit->checks.size(), 2);

    // An open one wins, also when it was left alone for longer.
    shop.pulls[5].updatedAt = kNoon + 1h;
    QCOMPARE(
        askOne(branchItem(u"example/shop"_s, u"cart"_s, kSha)).pull.value_or(ForgePull{}).number,
        7);

    const ForgeResult none = askOne(branchItem(u"example/shop"_s, u"other"_s, kSha));
    QCOMPARE(none.kind, Kind::Answered);
    QVERIFY(!none.pull);
}

void GitHubClientTest::leavesOutTheForksBranches()
{
    auto &shop = m_forge->repositories[u"example/shop"_s];
    shop.pulls[7].headBranch = u"main"_s;
    shop.pulls[7].isFork = true;
    QVERIFY(!askOne(branchItem(u"example/shop"_s, u"main"_s, kOther)).pull);
    // The folder has the fork's own commit, so it is the one.
    QVERIFY(askOne(branchItem(u"example/shop"_s, u"main"_s, kSha)).pull);
}

void GitHubClientTest::tellsWhatIsNotPushed()
{
    const ForgeResult result = askOne(branchItem(u"example/shop"_s, u"new"_s, kOther));
    QCOMPARE(result.kind, Kind::Answered);
    QVERIFY(result.commit);
    QCOMPARE(result.commit->status, ForgeCommit::Status::NotPushed);
}

void GitHubClientTest::readsATag()
{
    FakeGitHub::Repository &shop = m_forge->repositories[u"example/shop"_s];
    shop.tags.insert(u"v1.0.0"_s, kSha);
    shop.tags.insert(u"v1.1.0"_s, kOther); // no checks yet
    shop.tags.insert(u"cli/v2.0.0"_s, kSha);
    shop.annotatedTags.insert(u"cli/v2.0.0"_s);
    const auto tagItem = [](const QString &name) {
        ForgeItem item;
        item.path = u"example/shop"_s;
        item.tag = name;
        return item;
    };
    const ForgeAnswer answer = ask(
        {tagItem(u"v1.0.0"_s), tagItem(u"v1.1.0"_s), tagItem(u"cli/v2.0.0"_s), tagItem(u"v9"_s)});
    QCOMPARE(answer.outcome, Outcome::Answered);
    for (const ForgeResult &result : answer.results) {
        QCOMPARE(result.kind, Kind::Answered);
        QVERIFY(result.tag && !result.commit && !result.pull);
    }
    const ForgeCommit &light = *answer.results.at(0).tag;
    QCOMPARE(light.status, ForgeCommit::Status::Known);
    QCOMPARE(light.sha, kSha);
    QCOMPARE(light.checks.size(), 2);
    QCOMPARE(light.checks.at(1).state, ForgeCheck::State::Failed);
    QCOMPARE(answer.results.at(1).tag->sha, kOther);
    QVERIFY(answer.results.at(1).tag->checks.isEmpty());
    const ForgeCommit &annotated = *answer.results.at(2).tag;
    QCOMPARE(annotated.sha, kSha);
    QCOMPARE(annotated.checks.size(), 2);
    QCOMPARE(answer.results.at(3).tag->status, ForgeCommit::Status::NotPushed);
    const auto calls = m_forge->takeCalls();
    QCOMPARE(calls.size(), 1);
    QCOMPARE(calls.first().variables.value(u"t2"_s).toString(), u"refs/tags/cli/v2.0.0"_s);
}

void GitHubClientTest::tellsWhatTheTokenCannotSee()
{
    const ForgeAnswer answer =
        ask({pullItem(u"example/secret"_s, 1), pullItem(u"example/shop"_s, 7),
             pullItem(u"example/shop"_s, 99), pullItem(u"odd"_s, 1)});
    QCOMPARE(answer.outcome, Outcome::Answered);
    QCOMPARE(answer.results.at(0).kind, Kind::NoAccess);
    QCOMPARE(answer.results.at(1).kind, Kind::Answered);
    QCOMPARE(answer.results.at(2).kind, Kind::NoAccess);
    QCOMPARE(answer.results.at(3).kind, Kind::NoAccess);
    m_forge->takeCalls();
    QCOMPARE(askOne(pullItem(u"a/b/c"_s, 1)).kind, Kind::NoAccess);
    QCOMPARE(m_forge->takeCalls().size(), 0); // nothing to ask
}

void GitHubClientTest::keepsWhatTheTokenMayRead()
{
    m_forge->repositories[u"example/shop"_s].isCommitForbidden = true;
    const ForgeResult result = askOne(branchItem(u"example/shop"_s, u"cart"_s, kSha));
    QCOMPARE(result.kind, Kind::Answered);
    QVERIFY(result.pull);
    QCOMPARE(result.commit->status, ForgeCommit::Status::NoAccess);

    // Without the permission for checks, the pull request is still told.
    m_forge->moreErrors = {
        QJsonObject{{"type"_L1, "FORBIDDEN"_L1},
                    {"message"_L1, "Resource not accessible by personal access token"_L1},
                    {"path"_L1, QJsonArray{"i0"_L1, "pullRequest"_L1, "commits"_L1, "nodes"_L1, 0,
                                           "commit"_L1, "statusCheckRollup"_L1}}}};
    const ForgeAnswer answer = ask({pullItem(u"example/shop"_s, 7)});
    QCOMPARE(answer.results.first().kind, Kind::Answered);
    QCOMPARE(answer.warnings.size(), 1);
    QVERIFY(answer.warnings.first().contains("example/shop"_L1));
    QVERIFY(answer.warnings.first().contains("statusCheckRollup"_L1));
}

void GitHubClientTest::asksAgainAfterOtherErrors()
{
    m_forge->moreErrors = {
        QJsonObject{{"message"_L1, "Something went wrong"_L1}, {"path"_L1, QJsonArray{"i0"_L1}}}};
    const ForgeAnswer answer =
        ask({pullItem(u"example/shop"_s, 7), pullItem(u"example/shop"_s, 7)});
    QCOMPARE(answer.outcome, Outcome::Answered);
    QCOMPARE(answer.results.at(0).kind, Kind::Retry);
    QCOMPARE(answer.results.at(1).kind, Kind::Answered);
}

void GitHubClientTest::doesNotHideAFailureBehindManyChecks()
{
    auto &checks = m_forge->repositories[u"example/shop"_s].commits[kSha];
    checks = {FakeGitHub::passed(u"lint"_s)};
    m_forge->hiddenChecks = 30;
    const auto count = [this](State state) {
        const ForgeResult result = askOne(pullItem(u"example/shop"_s, 7));
        const QList<ForgeCheck> all = result.pull ? result.pull->checks : QList<ForgeCheck>();
        return std::ranges::count(all, state, &ForgeCheck::state);
    };
    m_forge->rollupState = u"FAILURE"_s;
    QCOMPARE(count(State::Failed), 1);
    QCOMPARE(count(State::Passed), 30);
    m_forge->rollupState = u"PENDING"_s;
    QCOMPARE(count(State::Queued), 30);
    m_forge->rollupState = u"SUCCESS"_s;
    QCOMPARE(count(State::Passed), 31);
    checks = {FakeGitHub::failed(u"test"_s)};
    m_forge->rollupState = u"FAILURE"_s;
    QCOMPARE(count(State::Failed), 1);
}

// As when a pull request got a label that its first run failed without. The jobs of the two can
// have other names, since those of a workflow that was skipped have only its own.
void GitHubClientTest::countsOnlyTheNewestRun()
{
    const auto ofRun = [](FakeGitHub::Check check, int number) {
        check.workflow = u"ci"_s;
        check.runNumber = number;
        return check;
    };
    m_forge->repositories[u"example/shop"_s].commits[kSha] = {
        ofRun(FakeGitHub::failed(u"result"_s), 9), ofRun(FakeGitHub::passed(u"result"_s), 10),
        ofRun(FakeGitHub::failed(u"build"_s), 9), ofRun(FakeGitHub::passed(u"build / linux"_s), 10),
        FakeGitHub::passed(u"another app's check"_s)};
    const auto namesOf = [](const QList<ForgeCheck> &checks) {
        QStringList names;
        for (const ForgeCheck &check : checks) {
            if (check.state == State::Passed)
                names.append(check.name);
            else
                names.append(check.name + " did not pass"_L1);
        }
        return names;
    };
    const QStringList expected{u"result"_s, u"build / linux"_s, u"another app's check"_s};
    const ForgeResult pull = askOne(pullItem(u"example/shop"_s, 7));
    QVERIFY(pull.pull);
    QCOMPARE(namesOf(pull.pull->checks), expected);
    const ForgeResult commit = askOne(branchItem(u"example/shop"_s, u"cart"_s, kSha));
    QVERIFY(commit.commit);
    QCOMPARE(namesOf(commit.commit->checks), expected);
}

void GitHubClientTest::countsRunsThatReplaceNothing_data()
{
    QTest::addColumn<FakeGitHub::Check>("older");
    QTest::addColumn<FakeGitHub::Check>("newer");
    const auto row = [](const char *name, const auto &change) {
        FakeGitHub::Check older = FakeGitHub::failed(u"test"_s);
        older.workflow = u"ci"_s;
        older.runNumber = 9;
        older.event = u"push"_s;
        older.ref = u"refs/heads/main"_s;
        FakeGitHub::Check newer = older;
        newer.conclusion = u"SUCCESS"_s;
        newer.runNumber = 10;
        change(older, newer);
        QTest::newRow(name) << older << newer;
    };
    using Check = FakeGitHub::Check;
    row("another workflow", [](Check &, Check &newer) { newer.workflow = u"release"_s; });
    row("another event", [](Check &, Check &newer) { newer.event = u"schedule"_s; });
    row("a tag", [](Check &, Check &newer) { newer.ref = u"refs/tags/v1.0.0"_s; });
    row("a tag of the branch's name",
        [](Check &, Check &newer) { newer.ref = u"refs/tags/main"_s; });
    row("the same run", [](Check &older, Check &newer) { newer.runNumber = older.runNumber; });
    row("runs that the token may not read",
        [](Check &older, Check &newer) { older.workflow = newer.workflow = QString(); });
}

void GitHubClientTest::countsRunsThatReplaceNothing()
{
    QFETCH(const FakeGitHub::Check, older);
    QFETCH(const FakeGitHub::Check, newer);
    m_forge->repositories[u"example/shop"_s].commits[kSha] = {older, newer};
    const ForgeResult result = askOne(pullItem(u"example/shop"_s, 7));
    QVERIFY(result.pull);
    QCOMPARE(result.pull->checks.size(), 2);
}

// GitHub's word on all of them counts the replaced failure too, so it says nothing of the checks
// that are not listed.
void GitHubClientTest::doesNotInventAFailureOfAReplacedRun()
{
    FakeGitHub::Check older = FakeGitHub::failed(u"test"_s);
    FakeGitHub::Check newer = FakeGitHub::passed(u"test"_s);
    older.workflow = newer.workflow = u"ci"_s;
    older.runNumber = 9;
    newer.runNumber = 10;
    m_forge->repositories[u"example/shop"_s].commits[kSha] = {older, newer};
    m_forge->hiddenChecks = 30;
    m_forge->rollupState = u"FAILURE"_s;
    const ForgeResult result = askOne(pullItem(u"example/shop"_s, 7));
    QVERIFY(result.pull);
    QCOMPARE(result.pull->checks.size(), 31);
    QCOMPARE(std::ranges::count(result.pull->checks, State::Failed, &ForgeCheck::state), 0);
}

void GitHubClientTest::saysWhenTheTokenIsRefused()
{
    m_forge->tokens["SECRET"].isRejected = true;
    const ForgeAnswer answer = ask({pullItem(u"example/shop"_s, 7)});
    QCOMPARE(answer.outcome, Outcome::Rejected);
    QCOMPARE(answer.results.size(), 1);
    QCOMPARE(answer.results.first().kind, Kind::Retry);
    // Qt must not try again by itself, as it does for a server that asks for a password.
    QCOMPARE(m_forge->takeCalls().size(), 1);
}

void GitHubClientTest::saysWhenTheQuotaIsSpent_data()
{
    QTest::addColumn<FakeReply>("reply");
    QTest::addColumn<int>("retryAfter"); // -1 for none
    using Headers = QList<std::pair<QByteArray, QByteArray>>;
    QTest::newRow("Retry-After")
        << FakeReply{403, R"({"message": "slow down"})", Headers{{"Retry-After", "90"}}, {}} << 90;
    QTest::newRow("none remaining")
        << FakeReply{403,
                     "{}",
                     Headers{{"X-RateLimit-Limit", "5000"}, {"X-RateLimit-Remaining", "0"}},
                     {}}
        << -1;
    QTest::newRow("a second limit")
        << FakeReply{403, R"({"message": "You have exceeded a secondary rate limit"})", {}, {}}
        << -1;
    QTest::newRow("429") << FakeReply{429, {}, {}, {}} << -1;
    QTest::newRow("in the answer")
        << FakeReply{200, R"({"errors": [{"type": "RATE_LIMITED", "message": "x"}]})", {}, {}}
        << -1;
}

void GitHubClientTest::saysWhenTheQuotaIsSpent()
{
    QFETCH(const FakeReply, reply);
    QFETCH(const int, retryAfter);
    m_forge->always = reply;
    const ForgeAnswer answer = ask({pullItem(u"example/shop"_s, 7)});
    QCOMPARE(answer.outcome, Outcome::RateLimited);
    QCOMPARE(answer.retryAfter ? static_cast<int>(answer.retryAfter->count()) : -1, retryAfter);
}

void GitHubClientTest::readsTheQuota()
{
    m_forge->tokens["SECRET"] = {false, 5000, 500, kNoon};
    const ForgeAnswer answer = ask({pullItem(u"example/shop"_s, 7)});
    QVERIFY(answer.quota);
    QCOMPARE(answer.quota->limit, 5000);
    QCOMPARE(answer.quota->remaining, 499);
    QCOMPARE(answer.quota->resetAt, kNoon);
    QVERIFY(answer.quota->isLow());
    QVERIFY(!(ForgeQuota{5000, 500, {}}.isLow()));
}

void GitHubClientTest::refusesAWholeAnswerOf403()
{
    m_forge->always = FakeReply{403, R"({"message": "SSO is needed"})", {}, {}};
    const ForgeAnswer answer = ask({pullItem(u"example/shop"_s, 7)});
    QCOMPARE(answer.outcome, Outcome::Answered);
    QCOMPARE(answer.results.first().kind, Kind::NoAccess);
}

void GitHubClientTest::survivesOddAnswers_data()
{
    QTest::addColumn<FakeReply>("reply");
    QTest::addColumn<QString>("says");
    const auto row = [](const char *name, int status, const QByteArray &body, const QString &says) {
        QTest::newRow(name) << FakeReply{status, body, {}, {}} << says;
    };
    row("an error of the server", 502, "<html>", u"502"_s);
    row("not there", 404, "{}", u"404"_s);
    row("nothing", 200, "", u"JSON"_s);
    row("half", 200, R"({"data": {"i0": {"pullRequest")", u"JSON"_s);
    row("a list", 200, "[]", u"JSON"_s);
    row("no data", 200, "{}", u"data"_s);
    row("null", 200, R"({"data": null})", u"data"_s);
    row("a syntax error", 200, R"({"errors": [{"message": "Parse error on SECRET"}]})",
        u"Parse error on …"_s);
    row("deep", 200, QByteArray(100'000, '['), u"JSON"_s);
    row("wrong types", 200, R"({"data": {"i0": {"pullRequest": {"number": "7"}}}})", {});
    row("text for an object", 200, R"({"data": {"i0": "x"}, "errors": ["x", {"path": "i0"}]})", {});
}

void GitHubClientTest::survivesOddAnswers()
{
    QFETCH(const FakeReply, reply);
    QFETCH(const QString, says);
    m_forge->always = reply;
    const ForgeAnswer answer = ask({pullItem(u"example/shop"_s, 7)});
    QCOMPARE(answer.results.size(), 1);
    QVERIFY(answer.results.first().kind != Kind::Answered);
    QVERIFY(!answer.error.contains("SECRET"_L1));
    if (says.isEmpty())
        return;
    QCOMPARE(answer.outcome, Outcome::Failed);
    QVERIFY2(answer.error.contains(says), qPrintable(answer.error));
}

void GitHubClientTest::cleansWhatItShows()
{
    auto &shop = m_forge->repositories[u"example/shop"_s];
    shop.pulls[7].title = u"One\nline "_s + QString(1000, u'x');
    shop.commits[kSha] = {
        {u"a\tb"_s, u"COMPLETED"_s, u"FAILURE"_s, {}, {}, u"javascript:alert(1)"_s, false}};
    const ForgeResult result = askOne(pullItem(u"example/shop"_s, 7));
    QVERIFY(result.pull);
    QVERIFY(result.pull->title.size() <= 300);
    QVERIFY(!result.pull->title.contains(u'\n'));
    QCOMPARE(result.pull->checks.first().url, QString());
    QVERIFY(!result.pull->checks.first().name.contains(u'\t'));
}

void GitHubClientTest::checksAToken()
{
    ForgeHttp http;
    m_forge->tokens["SECRET"] = {false, 5000, 4999, kNoon};
    ForgeAnswer ok = checkGitHub(m_entry, http);
    QCOMPARE(ok.outcome, Outcome::Answered);
    QVERIFY(ok.results.isEmpty());
    QVERIFY(ok.error.isEmpty());
    QVERIFY(ok.quota);
    QCOMPARE(ok.quota->remaining, 4998);
    const QList<FakeGitHub::Call> calls = m_forge->takeCalls();
    QCOMPARE(calls.size(), 1);
    QVERIFY(calls.first().query.contains("viewer"_L1));
    QCOMPARE(calls.first().token, "SECRET"_ba);

    m_forge->tokens["SECRET"].isRejected = true;
    const ForgeAnswer rejected = checkGitHub(m_entry, http);
    QCOMPARE(rejected.outcome, Outcome::Rejected);
    QVERIFY(!rejected.error.contains("SECRET"_L1));

    m_forge->tokens["SECRET"] = {false, 5000, 0, kNoon};
    const ForgeAnswer limited = checkGitHub(m_entry, http);
    QCOMPARE(limited.outcome, Outcome::RateLimited);

    m_forge->always = FakeReply{403, R"({"message": "Forbidden"})", {}, {}};
    const ForgeAnswer forbidden = checkGitHub(m_entry, http);
    QCOMPARE(forbidden.outcome, Outcome::Failed);
    QVERIFY(forbidden.error.contains("403"_L1));

    m_forge->always = FakeReply{200, R"({"errors": [{"message": "bad SECRET"}]})", {}, {}};
    const ForgeAnswer errored = checkGitHub(m_entry, http);
    QCOMPARE(errored.outcome, Outcome::Failed);
    QVERIFY(!errored.error.contains("SECRET"_L1));

    m_forge->always = FakeReply{200, R"({"data": {}})", {}, {}};
    QCOMPARE(checkGitHub(m_entry, http).outcome, Outcome::Failed);
}

QTEST_GUILESS_MAIN(GitHubClientTest)
#include "tst_githubclient.moc"
