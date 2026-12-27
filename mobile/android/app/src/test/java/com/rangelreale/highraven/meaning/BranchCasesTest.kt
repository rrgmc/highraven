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
private fun SharedCase.expectBranches() {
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
    val items = line.items(isInRow = true)
    put("name", JsonPrimitive(line.name))
    say("branch", line.branch)
    say("faded", line.isFaded)
    say("pulls", items.filterIsInstance<ForgeItem.Pull>().map { JsonPrimitive(it.pull.number) })
    say("tags", jsonTexts(items.filterIsInstance<ForgeItem.Tag>().map { it.tag.name }))
    val bars = items.mapNotNull { item ->
        when (item) {
            is ForgeItem.Pull -> "#${item.pull.number}".takeIf { item.pull.isOpen && look.shows(item.pull.checks) }
            is ForgeItem.Tag -> item.tag.name.takeIf { look.shows(item.tag.checks) }
            is ForgeItem.Commit -> "commit".takeIf { look.shows(item.commit.checks) }
        }
    }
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
