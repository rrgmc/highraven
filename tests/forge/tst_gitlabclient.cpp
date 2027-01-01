#include "FakeGitLab.h"
#include "forge/ForgeClient.h"

#include <QTest>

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
const QString kPath = u"team/platform/shop"_s;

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

FakeGitLab::Job job(const QString &name, const QString &status = u"success"_s)
{
    FakeGitLab::Job job;
    job.name = name;
    job.status = status;
    return job;
}

} // namespace

class GitLabClientTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void readsAMergeRequest();
    void readsWhenItWasMerged();
    void readsTheStatesOfJobs_data();
    void readsTheStatesOfJobs();
    void readsJobsByTheirPipeline_data();
    void readsJobsByTheirPipeline();
    void tellsWhenABlockedPipelineHoldsItUp();
    void readsWhatHoldsItUp_data();
    void readsWhatHoldsItUp();
    void findsTheMergeRequestOfABranch();
    void leavesOutTheForksBranches();
    void readsAForksPipelineInTheFork();
    void readsThePlaceInTheMergeTrain();
    void readsEveryPageOfJobs();
    void escapesPathsAndBranches();
    void tellsWhatIsNotPushed();
    void readsATag();
    void tellsWhatTheTokenCannotSee();
    void stopsAtItsRequests();
    void saysWhenTheTokenIsRefused();
    void keepsWhatItHasWhenTheQuotaIsSpent();
    void survivesOddAnswers_data();
    void survivesOddAnswers();
    void checksAToken();

private:
    ForgeAnswer ask(const QList<ForgeItem> &items);
    ForgeResult askOne(const ForgeItem &item);

    std::unique_ptr<FakeGitLab> m_forge;
    ForgeEntry m_entry;
};

void GitLabClientTest::init()
{
    m_forge = std::make_unique<FakeGitLab>();
    m_forge->tokens.insert("SECRET", {});
    m_entry.host = u"gitlab.example"_s;
    m_entry.kind = ForgeKind::GitLab;
    m_entry.api = m_forge->api();
    m_entry.token = "SECRET";
    FakeGitLab::Project shop;
    shop.id = 31;
    FakeGitLab::MergeRequest request;
    request.title = u"Add a cart"_s;
    request.sourceBranch = u"cart"_s;
    request.sha = kSha;
    request.pipeline = 900;
    request.updatedAt = kNoon;
    shop.mergeRequests.insert(7, request);
    shop.pipelines = {
        {900,
         kSha,
         {{u"build"_s, u"success"_s, false, kNoon, kNoon + 2min, {}},
          {u"test"_s, u"failed"_s, false, kNoon, kNoon + 1min, u"https://gitlab.example/j/2"_s}}}};
    m_forge->projects.insert(kPath, shop);
}

ForgeAnswer GitLabClientTest::ask(const QList<ForgeItem> &items)
{
    ForgeHttp http;
    return askGitLab(m_entry, items, http);
}

ForgeResult GitLabClientTest::askOne(const ForgeItem &item)
{
    const ForgeAnswer answer = ask({item});
    return answer.outcome == Outcome::Answered ? answer.results.value(0) : ForgeResult{};
}

void GitLabClientTest::readsAMergeRequest()
{
    m_forge->projects[kPath].mergeRequests[7].draft = true;
    const ForgeResult result = askOne(pullItem(kPath, 7));
    QCOMPARE(result.kind, Kind::Answered);
    QVERIFY(result.pull);
    QCOMPARE(result.pull->number, 7);
    QCOMPARE(result.pull->url, u"https://gitlab.example/team/platform/shop/-/merge_requests/7"_s);
    QCOMPARE(result.pull->state, u"open"_s);
    QVERIFY(result.pull->draft);
    QCOMPARE(result.pull->headBranch, u"cart"_s);
    QCOMPARE(result.pull->headSha, kSha);
    QCOMPARE(result.pull->checks.size(), 2);
    QCOMPARE(result.pull->checks.at(0).name, u"build"_s); // in the order of the stages
    QCOMPARE(result.pull->checks.at(0).completedAt, kNoon + 2min);
    QCOMPARE(result.pull->checks.at(1).state, State::Failed);
    QCOMPARE(result.pull->checks.at(1).url, u"https://gitlab.example/j/2"_s);
    const QList<FakeGitLab::Request> requests = m_forge->takeRequests();
    QCOMPARE(requests.size(), 2);
    QCOMPARE(requests.first().token, "SECRET"_ba);
}

