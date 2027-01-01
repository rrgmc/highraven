#include "forge/ForgeClient.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

using Outcome = ForgeAnswer::Outcome;
using State = ForgeCheck::State;

// %1 is "Steps" for those with the steps of each check, or nothing.
constexpr auto kPullFragment =
    " fragment Pull%1 on PullRequest { number url title state mergedAt isDraft headRefName "
    "headRefOid isCrossRepository reviewDecision mergeable mergeQueueEntry { position "
    "estimatedTimeToMerge } "
    "commits(last: 1) { nodes { commit { statusCheckRollup { ...Rollup%1 } } } } }"_L1;

constexpr auto kRollupFragment =
    " fragment Rollup%1 on StatusCheckRollup { state contexts(first: 100) { totalCount nodes { "
    "__typename "
    "... on CheckRun { name status conclusion startedAt completedAt detailsUrl%2 checkSuite { "
    "branch { prefix name } workflowRun { runNumber event workflow { id } } } } "
    "... on StatusContext { context state targetUrl createdAt } } } }"_L1;

// Each item with them costs a point of the quota more. A job with more steps than these counts
// those that are done only among these.
constexpr auto kSteps = " steps(first: 100) { totalCount nodes { name status } }"_L1;

QString aliasOf(qsizetype index)
{
    return u"i%1"_s.arg(index);
}

// "example/shop" in its two parts. GitHub has no other paths.
std::optional<std::pair<QString, QString>> ownerAndName(const QString &path)
{
    const QStringList parts = path.split(u'/');
    if (parts.size() != 2 || parts.first().isEmpty() || parts.last().isEmpty())
        return std::nullopt;
    return std::pair(parts.first(), parts.last());
}

// One query for all items, each under an alias. What comes from a session (names, branches,
// commits) goes in as a variable, never into the text of the query.
class Query
{
public:
    explicit Query(const QList<ForgeItem> &items)
    {
        for (qsizetype i = 0; i < items.size(); ++i)
            add(i, items.at(i));
    }

    bool isEmpty() const { return m_body.isEmpty(); }

    QByteArray toJson() const
    {
        QString text = u"query(%1) {%2 }"_s.arg(m_parameters.join(u", "_s), m_body);
        for (const auto &[suffix, uses] :
             {std::pair(QString(), m_plain), std::pair(u"Steps"_s, m_steps)}) {
            if (uses.pull)
                text += kPullFragment.arg(suffix);
            if (uses.rollup)
                text += kRollupFragment.arg(suffix, suffix.isEmpty() ? QString() : QString(kSteps));
        }
        return QJsonDocument(QJsonObject{{"query"_L1, text}, {"variables"_L1, m_values}})
            .toJson(QJsonDocument::Compact);
    }

private:
    void add(qsizetype index, const ForgeItem &item)
    {
        const auto repository = ownerAndName(item.path);
        if (!repository)
            return;
        const auto variable = [this, index](QLatin1StringView letter, QLatin1StringView type,
                                            const QJsonValue &value) {
            const QString name = letter + QString::number(index);
            m_parameters.append(u"$%1: %2!"_s.arg(name, type));
            m_values.insert(name, value);
            return u'$' + name;
        };
        const QString owner = variable("o"_L1, "String"_L1, repository->first);
        const QString name = variable("n"_L1, "String"_L1, repository->second);
        m_body += u" %1: repository(owner: %2, name: %3) { id"_s.arg(aliasOf(index), owner, name);
        const QString suffix = item.wantsSteps ? u"Steps"_s : QString();
        Uses &own = item.wantsSteps ? m_steps : m_plain;
        if (item.number > 0) {
            m_body += u" pullRequest(number: %1) { ...Pull%2 }"_s.arg(
                variable("p"_L1, "Int"_L1, item.number), suffix);
            own.pull = own.rollup = true;
        }
        if (item.wantsDefaultBranch)
            m_body += " defaultBranchRef { name }"_L1;
        if (item.wantsPull) {
            // Several, since the forks' branches of the same name come too. So without their steps.
            m_body += u" pullRequests(headRefName: %1, states: [OPEN, MERGED], first: 5, "
                      "orderBy: {field: UPDATED_AT, direction: DESC}) { nodes { ...Pull } }"_s.arg(
                          variable("b"_L1, "String"_L1, item.branch));
            m_plain.pull = m_plain.rollup = true;
        }
        if (!item.tag.isEmpty()) {
            // An annotated tag is an object of its own, which names the commit.
            m_body += u" ref(qualifiedName: %1) { target { oid "
                      "... on Commit { statusCheckRollup { ...Rollup } } "
                      "... on Tag { target { oid ... on Commit { statusCheckRollup { ...Rollup } } "
                      "} } } }"_s.arg(variable("t"_L1, "String"_L1, "refs/tags/"_L1 + item.tag));
            m_plain.rollup = true;
        }
        if (item.wantsCommit) {
            m_body +=
                u" object(oid: %1) { ... on Commit { statusCheckRollup { ...Rollup%2 } } }"_s.arg(
                    variable("s"_L1, "GitObjectID"_L1, item.headSha), suffix);
            own.rollup = true;
        }
        m_body += " }"_L1;
    }

