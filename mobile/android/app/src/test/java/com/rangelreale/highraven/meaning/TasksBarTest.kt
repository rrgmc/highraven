package com.rangelreale.highraven.meaning

import java.time.Instant
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.jsonObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** The details have the bar of the lists over the tasks, unless a report has its own. */
class TasksBarTest {
    private val now = Instant.parse("2026-12-18T12:00:00Z")

    private fun bar(state: String, statuses: List<String>, more: String = ""): ShownProgress? {
        val tasks = statuses.joinToString { """{"text": "Build", "status": "$it"}""" }
        val session = """{"id": "claude:1", "state": "$state", "tasks": [$tasks], "tasks_at": "2026-12-18T11:30:00Z"$more}"""
        return Session.fromJson(Json.parseToJsonElement(session).jsonObject).tasksBar(now)
    }

    private fun report(percent: Int) = """, "progress": {"percent": $percent}, "progress_at": "2026-12-18T11:40:00Z""""

    @Test
    fun hasAPieceForEachStep() {
        val statuses = listOf("completed", "in_progress", "pending")
        val steps = listOf(TaskStatus.Completed, TaskStatus.InProgress, TaskStatus.Pending)
        val working = checkNotNull(bar("working", statuses))
        assertEquals(steps, working.steps)
        assertFalse(working.isOld)
        // One that stopped has a gray one.
        val stopped = checkNotNull(bar("idle", statuses))
        assertEquals(steps, stopped.steps)
        assertTrue(stopped.isOld)
    }

    /** The checks go on whatever the session does, so their time is not old. */
    @Test
    fun aStoppedOneHasTheTimeOfItsChecks() {
        val forge = """, "forge": [{"repo": "github.com/example/shop", "pulls": [{"url": "https://github.com/example/shop/pull/4",
            "number": 4, "state": "open", "checks": {"state": "running", "total": 1, "running": 1, "eta_seconds": 1700},
            "polled_at": "2026-12-18T12:00:00Z"}]}]"""
        val stopped = checkNotNull(bar("idle", listOf("completed", "pending"), forge))
        assertTrue(stopped.isStopped && stopped.isOld && !stopped.isLeftOld)
        assertEquals(1700L, stopped.secondsLeft)
        assertTrue(stopped.isLeftAtLeast)
        assertNull(checkNotNull(bar("idle", listOf("completed", "pending"))).secondsLeft)
    }

    @Test
    fun aLongListHasAWholeBar() {
        val long = checkNotNull(bar("working", listOf("completed", "in_progress") + List(18) { "pending" }))
        assertTrue(long.steps.isEmpty())
        assertEquals(5, long.percent)
    }

    @Test
    fun aListThatIsOverHasNone() {
        assertNull(bar("idle", listOf("completed")))
        assertNull(bar("ended", listOf("completed", "pending")))
        assertNull(bar("idle", emptyList()))
    }

    @Test
    fun aReportHasItsOwnUntilItIsDropped() {
        val asked = """, "my_prompt_at": "2026-12-18T11:50:00Z""""
        for (state in listOf("working", "idle")) {
            assertNull(bar(state, listOf("completed", "in_progress"), report(60)))
            assertNotNull(bar(state, listOf("completed", "in_progress"), report(100) + asked))
        }
    }
}
