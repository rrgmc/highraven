package com.rangelreale.highraven.meaning

import java.time.Duration
import java.time.Instant
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

/** What a session is doing (docs/protocol.md, "States"). */
enum class SessionState(override val wire: String) : Named {
    /** Open, no turn yet. */
    Idle("idle"),
    Working("working"),

    /** Blocked on me. */
    NeedsInput("needs_input"),

    /** The turn ended with nothing more to say. */
    Finished("finished"),

    /** The turn ended, and work goes on. */
    Background("background"),
    Error("error"),
    Ended("ended"),

    /** Also a state that only a newer collector knows. */
    Unknown("unknown"),
}

enum class TitleSource(override val wire: String) : Named { None(""), Prompt("prompt"), Custom("custom") }

enum class SummarySource(override val wire: String) : Named { None(""), Auto("auto"), Manual("manual") }

/** Where what is known of a state comes from (docs/protocol.md, "How it is known"). */
enum class EventOrigin(override val wire: String) : Named {
    NotSaid(""),
    Hook("hook"),
    Protocol("protocol"),
    Timer("timer"),
    Text("text"),
    Process("process"),
    Liveness("liveness"),
}

enum class Confidence(override val wire: String) : Named {
    NotSaid(""),
    Announced("announced"),

    /** A guess. */
    Inferred("inferred"),
}

private const val MAX_OPTIONS = 10
private const val MAX_OPTION = 80

/** What a session waits on me for. */
data class Needs(
    /** "approval", "plan" (one to approve), "question", "confirmation", "auth", "other", or an agent's own with its name before it. */
    val reason: String = "other",
    /** The question, when there is one. */
    val message: String = "",
    val tool: String = "",
    val subagentId: String = "",
    /** Nothing stops for it, so it waits while work goes on. */
    val canWait: Boolean = false,
    /** The names of the answers that it offers, without what they mean. */
    val options: List<String> = emptyList(),
    /** How many are asked at once, when more than the one in [message]. */
    val questions: Int = 0,
) {
    /** It has a plan to approve, which stays on its computer. */
    val isPlan: Boolean get() = reason == PLAN

    fun toJson(): JsonObject = buildJsonObject {
        say("reason", reason)
        say("message", message)
        say("tool", tool)
        say("subagent_id", subagentId)
        say("can_wait", canWait)
        say("options", options.map(::JsonPrimitive))
        say("questions", questions)
    }

    companion object {
        internal const val PLAN = "plan"
        internal const val APPROVAL = "approval"

        fun fromJson(json: JsonObject) = Needs(
            cleanName(json.text("reason"), MAX_WORD).ifEmpty { "other" },
            cleanLine(json.text("message")),
            cleanName(json.text("tool"), MAX_ID),
            cleanName(json.text("subagent_id"), MAX_ID),
            json.flag("can_wait"),
            json.texts("options").map { cleanLine(it, MAX_OPTION) }.filter { it.isNotEmpty() }.take(MAX_OPTIONS),
            json.int("questions").takeIf { it > 1 } ?: 0,
        )
    }
}

/** Why a turn ended with an error, as far as it is known (docs/protocol.md, "Why a turn failed"). */
data class Failure(
    /**
     * [LIMIT], "too_many", "sign_in", "billing", "server", "model", "too_long", "refused", or one that
     * only a newer watcher knows, which says nothing here.
     */
    val reason: String = "",
    /** For a limit: "five_hours", "week" or "model_week", when it is known which. */
    val limit: String = "",
    /** For a limit: when it is over. */
    val until: Instant? = null,
) {
    fun toJson(): JsonObject = buildJsonObject {
        say("reason", reason)
        say("limit", limit)
        say("until", until)
    }

    companion object {
        /** The account has used up what its plan allows. */
        internal const val LIMIT = "limit"

        fun fromJson(json: JsonObject): Failure {
            val reason = cleanName(json.text("reason"), MAX_REASON)
            return if (reason == LIMIT) Failure(reason, cleanName(json.text("limit"), MAX_REASON), json.time("until")) else Failure(reason)
        }
    }
}

