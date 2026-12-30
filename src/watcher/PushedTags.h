#pragma once

#include <QList>
#include <QString>

namespace highraven
{

struct ToolCall;

// A tag that a shell call pushed, before it is known which repository has it.
struct TagPush {
    QString folder; // where git ran, absolute: its repository's remote "origin" has the tag
    QString name;
    QString repo; // "github.com/example/shop" when the call itself names it; then no folder

    friend bool operator==(const TagPush &, const TagPush &) = default;
};

// The same of a branch.
struct PushedBranch {
    QString folder;
    QString name;
    QString repo;
    QString sha; // what the branch is at since, when git said it

    friend bool operator==(const PushedBranch &, const PushedBranch &) = default;
};

struct Pushes {
    QList<TagPush> tags;
    QList<PushedBranch> branches;
};

// The tags that a shell call pushes (docs/watcher.md, "Tags"): git push of refs/tags/<name>, of
// tag <name>, of a name that has the form of a version, or of what its output calls a new tag; and
// gh release create and glab release create. `cwd` is where the call ran; cd and git -C move from
// it, also to a variable that the call sets to a plain text. Where the folder is not known, as
// after cd "$(mktemp -d)", only a tag counts whose repository the output names. A push to a remote
// other than "origin" counts only when the output names that remote. A deletion is no push.
//
// And the branches that git push says it pushed ("Pushes to a branch"), or that a quiet one names.
Pushes pushesOf(const ToolCall &call, const QString &cwd);

// Whether a name has the form of a version, as a release's tag has: v1, v1.2.3, 1.2, v2.0.0-rc.1,
// also below folders, as cli/v1.2.0.
bool looksLikeVersion(const QString &name);

} // namespace highraven
