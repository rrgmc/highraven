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

// What a repository has checked out.
struct GitHead {
    QString branch; // empty when a commit is checked out and no branch, or it cannot be read
    QString commit; // empty when there is none yet, or it cannot be read

    friend bool operator==(const GitHead &, const GitHead &) = default;
};
GitHead readHead(const QString &repository);

// The name of a repository's own folder; for a worktree, the one of the main repository.
QString repositoryName(const QString &repository);

// How a repository is told to others, for a session that works in `folder`: "." when it holds the
// folder, its path from there when it is inside, else only its folder's name.
QString relativeRepository(const QString &repository, const QString &folder);

} // namespace highraven