void GitLabClientTest::readsWhenItWasMerged()
{
    const auto timeOf = [this](const ForgeItem &item) {
        const ForgeResult result = askOne(item);
        return result.pull ? result.pull->mergedAt : kNoon;
    };
    QCOMPARE(timeOf(pullItem(kPath, 7)), kNoTime); // still open
    const qsizetype requests = m_forge->takeRequests().size();

    FakeGitLab::MergeRequest &request = m_forge->projects[kPath].mergeRequests[7];
    request.state = u"merged"_s;
    QCOMPARE(timeOf(pullItem(kPath, 7)), kNoTime); // merged, and GitLab does not say when
    m_forge->takeRequests();
    request.mergedAt = kNoon + 5min;
    QCOMPARE(timeOf(pullItem(kPath, 7)), kNoon + 5min);
    QCOMPARE(m_forge->takeRequests().size(), requests);
    QCOMPARE(timeOf(branchItem(kPath, u"cart"_s, kSha)), kNoon + 5min);
}

void GitLabClientTest::readsTheStatesOfJobs_data()
{
    QTest::addColumn<QString>("status");
    QTest::addColumn<bool>("mayFail");
    QTest::addColumn<State>("state");
    const auto row = [](const char *status, bool mayFail, State state) {
        QTest::addRow("%s%s", status, mayFail ? ", may fail" : "")
            << QString::fromLatin1(status) << mayFail << state;
    };
    row("success", false, State::Passed);
    row("failed", false, State::Failed);
    row("failed", true, State::Passed);
    row("running", false, State::Running);
    row("canceling", false, State::Running);
    row("manual", false, State::Skipped);
    row("manual", true, State::Skipped);
    row("skipped", false, State::Skipped);
    for (const char *waiting : {"created", "pending", "preparing", "scheduled",
                                "waiting_for_resource", "waiting_for_callback", "new_in_19"})
        row(waiting, false, State::Queued);
}

void GitLabClientTest::readsTheStatesOfJobs()
{
    QFETCH(const QString, status);
    QFETCH(const bool, mayFail);
    m_forge->projects[kPath].pipelines[0].jobs = {
        {u"one"_s, status, mayFail, kNoon, kNoon + 1min, {}}};
    const ForgeResult result = askOne(pullItem(kPath, 7));
    QVERIFY(result.pull);
    QCOMPARE(result.pull->checks.size(), 1);
    const ForgeCheck &check = result.pull->checks.first();
    QTEST(check.state, "state");
    // One that failed, but may, says nothing about the time it takes to pass.
    QCOMPARE(isSet(check.completedAt), status == "success"_L1);
}

void GitLabClientTest::readsJobsByTheirPipeline_data()
{
    QTest::addColumn<QString>("status");
    QTest::addColumn<QString>("pipeline");
    QTest::addColumn<bool>("mayFail");
    QTest::addColumn<State>("state");
    const auto row = [](const char *status, const char *pipeline, bool mayFail, State state) {
        QTest::addRow("%s in \"%s\"%s", status, pipeline, mayFail ? ", may fail" : "")
            << QString::fromLatin1(status) << QString::fromLatin1(pipeline) << mayFail << state;
    };
    row("canceled", "failed", false, State::Failed);
    row("canceled", "canceled", false, State::Failed);
    row("canceled", "failed", true, State::Skipped);
    row("canceled", "canceled", true, State::Skipped);
    for (const char *goingOn : {"manual", "running", "success", "canceling", ""})
        row("canceled", goingOn, false, State::Skipped);
    // Those behind a manual job that nobody started.
    row("created", "manual", false, State::Skipped);
    row("created", "manual", true, State::Skipped);
    for (const char *goingOn : {"created", "pending", "running", "success", ""})
        row("created", goingOn, false, State::Queued);
    row("pending", "manual", false, State::Queued);
}

