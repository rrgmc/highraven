#include "FakeGitHub.h"

#include <QJsonDocument>
#include <QRegularExpression>

namespace highraven::testing
{

using namespace Qt::StringLiterals;

namespace
{

QJsonValue textOrNull(const QString &text)
{
    return text.isEmpty() ? QJsonValue() : QJsonValue(text);
}

// What follows "i3: repository(" up to the next alias, and its end.
QString partOf(const QString &query, const QString &alias)
{
    const qsizetype start = query.indexOf(u' ' + alias + ": repository("_L1);
    if (start < 0)
        return {};
    static const QRegularExpression next(u" i[0-9]+: repository\\(| } fragment | }$"_s);
    const qsizetype end = query.indexOf(next, start + 1);
    return query.sliced(start, (end < 0 ? query.size() : end) - start);
}

} // namespace

FakeGitHub::FakeGitHub()
{
    setHandler([this](const FakeRequest &request) { return answer(request); });
}

FakeGitHub::Check FakeGitHub::passed(const QString &name)
{
    return {name, u"COMPLETED"_s, u"SUCCESS"_s, {}, {}, {}, false};
}

FakeGitHub::Check FakeGitHub::failed(const QString &name)
{
    return {name, u"COMPLETED"_s, u"FAILURE"_s, {}, {}, u"https://ci.example/"_s + name, false};
}

FakeGitHub::Check FakeGitHub::running(const QString &name, Time since)
{
    return {name, u"IN_PROGRESS"_s, {}, since, {}, {}, false};
}

FakeReply FakeGitHub::answer(const FakeRequest &request)
{
    Call call;
    call.token = request.headers.value("authorization");
    if (call.token.startsWith("bearer "))
        call.token.slice(7);
    const QJsonObject body = QJsonDocument::fromJson(request.body).object();
    call.query = body.value("query"_L1).toString();
    call.variables = body.value("variables"_L1).toObject();
    if (always) {
        m_calls.append(call);
        return *always;
    }
    if (request.path != "/graphql" || request.method != "POST")
        return {404, "{}", {}, {}};

    const auto known = tokens.find(call.token);
    if (known == tokens.end() || known->isRejected) {
        m_calls.append(call);
        return {401, R"({"message": "Bad credentials"})", {{"WWW-Authenticate", "Basic"}}, {}};
    }
    FakeReply reply;
    if (known->limit > 0) {
        const bool isSpent = known->remaining <= 0;
        if (!isSpent)
            --known->remaining;
        const auto reset =
            std::chrono::duration_cast<std::chrono::seconds>(known->resetAt.time_since_epoch());
        reply.headers = {{"X-RateLimit-Limit", QByteArray::number(known->limit)},
                         {"X-RateLimit-Remaining", QByteArray::number(known->remaining)},
                         {"X-RateLimit-Reset", QByteArray::number(qint64(reset.count()))}};
        if (isSpent) {
            m_calls.append(call);
            reply.status = 403;
            reply.body = R"({"message": "API rate limit exceeded"})";
            return reply;
        }
    }
    QJsonArray errors = moreErrors;
    QJsonObject json{{"data"_L1, data(call, errors)}};
    if (!errors.isEmpty())
        json.insert("errors"_L1, errors);
    m_calls.append(call);
    reply.body = QJsonDocument(json).toJson();
    return reply;
}

QJsonObject FakeGitHub::data(Call &call, QJsonArray &errors)
{
    QJsonObject data;
    if (call.query.contains("viewer"_L1))
        data.insert("viewer"_L1, QJsonObject{{"login"_L1, "octocat"_L1}});
    for (int i = 0; i < 64; ++i) { // more than a query ever has
        const QString alias = u"i%1"_s.arg(i);
        const QString part = partOf(call.query, alias);
        if (part.isEmpty())
            continue;
        ++call.aliases;
        const auto variable = [&](QLatin1StringView letter) {
            return part.contains(u'$' + letter + QString::number(i))
                       ? call.variables.value(letter + QString::number(i))
                       : QJsonValue(QJsonValue::Undefined);
        };
        const QString path = variable("o"_L1).toString() + u'/' + variable("n"_L1).toString();
        if (!repositories.contains(path)) {
            data.insert(alias, QJsonValue());
            errors.append(QJsonObject{{"type"_L1, "NOT_FOUND"_L1},
                                      {"path"_L1, QJsonArray{alias}},
                                      {"message"_L1, "Could not resolve to a Repository"_L1}});
            continue;
        }
        const Repository &repository = repositories[path];
        QJsonObject json{{"id"_L1, "R_1"_L1}};
        if (const QJsonValue number = variable("p"_L1); !number.isUndefined()) {
            if (repository.pulls.contains(number.toInt())) {
                json.insert("pullRequest"_L1,
                            pullJson(path, number.toInt(), part.contains("...PullSteps"_L1)));
            } else {
                json.insert("pullRequest"_L1, QJsonValue());
                errors.append(QJsonObject{{"type"_L1, "NOT_FOUND"_L1},
                                          {"path"_L1, QJsonArray{alias, "pullRequest"_L1}}});
            }
        }
        if (part.contains("defaultBranchRef"_L1)) {
            json.insert("defaultBranchRef"_L1, QJsonObject{{"name"_L1, repository.defaultBranch}});
        }
        if (const QJsonValue branch = variable("b"_L1); !branch.isUndefined()) {
            QList<int> numbers;
            for (auto it = repository.pulls.begin(); it != repository.pulls.end(); ++it) {
                if (it->headBranch == branch.toString() && it->state != "CLOSED"_L1)
                    numbers.append(it.key());
            }
            std::ranges::stable_sort(numbers, std::greater(), [&repository](int number) {
                return repository.pulls[number].updatedAt;
            });
            QJsonArray nodes;
            for (const int number : std::as_const(numbers))
                nodes.append(pullJson(path, number));
            json.insert("pullRequests"_L1, QJsonObject{{"nodes"_L1, nodes}});
        }
        if (const QJsonValue sha = variable("s"_L1); !sha.isUndefined()) {
            const auto commit = repository.commits.find(sha.toString());
            if (repository.isCommitForbidden) {
                json.insert("object"_L1, QJsonValue());
                errors.append(QJsonObject{{"type"_L1, "FORBIDDEN"_L1},
                                          {"path"_L1, QJsonArray{alias, "object"_L1}}});
            } else if (commit == repository.commits.end()) {
                json.insert("object"_L1, QJsonValue());
            } else {
                json.insert("object"_L1,
                            QJsonObject{{"statusCheckRollup"_L1,
                                         rollup(*commit, part.contains("...RollupSteps"_L1))}});
            }
        }
        if (const QJsonValue ref = variable("t"_L1); !ref.isUndefined()) {
            const QString name = ref.toString().sliced(QStringLiteral("refs/tags/").size());
            const auto tag = repository.tags.constFind(name);
            if (tag == repository.tags.constEnd()) {
                json.insert("ref"_L1, QJsonValue());
            } else {
                const auto checks = repository.commits.constFind(*tag);
                const QJsonObject commit{
                    {"oid"_L1, *tag},
                    {"statusCheckRollup"_L1,
                     checks == repository.commits.constEnd() ? QJsonValue() : rollup(*checks)}};
                json.insert("ref"_L1,
                            QJsonObject{{"target"_L1, repository.annotatedTags.contains(name)
                                                          ? QJsonObject{{"oid"_L1, "f00d"_L1},
                                                                        {"target"_L1, commit}}
                                                          : commit}});
            }
        }
        data.insert(alias, json);
    }
    return data;
}

QJsonObject FakeGitHub::pullJson(const QString &path, int number, bool withSteps) const
{
    const Repository &repository = *repositories.find(path);
    const Pull &pull = *repository.pulls.find(number);
    const QJsonObject commit{
        {"statusCheckRollup"_L1, rollup(repository.commits.value(pull.headSha), withSteps)}};
    return {
        {"number"_L1, number},
        {"url"_L1, u"https://github.com/%1/pull/%2"_s.arg(path).arg(number)},
        {"title"_L1, pull.title},
        {"state"_L1, pull.state},
        {"mergedAt"_L1, textOrNull(timeToText(pull.mergedAt))},
        {"isDraft"_L1, pull.draft},
        {"headRefName"_L1, pull.headBranch},
        {"headRefOid"_L1, pull.headSha},
        {"isCrossRepository"_L1, pull.isFork},
        {"reviewDecision"_L1, textOrNull(pull.review)},
        {"mergeable"_L1, pull.mergeable},
        {"mergeQueueEntry"_L1,
         pull.queue > 0
             ? QJsonValue(QJsonObject{{"position"_L1, pull.queue},
                                      {"estimatedTimeToMerge"_L1,
                                       pull.queueSeconds > 0 ? QJsonValue(pull.queueSeconds)
                                                             : QJsonValue()}})
             : QJsonValue()},
        {"commits"_L1, QJsonObject{{"nodes"_L1, QJsonArray{QJsonObject{{"commit"_L1, commit}}}}}}};
}

QJsonValue FakeGitHub::rollup(const QList<Check> &checks, bool withSteps) const
{
    if (checks.isEmpty())
        return {};
    QJsonArray nodes;
    for (const Check &check : checks) {
        if (check.isStatus) {
            nodes.append(QJsonObject{{"__typename"_L1, "StatusContext"_L1},
                                     {"context"_L1, check.name},
                                     {"state"_L1, check.status},
                                     {"targetUrl"_L1, textOrNull(check.url)},
                                     {"createdAt"_L1, textOrNull(timeToText(check.startedAt))}});
            continue;
        }
        QJsonValue run;
        if (!check.workflow.isEmpty()) {
            run = QJsonObject{{"runNumber"_L1, check.runNumber},
                              {"event"_L1, check.event},
                              {"workflow"_L1, QJsonObject{{"id"_L1, check.workflow}}}};
        }
        QJsonValue branch;
        if (!check.ref.isEmpty()) {
            const qsizetype name = check.ref.indexOf(u'/', 5) + 1; // after "refs/tags/"
            branch = QJsonObject{{"prefix"_L1, check.ref.first(name)},
                                 {"name"_L1, check.ref.sliced(name)}};
        }
        QJsonArray steps;
        for (const auto &[name, status] : check.steps)
            steps.append(QJsonObject{{"name"_L1, name}, {"status"_L1, status}});
        nodes.append(QJsonObject{
            {"__typename"_L1, "CheckRun"_L1},
            {"steps"_L1, withSteps ? QJsonValue(QJsonObject{{"totalCount"_L1, steps.size()},
                                                            {"nodes"_L1, steps}})
                                   : QJsonValue(QJsonValue::Undefined)},
            {"name"_L1, check.name},
            {"status"_L1, check.status},
            {"conclusion"_L1, textOrNull(check.conclusion)},
            {"startedAt"_L1, textOrNull(timeToText(check.startedAt))},
            {"completedAt"_L1, textOrNull(timeToText(check.completedAt))},
            {"detailsUrl"_L1, textOrNull(check.url)},
            {"checkSuite"_L1, QJsonObject{{"branch"_L1, branch}, {"workflowRun"_L1, run}}}});
    }
    return QJsonObject{{"state"_L1, rollupState},
                       {"contexts"_L1, QJsonObject{{"totalCount"_L1, nodes.size() + hiddenChecks},
                                                   {"nodes"_L1, nodes}}}};
}

} // namespace highraven::testing
