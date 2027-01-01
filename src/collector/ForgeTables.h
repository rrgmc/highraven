#pragma once

#include "forge/CheckSummary.h"
#include "protocol/Forge.h"

#include <QHash>
#include <QString>

#include <utility>

namespace highraven
{

// What the forges said, as ForgeStore keeps it and ForgePoller holds it in memory. A repository is
// named in lower case, "github.com/example/shop", since a forge takes it in any.
struct ForgeTables {
    using PullKey = std::pair<QString, int>;       // repository, number
    using BranchKey = std::pair<QString, QString>; // repository, branch
    using CommitKey = std::pair<QString, QString>; // repository, commit
    using TagKey = std::pair<QString, QString>;    // repository, tag

    struct Pull {
        PullStatus status;
        bool isSettled = false; // seen merged or closed twice: it is left alone
    };
    // What was last found for a branch.
    struct Branch {
        QString headSha; // the folder's head commit then
        int number = 0;  // 0 for no pull request
        Time lookedAt{};
    };
    // What was found for a tag. Its checks are those of its commit.
    struct Tag {
        QString sha;    // empty when the forge has none
        QString status; // then "not_pushed" or "no_access"
        Time lookedAt{};
    };
    struct Repository {
        QString defaultBranch;
        Time defaultAt{}; // when that was read
        bool hasNoAccess = false;
        Time polledAt{};
    };

    QHash<PullKey, Pull> pulls;
    QHash<CommitKey, CommitStatus> commits; // without what depends on the session's branch
    QHash<BranchKey, Branch> branches;
    QHash<TagKey, Tag> tags;
    QHash<QString, Repository> repositories;
    QHash<QString, CheckDurations> durations; // by repository
    // The newest run of each commit, by repository and commit. In what changed, one without jobs is
    // none any more: it goes on again.
    QHash<QString, QHash<QString, PastRun>> runs;

    // Puts the rows of `newer` in place of these.
    void take(const ForgeTables &newer)
    {
        pulls.insert(newer.pulls);
        commits.insert(newer.commits);
        branches.insert(newer.branches);
        tags.insert(newer.tags);
        repositories.insert(newer.repositories);
        for (auto it = newer.durations.begin(); it != newer.durations.end(); ++it)
            durations[it.key()].insert(it.value());
        for (auto repo = newer.runs.begin(); repo != newer.runs.end(); ++repo) {
            for (auto run = repo->begin(); run != repo->end(); ++run) {
                if (run->jobs.isEmpty())
                    runs[repo.key()].remove(run.key());
                else
                    runs[repo.key()].insert(run.key(), *run);
            }
        }
    }
};

} // namespace highraven
