#pragma once

#include "FakeGitHub.h"

#include <QUrlQuery>

namespace highraven::testing
{

// GitLab's REST addresses with invented projects, below /api/v4. It records the requests.
class FakeGitLab : public FakeServer
{
public:
    struct Job {
        QString name;
        QString status = QStringLiteral("success");
        bool mayFail = false;
        Time startedAt{};
        Time finishedAt{};
        QString url;
        QString stage = QStringLiteral("test");
    };
    struct Pipeline {
        int id = 0;
        QString sha;
        QList<Job> jobs;
        QString status = QStringLiteral("running");
    };
    struct MergeRequest {
        QString title;
        QString state = QStringLiteral("opened");
        QString sourceBranch;
        QString sha;
        QString mergeStatus = QStringLiteral("mergeable");
        bool draft = false;
        bool hasConflicts = false;
        bool autoMerge = false;
        int pipeline = 0;
        int pipelineProject = 0; // 0 for its own
        int sourceProject = 0;   // likewise
        Time updatedAt{};
        Time mergedAt{};
    };
    struct Project {
        int id = 0;
        QString defaultBranch = QStringLiteral("main");
        QMap<int, MergeRequest> mergeRequests;
        QList<Pipeline> pipelines;   // the newest last
        QSet<QString> commits;       // pushed, besides those with a pipeline
        QMap<QString, QString> tags; // the commit of each
        bool hasTrains = false;      // without, it is a server that has none
        QList<int> train;            // of every branch
        Time trainSince{};           // when each of them joined it
        QList<int> trained;          // how long the merged ones took, the newest first
        bool isForbidden = false;
    };
    struct Request {
        QByteArray token;
        QByteArray path; // below /api/v4, escaped
        QByteArray query;
    };

    FakeGitLab();

    QString api() const { return address() + QStringLiteral("/api/v4"); }

    QMap<QString, Project> projects; // by "group/project"
    QMap<QByteArray, FakeToken> tokens;
    int pageSize = 100;
    // Answers instead, for the requests for which it gives something.
    std::function<std::optional<FakeReply>(const Request &)> instead;

    QList<Request> takeRequests() { return std::exchange(m_requests, {}); }

private:
    FakeReply answer(const FakeRequest &request);
    FakeReply project(const QString &path, const QStringList &rest, const QUrlQuery &query);
    FakeReply page(const QJsonArray &all, const QUrlQuery &query) const;
    QJsonObject mergeRequestJson(const QString &path, int number, bool isAlone) const;

    QList<Request> m_requests;
};

} // namespace highraven::testing