    QStringList m_parameters;
    QJsonObject m_values;
    QString m_body;
    // Which fragments it names: GitHub refuses one that is not used.
    struct Uses {
        bool pull = false;
        bool rollup = false;
    };
    Uses m_plain;
    Uses m_steps;
};

State runState(const QString &status, const QString &conclusion)
{
    if (status == "IN_PROGRESS"_L1)
        return State::Running;
    if (status != "COMPLETED"_L1) // QUEUED, WAITING, PENDING, REQUESTED
        return State::Queued;
    if (conclusion == "SUCCESS"_L1 || conclusion == "NEUTRAL"_L1)
        return State::Passed;
    if (conclusion == "SKIPPED"_L1 || conclusion == "STALE"_L1)
        return State::Skipped;
    return State::Failed; // FAILURE, TIMED_OUT, CANCELED, ACTION_REQUIRED, STARTUP_FAILURE
}

State statusState(const QString &state)
{
    if (state == "SUCCESS"_L1)
        return State::Passed;
    if (state == "FAILURE"_L1 || state == "ERROR"_L1)
        return State::Failed;
    return state == "PENDING"_L1 ? State::Running : State::Queued; // EXPECTED
}

// The run of a workflow that a check is of. A new run for the same event and the same branch or tag
// replaces the one before. A tag and a branch at one commit have a run each, and both count.
struct WorkflowRun {
    QStringList series; // the same for the runs that replace each other, empty when not known
    int number = 0;     // the higher, the newer
};

WorkflowRun workflowRunOf(const QJsonObject &check)
{
    const QJsonValue suite = check.value("checkSuite"_L1);
    const QJsonValue run = suite["workflowRun"_L1];
    const QString workflow = run["workflow"_L1]["id"_L1].toString();
    const int number = run["runNumber"_L1].toInt();
    if (workflow.isEmpty() || number <= 0) // of another app, or the token may not read it
        return {};
    // GitHub gives no branch for one that was deleted or is a fork's.
    const QJsonValue branch = suite["branch"_L1];
    return {{workflow, run["event"_L1].toString(), branch["prefix"_L1].toString(),
             branch["name"_L1].toString()},
            number};
}

