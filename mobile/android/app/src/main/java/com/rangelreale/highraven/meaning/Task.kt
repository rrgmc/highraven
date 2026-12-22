package com.rangelreale.highraven.meaning

import java.time.Instant
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.buildJsonObject

private const val MAX_TASKS = 30
private const val MAX_TASK = 160

enum class TaskStatus(override val wire: String) : Named {
    Pending("pending"),
    InProgress("in_progress"),
    Completed("completed"),
    Failed("failed"),
}

/** One step of the list that an agent keeps of its work. */
data class Task(
    val text: String,
    val status: TaskStatus = TaskStatus.Pending,
    /** Of one in progress. */
    val startedAt: Instant? = null,
) {
    fun toJson(): JsonObject = buildJsonObject {
        say("text", text)
        say("status", status.wire)
        say("started_at", startedAt)
    }

    companion object {
        fun fromJson(json: JsonObject): Task {
            val status = named<TaskStatus>(json.text("status")) ?: TaskStatus.Pending
            return Task(
                cleanLine(json.text("text"), MAX_TASK),
                status,
                if (status == TaskStatus.InProgress) json.time("started_at") else null,
            )
        }
    }
}

/** Within the limits, and without those that have no text. */
internal fun tasksFrom(json: List<JsonObject>): List<Task> =
    json.map(Task::fromJson).filter { it.text.isNotEmpty() }.take(MAX_TASKS)

val List<Task>.completed: Int get() = count { it.status == TaskStatus.Completed }

/** Whether nothing is left to do: one that failed is not done, and is over. */
val List<Task>.areOver: Boolean get() = all { it.status == TaskStatus.Completed || it.status == TaskStatus.Failed }

/** The one that is being worked on. */
val List<Task>.current: Task? get() = find { it.status == TaskStatus.InProgress }
