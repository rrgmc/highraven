#pragma once

#include "TestBoard.h"
#include "collector/ForgePoller.h"
#include "forge/FakeGitHub.h"
#include "forge/FakeGitLab.h"

#include "support/Wait.h"

#include <memory>

namespace highraven::testing
{

inline const QString kMainSha = QString(40, u'a');
inline const QString kFixSha = QString(40, u'b');
inline const QString kNextSha = QString(40, u'c');
inline const QString kShop = QStringLiteral("github.com/example/shop");
inline const QString kFixUrl = QStringLiteral("https://github.com/example/shop/pull/12");

// A board whose sessions are polled from forges on loopback, at the time of the test's own clock.
class ForgeRig
{
public:
    ForgeRig()
    {
        github.tokens.insert("SECRET-1", {});
        gitlab.tokens.insert("SECRET-2", {});
        // An open pull request 12 for the branch "fix-login", whose one check runs.
        FakeGitHub::Pull pull;
        pull.title = QStringLiteral("Fix the login");
        pull.headBranch = QStringLiteral("fix-login");
        pull.headSha = kFixSha;
        pull.updatedAt = kNoon;
        FakeGitHub::Repository repository;
        repository.pulls.insert(12, pull);
        repository.commits.insert(kFixSha, {FakeGitHub::running(QStringLiteral("test"), kNoon)});
        repository.commits.insert(kMainSha, {FakeGitHub::passed(QStringLiteral("test"))});
        github.repositories.insert(QStringLiteral("example/shop"), repository);
        startOver();
    }

    // With nothing stored, and what is set here now.
    void startOver()
    {
        poller.reset();
        board.startOver(notices);
        makePoller();
    }

    // As after a restart of the collector.
    void reopen()
    {
        poller.reset();
        board.reopen(notices);
        makePoller();
    }

    void makePoller()
    {
        ForgePoller::Settings settings;
        settings.config = configOf({gitHubEntry(QStringLiteral("SECRET-1")), gitLabEntry()});
        settings.keep = keep;
        settings.clock = [this] { return board.time(); };
        settings.limits = limits;
        settings.tick = tick;
        poller = std::make_unique<ForgePoller>(*board, board.store(), settings);
    }

    QJsonObject gitHubEntry(const QString &token) const
    {
        return {{QStringLiteral("host"), QStringLiteral("github.com")},
                {QStringLiteral("kind"), QStringLiteral("github")},
                {QStringLiteral("api"), github.address()},
                {QStringLiteral("token"), token}};
    }
    QJsonObject gitLabEntry() const
    {
        return {{QStringLiteral("host"), QStringLiteral("gitlab.example")},
                {QStringLiteral("kind"), QStringLiteral("gitlab")},
                {QStringLiteral("api"), gitlab.api()},
                {QStringLiteral("owners"), QJsonArray{QStringLiteral("team")}},
                {QStringLiteral("token"), QStringLiteral("SECRET-2")}};
    }
    static ForgeConfig configOf(const QJsonArray &forges)
    {
        QString error;
        const auto config = ForgeConfig::fromJson(forges, error);
        if (!config)
            qFatal("the rig's own config is wrong: %s", qPrintable(error));
        return *config;
    }

    void pass(std::chrono::milliseconds time) { board.setTime(board.time() + time); }

    // One tick, and everything that it asks.
    void poll()
    {
        poller->tick();
        if (!waitUntil([this] { return !poller->isAsking(); }))
            qFatal("the forges were not answered");
    }
    // Polls after that time, and gives how many items were asked of GitHub.
    int itemsAfter(std::chrono::milliseconds time)
    {
        pass(time);
        github.takeCalls();
        poll();
        int items = 0;
        const QList<FakeGitHub::Call> calls = github.takeCalls();
        for (const FakeGitHub::Call &call : calls)
            items += call.aliases;
        return items;
    }

    static Repo repo(const QString &name, const QString &branch, const QString &sha,
                     const QString &dir = QStringLiteral("."))
    {
        return {dir, name, branch, sha, kNoon};
    }

    // The session is there, and at work in these repositories.
    void work(Script &script, const QList<Repo> &repos)
    {
        Event event = script.turn(board.time());
        event.repos = repos;
        board->apply({event});
    }
    void link(Script &script, const QStringList &urls)
    {
        Event event = script.event(EventType::PullRequestLink, board.time());
        event.prUrls = urls;
        board->apply({event});
    }

    // The session pushes tags, as Watcher tells it.
    void push(Script &script, const QList<TagLink> &tags)
    {
        Event event = script.tool(board.time());
        event.tags = tags;
        board->apply({event});
    }
    // The same of a branch.
    void pushBranch(Script &script, const QString &branch, const QString &sha = {})
    {
        Event event = script.tool(board.time());
        event.pushes = {{kShop, branch, sha}};
        board->apply({event});
    }
    // Whether the last poll asked GitHub about this commit or this tag.
    bool asked(const QString &what)
    {
        const QList<FakeGitHub::Call> calls = github.takeCalls();
        return std::ranges::any_of(calls, [&what](const FakeGitHub::Call &call) {
            return std::ranges::any_of(call.variables, [&what](const QJsonValue &value) {
                return value.toString() == what ||
                       value.toString() == QStringLiteral("refs/tags/") + what;
            });
        });
    }
    QList<RepoStatus> forge(const Script &script) { return board->session(script.key()).forge; }
    FakeGitHub::Repository &shop() { return github.repositories[QStringLiteral("example/shop")]; }

    FakeGitHub github;
    FakeGitLab gitlab;
    NoticeRules notices;
    std::chrono::milliseconds keep = std::chrono::days(35);
    ForgeLimits limits;
    std::chrono::milliseconds tick = std::chrono::seconds(15); // once started
    TestBoard board;
    std::unique_ptr<ForgePoller> poller;
};

} // namespace highraven::testing