/** One repository that a session works in. */
data class Repo(
    /** Relative to the session's folder: "." is the folder itself. */
    val dir: String = "",
    /** "github.com/example/shop"; empty when not known */
    val repo: String = "",
    /** Empty when the head is detached. */
    val branch: String = "",
    val headSha: String = "",
    val touchedAt: Instant? = null,
    /** When the session last edited a file or committed there, not only looked. */
    val changedAt: Instant? = null,
    /** Not the main checkout, as far as is known. */
    val isWorktree: Boolean = false,
    /** Where the head was at first: while it is still there, the session has committed nothing. */
    val firstSha: String = "",
) {
    fun toJson(): JsonObject = buildJsonObject {
        say("dir", dir)
        say("repo", repo)
        say("branch", branch)
        say("head_sha", headSha)
        say("touched_at", touchedAt)
        say("changed_at", changedAt)
        say("worktree", isWorktree)
        say("first_sha", firstSha)
    }

    companion object {
        fun fromJson(json: JsonObject) = Repo(
            cleanName(json.text("dir"), MAX_ID),
            cleanName(json.text("repo"), MAX_REPO),
            cleanName(json.text("branch"), MAX_REPO),
            cleanName(json.text("head_sha"), MAX_SHA),
            json.time("touched_at"),
            json.time("changed_at"),
            json.flag("worktree"),
            cleanName(json.text("first_sha"), MAX_SHA),
        )
    }
}

/** A pull or merge request that a session linked. */
data class PullLink(
    val url: String,
    val repo: String,
    val number: Int,
    /** The last time. */
    val linkedAt: Instant? = null,
) {
    fun toJson(): JsonObject = buildJsonObject {
        put("url", JsonPrimitive(url))
        put("repo", JsonPrimitive(repo))
        put("number", JsonPrimitive(number))
        say("linked_at", linkedAt)
    }

    companion object {
        fun fromJson(json: JsonObject) =
            PullLink(json.text("url"), json.text("repo"), json.int("number"), json.time("linked_at"))
    }
}

/** A tag that a session pushed, which as a rule names a release. */
data class TagLink(val repo: String, val name: String, val linkedAt: Instant? = null) {
    fun toJson(): JsonObject = buildJsonObject {
        put("repo", JsonPrimitive(repo))
        put("name", JsonPrimitive(name))
        say("linked_at", linkedAt)
    }

    companion object {
        /** Null for one whose names cannot be in an address as they are. */
        fun fromJson(json: JsonObject): TagLink? {
            val repo = json.text("repo").trim(::isSpace)
            val name = json.text("name").trim(::isSpace)
            return if (isRepoName(repo) && isTagName(name)) TagLink(repo, name, json.time("linked_at")) else null
        }
    }
}

/** A session's context size and its token use so far, its subagents' included. */
data class Tokens(
    val model: String = "",
    /** Of the last reply. */
    val context: Long = 0,
    /** Of the model; 0 when not known. */
    val window: Long = 0,
    val input: Long = 0,
    val cacheWrite: Long = 0,
    val cacheRead: Long = 0,
    val output: Long = 0,
    /** How hard the model thinks: "medium". Empty when it is not known. */
    val effort: String = "",
) {
    fun toJson(): JsonObject = buildJsonObject {
        say("model", model)
        say("context", context)
        say("window", window)
        say("input", input)
        say("cache_write", cacheWrite)
        say("cache_read", cacheRead)
        say("output", output)
        say("effort", effort)
    }

    companion object {
        fun fromJson(json: JsonObject): Tokens {
            fun count(key: String) = json.long(key).coerceAtLeast(0)
            return Tokens(
                cleanName(json.text("model"), MAX_WORD),
                count("context"),
                count("window"),
                count("input"),
                count("cache_write"),
                count("cache_read"),
                count("output"),
                cleanName(json.text("effort"), MAX_WORD),
            )
        }
    }
}