void GitLabClientTest::readsJobsByTheirPipeline()
{
    QFETCH(const QString, status);
    QFETCH(const QString, pipeline);
    QFETCH(const bool, mayFail);
    auto &newest = m_forge->projects[kPath].pipelines[0];
    newest.status = pipeline;
    newest.jobs = {{u"one"_s, status, mayFail, kNoon, kNoon + 1min, {}}};
    const ForgeResult result = askOne(branchItem(kPath, u"cart"_s, kSha));
    QVERIFY(result.pull);
    QCOMPARE(result.pull->checks.size(), 1);
    QTEST(result.pull->checks.first().state, "state");
    QVERIFY(!isSet(result.pull->checks.first().completedAt));
    // A commit's pipeline comes from another request.
    QVERIFY(result.commit);
    QCOMPARE(result.commit->checks.size(), 1);
    QTEST(result.commit->checks.first().state, "state");
}

void GitLabClientTest::tellsWhenABlockedPipelineHoldsItUp()
{
    auto &project = m_forge->projects[kPath];
    const auto mergeable = [&](const QString &pipeline, const QString &status) {
        project.pipelines[0].status = pipeline;
        project.mergeRequests[7].mergeStatus = status;
        return askOne(pullItem(kPath, 7)).pull->mergeable;
    };
    // Its checks all passed, so without this it would look ready to merge.
    QCOMPARE(mergeable(u"manual"_s, u"ci_must_pass"_s), u"unknown"_s);
    QCOMPARE(mergeable(u"manual"_s, u"ci_still_running"_s), u"unknown"_s);
    QCOMPARE(mergeable(u"manual"_s, u"mergeable"_s), u"mergeable"_s);
    QCOMPARE(mergeable(u"running"_s, u"ci_still_running"_s), u"mergeable"_s);
}

void GitLabClientTest::readsWhatHoldsItUp_data()
{
    QTest::addColumn<QString>("status");
    QTest::addColumn<QString>("review");
    QTest::addColumn<QString>("mergeable");
    const auto row = [](const char *status, const char *review, const char *mergeable) {
        QTest::addRow("\"%s\"", status)
            << QString::fromLatin1(status) << QString::fromLatin1(review)
            << QString::fromLatin1(mergeable);
    };
    row("mergeable", "", "mergeable");
    row("not_approved", "review_required", "mergeable");
    row("requested_changes", "changes_requested", "mergeable");
    row("ci_still_running", "", "mergeable");
    row("draft_status", "", "mergeable");
    row("conflict", "", "conflicting");
    row("need_rebase", "", "conflicting");
    row("checking", "", "unknown");
    row("unchecked", "", "unknown");
    row("", "", "unknown");
}

void GitLabClientTest::readsWhatHoldsItUp()
{
    QFETCH(const QString, status);
    auto &request = m_forge->projects[kPath].mergeRequests[7];
    request.mergeStatus = status;
    ForgeResult result = askOne(pullItem(kPath, 7));
    QVERIFY(result.pull);
    QTEST(result.pull->review, "review");
    QTEST(result.pull->mergeable, "mergeable");
    request.hasConflicts = true;
    result = askOne(pullItem(kPath, 7));
    QCOMPARE(result.pull->mergeable, u"conflicting"_s);
}

void GitLabClientTest::findsTheMergeRequestOfABranch()
{
    auto &project = m_forge->projects[kPath];
    FakeGitLab::MergeRequest closed = project.mergeRequests[7];
    closed.state = u"closed"_s;
    closed.updatedAt = kNoon + 1h;
    project.mergeRequests.insert(8, closed);
    closed.state = u"merged"_s; // newer too, but not open
    project.mergeRequests.insert(9, closed);
    const ForgeResult result = askOne(branchItem(kPath, u"cart"_s, kSha));
    QCOMPARE(result.kind, Kind::Answered);
    QCOMPARE(result.defaultBranch, u"main"_s);
    QCOMPARE(result.pull.value_or(ForgePull{}).number, 7);
    QCOMPARE(result.pull->checks.size(), 2);
    QVERIFY(result.commit);
    QCOMPARE(result.commit->checks.size(), 2);

    const ForgeResult none = askOne(branchItem(kPath, u"other"_s, kSha));
    QCOMPARE(none.kind, Kind::Answered);
    QVERIFY(!none.pull);
}

void GitLabClientTest::leavesOutTheForksBranches()
{
    m_forge->projects[kPath].mergeRequests[7].sourceProject = 99;
    QVERIFY(!askOne(branchItem(kPath, u"cart"_s, kOther)).pull);
    QVERIFY(askOne(branchItem(kPath, u"cart"_s, kSha)).pull);
}

