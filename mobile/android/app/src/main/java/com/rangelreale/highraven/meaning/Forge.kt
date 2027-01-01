package com.rangelreale.highraven.meaning

import java.time.Duration
import java.time.Instant
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

// What GitHub and GitLab say about a session's repositories (docs/protocol.md, "Pull requests in a
// session").

/** The checks of a pull request or of a commit, counted. */
data class Checks(
    /** "passed", "failed", "running" or "queued" */
    val state: String = "",
    val total: Int = 0,
    val passed: Int = 0,
    val failed: Int = 0,
    val running: Int = 0,
    val queued: Int = 0,
    val skipped: Int = 0,
    /** Can be fewer than [failed]. */
    val failing: List<Failing> = emptyList(),
    /** From when they were polled. Null when it is not known. */
    val etaSeconds: Int? = null,
    /** They took longer than usual when they were polled. */
    val isOverdue: Boolean = false,
    /** By how much then. 0 when it is not known. */
    val overdueSeconds: Int = 0,
    /** Without the skipped ones, while some go on. None when they are too many for a bar. */
    val jobs: List<Job> = emptyList(),
    /** In place of [jobs] when they are too many: those of GitLab. */
    val stages: List<Job> = emptyList(),
) {
    data class Failing(val name: String, val url: String)

    /** One of them, or a stage of many. What is below [state] is only of one that runs. */
    data class Job(
        val name: String = "",
        /** "passed", "failed", "running" or "queued" */
        val state: String = "",
        val startedAt: Instant? = null,
        /** The last time that it passed: 0 when it is not known. */
        val tookSeconds: Int = 0,
        /** Of a forge that tells its steps. Those of a stage are its jobs. */
        val stepsDone: Int = 0,
        val steps: Int = 0,
        /** The one that goes on. */
        val step: String = "",
    ) {
        /** How much of it is done, in percent: by the time that it took, or else by its steps. */
        fun share(now: Instant): Int = when {
            state == "passed" || state == "failed" -> 100
            state != "running" -> 0
            tookSeconds > 0 && startedAt != null -> percentOf(Duration.between(startedAt, now).seconds, tookSeconds)
            else -> percentOf(stepsDone.toLong(), steps)
        }

        fun toJson(): JsonObject = buildJsonObject {
            say("name", name)
            say("state", state)
            say("started_at", startedAt)
            say("took_seconds", tookSeconds)
            say("steps_done", stepsDone)
            say("steps", steps)
            say("step", step)
        }

        companion object {
            private fun percentOf(done: Long, total: Int): Int =
                if (total <= 0) 0 else (done.coerceIn(0, total.toLong()) * 100 / total).toInt()

            fun fromJson(json: JsonObject) = Job(
                json.text("name"),
                json.text("state"),
                json.time("started_at"),
                json.count("took_seconds"),
                json.count("steps_done"),
                json.count("steps"),
                json.text("step"),
            )
        }
    }

    /** Skipped ones have no part. */
    val counted: Long get() = passed.toLong() + failed + running + queued

    /** What a bar of them is made of. Empty when nobody said, as an older collector does not. */
    val pieces: List<Job> get() = jobs.ifEmpty { stages }

    fun toJson(): JsonObject = buildJsonObject {
        say("state", state)
        say("total", total)
        say("passed", passed)
        say("failed", failed)
        say("running", running)
        say("queued", queued)
        say("skipped", skipped)
        say(
            "failing",
            failing.map {
                buildJsonObject {
                    say("name", it.name)
                    say("url", it.url)
                }
            },
        )
        if (etaSeconds != null) put("eta_seconds", JsonPrimitive(etaSeconds))
        say("overdue", isOverdue)
        say("overdue_seconds", overdueSeconds)
        say("jobs", jobs.map { it.toJson() })
        say("stages", stages.map { it.toJson() })
    }

    companion object {
        fun fromJson(json: JsonObject) = Checks(
            state = json.text("state"),
            total = json.count("total"),
            passed = json.count("passed"),
            failed = json.count("failed"),
            running = json.count("running"),
            queued = json.count("queued"),
            skipped = json.count("skipped"),
            failing = json.objects("failing").map { Failing(it.text("name"), it.text("url")) },
            etaSeconds = if (json.longOrNull("eta_seconds") != null) json.int("eta_seconds") else null,
            isOverdue = json.flag("overdue"),
            overdueSeconds = json.count("overdue_seconds"),
            jobs = json.objects("jobs").map(Job::fromJson),
            stages = json.objects("stages").map(Job::fromJson),
        )
    }
}

