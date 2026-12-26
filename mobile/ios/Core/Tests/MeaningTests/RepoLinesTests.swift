import Meaning
import TestSupport
import Testing

/// Beside the shared cases of the branches and of the layouts.
@Suite struct RepoLinesTests {
    private func session(_ text: String) -> Session { Session(json: json(text)) }

    private func shown(_ lines: [RepoLine]) -> [String] {
        lines.map { line in
            [line.name, line.branch, "\(line.pulls.map(\.number))"].filter { !$0.isEmpty }.joined(separator: " ")
        }
    }

    private let noon = time("2026-12-01T12:00:00Z")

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

    /// Worked in, then an open pull request, then the rest: of each, the one that was changed last.
    @Test func theMostImportantComesFirstAndTheOthersAreFaded() {
        let lines = session(
            """
            {"id": "a", "last_prompt_at": "2026-12-01T12:00:00Z", "repos": [
              {"dir": "../docs", "repo": "github.com/example/docs", "touched_at": "2026-12-01T12:30:00Z"},
              {"dir": "../shop", "repo": "github.com/example/shop", "touched_at": "2026-12-01T12:20:00Z",
               "changed_at": "2026-12-01T12:20:00Z"},
              {"dir": "../old", "repo": "github.com/example/old", "touched_at": "2026-12-01T10:00:00Z"},
              {"dir": "../tools", "repo": "github.com/example/tools", "touched_at": "2026-12-01T09:00:00Z",
               "changed_at": "2026-12-01T09:00:00Z"},
              {"dir": "../api", "repo": "github.com/example/api", "touched_at": "2026-12-01T08:00:00Z"}],
             "forge": [{"dir": "../api", "repo": "github.com/example/api", "pulls": [
               {"url": "https://github.com/example/api/pull/1", "number": 1, "state": "open"}]}]}
            """
        ).repoLines
        #expect(lines.map(\.name) == ["shop", "docs", "api", "tools", "old"])
        #expect(lines.filter { !$0.isFaded }.map(\.name) == ["shop"])
    }

    /// One that was not worked in since the prompt shows only for a pull request that is not over.
    @Test func theActiveOnesAreWorkedInOrHaveAnOpenPullRequest() {
        #expect(shown(several.activeRepoLines(now: noon)) == ["shop search [3, 9]", "docs 0123456 [7]", "api [1]"])
    }

    /// A session that goes on for weeks would fill its row with them.
    @Test func aRowLeavesOutOldPullRequestsThatAreNotOpen() {
        func link(_ number: Int, _ linkedAt: String) -> String {
            #"{"url": "https://github.com/example/shop/pull/\#(number)", "repo": "github.com/example/shop", "#
                + #""number": \#(number)\#(linkedAt)}"#
        }
        func told(_ number: Int, _ state: String) -> String {
            #"{"url": "https://github.com/example/shop/pull/\#(number)", "number": \#(number), "state": "\#(state)"}"#
        }
        let at = #", "linked_at": "2026-12-01T12:00:00Z""#
        // 4 is one that no forge has told of, and 5 has no time.
        let session = session(
            """
            {"id": "a", "repos": [{"dir": ".", "repo": "github.com/example/shop", "branch": "search"}],
             "pulls": [\(link(1, at)), \(link(2, at)), \(link(3, at)), \(link(4, at)), \(link(5, ""))],
             "forge": [{"dir": ".", "repo": "github.com/example/shop",
                        "pulls": [\(told(1, "open")), \(told(2, "merged")), \(told(3, "closed"))]}]}
            """)
        func after(_ hours: Int) -> [Int] {
            session.activeRepoLines(now: noon.adding(seconds: hours * 3600)).flatMap { $0.pulls.map(\.number) }
        }
        #expect(after(23) == [1, 2, 3, 4, 5])
        #expect(after(24) == [1, 4, 5])
        #expect(after(71) == [1, 4, 5])
        #expect(after(72) == [1, 5])
        #expect(session.repoBrief(now: noon.adding(seconds: 72 * 3600))?.others == 1)
        #expect(session.repoLines.first?.pulls.count == 5)

        // One that keeps the line of a repository that the session has left.
        let left = self.session(#"{"id": "a", "pulls": [\#(link(4, at))]}"#)
        #expect(left.activeRepoLines(now: noon.adding(seconds: 71 * 3600)).count == 1)
        #expect(left.activeRepoLines(now: noon.adding(seconds: 72 * 3600)).isEmpty)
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
