#pragma once

#include "FakeServer.h"
#include "protocol/Time.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QSet>

#include <optional>

namespace highraven::testing
{

// How a fake treats one token.
struct FakeToken {
    bool isRejected = false;
    int limit = 0; // 0 sends no headers about it
    int remaining = 0;
    Time resetAt{};
};

// GitHub's GraphQL address with invented repositories. It reads the queries that the client makes,
// alias by alias, and records them.
class FakeGitHub : public FakeServer
{
public:
    struct Check {
        QString name;
        QString status = QStringLiteral("COMPLETED");
        QString conclusion;
        Time startedAt{};
        Time completedAt{};
        QString url;
        bool isStatus = false; // a commit status, with `status` as its state
        // The run that it is of. Without a workflow, GitHub names no run.
        QString workflow{};
        int runNumber = 0;
        QString event = QStringLiteral("pull_request");
        QString ref{}; // "refs/tags/v1.0.0", or empty for a branch that is gone
        QList<QPair<QString, QString>> steps{}; // the name and status of each
    };
    struct Pull {
        QString title;
        QString state = QStringLiteral("OPEN");
        QString headBranch;
        QString headSha;
        bool draft = false;
        QString review;
        QString mergeable = QStringLiteral("MERGEABLE");
        int queue = 0;
        int queueSeconds = 0; // 0 for an estimate of null
        bool isFork = false;
        Time updatedAt{};
        Time mergedAt{};
    };
    struct Repository {
        QString defaultBranch = QStringLiteral("main");
        QMap<int, Pull> pulls;
        QMap<QString, QList<Check>> commits; // any other is not pushed
        bool isCommitForbidden = false;
        QMap<QString, QString> tags; // the commit of each
        QSet<QString> annotatedTags; // objects of their own, which name the commit
    };
    struct Call {
        QByteArray token;
        int aliases = 0;
        QString query;
        QJsonObject variables;
    };

    FakeGitHub();

    static Check passed(const QString &name);
    static Check failed(const QString &name);
    static Check running(const QString &name, Time since = {});

    QMap<QString, Repository> repositories; // by "example/shop"
    QMap<QByteArray, FakeToken> tokens;
    // Answers in place of everything above, when it is set.
    std::optional<FakeReply> always;
    // Added to the answer's errors.
    QJsonArray moreErrors;
    // How many checks a page says there are besides those in it.
    int hiddenChecks = 0;
    QString rollupState;

    // The calls since the last time.
    QList<Call> takeCalls() { return std::exchange(m_calls, {}); }

    qsizetype callCount() const { return m_calls.size(); }

private:
    FakeReply answer(const FakeRequest &request);
    QJsonObject data(Call &call, QJsonArray &errors);
    QJsonObject pullJson(const QString &path, int number, bool withSteps = false) const;
    QJsonValue rollup(const QList<Check> &checks, bool withSteps = false) const;

    QList<Call> m_calls;
};

} // namespace highraven::testing