/** A pull or merge request, as it was polled. */
data class PullStatus(
    val url: String = "",
    val number: Int = 0,
    val title: String = "",
    /** "open", "merged" or "closed"; empty when it was never read */
    val state: String = "",
    val isDraft: Boolean = false,
    val headBranch: String = "",
    val headSha: String = "",
    /** "approved", "changes_requested" or "review_required" */
    val review: String = "",
    /** "mergeable", "conflicting" or "unknown" */
    val mergeable: String = "",
    /** Its place in the merge queue, or 0. */
    val mergeQueue: Int = 0,
    /** Until it is merged, from [polledAt]. 0 when it is not known. */
    val mergeQueueSeconds: Int = 0,
    /** The session has commits for it that the forge does not have, so all this is of an older one. */
    val isUnpushed: Boolean = false,
    /** "no_access" */
    val status: String = "",
    val checks: Checks? = null,
    val polledAt: Instant? = null,
    /** The forge's own time, and when the collector first found it merged. */
    val mergedAt: Instant? = null,
    val mergeSeenAt: Instant? = null,
) {
    val isOpen: Boolean get() = state == "open"

    fun toJson(): JsonObject = buildJsonObject {
        say("url", url)
        say("number", number)
        say("title", title)
        say("state", state)
        say("merged_at", mergedAt)
        say("merge_seen_at", mergeSeenAt)
        say("draft", isDraft)
        say("head_branch", headBranch)
        say("head_sha", headSha)
        say("review", review)
        say("mergeable", mergeable)
        say("merge_queue", mergeQueue)
        say("merge_queue_seconds", mergeQueueSeconds)
        say("unpushed", isUnpushed)
        say("status", status)
        if (checks != null) put("checks", checks.toJson())
        say("polled_at", polledAt)
    }

    companion object {
        fun fromJson(json: JsonObject) = PullStatus(
            url = json.text("url"),
            number = json.int("number"),
            title = json.text("title"),
            state = json.text("state"),
            isDraft = json.flag("draft"),
            headBranch = json.text("head_branch"),
            headSha = json.text("head_sha"),
            review = json.text("review"),
            mergeable = json.text("mergeable"),
            mergeQueue = json.count("merge_queue"),
            mergeQueueSeconds = json.count("merge_queue_seconds"),
            isUnpushed = json.flag("unpushed"),
            status = json.text("status"),
            checks = json.checks(),
            polledAt = json.time("polled_at"),
            mergedAt = json.time("merged_at"),
            mergeSeenAt = json.time("merge_seen_at"),
        )
    }
}

/** The head commit of a repository whose branch has no pull request. */
data class CommitStatus(
    val sha: String = "",
    /** Its failure is the branch's, not the session's. */
    val isOnDefaultBranch: Boolean = false,
    val checks: Checks? = null,
    /** "not_pushed" or "no_access" */
    val status: String = "",
    val polledAt: Instant? = null,
) {
    fun toJson(): JsonObject = buildJsonObject {
        say("sha", sha)
        say("default", isOnDefaultBranch)
        if (checks != null) put("checks", checks.toJson())
        say("status", status)
        say("polled_at", polledAt)
    }

    companion object {
        fun fromJson(json: JsonObject) = CommitStatus(
            json.text("sha"),
            json.flag("default"),
            json.checks(),
            json.text("status"),
            json.time("polled_at"),
        )
    }
}

