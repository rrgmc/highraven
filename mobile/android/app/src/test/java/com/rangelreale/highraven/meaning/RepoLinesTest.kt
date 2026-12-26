package com.rangelreale.highraven.meaning

import java.time.Instant
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class RepoLinesTest {
    private val noon = Instant.parse("2026-12-01T12:00:00Z")

    private fun session(json: String) = Session.fromJson(checkNotNull(jsonObjectOf(json)))

    private fun shown(lines: List<RepoLine>) =
        lines.map { line -> "${line.name} ${line.branch} ${line.pulls.map { it.number }}".replace("  ", " ") }

    private val several = session(
        """
        {"id": "a", "project": "example/shop", "last_prompt_at": "2026-12-01T12:00:00Z",
         "repos": [
           {"dir": ".", "repo": "github.com/example/shop", "branch": "search", "touched_at": "2026-12-01T12:05:00Z"},
           {"dir": "../docs", "repo": "github.com/example/docs", "branch": "", "head_sha": "0123456789", "touched_at": "2026-12-01T09:00:00Z"},
           {"dir": "../old", "repo": "github.com/example/old", "branch": "main", "touched_at": "2026-12-01T08:00:00Z"}],
         "pulls": [
           {"url": "https://github.com/example/shop/pull/3", "repo": "github.com/example/shop", "number": 3},
           {"url": "https://github.com/example/shop/pull/9", "repo": "github.com/example/shop", "number": 9},
           {"url": "https://github.com/example/api/pull/1", "repo": "github.com/example/api", "number": 1}],
         "forge": [
           {"dir": ".", "repo": "github.com/example/shop", "pulls": [
             {"url": "https://github.com/example/shop/pull/3", "number": 3, "state": "merged"}]},
           {"dir": "../docs", "repo": "github.com/example/docs", "pulls": [
             {"url": "https://github.com/example/docs/pull/7", "number": 7, "state": "open"}]}]}
        """,
    )

    @Test
    fun hasEveryRepositoryWithItsPullRequests() {
        // 9 and 1 were linked, and no forge has told of them.
        assertEquals(listOf("shop search [3, 9]", "docs 0123456 [7]", "old main []", "api [1]"), shown(several.repoLines))
    }

    /** Worked in, then an open pull request, then the rest: of each, the one that was changed last. */
    @Test
    fun theMostImportantComesFirstAndTheOthersAreFaded() {
        val lines = session(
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
            """,
        ).repoLines
        assertEquals(listOf("shop", "docs", "api", "tools", "old"), lines.map { it.name })
        assertEquals(listOf("shop"), lines.filterNot { it.isFaded }.map { it.name })
    }

    /** One that was not worked in since the prompt shows only for a pull request that is not over. */
    @Test
    fun theActiveOnesAreWorkedInOrHaveAnOpenPullRequest() {
        assertEquals(listOf("shop search [3, 9]", "docs 0123456 [7]", "api [1]"), shown(several.activeRepoLines(noon)))
    }

    @Test
    fun aRowHasTheFirstPullRequestAndCountsTheOthers() {
        val brief = checkNotNull(several.repoBrief(noon))
        assertEquals("shop", brief.line.name)
        assertEquals(3, brief.pull?.number)
        assertEquals(3, brief.others)
        assertNull(session("""{"id": "a"}""").repoBrief(noon))
    }

    @Test
    fun aRowCanHaveOnlyTheRepositoryOrOnlyThePullRequest() {
        assertEquals(several.repoBrief(noon), several.repoBrief(repositories = true, pulls = true, now = noon))
        assertNull(several.repoBrief(repositories = false, pulls = false, now = noon))
        assertEquals(3, several.repoBrief(repositories = false, pulls = true, now = noon)?.pull?.number)
        val place = checkNotNull(several.repoBrief(repositories = true, pulls = false, now = noon))
        assertEquals(Triple("shop", null, 0), Triple(place.line.name, place.pull, place.others))

        // A branch without a pull request: its checks only while they run or when they failed.
        fun branch(checks: String) = session(
            """
            {"id": "a", "repos": [{"dir": ".", "repo": "github.com/example/shop", "branch": "main"}],
             "forge": [{"dir": ".", "repo": "github.com/example/shop", "commit": {"sha": "a", "checks": $checks}}]}
            """,
        ).repoBrief(repositories = false, pulls = true, now = noon)
        assertEquals("shop", branch("""{"total": 2, "passed": 1, "running": 1}""")?.line?.name)
        assertEquals("shop", branch("""{"total": 2, "passed": 1, "failed": 1}""")?.line?.name)
        assertNull(branch("""{"total": 2, "passed": 2}"""))
    }

    @Test
    fun aRepositoryWithoutAPullRequestGivesWayToOneThatHasIt() {
        val session = session(
            """
            {"id": "a", "repos": [{"dir": "docs", "repo": "github.com/example/docs", "branch": "main"}],
             "pulls": [{"url": "https://github.com/example/shop/pull/3", "repo": "github.com/example/shop", "number": 3}]}
            """,
        )
        assertEquals("shop", session.repoBrief(noon)?.line?.name)
        assertEquals(0, session.repoBrief(noon)?.others)
    }

    @Test
    fun theMainCheckoutIsLeftOutWhileAWorktreeOfItIsWorkedIn() {
        val session = session(
            """
            {"id": "a", "last_prompt_at": "2026-12-01T12:00:00Z", "repos": [
              {"dir": ".", "repo": "github.com/example/shop", "branch": "main", "touched_at": "2026-12-01T12:05:00Z"},
              {"dir": "wt", "repo": "github.com/example/shop", "branch": "fix", "worktree": true, "touched_at": "2026-12-01T12:04:00Z"}]}
            """,
        )
        assertEquals(listOf("shop fix []"), shown(session.activeRepoLines(noon)))
        assertEquals(2, session.repoLines.size)
    }

    /** A session that goes on for weeks would fill its row with them. */
    @Test
    fun aRowLeavesOutOldPullRequestsThatAreNotOpen() {
        fun link(number: Int, linkedAt: String) =
            """{"url": "https://github.com/example/shop/pull/$number", "repo": "github.com/example/shop", "number": $number$linkedAt}"""
        fun told(number: Int, state: String) =
            """{"url": "https://github.com/example/shop/pull/$number", "number": $number, "state": "$state"}"""
        val at = """, "linked_at": "2026-12-01T12:00:00Z""""
        // 4 is one that no forge has told of, and 5 has no time.
        val session = session(
            """
            {"id": "a", "repos": [{"dir": ".", "repo": "github.com/example/shop", "branch": "search"}],
             "pulls": [${link(1, at)}, ${link(2, at)}, ${link(3, at)}, ${link(4, at)}, ${link(5, "")}],
             "forge": [{"dir": ".", "repo": "github.com/example/shop",
                        "pulls": [${told(1, "open")}, ${told(2, "merged")}, ${told(3, "closed")}]}]}
            """,
        )
        fun after(hours: Long) = session.activeRepoLines(noon.plusSeconds(hours * 3600)).single().pulls.map { it.number }
        assertEquals(listOf(1, 2, 3, 4, 5), after(23))
        assertEquals(listOf(1, 4, 5), after(24))
        assertEquals(listOf(1, 4, 5), after(71))
        assertEquals(listOf(1, 5), after(72))
        assertEquals(1, session.repoBrief(noon.plusSeconds(72 * 3600))?.others)
        assertEquals(5, session.repoLines.single().pulls.size)

        // One that keeps the line of a repository that the session has left.
        val left = session("""{"id": "a", "pulls": [${link(4, at)}]}""")
        assertEquals(1, left.activeRepoLines(noon.plusSeconds(71 * 3600)).size)
        assertEquals(0, left.activeRepoLines(noon.plusSeconds(72 * 3600)).size)
    }

    /** The collector says when it was merged, which this app does not show. */
    @Test
    fun theTimeOfTheMergeChangesNothing() {
        fun pulls(more: String) = session(
            """{"id": "a", "forge": [{"dir": ".", "pulls": [{"number": 4, "state": "merged"$more}]}]}""",
        ).forge.single().pulls
        assertEquals("merged", pulls("").single().state)
        assertEquals(pulls(""), pulls(""", "merged_at": "2026-12-01T12:00:00.000Z""""))
    }

    @Test
    fun aFolderWithoutARepositoryHasTheNameOfTheProject() {
        val session = session("""{"id": "a", "project": "me/notes", "repos": [{"dir": "."}, {"dir": "sub/tools"}]}""")
        assertEquals(listOf("notes", "tools"), session.repoLines.map { it.name })
    }

    @Test
    fun theTimeLeftGoesOnFromWhenItWasTold() {
        val then = Instant.parse("2026-12-01T12:00:00Z")
        val checks = Checks(running = 1, etaSeconds = 300)
        assertEquals(180L, checks.secondsLeft(then, then.plusSeconds(120)))
        assertEquals(300L, checks.secondsLeft(null, then))
        assertNull(checks.copy(running = 0).secondsLeft(then, then))
        assertNull(checks.copy(etaSeconds = null).secondsLeft(then, then))
    }

    @Test
    fun aFailedCheckOfTheDefaultBranchIsNotTheSessions() {
        fun fails(forge: String) = session("""{"id": "a", "forge": [$forge]}""").forge.hasFailingChecks
        val failed = """"checks": {"failed": 1}"""
        assertEquals(true, fails("""{"commit": {$failed}}"""))
        assertEquals(false, fails("""{"commit": {"default": true, $failed}}"""))
        assertEquals(true, fails("""{"pulls": [{"state": "open", $failed}]}"""))
        assertEquals(false, fails("""{"pulls": [{"state": "merged", $failed}]}"""))
        assertEquals(true, fails("""{"tags": [{"name": "v1", $failed}]}"""))
        assertEquals(false, fails("""{"pulls": [{"state": "open"}]}"""))
    }
}
