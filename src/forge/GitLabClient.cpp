#include "forge/ForgeClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QUrlQuery>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

using Outcome = ForgeAnswer::Outcome;
using State = ForgeCheck::State;

constexpr int kMaxRequests = 40; // of one call
constexpr int kMaxJobPages = 5;  // of 100 jobs

// Ends the whole call: the token is refused or out of quota, or the network failed.
struct CallEnded {
    Outcome outcome;
    QString error;
};

// This item cannot be answered now; the others can.
struct ItemFailed {
    QString error; // empty when only the requests of this call are used up
};

// Nothing of the pipeline runs or will by itself: it waits for a manual job.
bool isBlocked(const QString &pipelineStatus)
{
    return pipelineStatus == "manual"_L1;
}

State jobState(const QString &status, bool mayFail, const QString &pipelineStatus)
{
    if (status == "success"_L1)
        return State::Passed;
    if (status == "failed"_L1)
        return mayFail ? State::Passed : State::Failed;
    // A canceled job is a failure only when it stopped the pipeline, which can go on without it.
    if (status == "canceled"_L1) {
        const bool isStopped = pipelineStatus == "failed"_L1 || pipelineStatus == "canceled"_L1;
        return isStopped && !mayFail ? State::Failed : State::Skipped;
    }
    if (status == "running"_L1 || status == "canceling"_L1)
        return State::Running;
    // A manual job that nobody started does not keep the checks going.
    if (status == "skipped"_L1 || status == "manual"_L1)
        return State::Skipped;
    // Nothing runs in such a pipeline: what is left waits for a manual job, maybe forever.
    if (status == "created"_L1 && isBlocked(pipelineStatus))
        return State::Skipped;
    return State::Queued; // created, pending, preparing, scheduled, waiting_for_…
}

ForgeCheck checkOf(const QJsonObject &job, const QString &pipelineStatus)
{
    const QString status = job.value("status"_L1).toString();
    ForgeCheck check;
    check.name = cleanText(job.value("name"_L1).toString());
    check.stage = cleanText(job.value("stage"_L1).toString());
    check.url = cleanUrl(job.value("web_url"_L1).toString());
    check.state = jobState(status, job.value("allow_failure"_L1).toBool(), pipelineStatus);
    check.startedAt = timeFromText(job.value("started_at"_L1).toString());
    // How long a job took to fail says nothing about how long it takes.
    if (status == "success"_L1)
        check.completedAt = timeFromText(job.value("finished_at"_L1).toString());
    return check;
}

QString mergeableOf(const QJsonObject &json)
{
    static const QStringList notKnownYet{u""_s,          u"unchecked"_s,         u"checking"_s,
                                         u"preparing"_s, u"approvals_syncing"_s, u"not_open"_s};
    const QString status = json.value("detailed_merge_status"_L1).toString();
    if (json.value("has_conflicts"_L1).toBool() || status == "conflict"_L1 ||
        status == "need_rebase"_L1)
        return u"conflicting"_s;
    // What else holds it up (a review, a pipeline, a draft) is told on its own.
    return notKnownYet.contains(status) ? u"unknown"_s : u"mergeable"_s;
}

ForgePull pullOf(const QJsonObject &json)
{
    const auto text = [&json](QLatin1StringView key) { return json.value(key).toString(); };
    ForgePull pull;
    pull.number = json.value("iid"_L1).toInt();
    pull.url = cleanUrl(text("web_url"_L1));
    pull.title = cleanText(text("title"_L1));
    const QString state = text("state"_L1);
    // "locked" is one that is being merged.
    pull.state = state == "merged"_L1 || state == "closed"_L1 ? state : u"open"_s;
    pull.mergedAt = timeFromText(text("merged_at"_L1));
    pull.draft = json.value("draft"_L1).toBool() || json.value("work_in_progress"_L1).toBool();
    pull.headBranch = text("source_branch"_L1);
    pull.headSha = text("sha"_L1).toLower();
    const QString status = text("detailed_merge_status"_L1);
    if (status == "not_approved"_L1)
        pull.review = u"review_required"_s;
    else if (status == "requested_changes"_L1)
        pull.review = u"changes_requested"_s;
    pull.mergeable = mergeableOf(json);
    return pull;
}

// One call: up to kMaxRequests requests, one after the other.
class Call
{
public:
    Call(const ForgeEntry &entry, ForgeHttp &http) : m_entry(entry), m_http(http) {}

    ForgeResult ask(const ForgeItem &item);
    void check();

    std::optional<ForgeQuota> quota() const { return m_quota; }
    std::optional<std::chrono::seconds> retryAfter() const { return m_retryAfter; }

private:
    using Parameters = QList<std::pair<QString, QString>>;

