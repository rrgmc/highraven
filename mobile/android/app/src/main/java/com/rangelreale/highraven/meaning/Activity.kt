package com.rangelreale.highraven.meaning

import java.time.Instant
import java.time.LocalDate
import java.time.format.DateTimeParseException
import kotlinx.serialization.json.JsonObject

/** What kind of thing happened. */
enum class ActivityKind(override val wire: String) : Named {
    /** The session opened or resumed. */
    Start("start"),

    /** Its state changed, or it moved again after being possibly stuck. */
    State("state"),
    Stuck("stuck"),
    Summary("summary"),

    /** The collector sent a notice. */
    Notice("notice"),
    End("end"),

    // The details, which only a timeline has.
    /** It asked me something, or its turn failed. */
    Need("need"),

    /** It finished steps of its list of tasks. */
    Steps("steps"),

    /** It linked a pull request. */
    Pull("pull"),

    /** It pushed a tag. */
    Tag("tag"),

    /** Its context was compacted. */
    Compact("compact"),
}

/** One entry of a session's timeline, or of the activity feed. */
data class Activity(
    /** Its place, for the next page; treat it as opaque. */
    val cursor: String = "",
    val time: Instant? = null,
    val kind: ActivityKind = ActivityKind.State,
    /** After it. */
    val state: SessionState = SessionState.Unknown,
    /** That state is a guess. */
    val isInferred: Boolean = false,
    /** Before it, for [ActivityKind.State]. */
    val from: SessionState? = null,
    /** For [ActivityKind.State]: a prompt of mine changed it. */
    val isMyPrompt: Boolean = false,
    val summary: String = "",
    val summarySource: SummarySource = SummarySource.None,
    /** How it started, why it or a wait on CI ended, or a notice's kind. */
    val detail: String = "",
    /** For a notice and a need: what the session waited on. */
    val question: String = "",
    /** For a notice and a need: what it waited for, as [Needs.reason] has it. */
    val reason: String = "",
    /** For a notice and a need: why the turn failed. */
    val failure: Failure? = null,
    /** For a need: the tool that waits for my approval. */
    val tool: String = "",
    /** For [ActivityKind.Steps]: their texts. */
    val steps: List<String> = emptyList(),
    /** For [ActivityKind.Pull]: its address. */
    val pull: String = "",
    /** The same, only in [sinceLook]. */
    val isMerged: Boolean = false,
    /** For [ActivityKind.Tag]: "github.com/example/shop", and its name. */
    val repo: String = "",
    val tag: String = "",
    /** For a notice that tells of it. */
    val status: SessionStatus = SessionStatus(),
    /** What an entry in the background waits on. */
    val subagents: Int = 0,
    val waitPr: String = "",
    val background: Boolean = false,
    /** The session, as it is now. */
    val sessionId: String = "",
    val title: String = "",
    val project: String = "",
    val machine: String = "",
    val account: String = "",
) {
    companion object {
        fun fromJson(json: JsonObject) = Activity(
            cursor = json.text("cursor"),
            time = json.time("time"),
            kind = named<ActivityKind>(json.text("kind")) ?: ActivityKind.State,
            state = named<SessionState>(json.text("state")) ?: SessionState.Unknown,
            isInferred = json.flag("inferred"),
            from = named<SessionState>(json.text("from")),
            isMyPrompt = json.flag("my_prompt"),
            summary = json.text("summary"),
            summarySource = named<SummarySource>(json.text("summary_source")) ?: SummarySource.None,
            detail = json.text("detail"),
            question = json.text("question"),
            reason = json.text("reason"),
            failure = json.objectOrNull("failure")?.let(Failure::fromJson),
            tool = json.text("tool"),
            steps = json.texts("steps"),
            pull = json.text("pull"),
            repo = json.text("repo"),
            tag = json.text("tag"),
            status = SessionStatus.fromJson(json.obj("status")),
            subagents = json.int("subagents"),
            waitPr = json.text("wait_pr"),
            background = json.flag("background"),
            sessionId = json.text("session"),
            title = json.text("title"),
            project = json.text("project"),
            machine = json.text("machine"),
            account = json.text("account"),
        )
    }
}

/**
 * What happened since I looked at a session, for its details: the steps that it finished in one
 * entry, the pull requests that it linked or that were merged, what it asked, and its newest summary
 * (docs/protocol.md, "Since I last looked"). [entries] are of its timeline, newest first. Empty when
 * I never looked.
 */
fun sinceLook(entries: List<Activity>, forge: List<RepoStatus>, look: Instant?): List<Activity> {
    if (look == null) return emptyList()
    val since = entries.filter { it.time.orOldest() > look }.asReversed()
    fun of(kind: ActivityKind) = since.filter { it.kind == kind }
    val merged = forge.flatMap { it.pulls }
        .filter { it.state == "merged" && (it.mergedAt ?: it.mergeSeenAt).orOldest() > look }
        .map { it.url }.distinct()
    val steps = of(ActivityKind.Steps).flatMap { it.steps }
    val asked = of(ActivityKind.Need).filter { it.failure == null && (it.question.isNotEmpty() || it.reason == Needs.PLAN) }
    return buildList {
        if (steps.isNotEmpty()) add(Activity(kind = ActivityKind.Steps, steps = steps))
        addAll(of(ActivityKind.Pull).filter { it.pull !in merged })
        merged.forEach { add(Activity(kind = ActivityKind.Pull, pull = it, isMerged = true)) }
        addAll(asked.distinctBy { it.question to it.reason })
        of(ActivityKind.Summary).lastOrNull()?.let(::add)
    }
}

/** A page of entries, newest first: the answer of `GET /activity`, and part of a timeline. */
data class ActivityPage(
    val entries: List<Activity> = emptyList(),
    /** The `before` of the next page; empty on the last one. */
    val more: String = "",
    /** The log has nothing older. Null when nothing was deleted yet. */
    val logStart: Instant? = null,
) {
    companion object {
        fun fromJson(json: JsonObject) =
            ActivityPage(json.objects("entries").map(Activity::fromJson), json.text("more"), json.time("log_start"))
    }
}

/** How a session spent a day, by the collector's own clock and time zone. */
data class WorkDay(val day: LocalDate, val times: WorkTimes)

/** A page of one session's timeline: the answer of `GET /sessions/{id}/history`. */
data class SessionHistory(
    val page: ActivityPage = ActivityPage(),
    /** The session is older than what the log still has. */
    val isStartCut: Boolean = false,
    /** Newest first, without the days that it did not live in. */
    val days: List<WorkDay> = emptyList(),
) {
    companion object {
        fun fromJson(json: JsonObject) = SessionHistory(
            ActivityPage.fromJson(json),
            json.flag("start_is_cut"),
            json.objects("days").mapNotNull { day ->
                dayFromText(day.text("day"))?.let { WorkDay(it, WorkTimes.fromJson(day)) }
            },
        )
    }
}

private fun dayFromText(text: String): LocalDate? = try {
    LocalDate.parse(text)
} catch (_: DateTimeParseException) {
    null
}
