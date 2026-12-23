#pragma once

#include <QString>

namespace highraven
{

// Git repositories, found and read through their files alone: no git process runs, so it is quick
// enough for every event. A worktree is a repository of its own.

// The folder of the repository that holds `path`: the nearest one upward with a .git folder or
// file. Empty when there is none. `path` is absolute and need not exist yet.
QString repositoryOf(const QString &path);
// Whether `folder` is a repository's own folder. False once it was deleted, as a worktree is when
// its work is merged; one that is there and cannot be read is still one.
bool isRepository(const QString &folder);
// Whether its files lead to another server, which nothing may follow, or to nothing that can be read.
bool leadsElsewhere(const QString &repository);
// Whether it is a worktree and not the main checkout. False when it cannot be read.
bool isWorktree(const QString &repository);
// Whether both are checkouts of one repository: worktrees of it, or its main checkout.
bool isSameRepository(const QString &repository, const QString &other);

// What a repository has checked out.
struct GitHead {
    QString branch; // empty when a commit is checked out and no branch, or it cannot be read
    QString commit; // empty when there is none yet, or it cannot be read

    friend bool operator==(const GitHead &, const GitHead &) = default;
};
GitHead readHead(const QString &repository);

// The name of a repository's own folder; for a worktree, the one of the main repository.
QString repositoryName(const QString &repository);

// How a repository is told to others, for a session that works in `folder`, whose own repository is
// `nearest`: "." for that one, its path from the folder when it is inside, else only its folder's
// name. A main checkout often holds its worktrees, and must not be "." beside one of them.
QString relativeRepository(const QString &repository, const QString &folder,
                           const QString &nearest);

} // namespace highraven