    struct Page {
        enum class Kind { Found, Missing, Forbidden };

        Kind kind = Kind::Found;
        QJsonDocument json;
        bool hasMore = false;

        bool isFound() const { return kind == Kind::Found; }
        QJsonArray list() const
        {
            if (isFound() && !json.isArray())
                throw ItemFailed{u"the answer is not a list"_s};
            return json.array();
        }
    };

    Page get(const QString &path, const Parameters &parameters = {});
    std::optional<ForgePull> pull(const QString &project, int number);
    // The number of an open one, else of the newest; 0 when the branch has none.
    std::optional<int> pullNumber(const QString &project, const QString &branch,
                                  const QString &headSha);
    ForgeCommit commit(const QString &project, const QString &sha);
    // Nothing when the project cannot be read.
    std::optional<ForgeCommit> tag(const QString &project, const QString &name);
    // `pipeline` is what GitLab says of it: its "id" and "status".
    QList<ForgeCheck> checks(const QString &project, const QJsonValue &pipeline);
    void readTrain(ForgePull &pull, const QString &project, const QString &target);

    const ForgeEntry &m_entry;
    ForgeHttp &m_http;
    int m_requests = 0;
    std::optional<ForgeQuota> m_quota;
    std::optional<std::chrono::seconds> m_retryAfter;
};

// `path` is already escaped, so it must not go through QString::arg(): "%2F" would be a place in
// it.
Call::Page Call::get(const QString &path, const Parameters &parameters)
{
    if (m_requests >= kMaxRequests || m_http.isOver())
        throw ItemFailed{};
    ++m_requests;
    QUrlQuery query;
    for (const auto &[name, value] : parameters) {
        // "+" would mean a space there, and QUrlQuery leaves it as it is.
        query.addQueryItem(name, QString::fromLatin1(QUrl::toPercentEncoding(value)));
    }
    QUrl url(m_entry.api + path, QUrl::StrictMode);
    url.setQuery(query);
    QNetworkRequest request(url);
    request.setRawHeader("PRIVATE-TOKEN", m_entry.token);
    const ForgeHttp::Answer sent = m_http.get(request);
    if (sent.status == 0)
        throw CallEnded{Outcome::Failed, sent.error};
    if (const auto quota = quotaIn(sent.headers, u"ratelimit-"_s))
        m_quota = quota;
    m_retryAfter = retryAfterIn(sent.headers);

    Page page;
    switch (sent.status) {
    case 200:
        break;
    case 401:
        throw CallEnded{Outcome::Rejected, {}};
    case 429:
        throw CallEnded{Outcome::RateLimited, {}};
    case 403:
        if (m_quota && m_quota->remaining == 0)
            throw CallEnded{Outcome::RateLimited, {}};
        page.kind = Page::Kind::Forbidden;
        return page;
    case 404:
        page.kind = Page::Kind::Missing;
        return page;
    default:
        throw ItemFailed{u"it answers with status %1"_s.arg(sent.status)};
    }
    page.json = QJsonDocument::fromJson(sent.body);
    if (page.json.isNull())
        throw ItemFailed{u"the answer is not JSON"_s};
    page.hasMore = !sent.headers.value("x-next-page").trimmed().isEmpty();
    return page;
}

// The project as one escaped segment, its groups included. Nothing for what cannot be one.
std::optional<QString> projectPath(const QString &path)
{
    const QStringList parts = path.split(u'/');
    const bool isOdd = std::ranges::any_of(parts, [](const QString &part) {
        return part.isEmpty() || part == "."_L1 || part == ".."_L1;
    });
    if (parts.size() < 2 || isOdd)
        return std::nullopt;
    return "/projects/"_L1 + QString::fromLatin1(QUrl::toPercentEncoding(path));
}

ForgeResult Call::ask(const ForgeItem &item)
{
    ForgeResult result;
    result.kind = ForgeResult::Kind::NoAccess;
    const auto project = projectPath(item.path);
    if (!project)
        return result;
    if (item.number > 0) {
        result.pull = pull(*project, item.number);
        if (result.pull)
            result.kind = ForgeResult::Kind::Answered;
        return result;
    }
    if (!item.tag.isEmpty()) {
        result.tag = tag(*project, item.tag);
        if (result.tag)
            result.kind = ForgeResult::Kind::Answered;
        return result;
    }
    if (item.wantsDefaultBranch) {
        const Page page = get(*project);
        if (!page.isFound())
            return result;
        result.defaultBranch = page.json["default_branch"_L1].toString();
    }
    if (item.wantsPull) {
        const auto number = pullNumber(*project, item.branch, item.headSha);
        if (!number)
            return result;
        // One that was deleted between the two requests is none.
        if (*number > 0)
            result.pull = pull(*project, *number);
    }
    if (item.wantsCommit)
        result.commit = commit(*project, item.headSha);
    result.kind = ForgeResult::Kind::Answered;
    return result;
}