/** A tag that the session pushed, with the checks of the commit that it names. */
data class TagStatus(
    val name: String = "",
    /** Its page on the forge. */
    val url: String = "",
    /** Empty until the forge has said. */
    val sha: String = "",
    val checks: Checks? = null,
    /** "not_pushed" or "no_access" */
    val status: String = "",
    val polledAt: Instant? = null,
) {
    fun toJson(): JsonObject = buildJsonObject {
        say("name", name)
        say("url", url)
        say("sha", sha)
        if (checks != null) put("checks", checks.toJson())
        say("status", status)
        say("polled_at", polledAt)
    }

    companion object {
        fun fromJson(json: JsonObject) = TagStatus(
            json.text("name"),
            json.text("url"),
            json.text("sha"),
            json.checks(),
            json.text("status"),
            json.time("polled_at"),
        )
    }
}

/**
 * One of a session's repositories, found by [dir] and [repo]. One without a [dir] holds the pull
 * requests and tags of a repository that the session does not work in.
 */
data class RepoStatus(
    val dir: String = "",
    val repo: String = "",
    /** "token_failing", "no_access" or "not_pushed" */
    val status: String = "",
    /** Open ones first, then the newest. */
    val pulls: List<PullStatus> = emptyList(),
    val commit: CommitStatus? = null,
    /** The newest first. */
    val tags: List<TagStatus> = emptyList(),
) {
    fun toJson(): JsonObject = buildJsonObject {
        say("dir", dir)
        say("repo", repo)
        say("status", status)
        say("pulls", pulls.map { it.toJson() })
        if (commit != null) put("commit", commit.toJson())
        say("tags", tags.map { it.toJson() })
    }

    companion object {
        fun fromJson(json: JsonObject) = RepoStatus(
            json.text("dir"),
            json.text("repo"),
            json.text("status"),
            json.objects("pulls").map(PullStatus::fromJson),
            json.objectOrNull("commit")?.let(CommitStatus::fromJson),
            json.objects("tags").map(TagStatus::fromJson),
        )
    }
}

/**
 * Whether a check failed that is the session's: not one of a pull request that is over, nor of a
 * commit on the default branch.
 */
val List<RepoStatus>.hasFailingChecks: Boolean
    get() = any { repo ->
        (repo.commit != null && !repo.commit.isOnDefaultBranch && repo.commit.checks.hasFailed) ||
            repo.pulls.any { it.isOpen && it.checks.hasFailed } ||
            repo.tags.any { it.checks.hasFailed }
    }

internal val Checks?.hasFailed: Boolean get() = this != null && failed > 0

/** They go on, or have yet to start. */
val Checks.isRunning: Boolean get() = running + queued > 0

/**
 * A token for GitHub or GitLab that the collector cannot use now, so that what the sessions show of
 * its repositories is old.
 */
data class ForgeTrouble(
    val host: String,
    /** "github" or "gitlab" */
    val kind: String,
    /** None for the host's fallback. */
    val owners: List<String>,
    /** "rejected" or "rate_limited" */
    val trouble: String,
    /** When the collector tries it again. */
    val until: Instant?,
) {
    /** The same for as long as it is the same trouble: each new try changes [until]. */
    val key: String get() = listOf(host, kind, owners.joinToString(","), trouble).joinToString(" ")

    companion object {
        /** The collector's token is not taken any more, so only a new one helps. */
        const val REJECTED = "rejected"
        const val RATE_LIMITED = "rate_limited"

        fun fromJson(json: JsonObject) = ForgeTrouble(
            json.text("host"),
            json.text("kind"),
            json.texts("owners"),
            json.text("trouble"),
            json.time("until"),
        )
    }
}

/** The answer of `GET /forges`, and what the stream's `forges` has. */
fun forgeTroublesFrom(answer: JsonObject): List<ForgeTrouble> = answer.objects("troubles").map(ForgeTrouble::fromJson)

private fun JsonObject.count(key: String): Int = int(key).coerceAtLeast(0)

private fun JsonObject.checks(): Checks? = objectOrNull("checks")?.let(Checks::fromJson)