/** How a stretch of a session's life was spent, in seconds. */
data class WorkTimes(
    val worked: Long = 0,
    /** For my answer: a question, a permission or an error. */
    val waiting: Long = 0,
    val idle: Long = 0,
    /** The part of [worked] while only subagents or its own tasks ran. */
    val background: Long = 0,
) {
    val isEmpty: Boolean get() = worked == 0L && waiting == 0L && idle == 0L

    companion object {
        fun fromJson(json: JsonObject) = WorkTimes(
            json.long("worked_seconds"),
            json.long("waiting_seconds"),
            json.long("idle_seconds"),
            json.long("background_seconds"),
        )
    }
}

/**
 * How long a session rested since its list of tasks began: all that is no working time
 * (docs/protocol.md, "When a list of tasks may end").
 */
data class TasksRest(
    /** Seconds, while it was at the steps that are finished. */
    val done: Long = 0,
    /** Since then, in the rests that are over. */
    val step: Long = 0,
    /** When the rest that goes on now began. */
    val since: Instant? = null,
) {
    companion object {
        /** Longer than any rest, and short enough to reckon with in milliseconds. */
        internal const val MOST = 1_000_000_000L

        fun fromJson(json: JsonObject) = TasksRest(
            json.long("tasks_rest_seconds").coerceIn(0, MOST),
            json.long("step_rest_seconds").coerceIn(0, MOST),
            json.time("rest_since"),
        )
    }
}

/**
 * How long a list of tasks may still take once the step in progress has taken [after], by the lists that are
 * over: half of those took between [least] and [most] from then on. In seconds of work (docs/protocol.md,
 * "When a list of tasks may end").
 */
data class TasksEstimate(val after: Long = 0, val least: Long = 0, val most: Long = 0) {
    internal fun toJson() = buildJsonObject {
        put("after", JsonPrimitive(after))
        put("least", JsonPrimitive(least))
        put("most", JsonPrimitive(most))
    }

    companion object {
        fun fromJson(json: JsonObject) =
            TasksEstimate(json.seconds("after"), json.seconds("least"), json.seconds("most"))

        private fun JsonObject.seconds(key: String) = long(key).coerceIn(0, TasksRest.MOST)
    }
}

/** How long a list of tasks may still take, in seconds. */
data class ListLeft(val least: Long, val most: Long)

/**
 * One session, as `GET /sessions` and the live stream give it. A text that is empty, a time that is
 * null and a count of 0 say nothing.
 *
 * What an agent can report (`capabilities`) and its own data are not read, as nothing here shows them.
 */
