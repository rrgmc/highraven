package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.SharedCase
import com.rangelreale.highraven.SharedCases
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import org.junit.Test
import org.junit.runner.RunWith
import org.junit.runners.Parameterized

/** The line of all pull requests, in the words of the desktop. */
@RunWith(Parameterized::class)
class PullsSummaryCasesTest(private val case: SharedCase) {
    @Test
    fun sumsUpPullRequests() {
        val session = Session.fromJson(case.input.obj("session"))
        case.expect(session.pullsSummary(checkNotNull(case.input.time("now")))?.let(::jsonOf) ?: JsonNull)
    }

    private fun jsonOf(summary: PullsSummary) = buildJsonObject {
        val checks = summary.checks
        put("bar", if (checks == null) JsonNull else buildJsonObject {
            say("passed", checks.passed)
            say("failed", checks.failed)
            say("running", checks.running)
            say("queued", checks.queued)
        })
        if (checks != null) put("percent", JsonPrimitive(checks.percentDone))
        summary.secondsLeft?.let { put("left", JsonPrimitive(Texts.checksLeft(it))) }
        val items = summary.live.map(::text) + summary.waits.map(::text) + summary.tags.map { it.name } + summary.over.map(::text)
        put("items", jsonTexts(items))
    }

    private fun text(group: List<PullStatus>): String {
        val pull = group.singleOrNull() ?: return "${group.size} " + when (group.first().state) {
            "open" -> if (group.first().isDraft) "drafts" else "open"
            "" -> "PRs"
            else -> group.first().state
        }
        return "#${pull.number}"
    }

    private fun text(wait: PullWait): String = when (wait.kind) {
        PullWait.Kind.Conflict -> if (wait.count == null) "conflict" else "${wait.count} in conflict"
        PullWait.Kind.ChecksFailed -> "${wait.count} failing"
        PullWait.Kind.ChangesRequested -> if (wait.count == null) "changes requested" else "${wait.count} with changes requested"
        PullWait.Kind.Approved -> if (wait.count == null) "approved" else "${wait.count} approved"
        PullWait.Kind.Queue -> if (wait.count == null) "queue ${wait.place}" + wait.secondsLeft?.let { ", ${Texts.checksLeft(it)}" }.orEmpty() else "${wait.count} in the queue"
    }

    companion object {
        @JvmStatic
        @Parameterized.Parameters(name = "{0}")
        fun cases() = SharedCases.of("pulls_summary.json", setOf("now", "session"))
    }
}
