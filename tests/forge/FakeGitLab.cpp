#include "FakeGitLab.h"

#include <QJsonDocument>

#include <algorithm>

namespace highraven::testing
{

using namespace Qt::StringLiterals;

namespace
{

FakeReply json(const QJsonObject &object)
{
    return {200, QJsonDocument(object).toJson(), {}, {}};
}

FakeReply missing()
{
    return {404, R"({"message": "404 Not Found"})", {}, {}};
}

QJsonValue timeOrNull(Time time)
{
    return isSet(time) ? QJsonValue(timeToText(time)) : QJsonValue();
}

} // namespace

FakeGitLab::FakeGitLab()
{
    setHandler([this](const FakeRequest &request) { return answer(request); });
}

FakeReply FakeGitLab::answer(const FakeRequest &request)
{
    if (!request.path.startsWith("/api/v4/") || request.method != "GET")
        return missing();
    const Request made{request.headers.value("private-token"), request.path.sliced(7),
                       request.query};
    m_requests.append(made);
    if (instead) {
        if (const auto reply = instead(made))
            return *reply;
    }
    const auto token = tokens.find(made.token);
    if (token == tokens.end() || token->isRejected)
        return {401, R"({"message": "401 Unauthorized"})", {}, {}};
    QList<std::pair<QByteArray, QByteArray>> headers;
    if (token->limit > 0) {
        const bool isSpent = token->remaining <= 0;
        if (!isSpent)
            --token->remaining;
        const auto reset =
            std::chrono::duration_cast<std::chrono::seconds>(token->resetAt.time_since_epoch());
        headers = {{"RateLimit-Limit", QByteArray::number(token->limit)},
                   {"RateLimit-Remaining", QByteArray::number(token->remaining)},
                   {"RateLimit-Reset", QByteArray::number(qint64(reset.count()))}};
        if (isSpent)
            return {429, "Retry later", headers, {}};
    }
    if (made.path == "/user") {
        FakeReply reply = json({{"id"_L1, 1}, {"username"_L1, "alice"_L1}});
        reply.headers += headers;
        return reply;
    }

    // "/projects/group%2Fproject/…", or with the project's number.
    QStringList parts;
    const QByteArrayList escaped = made.path.sliced(1).split('/');
    for (const QByteArray &part : escaped)
        parts.append(QUrl::fromPercentEncoding(part));
    QString path;
    for (auto it = projects.begin(); it != projects.end(); ++it) {
        if (it.key().compare(parts.value(1), Qt::CaseInsensitive) == 0 ||
            QString::number(it->id) == parts.value(1))
            path = it.key();
    }
    FakeReply reply = missing();
    if (!path.isEmpty() && parts.first() == "projects"_L1) {
        reply = projects[path].isForbidden
                    ? FakeReply{403, R"({"message": "403 Forbidden"})", {}, {}}
                    : project(path, parts.sliced(2), QUrlQuery(QString::fromLatin1(made.query)));
    }
    reply.headers += headers;
    return reply;
}

FakeReply FakeGitLab::project(const QString &path, const QStringList &rest, const QUrlQuery &query)
{
    const Project &project = projects[path];
    const auto value = [&query](const QString &name) {
        return query.queryItemValue(name, QUrl::FullyDecoded);
    };
    if (rest.isEmpty()) {
        return json({{"id"_L1, project.id},
                     {"path_with_namespace"_L1, path},
                     {"default_branch"_L1, project.defaultBranch}});
    }
    if (rest == QStringList{u"merge_requests"_s}) {
        QList<int> numbers;
        for (auto it = project.mergeRequests.begin(); it != project.mergeRequests.end(); ++it) {
            if (it->sourceBranch == value(u"source_branch"_s))
                numbers.append(it.key());
        }
        std::ranges::stable_sort(numbers, std::greater(), [&project](int number) {
            return project.mergeRequests[number].updatedAt;
        });
        QJsonArray all;
        for (const int number : std::as_const(numbers))
            all.append(mergeRequestJson(path, number, false));
        return page(all, query);
    }
    if (rest.size() == 2 && rest.first() == "merge_requests"_L1) {
        const int number = rest.at(1).toInt();
        return project.mergeRequests.contains(number) ? json(mergeRequestJson(path, number, true))
                                                      : missing();
    }
    if (rest == QStringList{u"pipelines"_s}) {
        QJsonArray all;
        for (const Pipeline &pipeline : project.pipelines) {
            if (pipeline.sha == value(u"sha"_s))
                all.prepend(QJsonObject{{"id"_L1, pipeline.id},
                                        {"sha"_L1, pipeline.sha},
                                        {"status"_L1, pipeline.status}});
        }
        return page(all, query);
    }
    if (rest.size() == 3 && rest.first() == "pipelines"_L1 && rest.last() == "jobs"_L1) {
        for (const Pipeline &pipeline : project.pipelines) {
            if (pipeline.id != rest.at(1).toInt())
                continue;
            QJsonArray all;
            int id = 1000 * pipeline.id;
            for (const Job &job : pipeline.jobs) {
                // The newest first, as GitLab does.
                all.prepend(QJsonObject{{"id"_L1, ++id},
                                        {"name"_L1, job.name},
                                        {"status"_L1, job.status},
                                        {"stage"_L1, job.stage},
                                        {"allow_failure"_L1, job.mayFail},
                                        {"web_url"_L1, job.url},
                                        {"started_at"_L1, timeOrNull(job.startedAt)},
                                        {"finished_at"_L1, timeOrNull(job.finishedAt)}});
            }
            return page(all, query);
        }
        return missing();
    }
    if (rest.size() == 3 && rest.first() == "repository"_L1 && rest.at(1) == "tags"_L1) {
        const auto tag = project.tags.constFind(rest.at(2));
        if (tag == project.tags.constEnd())
            return missing();
        return json({{"name"_L1, rest.at(2)}, {"commit"_L1, QJsonObject{{"id"_L1, *tag}}}});
    }
    if (rest.size() == 3 && rest.first() == "repository"_L1 && rest.at(1) == "commits"_L1) {
        const bool isPushed =
            project.commits.contains(rest.at(2)) ||
            std::ranges::any_of(project.pipelines, [&rest](const Pipeline &pipeline) {
                return pipeline.sha == rest.at(2);
            });
        return isPushed ? json({{"id"_L1, rest.at(2)}}) : missing();
    }
    if (rest.size() == 2 && rest.first() == "merge_trains"_L1 && project.hasTrains) {
        QJsonArray all;
        if (query.queryItemValue(u"scope"_s) == "complete"_L1) {
            all.append(QJsonObject{{"status"_L1, "skip_merged"_L1}, {"duration"_L1, 1}});
            for (const int seconds : project.trained)
                all.append(QJsonObject{{"status"_L1, "merged"_L1}, {"duration"_L1, seconds}});
            return page(all, query);
        }
        for (const int number : project.train)
            all.append(QJsonObject{{"merge_request"_L1, QJsonObject{{"iid"_L1, number}}},
                                   {"created_at"_L1, timeToText(project.trainSince)},
                                   {"duration"_L1, QJsonValue()}});
        return page(all, query);
    }
    return missing();
}

FakeReply FakeGitLab::page(const QJsonArray &all, const QUrlQuery &query) const
{
    const int size = std::min(pageSize, query.queryItemValue(u"per_page"_s).toInt());
    const int number = std::max(1, query.queryItemValue(u"page"_s).toInt());
    QJsonArray part;
    for (qsizetype i = (number - 1) * size; i < std::min<qsizetype>(number * size, all.size()); ++i)
        part.append(all.at(i));
    const QByteArray next =
        all.size() > number * size ? QByteArray::number(number + 1) : QByteArray();
    return {200, QJsonDocument(part).toJson(), {{"X-Next-Page", next}}, {}};
}

QJsonObject FakeGitLab::mergeRequestJson(const QString &path, int number, bool isAlone) const
{
    const Project &project = *projects.find(path);
    const MergeRequest &request = *project.mergeRequests.find(number);
    QJsonObject json{
        {"iid"_L1, number},
        {"project_id"_L1, project.id},
        {"source_project_id"_L1, request.sourceProject > 0 ? request.sourceProject : project.id},
        {"web_url"_L1, u"https://gitlab.example/%1/-/merge_requests/%2"_s.arg(path).arg(number)},
        {"title"_L1, request.title},
        {"state"_L1, request.state},
        {"merged_at"_L1, timeOrNull(request.mergedAt)},
        {"draft"_L1, request.draft},
        {"source_branch"_L1, request.sourceBranch},
        {"target_branch"_L1, "release/1.0"_L1},
        {"sha"_L1, request.sha},
        {"has_conflicts"_L1, request.hasConflicts},
        {"detailed_merge_status"_L1, request.mergeStatus},
        {"merge_when_pipeline_succeeds"_L1, request.autoMerge}};
    // The list does not have the pipeline, as GitLab's does not.
    if (isAlone && request.pipeline > 0) {
        const int owner = request.pipelineProject > 0 ? request.pipelineProject : project.id;
        QString status;
        for (const Project &one : projects) {
            for (const Pipeline &pipeline : one.pipelines) {
                if (one.id == owner && pipeline.id == request.pipeline)
                    status = pipeline.status;
            }
        }
        json.insert("head_pipeline"_L1, QJsonObject{{"id"_L1, request.pipeline},
                                                    {"project_id"_L1, owner},
                                                    {"status"_L1, status}});
    }
    return json;
}

} // namespace highraven::testing