void GitLabClientTest::readsAForksPipelineInTheFork()
{
    FakeGitLab::Project fork;
    fork.id = 99;
    fork.pipelines = {{901, kSha, {job(u"in the fork"_s)}}};
    m_forge->projects.insert(u"someone/shop"_s, fork);
    auto &request = m_forge->projects[kPath].mergeRequests[7];
    request.pipeline = 901;
    request.pipelineProject = 99;
    const ForgeResult result = askOne(pullItem(kPath, 7));
    QVERIFY(result.pull);
    QCOMPARE(result.pull->checks.size(), 1);
    QCOMPARE(result.pull->checks.first().name, u"in the fork"_s);
}

void GitLabClientTest::readsThePlaceInTheMergeTrain()
{
    auto &project = m_forge->projects[kPath];
    project.hasTrains = true;
    project.train = {3, 7, 9};
    QCOMPARE(askOne(pullItem(kPath, 7)).pull.value_or(ForgePull{}).mergeQueue,
             0); // not set to merge by itself
    project.mergeRequests[7].autoMerge = true;
    QCOMPARE(askOne(pullItem(kPath, 7)).pull.value_or(ForgePull{}).mergeQueue, 2);
    QVERIFY(m_forge->takeRequests().last().path.endsWith("/merge_trains/release%2F1.0"));
    // GitLab does not say how long it takes, but how long those before took.
    project.trainSince = timeFromText(u"2026-12-18T12:00:00Z");
    QCOMPARE(askOne(pullItem(kPath, 7)).pull.value_or(ForgePull{}).usualQueueSeconds, 0);
    project.trained = {600, 3000, 900};
    const ForgePull inTrain = askOne(pullItem(kPath, 7)).pull.value_or(ForgePull{});
    QCOMPARE(inTrain.mergeQueue, 2);
    QCOMPARE(inTrain.queuedAt, project.trainSince);
    QCOMPARE(inTrain.usualQueueSeconds, 900); // the middle one
    project.hasTrains = false;
    const ForgeResult without = askOne(pullItem(kPath, 7));
    QCOMPARE(without.kind, Kind::Answered);
    QCOMPARE(without.pull->mergeQueue, 0);
}

void GitLabClientTest::readsEveryPageOfJobs()
{
    auto &jobs = m_forge->projects[kPath].pipelines[0].jobs;
    jobs.clear();
    for (int i = 0; i < 10; ++i)
        jobs.append(job(u"job %1"_s.arg(i)));
    m_forge->pageSize = 4;
    const ForgeResult result = askOne(pullItem(kPath, 7));
    QVERIFY(result.pull);
    QCOMPARE(result.pull->checks.size(), 10);
    QCOMPARE(result.pull->checks.first().name, u"job 0"_s);
    QCOMPARE(result.pull->checks.first().stage, u"test"_s);
    QCOMPARE(m_forge->takeRequests().size(), 4);

    m_forge->pageSize = 1; // ten pages: too many
    QCOMPARE(askOne(pullItem(kPath, 7)).pull.value_or(ForgePull{}).checks.size(), 5);
}

void GitLabClientTest::escapesPathsAndBranches()
{
    const QString branch = u"fix/a+b &state=opened#ü"_s;
    const QString path = u"Team/Sub.Group/my-shop"_s;
    FakeGitLab::Project project = m_forge->projects.take(kPath);
    project.mergeRequests[7].sourceBranch = branch;
    m_forge->projects.insert(path, project);
    QVERIFY(askOne(branchItem(path, branch, kSha)).pull);
    const QList<FakeGitLab::Request> requests = m_forge->takeRequests();
    QCOMPARE(requests.first().path, "/projects/Team%2FSub.Group%2Fmy-shop"_ba);
    QVERIFY2(requests.at(1).query.contains("source_branch=fix%2Fa%2Bb%20%26state%3Dopened%23"),
             requests.at(1).query.constData());
    for (const QString &odd : {u"shop"_s, u"team/../admin"_s, u"team//shop"_s}) {
        QCOMPARE(askOne(pullItem(odd, 7)).kind, Kind::NoAccess);
        QCOMPARE(m_forge->takeRequests().size(), 0);
    }
}