// How far a job is. GitHub names its steps once it starts, and can add some to clean up at its end.
void readSteps(ForgeCheck &check, const QJsonObject &steps)
{
    check.steps = std::clamp(steps.value("totalCount"_L1).toInt(), 0, 10'000);
    const QJsonArray nodes = steps.value("nodes"_L1).toArray();
    for (const auto &node : nodes) {
        const QString status = node["status"_L1].toString();
        if (status == "COMPLETED"_L1)
            ++check.stepsDone;
        else if (status == "IN_PROGRESS"_L1 && check.step.isEmpty())
            check.step = cleanText(node["name"_L1].toString());
    }
    check.stepsDone = std::min(check.stepsDone, check.steps);
}

// GitHub lists the checks of every run on the commit, also of those that a newer run replaced.
// Only those of the newest are given.
QList<ForgeCheck> checksOf(const QJsonObject &rollup)
{
    QList<ForgeCheck> checks;
    const QJsonObject contexts = rollup.value("contexts"_L1).toObject();
    const QJsonArray nodes = contexts.value("nodes"_L1).toArray();
    QHash<QStringList, int> newest;
    for (const auto &node : nodes) {
        const WorkflowRun run = workflowRunOf(node.toObject());
        int &number = newest[run.series];
        number = std::max(number, run.number);
    }
    bool isFailureListed = false; // also a replaced one, which GitHub's own word counts
    for (const auto &node : nodes) {
        const QJsonObject json = node.toObject();
        const auto text = [&json](QLatin1StringView key) { return json.value(key).toString(); };
        ForgeCheck check;
        if (text("__typename"_L1) == "CheckRun"_L1) {
            check.name = cleanText(text("name"_L1));
            check.url = cleanUrl(text("detailsUrl"_L1));
            check.state = runState(text("status"_L1), text("conclusion"_L1));
            check.startedAt = timeFromText(text("startedAt"_L1));
            check.completedAt = timeFromText(text("completedAt"_L1));
            readSteps(check, json.value("steps"_L1).toObject());
        } else if (text("__typename"_L1) == "StatusContext"_L1) {
            check.name = cleanText(text("context"_L1));
            check.url = cleanUrl(text("targetUrl"_L1));
            check.state = statusState(text("state"_L1));
            check.startedAt = timeFromText(text("createdAt"_L1));
        } else {
            continue;
        }
        isFailureListed = isFailureListed || check.state == State::Failed;
        const WorkflowRun run = workflowRunOf(json);
        if (run.number == newest.value(run.series))
            checks.append(check);
    }
    // Of more than a page of them, GitHub's own word on all together says how the others are, so
    // that a failure among them never looks like a pass.
    const int others =
        std::min(contexts.value("totalCount"_L1).toInt(), 10'000) - static_cast<int>(nodes.size());
    if (others > 0) {
        const State all = statusState(rollup.value("state"_L1).toString());
        ForgeCheck other;
        other.state = all == State::Failed ? State::Passed : all;
        if (other.state == State::Running) // which ones run is not known
            other.state = State::Queued;
        checks.append(QList<ForgeCheck>(others, other));
        if (all == State::Failed && !isFailureListed) {
            checks.last().state = State::Failed;
            checks.last().name = u"one of %1 more"_s.arg(others);
        }
    }
    return checks;
}

ForgePull pullOf(const QJsonObject &json)
{
    const auto text = [&json](QLatin1StringView key) { return json.value(key).toString(); };
    ForgePull pull;
    pull.number = json.value("number"_L1).toInt();
    pull.url = cleanUrl(text("url"_L1));
    pull.title = cleanText(text("title"_L1));
    pull.state = text("state"_L1).toLower();
    pull.mergedAt = timeFromText(text("mergedAt"_L1));
    pull.draft = json.value("isDraft"_L1).toBool();
    pull.headBranch = text("headRefName"_L1);
    pull.headSha = text("headRefOid"_L1).toLower();
    pull.review = text("reviewDecision"_L1).toLower();
    pull.mergeable = text("mergeable"_L1).toLower();
    const QJsonValue entry = json.value("mergeQueueEntry"_L1);
    pull.mergeQueue = entry["position"_L1].toInt();
    pull.mergeQueueSeconds = std::max(0, entry["estimatedTimeToMerge"_L1].toInt());
    const QJsonArray commits = json.value("commits"_L1)["nodes"_L1].toArray();
    if (!commits.isEmpty())
        pull.checks = checksOf(commits.last()["commit"_L1]["statusCheckRollup"_L1].toObject());
    return pull;
}

// An open one, else the newest. It is the repository's own, or a fork's whose head is the very
// commit.
std::optional<ForgePull> branchPull(const QJsonArray &nodes, const QString &headSha)
{
    std::optional<ForgePull> best;
    for (const auto &node : nodes) {
        const ForgePull pull = pullOf(node.toObject());
        if (node["isCrossRepository"_L1].toBool() && pull.headSha != headSha)
            continue;
        if (!best || (best->state != "open"_L1 && pull.state == "open"_L1))
            best = pull;
    }
    return best;
}

// The commit of a tag, from `ref { target }`. The target of an annotated tag is the tag's own
// object, whose target is the commit.
ForgeCommit tagOf(const QJsonValue &ref, bool isForbidden)
{
    ForgeCommit tag;
    QJsonObject target = ref["target"_L1].toObject();
    if (target.value("target"_L1).isObject())
        target = target.value("target"_L1).toObject();
    tag.sha = target.value("oid"_L1).toString().toLower();
    if (tag.sha.isEmpty()) {
        tag.status = isForbidden ? ForgeCommit::Status::NoAccess : ForgeCommit::Status::NotPushed;
        return tag;
    }
    tag.checks = checksOf(target.value("statusCheckRollup"_L1).toObject());
    return tag;
}

// What GitHub says went wrong under one alias.
struct AliasErrors {
    bool isLasting = true; // only NOT_FOUND and FORBIDDEN, which asking again does not change
    bool isCommitForbidden = false;
    bool isTagForbidden = false;
    QStringList forbidden; // below the repository
};

ForgeResult resultOf(const ForgeItem &item, const QJsonObject &repository,
                     const AliasErrors &errors)
{
    ForgeResult result;
    if (!errors.isLasting)
        return result;
    result.kind = ForgeResult::Kind::NoAccess;
    if (repository.isEmpty())
        return result;
    if (item.number > 0) {
        const QJsonObject pull = repository.value("pullRequest"_L1).toObject();
        if (pull.isEmpty())
            return result;
        result.pull = pullOf(pull);
        if (result.pull->number != item.number) {
            result.kind = ForgeResult::Kind::Retry;
            return result;
        }
    }
    result.kind = ForgeResult::Kind::Answered;
    if (item.wantsDefaultBranch)
        result.defaultBranch = repository.value("defaultBranchRef"_L1)["name"_L1].toString();
    if (item.wantsPull) {
        result.pull =
            branchPull(repository.value("pullRequests"_L1)["nodes"_L1].toArray(), item.headSha);
    }
    if (!item.tag.isEmpty())
        result.tag = tagOf(repository.value("ref"_L1), errors.isTagForbidden);
    if (item.wantsCommit) {
        ForgeCommit commit;
        const QJsonValue object = repository.value("object"_L1);
        if (object.isObject())
            commit.checks = checksOf(object["statusCheckRollup"_L1].toObject());
        else if (errors.isCommitForbidden)
            commit.status = ForgeCommit::Status::NoAccess;
        else
            commit.status = ForgeCommit::Status::NotPushed;
        result.commit = commit;
    }
    return result;
}

// Whether a 403 or a 429 is a limit, and not a refusal.
bool isRateLimit(const ForgeHttp::Answer &http, const ForgeAnswer &answer)
{
    return http.status == 429 || answer.retryAfter ||
           (answer.quota && answer.quota->remaining == 0) ||
           http.body.toLower().contains("rate limit");
}

} // namespace

ForgeAnswer askGitHub(const ForgeEntry &entry, const QList<ForgeItem> &items, ForgeHttp &http)
{
    ForgeAnswer answer = noAnswer(Outcome::Failed, items.size());
    const auto ended = [&answer, &entry](Outcome outcome, const QString &error = {}) {
        answer.outcome = outcome;
        answer.error = forLog(error, entry);
        return answer;
    };
    const auto refuseAll = [&answer] {
        for (ForgeResult &result : answer.results)
            result.kind = ForgeResult::Kind::NoAccess;
    };

    const Query query(items);
    if (query.isEmpty()) {
        refuseAll();
        return ended(Outcome::Answered);
    }
    QNetworkRequest request(QUrl(entry.api + "/graphql"_L1));
    request.setRawHeader("Authorization", "bearer " + entry.token);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    const ForgeHttp::Answer sent = http.post(request, query.toJson());
    if (sent.status == 0)
        return ended(Outcome::Failed, sent.error);
    answer.quota = quotaIn(sent.headers, u"x-ratelimit-"_s);
    answer.retryAfter = retryAfterIn(sent.headers);
    if (sent.status == 401)
        return ended(Outcome::Rejected);
    if (sent.status == 403 || sent.status == 429) {
        if (isRateLimit(sent, answer))
            return ended(Outcome::RateLimited);
        refuseAll();
        return ended(Outcome::Answered);
    }
    if (sent.status != 200)
        return ended(Outcome::Failed, u"it answers with status %1"_s.arg(sent.status));

    const QJsonDocument document = QJsonDocument::fromJson(sent.body);
    if (!document.isObject())
        return ended(Outcome::Failed, u"the answer is not a JSON object"_s);
    const QJsonValue data = document["data"_L1];
    QHash<QString, AliasErrors> errors;
    const QJsonArray said = document["errors"_L1].toArray();
    for (const auto &error : said) {
        const QString type = error["type"_L1].toString();
        if (type.startsWith("RATE_LIMIT"_L1))
            return ended(Outcome::RateLimited);
        const QJsonArray path = error["path"_L1].toArray();
        if (path.isEmpty() && !data.isObject())
            return ended(Outcome::Failed, error["message"_L1].toString());
        if (path.isEmpty())
            continue;
        AliasErrors &own = errors[path.first().toString()];
        if (type != "NOT_FOUND"_L1 && type != "FORBIDDEN"_L1) {
            own.isLasting = false;
        } else if (type == "FORBIDDEN"_L1 && path.size() > 1) {
            own.isCommitForbidden =
                own.isCommitForbidden || (path.size() == 2 && path.at(1) == "object"_L1);
            own.isTagForbidden = own.isTagForbidden || path.at(1) == "ref"_L1;
            QStringList names;
            for (qsizetype i = 1; i < path.size(); ++i) {
                if (path.at(i).isString())
                    names.append(path.at(i).toString());
            }
            own.forbidden.append(names.join(u'.'));
        }
    }
    if (!data.isObject())
        return ended(Outcome::Failed, u"the answer has no data"_s);

    for (qsizetype i = 0; i < items.size(); ++i) {
        const ForgeItem &item = items.at(i);
        const AliasErrors own = errors.value(aliasOf(i));
        if (!ownerAndName(item.path)) {
            answer.results[i].kind = ForgeResult::Kind::NoAccess;
            continue;
        }
        answer.results[i] = resultOf(item, data[aliasOf(i)].toObject(), own);
        for (const QString &what : own.forbidden) {
            answer.warnings.append(
                forLog(u"the token may not read %1 of %2"_s.arg(what, item.path), entry));
        }
    }
    return ended(Outcome::Answered);
}

ForgeAnswer checkGitHub(const ForgeEntry &entry, ForgeHttp &http)
{
    ForgeAnswer answer = noAnswer(Outcome::Failed, 0);
    const auto ended = [&answer, &entry](Outcome outcome, const QString &error = {}) {
        answer.outcome = outcome;
        answer.error = forLog(error, entry);
        return answer;
    };

    QNetworkRequest request(QUrl(entry.api + "/graphql"_L1));
    request.setRawHeader("Authorization", "bearer " + entry.token);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    const QByteArray body = QJsonDocument(QJsonObject{{"query"_L1, "{ viewer { login } }"_L1}})
                                .toJson(QJsonDocument::Compact);
    const ForgeHttp::Answer sent = http.post(request, body);
    if (sent.status == 0)
        return ended(Outcome::Failed, sent.error);
    answer.quota = quotaIn(sent.headers, u"x-ratelimit-"_s);
    answer.retryAfter = retryAfterIn(sent.headers);
    if (sent.status == 401)
        return ended(Outcome::Rejected);
    if ((sent.status == 403 || sent.status == 429) && isRateLimit(sent, answer))
        return ended(Outcome::RateLimited);
    if (sent.status != 200)
        return ended(Outcome::Failed, u"it answers with status %1"_s.arg(sent.status));

    const QJsonDocument document = QJsonDocument::fromJson(sent.body);
    if (!document.isObject())
        return ended(Outcome::Failed, u"the answer is not a JSON object"_s);
    const QJsonValue data = document["data"_L1];
    const QJsonArray said = document["errors"_L1].toArray();
    for (const auto &error : said) {
        const QString type = error["type"_L1].toString();
        if (type.startsWith("RATE_LIMIT"_L1))
            return ended(Outcome::RateLimited);
        if (error["path"_L1].toArray().isEmpty() && !data.isObject())
            return ended(Outcome::Failed, error["message"_L1].toString());
    }
    if (!data.isObject() || !data["viewer"_L1].isObject())
        return ended(Outcome::Failed, u"the answer has no data"_s);
    return ended(Outcome::Answered);
}

} // namespace highraven
