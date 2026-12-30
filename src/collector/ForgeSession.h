#pragma once

#include "collector/ForgeTables.h"
#include "forge/ForgeConfig.h"
#include "protocol/Session.h"

namespace highraven
{

// A session as the forges can tell something of it: the repositories and pull requests that a token
// is for. The functions below say how they belong together, the same for the polling, for what the
// API shows and for the notices.
struct ForgeSession {
    struct Line { // one of Session::repos
        QString dir;
        QString name; // as the session has it
        QString repo; // as ForgeTables has it
        QString branch;
        QString headSha; // a whole hash in lower case, or empty
        int entry = 0;   // of the ForgeConfig
        Time pushedAt{}; // when the session last pushed a branch of the repository
    };
    struct Link { // one of Session::pulls, or the one that the session waits on
        ForgeTables::PullKey pull;
        QString name; // of its repository, as the link has it
        QString url;
        int entry = 0;
    };
    struct Tag { // one of Session::tags
        ForgeTables::TagKey tag;
        QString name; // of its repository, as the session has it
        QString url;  // its page on the forge
        Time linkedAt{};
        int entry = 0;
    };
    // A pull request that shows in the session, at one of its lines, or at none (-1).
    struct Shown {
        ForgeTables::PullKey pull;
        qsizetype line = -1;
    };

    static ForgeSession of(const Session &session, const ForgeConfig &config);

    // The pull request of the line's branch: an open one first, linked or found by the branch.
    // Nothing on the default branch: one that is found there is a fork's.
    std::optional<ForgeTables::PullKey> pullOf(const Line &line, const ForgeTables &tables) const;
    // Every pull request that is known: the lines' own, then the linked ones.
    QList<Shown> shown(const ForgeTables &tables) const;
    // Those that are open, and the linked ones that no forge was asked about yet.
    QList<Link> openPulls(const ForgeTables &tables) const;
    // Whether a line has commits for this pull request that the forge does not have.
    bool hasUnpushed(const ForgeTables::PullKey &key, const ForgeTables &tables) const;
    // The one that the session waits on: the one that the wait names, or else the only one of its
    // lines. With several the wait cannot be tied to one, and its limit ends it.
    std::optional<ForgeTables::PullKey> waitedPull(const ForgeTables &tables) const;

    QString id;
    QList<Line> lines;
    QList<Link> links;
    QList<Tag> tags;          // the newest first
    QList<BranchPush> pushes; // the same, with the repository as ForgeTables has it
    std::optional<Link> namedWait;
    bool isWaiting = false; // on CI
    Time waitSince{};
    // When it stopped working, while it has not gone on: its open pull requests are asked about at
    // once then, since a push can have mended what they wait for (docs/collector.md, "What is
    // polled").
    Time stoppedAt{};
    // It ended long ago, and I keep it on the board: only its open pull requests are asked about,
    // and seldom.
    bool isLongOver = false;
};

// "github.com/Example/Shop" as ForgeTables has it.
QString forgeRepo(const QString &name);
// Whether the pull request speaks for the line's head commit, so that the commit's own checks say
// nothing more.
bool covers(const PullStatus &pull, const ForgeSession::Line &line);
// Whether the line's head commit is another one than that of its open pull request: one that is not
// pushed yet, or an older one.
bool isElsewhere(const PullStatus &pull, const ForgeSession::Line &line);
bool isOnDefaultBranch(const ForgeSession::Line &line, const ForgeTables &tables);

} // namespace highraven
