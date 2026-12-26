package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

/** The lines of a session's branches, with the pull requests, tags and bars of checks that show. */
internal fun SharedCase.expectBranches() {
    val look = SessionLook.fromJson(input.obj("choices"))
    val branches = checkNotNull(Session.fromJson(input.obj("session")).branches(look, checkNotNull(input.time("now"))))
    expect(
        buildJsonObject {
            put("lines", JsonArray(branches.lines.map { jsonOf(it, look) }))
            put("more", JsonPrimitive(branches.more))
            put("problems", JsonPrimitive(branches.problems))
        },
    )
}

private fun jsonOf(line: RepoLine, look: SessionLook) = buildJsonObject {
    val tags = line.status?.tags.orEmpty()
    put("name", JsonPrimitive(line.name))
    say("branch", line.branch)
    say("faded", line.isFaded)
    say("pulls", line.pulls.map { JsonPrimitive(it.number) })
    say("tags", jsonTexts(tags.map { it.name }))
    val bars = line.pulls.filter { it.isOpen && look.shows(it.checks) }.map { "#${it.number}" } +
        tags.filter { look.shows(it.checks) }.map { it.name } +
        listOfNotNull("commit".takeIf { look.shows(line.status?.commit?.checks) })
    say("bars", jsonTexts(bars))
}

@RunWith(Parameterized::class)
class BranchCasesTest(private val case: SharedCase) {
    @Test
    fun choosesBranches() = case.expectBranches()

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("branches.json", setOf("now", "choices", "session"))
    }
}