void GitLabClientTest::tellsWhatIsNotPushed()
{
    const ForgeResult local = askOne(branchItem(kPath, u"new"_s, kOther));
    QVERIFY(local.commit);
    QCOMPARE(local.commit->status, ForgeCommit::Status::NotPushed);
    m_forge->projects[kPath].commits.insert(kOther);
    const ForgeResult pushed = askOne(branchItem(kPath, u"new"_s, kOther));
    QVERIFY(pushed.commit);
    QCOMPARE(pushed.commit->status, ForgeCommit::Status::Known);
    QVERIFY(pushed.commit->checks.isEmpty());
}

void GitLabClientTest::readsATag()
{
    FakeGitLab::Project &shop = m_forge->projects[kPath];
    shop.tags.insert(u"v1.0.0"_s, kSha);
    shop.tags.insert(u"cli/v2.0.0"_s, kOther);
    shop.commits.insert(kOther);
    const auto tagItem = [](const QString &name) {
        ForgeItem item;
        item.path = kPath;
        item.tag = name;
        return item;
    };
    const ForgeResult found = askOne(tagItem(u"v1.0.0"_s));
    QCOMPARE(found.kind, ForgeResult::Kind::Answered);
    QVERIFY(found.tag && !found.commit);
    QCOMPARE(found.tag->sha, kSha);
    QCOMPARE(found.tag->checks.size(), 2);
    m_forge->takeRequests();
    const ForgeResult below = askOne(tagItem(u"cli/v2.0.0"_s));
    QCOMPARE(below.tag->sha, kOther);
    QCOMPARE(below.tag->status, ForgeCommit::Status::Known);
    QVERIFY(below.tag->checks.isEmpty());
    QVERIFY(m_forge->takeRequests().first().path.contains("/repository/tags/cli%2Fv2.0.0"));
    QCOMPARE(askOne(tagItem(u"v9"_s)).tag->status, ForgeCommit::Status::NotPushed);
    m_forge->projects[kPath].isForbidden = true;
    QCOMPARE(askOne(tagItem(u"v1.0.0"_s)).kind, ForgeResult::Kind::NoAccess);
}

void GitLabClientTest::tellsWhatTheTokenCannotSee()
{
    FakeGitLab::Project closed;
    closed.id = 40;
    closed.isForbidden = true;
    m_forge->projects.insert(u"team/closed"_s, closed);
    const ForgeAnswer answer =
        ask({pullItem(u"team/unknown"_s, 1), pullItem(u"team/closed"_s, 1), pullItem(kPath, 99),
             branchItem(u"team/unknown"_s, u"main"_s, kSha), pullItem(kPath, 7)});
    QCOMPARE(answer.outcome, Outcome::Answered);
    for (int i = 0; i < 4; ++i)
        QCOMPARE(answer.results.at(i).kind, Kind::NoAccess);
    QCOMPARE(answer.results.at(4).kind, Kind::Answered);
}

void GitLabClientTest::stopsAtItsRequests()
{
    const QList<ForgeItem> items(30, pullItem(kPath, 7)); // of two requests each
    const ForgeAnswer answer = ask(items);
    QCOMPARE(answer.outcome, Outcome::Answered);
    QCOMPARE(m_forge->takeRequests().size(), 40);
    QCOMPARE(answer.results.at(19).kind, Kind::Answered);
    QCOMPARE(answer.results.at(20).kind, Kind::Retry);
    QVERIFY(answer.error.isEmpty());
}

void GitLabClientTest::saysWhenTheTokenIsRefused()
{
    m_forge->tokens["SECRET"].isRejected = true;
    const ForgeAnswer answer = ask({pullItem(kPath, 7), pullItem(kPath, 7)});
    QCOMPARE(answer.outcome, Outcome::Rejected);
    QCOMPARE(answer.results.size(), 2);
    QCOMPARE(m_forge->takeRequests().size(), 1);
}

void GitLabClientTest::keepsWhatItHasWhenTheQuotaIsSpent()
{
    m_forge->tokens["SECRET"] = {false, 600, 2, kNoon};
    const ForgeAnswer answer = ask({pullItem(kPath, 7), pullItem(kPath, 7)});
    QCOMPARE(answer.outcome, Outcome::RateLimited);
    QCOMPARE(answer.results.at(0).kind, Kind::Answered);
    QCOMPARE(answer.results.at(1).kind, Kind::Retry);
    QVERIFY(answer.quota);
    QCOMPARE(answer.quota->remaining, 0);
    QCOMPARE(answer.quota->resetAt, kNoon);
}