data class Session(
    /** Treat it as opaque. */
    val id: String,
    val agent: String = "",
    val agentVersion: String = "",
    val machine: String = "",
    /** Its name, as the collector has it; empty while it has none. */
    val account: String = "",
    val accountId: String = "",
    /** Where it is signed in on that machine. */
    val accountPlace: String = "",
    val project: String = "",
    val cwd: String = "",
    /** Mine, when I renamed it. */
    val title: String = "",
    /** Of its agent's own title. */
    val titleSource: TitleSource = TitleSource.None,
    /** I gave it its title, and only High Raven knows that one (docs/protocol.md, "My own titles"). */
    val isRenamed: Boolean = false,
    /** Of one that I renamed: what its agent calls it. Empty when that has no title for it. */
    val originalTitle: String = "",
    val state: SessionState = SessionState.Unknown,
    val stateSince: Instant? = null,
    /** The agent's own name of the event that led to the state. */
    val stateEvent: String = "",
    val stateOrigin: EventOrigin = EventOrigin.NotSaid,
    val stateConfidence: Confidence = Confidence.NotSaid,
    /** When that event happened, for a state that the silence after it led to. */
    val stateEventAt: Instant? = null,
    /** While it needs input, and in the background for a question that can wait. */
    val needs: Needs? = null,
    /** It works only on a report, and the question that it waited with is still open. */
    val stillAsks: Boolean = false,
    /** Why its last turn failed, while the state is an error and its agent says why. */
    val failure: Failure? = null,
    /** Running now. */
    val subagents: Int = 0,
    /** Those that run, and that ended a short while ago, by their start. [subagents] can be more. */
    val subagentRuns: List<SubagentRun> = emptyList(),
    /** Null when it is not known. */
    val cache: ContextCache? = null,
    /** The CI wait: an address, [WAIT_ON_CI], [WAIT_ON_RUN], or empty. */
    val waitPr: String = "",
    /** Something else that the last turn started goes on. */
    val background: Boolean = false,
    val waitSince: Instant? = null,
    /** Null for a session that is known only from a summary. */
    val startedAt: Instant? = null,
    val lastEventAt: Instant? = null,
    val lastPromptAt: Instant? = null,
    /** The last one of mine: the other can be one of its own. */
    val myPromptAt: Instant? = null,
    val summary: String = "",
    val summaryAt: Instant? = null,
    val summarySource: SummarySource = SummarySource.None,
    /** How often it sends one, or 0, and when that ends by itself. */
    val summaryEverySeconds: Int = 0,
    val summaryUntil: Instant? = null,
    /** When its summaries went on after a pause, if none came since: the next is due one interval after it. */
    val summaryResumedAt: Instant? = null,
    /** The last one that it reported. */
    val progress: Progress? = null,
    val progressAt: Instant? = null,
    /** The same of its reports. */
    val progressResumedAt: Instant? = null,
    /** Most recently touched first. */
    val repos: List<Repo> = emptyList(),
    /** Most recently linked first. */
    val pulls: List<PullLink> = emptyList(),
    /** Most recently pushed first. */
    val tags: List<TagLink> = emptyList(),
    /** What GitHub and GitLab say about them. */
    val forge: List<RepoStatus> = emptyList(),
    val tokens: Tokens? = null,
    val open: OpenLinks = OpenLinks(),
    /** The list that the agent keeps of its work. */
    val tasks: List<Task> = emptyList(),
    /** When the agent last changed it. */
    val tasksAt: Instant? = null,
    /** When it last sent the same one again, since then. */
    val tasksConfirmedAt: Instant? = null,
    /** When this list began. */
    val tasksSince: Instant? = null,
    /** What the pace of its steps leaves out. */
    val tasksRest: TasksRest = TasksRest(),
    /** For the step in progress, the lowest [TasksEstimate.after] first. Empty while too few lists are over. */
    val tasksEstimates: List<TasksEstimate> = emptyList(),
    /** When the context of its own agent was last compacted. */
    val compactedAt: Instant? = null,
    /** The oldest news of it that I have not seen. Null when there is none (docs/protocol.md, "Seen and unseen"). */
    val unseenSince: Instant? = null,

    /** How far I have seen it, by the clock of its computer. Null when I never looked. */
    val seenUntil: Instant? = null,
    /** What the collector's watcher cannot read of it. */
    val unreadable: List<String> = emptyList(),
    /** What it is doing. Worked out from the state when its kind is not known here. */
    val status: SessionStatus = SessionStatus(),
    /** How its pull requests or its branch stand. Null when there is nothing to do or to tell. */
    val work: WorkStatus? = null,
    /** The ID of what it needs me for. Empty when it does not. */
    val wait: String = "",
    /** Possibly. */
    val isStuck: Boolean = false,
    val isStale: Boolean = false,
    val isArchived: Boolean = false,
    val category: SessionCategory = SessionCategory(),
    /** The level that I gave it. Null for the default one. */
    val attention: SessionAttention? = null,
    /** The IDs of its switches that are on. */
    val switches: List<String> = emptyList(),
    val times: WorkTimes = WorkTimes(),
) {
    /** It may wait for me: a guess, where the agent does not say so. */
    val mayNeedInput: Boolean get() = state == SessionState.NeedsInput && stateConfidence == Confidence.Inferred

    /** It stopped for a permission to use a tool. Never of a guess, nor of a plan to approve, which is more like a question. */
    val needsApproval: Boolean get() = state == SessionState.NeedsInput && !mayNeedInput && needs?.reason == Needs.APPROVAL

    val isUnseen: Boolean get() = unseenSince != null

    /** It asked something, and goes on without the answer for now. */
    val asksMeanwhile: Boolean get() = state == SessionState.Background && needs != null

    /** It was asked something after its summary was written. */
    val isSummaryOutdated: Boolean get() = summary.isNotEmpty() && summaryAt.orOldest() < lastPromptAt.orOldest()

    /** I asked it something after it reported its progress. A prompt of its own goes on with the same work. */
    val wasAskedSinceReport: Boolean
        get() = progress != null && progressAt.orOldest() < myPromptAt.orOldest()

    /** It counted other things than the steps of its list, or its list as it stood at another time. */
    val reportsAnotherCount: Boolean
        get() = progress != null && progress.total > 0 && tasks.isNotEmpty() &&
            (progress.total != tasks.size || progress.done != tasks.completed)

    /**
     * The age of its report counts from here. It paused its reports while it waited for me, and did no
     * work meanwhile, so the last one is as good as new when they go on.
     */
    internal val progressCountsFrom: Instant? get() = listOfNotNull(progressAt, progressResumedAt).maxOrNull()

    /** And no newer report is about to come: one that reports at an interval may leave out one. */
    fun isProgressOutdated(now: Instant): Boolean =
        wasAskedSinceReport && now >= progressCountsFrom.orOldest().plusSeconds(2L * (progress?.everySeconds ?: 0))

    /**
     * What it reported. Once I asked something else, one of 100% is dropped at once, as it says
     * nothing of that, and any other after a while (docs/protocol.md, "Progress").
     */
    fun reportToShow(now: Instant): Progress? = progress?.takeUnless {
        val shows = if (it.everySeconds > 0) Duration.ofSeconds(INTERVALS_SHOWN * it.everySeconds) else OUTDATED_REPORT_SHOWS
        wasAskedSinceReport && (it.percent == 100 || now >= progressCountsFrom.orOldest() + shows)
    }

    /**
     * The agent may have lost its list of tasks with its context (docs/protocol.md, "How old a list
     * of tasks is").
     */
    val tasksMayBeOutOfDate: Boolean
        get() = compactedAt != null && !tasks.areOver && compactedAt >= tasksAt.orOldest() &&
            compactedAt >= tasksConfirmedAt.orOldest()

    /**
     * How long its list of tasks may still take, by the lists that are over (docs/protocol.md, "When a list of
     * tasks may end"). Null while it rests, with too few lists to go by, or with a list that may be out of date.
     */
    fun listLeft(now: Instant): ListLeft? {
        val goesOn = state == SessionState.Working || state == SessionState.Background
        if (!goesOn || tasksRest.since != null || tasks.areOver || tasksMayBeOutOfDate) return null
        val begun = tasks.current?.startedAt ?: tasksAt.orOldest()
        val worked = (Duration.between(begun, now).seconds - tasksRest.step).coerceAtLeast(0)
        val latest = tasksEstimates.lastOrNull { it.after <= worked } ?: return null
        val since = worked - latest.after
        // Without any left, it takes longer than all that it could go by.
        return ListLeft((latest.least - since).coerceAtLeast(0), latest.most - since).takeIf { it.most > 0 }
    }

    /**
     * How it has spent its life until [now]: the collector counted up to when it told of it, at
     * [receivedAt].
     */
    fun timesAt(receivedAt: Instant, now: Instant): WorkTimes {
        val since = Duration.between(receivedAt, now).seconds
        if (since <= 0 || startedAt == null) return times
        return when (state) {
            SessionState.Working ->
                if (isStuck) times.copy(idle = times.idle + since) else times.copy(worked = times.worked + since)
            SessionState.Background ->
                if ((subagents > 0 || background) && !isStuck) {
                    times.copy(worked = times.worked + since, background = times.background + since)
                } else {
                    times.copy(idle = times.idle + since)
                }
            SessionState.NeedsInput, SessionState.Error -> times.copy(waiting = times.waiting + since)
            // A finished turn asked nothing.
            SessionState.Finished, SessionState.Idle, SessionState.Unknown -> times.copy(idle = times.idle + since)
            SessionState.Ended -> times
        }
    }

    /** As the collector writes it, for the copy that is kept on the device. */
    fun toJson(): JsonObject = buildJsonObject {
        say("id", id)
        say("agent", agent)
        say("agent_version", agentVersion)
        say("machine", machine)
        say("account", account)
        say("account_id", accountId)
        say("account_place", accountPlace)
        say("project", project)
        say("cwd", cwd)
        say("title", title)
        say("title_source", titleSource.wire)
        say("renamed", isRenamed)
        say("original_title", originalTitle)
        say("state", state.wire)
        say("state_since", stateSince)
        say("state_event", stateEvent)
        say("state_origin", stateOrigin.wire)
        say("state_confidence", stateConfidence.wire)
        say("state_event_at", stateEventAt)
        if (needs != null) put("needs", needs.toJson())
        say("still_asks", stillAsks)
        if (failure != null) put("failure", failure.toJson())
        say("subagents", subagents)
        say("subagent_runs", subagentRuns.map { it.toJson() })
        if (cache != null) put("cache", cache.toJson())
        say("wait_pr", waitPr)
        say("background", background)
        say("wait_since", waitSince)
        say("started_at", startedAt)
        say("last_event_at", lastEventAt)
        say("last_prompt_at", lastPromptAt)
        say("my_prompt_at", myPromptAt)
        say("summary", summary)
        say("summary_at", summaryAt)
        say("summary_source", summarySource.wire)
        if (summaryEverySeconds > 0) put("summary_every_seconds", JsonPrimitive(summaryEverySeconds))
        say("summary_until", summaryUntil)
        say("summary_resumed_at", summaryResumedAt)
        if (progress != null) put("progress", progress.toJson())
        say("progress_at", progressAt)
        say("progress_resumed_at", progressResumedAt)
        say("repos", repos.map { it.toJson() })
        say("pulls", pulls.map { it.toJson() })
        say("tags", tags.map { it.toJson() })
        say("forge", forge.map { it.toJson() })
        if (tokens != null) put("tokens", tokens.toJson())
        if (!open.isEmpty) put("open", open.toJson())
        say("tasks", tasks.map { it.toJson() })
        say("tasks_at", tasksAt)
        say("tasks_confirmed_at", tasksConfirmedAt)
        say("tasks_since", tasksSince)
        say("tasks_rest_seconds", tasksRest.done)
        say("step_rest_seconds", tasksRest.step)
        say("rest_since", tasksRest.since)
        say("tasks_estimates", tasksEstimates.map { it.toJson() })
        say("compacted_at", compactedAt)
        say("unseen_since", unseenSince)
        say("seen_until", seenUntil)
        say("unreadable", jsonTexts(unreadable))
        if (status.kind != StatusKind.Unknown) put("status", status.toJson())
        if (work != null) put("work", work.toJson())
        say("wait", wait)
        say("stuck", isStuck)
        say("stale", isStale)
        say("archived", isArchived)
        put("category", category.toJson())
        if (attention != null) put("attention", attention.toJson())
        say("switches", jsonTexts(switches))
        say("worked_seconds", times.worked)
        say("waiting_seconds", times.waiting)
        say("idle_seconds", times.idle)
        say("background_seconds", times.background)
    }

    companion object {
        fun fromJson(json: JsonObject): Session {
            val tasks = tasksFrom(json.objects("tasks"))
            val progress = Progress.fromJson(json.obj("progress"))
            val session = Session(
                id = json.text("id"),
                agent = json.text("agent"),
                agentVersion = json.text("agent_version"),
                machine = json.text("machine"),
                account = json.text("account"),
                accountId = json.text("account_id"),
                accountPlace = json.text("account_place"),
                project = json.text("project"),
                cwd = json.text("cwd"),
                title = json.text("title"),
                titleSource = named<TitleSource>(json.text("title_source")) ?: TitleSource.None,
                isRenamed = json.flag("renamed"),
                originalTitle = if (json.flag("renamed")) json.text("original_title") else "",
                state = named<SessionState>(json.text("state")) ?: SessionState.Unknown,
                stateSince = json.time("state_since"),
                stateEvent = json.text("state_event"),
                stateOrigin = named<EventOrigin>(json.text("state_origin")) ?: EventOrigin.NotSaid,
                stateConfidence = named<Confidence>(json.text("state_confidence")) ?: Confidence.NotSaid,
                stateEventAt = json.time("state_event_at"),
                needs = json.objectOrNull("needs")?.let(Needs::fromJson),
                stillAsks = json.flag("still_asks"),
                failure = json.objectOrNull("failure")?.let(Failure::fromJson),
                subagents = json.int("subagents"),
                subagentRuns = json.objects("subagent_runs").map(SubagentRun::fromJson),
                cache = json.objectOrNull("cache")?.let(ContextCache::fromJson),
                waitPr = json.text("wait_pr"),
                background = json.flag("background"),
                waitSince = json.time("wait_since"),
                startedAt = json.time("started_at"),
                lastEventAt = json.time("last_event_at"),
                lastPromptAt = json.time("last_prompt_at"),
                myPromptAt = json.time("my_prompt_at"),
                summary = json.text("summary"),
                summaryAt = json.time("summary_at"),
                summarySource = named<SummarySource>(json.text("summary_source")) ?: SummarySource.None,
                summaryEverySeconds = json.reportSeconds("summary_every_seconds"),
                summaryUntil = json.time("summary_until").takeIf { json.reportSeconds("summary_every_seconds") > 0 },
                summaryResumedAt = json.time("summary_resumed_at"),
                progress = progress,
                progressAt = if (progress == null) null else json.time("progress_at"),
                progressResumedAt = if (progress == null) null else json.time("progress_resumed_at"),
                repos = json.objects("repos").map(Repo::fromJson),
                pulls = json.objects("pulls").map(PullLink::fromJson),
                tags = json.objects("tags").mapNotNull(TagLink::fromJson),
                forge = json.objects("forge").map(RepoStatus::fromJson),
                tokens = json.objectOrNull("tokens")?.let(Tokens::fromJson),
                open = OpenLinks.fromJson(json.obj("open")),
                tasks = tasks,
                tasksAt = if (tasks.isEmpty()) null else json.time("tasks_at"),
                tasksConfirmedAt = if (tasks.isEmpty()) null else json.time("tasks_confirmed_at"),
                tasksSince = if (tasks.isEmpty()) null else json.time("tasks_since"),
                tasksRest = if (tasks.isEmpty()) TasksRest() else TasksRest.fromJson(json),
                tasksEstimates =
                    if (tasks.isEmpty()) emptyList() else json.objects("tasks_estimates").map(TasksEstimate::fromJson),
                compactedAt = json.time("compacted_at"),
                unseenSince = json.time("unseen_since"),
                seenUntil = json.time("seen_until"),
                unreadable = json.texts("unreadable"),
                status = SessionStatus.fromJson(json.obj("status")),
                work = WorkStatus.fromJson(json.obj("work")).takeUnless { it.kind == WorkKind.Unknown },
                wait = json.text("wait"),
                isStuck = json.flag("stuck"),
                isStale = json.flag("stale"),
                isArchived = json.flag("archived"),
                category = SessionCategory.fromJson(json.obj("category")),
                attention = json.objectOrNull("attention")?.let(SessionAttention::fromJson)?.takeIf { it.level.isNotEmpty() },
                switches = json.texts("switches").filter { it.isNotEmpty() }.distinct(),
                times = WorkTimes.fromJson(json),
            )
            // A newer collector may tell one that is not known here.
            return if (session.status.kind == StatusKind.Unknown) session.copy(status = SessionStatus(statusOf(session))) else session
        }
    }
}

/** The answer of `GET /sessions`. One without an ID could not be found again, and is left out. */
fun sessionsFrom(answer: JsonObject): List<Session> =
    answer.objects("sessions").map(Session::fromJson).filter { it.id.isNotEmpty() }

/** [Session.waitPr] when it waits on CI for a pull request that is not known. */
const val WAIT_ON_CI = "ci"

/** [Session.waitPr] when it waits on a run of CI that no pull request is known to hold. */
const val WAIT_ON_RUN = "run"

// The longest texts that are kept, in characters.
private const val MAX_ID = 200
private const val MAX_WORD = 100
private const val MAX_REASON = 40
private const val MAX_REPO = 300
private const val MAX_SHA = 64