void Call::check()
{
    const Page page = get(u"/user"_s);
    if (page.kind == Page::Kind::Forbidden)
        throw CallEnded{Outcome::Failed, u"it answers with status 403"_s};
    if (page.kind == Page::Kind::Missing)
        throw CallEnded{Outcome::Failed, u"it answers with status 404"_s};
    if (!page.json.isObject())
        throw CallEnded{Outcome::Failed, u"the answer is not a JSON object"_s};
}

std::optional<ForgePull> Call::pull(const QString &project, int number)
{
    const Page page = get(project + "/merge_requests/"_L1 + QString::number(number));
    if (!page.isFound())
        return std::nullopt;
    const QJsonObject json = page.json.object();
    ForgePull pull = pullOf(json);
    if (pull.number != number)
        throw ItemFailed{u"the answer is not the merge request"_s};
    const QJsonValue pipeline = json.value("head_pipeline"_L1);
    if (pipeline["id"_L1].toInteger() > 0) {
        // That of a fork's merge request can be the fork's.
        const qint64 owner = pipeline["project_id"_L1].toInteger();
        pull.checks = checks(owner > 0 ? u"/projects/%1"_s.arg(owner) : project, pipeline);
        // The checks do not tell of a blocked pipeline, so this does where it holds up the merge.
        static const QStringList needsPipeline{u"ci_must_pass"_s, u"ci_still_running"_s};
        if (isBlocked(pipeline["status"_L1].toString()) &&
            needsPipeline.contains(json.value("detailed_merge_status"_L1).toString()))
            pull.mergeable = u"unknown"_s;
    }
    const QString target = json.value("target_branch"_L1).toString();
    if (pull.state == "open"_L1 && json.value("merge_when_pipeline_succeeds"_L1).toBool() &&
        !target.isEmpty())
        readTrain(pull, project, target);
    return pull;
}

std::optional<int> Call::pullNumber(const QString &project, const QString &branch,
                                    const QString &headSha)
{
    const Page page = get(project + "/merge_requests"_L1, {{u"source_branch"_s, branch},
                                                           {u"state"_s, u"all"_s},
                                                           {u"order_by"_s, u"updated_at"_s},
                                                           {u"sort"_s, u"desc"_s},
                                                           {u"per_page"_s, u"20"_s}});
    if (!page.isFound())
        return std::nullopt;
    const QJsonArray array = page.list();
    int merged = 0;
    for (const auto &json : array) {
        const QString state = json["state"_L1].toString();
        // A fork can have a branch of the same name. Its merge request is this one only when its
        // head is the very commit.
        const QJsonValue source = json["source_project_id"_L1];
        const bool isOwn = !source.isDouble() || source == json["project_id"_L1];
        if (state == "closed"_L1 || json["source_branch"_L1].toString() != branch ||
            (!isOwn && json["sha"_L1].toString().toLower() != headSha))
            continue;
        const int number = json["iid"_L1].toInt();
        if (state != "merged"_L1)
            return number;
        if (merged == 0)
            merged = number;
    }
    return merged;
}

ForgeCommit Call::commit(const QString &project, const QString &sha)
{
    ForgeCommit commit;
    const Page pipelines = get(project + "/pipelines"_L1, {{u"sha"_s, sha},
                                                           {u"order_by"_s, u"id"_s},
                                                           {u"sort"_s, u"desc"_s},
                                                           {u"per_page"_s, u"1"_s}});
    if (!pipelines.isFound()) {
        commit.status = ForgeCommit::Status::NoAccess;
        return commit;
    }
    if (const QJsonValue newest = pipelines.list().at(0); newest["id"_L1].toInteger() > 0) {
        commit.checks = checks(project, newest);
        return commit;
    }
    const Page known = get(project + "/repository/commits/"_L1 + sha);
    // The project itself answered just now, so this is about the commit.
    if (known.kind == Page::Kind::Missing)
        commit.status = ForgeCommit::Status::NotPushed;
    else if (known.kind == Page::Kind::Forbidden)
        commit.status = ForgeCommit::Status::NoAccess;
    return commit;
}

std::optional<ForgeCommit> Call::tag(const QString &project, const QString &name)
{
    const Page page =
        get(project + "/repository/tags/"_L1 + QString::fromLatin1(QUrl::toPercentEncoding(name)));
    if (page.kind == Page::Kind::Forbidden)
        return std::nullopt;
    if (page.kind == Page::Kind::Missing) {
        ForgeCommit missing;
        missing.status = ForgeCommit::Status::NotPushed;
        return missing;
    }
    const QString sha = page.json["commit"_L1]["id"_L1].toString().toLower();
    if (sha.isEmpty())
        throw ItemFailed{u"the answer is not a tag"_s};
    ForgeCommit found = commit(project, sha);
    found.sha = sha;
    return found;
}