void GitLabClientTest::survivesOddAnswers_data()
{
    QTest::addColumn<QByteArray>("where");
    QTest::addColumn<int>("status");
    QTest::addColumn<QByteArray>("body");
    QTest::newRow("an error of the server") << "/merge_requests/7"_ba << 502 << "<html>"_ba;
    QTest::newRow("not JSON") << "/merge_requests/7"_ba << 200 << "<html>"_ba;
    QTest::newRow("a list") << "/merge_requests/7"_ba << 200 << "[]"_ba;
    QTest::newRow("no fields") << "/merge_requests/7"_ba << 200 << "{}"_ba;
    QTest::newRow("jobs that are no list") << "/jobs"_ba << 200 << "{}"_ba;
    QTest::newRow("jobs that fail") << "/jobs"_ba << 500 << ""_ba;
    QTest::newRow("merge requests that are no list") << "/merge_requests"_ba << 200 << "{}"_ba;
    QTest::newRow("pipelines that are no list") << "/pipelines"_ba << 200 << "{}"_ba;
}

void GitLabClientTest::survivesOddAnswers()
{
    QFETCH(const QByteArray, where);
    QFETCH(const int, status);
    QFETCH(const QByteArray, body);
    m_forge->instead = [&](const FakeGitLab::Request &request) -> std::optional<FakeReply> {
        if (request.path.endsWith(where))
            return FakeReply{status, body, {}, {}};
        return std::nullopt;
    };
    const bool isOfBranch = where == "/merge_requests" || where == "/pipelines";
    const ForgeItem item = isOfBranch ? branchItem(kPath, u"cart"_s, kSha) : pullItem(kPath, 7);
    ForgeItem good;
    good.path = kPath;
    good.wantsDefaultBranch = true;
    const ForgeAnswer answer = ask({item, good});
    QCOMPARE(answer.outcome, Outcome::Answered);
    QCOMPARE(answer.results.at(0).kind, Kind::Retry);
    QVERIFY(!answer.error.isEmpty());
    QCOMPARE(answer.results.at(1).kind, Kind::Answered);
    QCOMPARE(ask({item}).outcome, Outcome::Failed);
}

void GitLabClientTest::checksAToken()
{
    ForgeHttp http;
    m_forge->tokens["SECRET"] = {false, 600, 599, kNoon};
    const ForgeAnswer ok = checkGitLab(m_entry, http);
    QCOMPARE(ok.outcome, Outcome::Answered);
    QVERIFY(ok.results.isEmpty());
    QVERIFY(ok.error.isEmpty());
    QVERIFY(ok.quota);
    QCOMPARE(ok.quota->remaining, 598);
    const QList<FakeGitLab::Request> requests = m_forge->takeRequests();
    QCOMPARE(requests.size(), 1);
    QCOMPARE(requests.first().path, "/user"_ba);
    QCOMPARE(requests.first().token, "SECRET"_ba);

    m_forge->tokens["SECRET"].isRejected = true;
    const ForgeAnswer rejected = checkGitLab(m_entry, http);
    QCOMPARE(rejected.outcome, Outcome::Rejected);
    QVERIFY(!rejected.error.contains("SECRET"_L1));

    m_forge->tokens["SECRET"] = {false, 600, 0, kNoon};
    QCOMPARE(checkGitLab(m_entry, http).outcome, Outcome::RateLimited);

    m_forge->instead = [](const FakeGitLab::Request &) {
        return FakeReply{403, R"({"error": "insufficient_scope"})", {}, {}};
    };
    const ForgeAnswer forbidden = checkGitLab(m_entry, http);
    QCOMPARE(forbidden.outcome, Outcome::Failed);
    QVERIFY(forbidden.error.contains("403"_L1));

    m_forge->instead = [](const FakeGitLab::Request &) { return FakeReply{200, "[]", {}, {}}; };
    QCOMPARE(checkGitLab(m_entry, http).outcome, Outcome::Failed);

    m_forge->instead = [](const FakeGitLab::Request &) { return FakeReply{502, "<html>", {}, {}}; };
    const ForgeAnswer down = checkGitLab(m_entry, http);
    QCOMPARE(down.outcome, Outcome::Failed);
    QVERIFY(!down.error.contains("SECRET"_L1));
}

QTEST_GUILESS_MAIN(GitLabClientTest)
#include "tst_gitlabclient.moc"
