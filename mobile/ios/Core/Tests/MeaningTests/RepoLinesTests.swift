import Meaning
import TestSupport
import Testing

@Suite struct RepoLinesTests {
    private func session(_ text: String) -> Session { Session(json: json(text)) }

    private func shown(_ lines: [RepoLine]) -> [String] {
        lines.map { line in
            [line.name, line.branch, "\(line.pulls.map(\.number))"].filter { !$0.isEmpty }.joined(separator: " ")
        }
    }

    private let several = Session(
        json: json(
            """
            {"id": "a", "project": "example/shop", "last_prompt_at": "2026-12-01T12:00:00Z",
             "repos": [
               {"dir": ".", "repo": "github.com/example/shop", "branch": "search",
                "touched_at": "2026-12-01T12:05:00Z"},
               {"dir": "../docs", "repo": "github.com/example/docs", "branch": "", "head_sha": "0123456789",
                "touched_at": "2026-12-01T09:00:00Z"},
               {"dir": "../old", "repo": "github.com/example/old", "branch": "main",
                "touched_at": "2026-12-01T08:00:00Z"}],
             "pulls": [
               {"url": "https://github.com/example/shop/pull/3", "repo": "github.com/example/shop", "number": 3},
               {"url": "https://github.com/example/shop/pull/9", "repo": "github.com/example/shop", "number": 9},
               {"url": "https://github.com/example/api/pull/1", "repo": "github.com/example/api", "number": 1}],
             "forge": [
               {"dir": ".", "repo": "github.com/example/shop", "pulls": [
                 {"url": "https://github.com/example/shop/pull/3", "number": 3, "state": "merged"}]},
               {"dir": "../docs", "repo": "github.com/example/docs", "pulls": [
                 {"url": "https://github.com/example/docs/pull/7", "number": 7, "state": "open"}]}]}
            """))

    @Test func hasEveryRepositoryWithItsPullRequests() {
        // 9 and 1 were linked, and no forge has told of them.
        #expect(shown(several.repoLines) == ["shop search [3, 9]", "docs 0123456 [7]", "old main []", "api [1]"])
    }

    /// One that was not worked in since the prompt shows only for a pull request that is not over.
    @Test func theActiveOnesAreWorkedInOrHaveAnOpenPullRequest() {
        #expect(shown(several.activeRepoLines) == ["shop search [3, 9]", "docs 0123456 [7]", "api [1]"])
    }

    @Test func aRowHasTheFirstPullRequestAndCountsTheOthers() throws {
        let brief = try #require(several.repoBrief)
        #expect(brief.line.name == "shop" && brief.pull?.number == 3 && brief.others == 3)
        #expect(session(#"{"id": "a"}"#).repoBrief == nil)
    }

    @Test func aRowCanHaveOnlyTheRepositoryOrOnlyThePullRequest() throws {
        #expect(several.repoBrief(repositories: true, pulls: true) == several.repoBrief)
        #expect(several.repoBrief(repositories: false, pulls: false) == nil)
        #expect(several.repoBrief(repositories: false, pulls: true)?.pull?.number == 3)
        let place = try #require(several.repoBrief(repositories: true, pulls: false))
        #expect(place.line.name == "shop" && place.pull == nil && place.others == 0)

        // A branch without a pull request: its checks only while they run or when they failed.
        func branch(_ checks: String) -> String? {
            session(
                """
                {"id": "a", "repos": [{"dir": ".", "repo": "github.com/example/shop", "branch": "main"}],
                 "forge": [{"dir": ".", "repo": "github.com/example/shop", "commit": {"sha": "a", "checks": \(checks)}}]}
                """
            ).repoBrief(repositories: false, pulls: true)?.line.name
        }
        #expect(branch(#"{"total": 2, "passed": 1, "running": 1}"#) == "shop")
        #expect(branch(#"{"total": 2, "passed": 1, "failed": 1}"#) == "shop")
        #expect(branch(#"{"total": 2, "passed": 2}"#) == nil)
    }

    @Test func aRepositoryWithoutAPullRequestGivesWayToOneThatHasIt() {
        let brief = session(
            """
            {"id": "a", "repos": [{"dir": "docs", "repo": "github.com/example/docs", "branch": "main"}],
             "pulls": [{"url": "https://github.com/example/shop/pull/3", "repo": "github.com/example/shop", "number": 3}]}
            """
        ).repoBrief
        #expect(brief?.line.name == "shop" && brief?.others == 0)
    }

    @Test func theMainCheckoutIsLeftOutWhileAWorktreeOfItIsWorkedIn() {
        let session = session(
            """
            {"id": "a", "last_prompt_at": "2026-12-01T12:00:00Z", "repos": [
              {"dir": ".", "repo": "github.com/example/shop", "branch": "main", "touched_at": "2026-12-01T12:05:00Z"},
              {"dir": "wt", "repo": "github.com/example/shop", "branch": "fix", "worktree": true,
               "touched_at": "2026-12-01T12:04:00Z"}]}
            """)
        #expect(shown(session.activeRepoLines) == ["shop fix []"])
        #expect(session.repoLines.count == 2)
    }

    @Test func aFolderWithoutARepositoryHasTheNameOfTheProject() {
        let session = session(#"{"id": "a", "project": "me/notes", "repos": [{"dir": "."}, {"dir": "sub/tools"}]}"#)
        #expect(session.repoLines.map(\.name) == ["notes", "tools"])
    }

    @Test func theTimeLeftGoesOnFromWhenItWasTold() {
        let then = time("2026-12-01T12:00:00Z")
        let checks = changed(Checks()) { ($0.running, $0.etaSeconds) = (1, 300) }
        #expect(checks.secondsLeft(polledAt: then, now: then.adding(seconds: 120)) == 180)
        #expect(checks.secondsLeft(polledAt: nil, now: then) == 300)
        #expect(changed(checks) { $0.running = 0 }.secondsLeft(polledAt: then, now: then) == nil)
        #expect(changed(checks) { $0.etaSeconds = nil }.secondsLeft(polledAt: then, now: then) == nil)
    }

    @Test func aFailedCheckOfTheDefaultBranchIsNotTheSessions() {
        func fails(_ forge: String) -> Bool { session(#"{"id": "a", "forge": [\#(forge)]}"#).forge.hasFailingChecks }
        let failed = #""checks": {"failed": 1}"#
        #expect(fails(#"{"commit": {\#(failed)}}"#))
        #expect(!fails(#"{"commit": {"default": true, \#(failed)}}"#))
        #expect(fails(#"{"pulls": [{"state": "open", \#(failed)}]}"#))
        #expect(!fails(#"{"pulls": [{"state": "merged", \#(failed)}]}"#))
        #expect(fails(#"{"tags": [{"name": "v1", \#(failed)}]}"#))
        #expect(!fails(#"{"pulls": [{"state": "open"}]}"#))
    }
}