// The pipeline's jobs, in the order in which they were made, which is that of the stages.
QList<ForgeCheck> Call::checks(const QString &project, const QJsonValue &pipeline)
{
    const QString path =
        project + "/pipelines/"_L1 + QString::number(pipeline["id"_L1].toInteger()) + "/jobs"_L1;
    const QString status = pipeline["status"_L1].toString();
    std::vector<std::pair<qint64, ForgeCheck>> jobs;
    for (int number = 1; number <= kMaxJobPages; ++number) {
        const Page page =
            get(path, {{u"per_page"_s, u"100"_s}, {u"page"_s, QString::number(number)}});
        const QJsonArray array = page.list();
        for (const auto &job : array)
            jobs.emplace_back(job["id"_L1].toInteger(), checkOf(job.toObject(), status));
        if (!page.hasMore || array.isEmpty())
            break;
    }
    std::ranges::stable_sort(jobs, {}, &std::pair<qint64, ForgeCheck>::first);
    QList<ForgeCheck> checks;
    for (const auto &[id, check] : jobs)
        checks.append(check);
    return checks;
}

// Its place, from 1, and what tells how long it may take, which GitLab does not say. Nothing when
// it is in none, also on a server without merge trains, which are paid for.
void Call::readTrain(ForgePull &pull, const QString &project, const QString &target)
{
    const QString path =
        project + "/merge_trains/"_L1 + QString::fromLatin1(QUrl::toPercentEncoding(target));
    try {
        const Page page = get(
            path, {{u"scope"_s, u"active"_s}, {u"sort"_s, u"asc"_s}, {u"per_page"_s, u"100"_s}});
        const QJsonArray cars = page.list();
        for (qsizetype i = 0; i < cars.size() && pull.mergeQueue == 0; ++i) {
            if (cars.at(i)["merge_request"_L1]["iid"_L1].toInt() != pull.number)
                continue;
            pull.mergeQueue = static_cast<int>(i) + 1;
            pull.queuedAt = timeFromText(cars.at(i)["created_at"_L1].toString());
        }
        if (pull.mergeQueue == 0 || !isSet(pull.queuedAt))
            return;
        const Page over = get(path, {{u"scope"_s, u"complete"_s},
                                     {u"sort"_s, u"desc"_s},
                                     {u"per_page"_s, u"20"_s}});
        QList<int> took;
        const QJsonArray merged = over.list();
        for (const QJsonValue car : merged) {
            // One that was merged without its train took no time.
            if (const int seconds = car["duration"_L1].toInt();
                seconds > 0 && car["status"_L1].toString() == "merged"_L1)
                took.append(seconds);
        }
        std::ranges::sort(took);
        if (!took.isEmpty())
            pull.usualQueueSeconds = took.at(took.size() / 2);
    } catch (const ItemFailed &) {
        // The rest of the merge request is known.
    }
}

} // namespace

ForgeAnswer askGitLab(const ForgeEntry &entry, const QList<ForgeItem> &items, ForgeHttp &http)
{
    ForgeAnswer answer = noAnswer(Outcome::Answered, items.size());
    Call call(entry, http);
    qsizetype failed = 0;
    try {
        for (qsizetype i = 0; i < items.size(); ++i) {
            try {
                answer.results[i] = call.ask(items.at(i));
            } catch (const ItemFailed &failure) {
                if (failure.error.isEmpty())
                    break; // no requests left, so for none of the others either
                ++failed;
                answer.error = forLog(failure.error, entry);
            }
        }
        if (failed > 0 && failed == items.size())
            answer.outcome = Outcome::Failed;
    } catch (const CallEnded &ended) {
        answer.outcome = ended.outcome;
        answer.error = forLog(ended.error, entry);
    }
    answer.quota = call.quota();
    answer.retryAfter = call.retryAfter();
    return answer;
}

ForgeAnswer checkGitLab(const ForgeEntry &entry, ForgeHttp &http)
{
    ForgeAnswer answer = noAnswer(Outcome::Answered, 0);
    Call call(entry, http);
    try {
        call.check();
    } catch (const ItemFailed &failure) {
        answer.outcome = Outcome::Failed;
        answer.error = forLog(failure.error, entry);
    } catch (const CallEnded &ended) {
        answer.outcome = ended.outcome;
        answer.error = forLog(ended.error, entry);
    }
    answer.quota = call.quota();
    answer.retryAfter = call.retryAfter();
    return answer;
}

} // namespace highraven
