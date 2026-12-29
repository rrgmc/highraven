package com.rangelreale.highraven.meaning

import java.time.Duration
import java.time.Instant
import java.time.ZoneId
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

// How much of each account's plan is used (docs/protocol.md, "Account usage"), as the desktop has it
// in src/protocol/Usage.cpp and src/ui/data/UsageModel.cpp.

/** How much of one limit of a plan is used. */
data class UsageLimit(
    /** How long it lasts, or 0 when only its [name] is known. */
    val minutes: Int,
    /** The agent's own, for one of no known length. */
    val name: String,
    /** The model that it is for, or empty for one that counts everything. */
    val scope: String,
    /** In percent. Null when it could not be read, which is not 0. */
    val used: Int?,
    val resetsAt: Instant?,
) {
    fun hasStartedAgain(now: Instant): Boolean = resetsAt != null && resetsAt <= now

    /** What was used before it started again is never shown. */
    fun usedAt(now: Instant): Int? = used.takeUnless { hasStartedAgain(now) }

    internal fun toJson() = buildJsonObject {
        say("minutes", minutes)
        say("name", name)
        say("scope", scope)
        if (used != null) put("used", JsonPrimitive(used)) // 0 says something here
        say("resets_at", resetsAt)
    }

    companion object {
        private const val MOST_MINUTES = 366 * 24 * 60L
        private const val MOST_TEXT = 64

        /** Null for one that makes no sense here, which can be of a newer collector. */
        internal fun fromJson(json: JsonObject): UsageLimit? {
            fun shortText(key: String): String? =
                if (key !in json) "" else (json[key] as? JsonPrimitive)?.takeIf { it.isString && it.content.length <= MOST_TEXT }?.content

            fun isWrong(key: String, range: LongRange) = key in json && json.longOrNull(key).let { it == null || it !in range }
            val name = shortText("name") ?: return null
            val scope = shortText("scope") ?: return null
            val resetsAt = json.time("resets_at")
            if (isWrong("minutes", 1..MOST_MINUTES) || isWrong("used", 0..100L)) return null
            if ("minutes" !in json && name.isEmpty() || "resets_at" in json && resetsAt == null) return null
            val minutes = json.int("minutes")
            return UsageLimit(minutes, if (minutes > 0) "" else name, scope, json.longOrNull("used")?.toInt(), resetsAt)
        }
    }
}

/** Why there are no limits. */
enum class UsageTrouble(override val wire: String) : Named {
    /** Such as with an API key. */
    NoPlan("no_plan"),

    /** An answer in another form than is known. */
    Unreadable("unreadable"),
    NoAnswer("no_answer"),
}

/** What an agent said once of one account's plan. */
data class UsageReading(
    val agent: String,
    val accountId: String,
    /** Where it is signed in: "~/.claude-work". */
    val accountPlace: String,
    /** The one that read it. */
    val machine: String,
    val takenAt: Instant?,
    val limits: List<UsageLimit>,
    /** Null while there are [limits]. */
    val trouble: UsageTrouble?,
) {
    /** Too long ago to rely on. */
    fun isOldAt(now: Instant): Boolean = takenAt == null || Duration.between(takenAt, now) > OLD

    fun toJson(): JsonObject = buildJsonObject {
        say("agent", agent)
        say("account_id", accountId)
        say("account_place", accountPlace)
        say("machine", machine)
        say("taken_at", takenAt)
        if (trouble == null) say("limits", limits.map { it.toJson() }) else say("trouble", trouble.wire)
    }

    companion object {
        private val OLD = Duration.ofMinutes(30)
        private const val MOST_LIMITS = 20

        fun fromJson(json: JsonObject): UsageReading {
            val trouble = json.text("trouble").ifEmpty { null }?.let { named<UsageTrouble>(it) ?: UsageTrouble.NoAnswer }
            val limits = if (trouble == null) json.objects("limits").mapNotNull(UsageLimit::fromJson).take(MOST_LIMITS) else emptyList()
            return UsageReading(
                json.text("agent"),
                json.text("account_id"),
                json.text("account_place"),
                json.text("machine"),
                json.time("taken_at"),
                limits,
                trouble ?: UsageTrouble.NoAnswer.takeIf { limits.isEmpty() },
            )
        }
    }
}

/** The answer of `GET /usage`, and what the stream's `usage` has. */
fun usageFrom(answer: JsonObject): List<UsageReading> = answer.objects("usage").map(UsageReading::fromJson)

enum class UsageOrder(override val wire: String) : Named {
    Fullest("fullest"),
    Name("name"),
}

/** The settings of a view of the account usage: those of the desktop's panel. */
data class UsageSettings(
    /** Only its account and its agent count: a limit is of no session. */
    val filter: SessionFilter = SessionFilter(),
    val order: UsageOrder = UsageOrder.Fullest,
    /** Whether the limits of single models show. */
    val modelLimits: Boolean = true,
    /** As it was read. What only a newer version knows of it is written back. */
    val stored: JsonObject = NoJson,
) {
    fun toJson(): JsonObject {
        val written = buildJsonObject {
            filter.toJson(stored.obj("filter")).let { if (it.isNotEmpty()) put("filter", it) }
            if (order != UsageOrder.Fullest) say("order", order.wire)
            if (!modelLimits) put("model_limits", JsonPrimitive(false))
        }
        return JsonObject(stored - setOf("filter", "order", "model_limits") + written)
    }

    companion object {
        fun fromJson(json: JsonObject) = UsageSettings(
            SessionFilter.fromJson(json.obj("filter")).let { SessionFilter(account = it.account, agent = it.agent) },
            named<UsageOrder>(json.text("order")) ?: UsageOrder.Fullest,
            json.flagOrNull("model_limits") ?: true,
            json,
        )
    }
}

/** An account with its limits, as a view shows it. */
data class AccountUsage(
    val key: String,
    /** The account's name, or where it is. */
    val title: String,
    val agent: String,
    /** How many it has that neither ended nor are archived. */
    val sessions: Int,
    val takenAt: Instant?,
    val isOld: Boolean,
    val limits: List<UsageLimit>,
    /** Why there are no limits. */
    val trouble: UsageTrouble?,
)

/** The accounts of all readings, in the order of the view. */
fun usageOf(readings: List<UsageReading>, sessions: Collection<Session>, settings: UsageSettings, now: Instant): List<AccountUsage> {
    val byAccount = sessions.groupBy { it.agent to it.accountId }
    return readings.mapNotNull { reading ->
        val own = byAccount[reading.agent to reading.accountId].orEmpty()
        val name = own.lastOrNull { it.account.isNotEmpty() }?.account.orEmpty()
        if (!settings.filter.agent.matches(reading.agent) || !settings.filter.account.matches(name)) return@mapNotNull null
        // An agent can have no others, and its account would then say nothing.
        val hasWhole = reading.limits.any { it.scope.isEmpty() }
        AccountUsage(
            "${reading.agent} ${reading.accountId}",
            name.ifEmpty { listOf(reading.accountPlace, reading.machine).filter { it.isNotEmpty() }.joinToString(" · ") },
            reading.agent,
            own.count { it.state != SessionState.Ended && !it.isArchived },
            reading.takenAt,
            reading.isOldAt(now),
            reading.limits.filter { settings.modelLimits || !hasWhole || it.scope.isEmpty() },
            reading.trouble,
        )
    }.sortedWith(
        // Only what is known counts.
        compareByDescending<AccountUsage> { account ->
            if (settings.order == UsageOrder.Fullest) account.limits.maxOfOrNull { it.usedAt(now) ?: -1 } ?: -1 else 0
        }.thenBy(String.CASE_INSENSITIVE_ORDER) { it.title }.thenBy { it.key },
    )
}

/** Of the texts of a limit, what a line has beside the number and the bar. */
fun Texts.usageDetail(limit: UsageLimit, now: Instant, zone: ZoneId): String = when {
    limit.hasStartedAgain(now) -> {
        val isToday = limit.resetsAt?.atZone(zone)?.toLocalDate() == now.atZone(zone).toLocalDate()
        "started again ${if (isToday) "at" else "on"} ${moment(limit.resetsAt, now, zone)}, not read since"
    }
    limit.used == null -> "unknown"
    limit.resetsAt == null -> ""
    else -> startsAgain(limit.resetsAt, now, zone)
}

/** "24% used, starts again on Sat 15:00" */
fun Texts.usage(limit: UsageLimit, now: Instant, zone: ZoneId): String =
    listOfNotNull(limit.usedAt(now)?.let { "$it% used" }, usageDetail(limit, now, zone).ifEmpty { null }).joinToString(", ")

/** "5 hours", "Week · Fable" */
fun Texts.usageLimit(limit: UsageLimit): String {
    fun several(count: Int, one: String, many: String) = if (count == 1) one else "$count $many"
    val minutes = limit.minutes
    val name = when {
        minutes <= 0 -> limit.name
        minutes % WEEK == 0 -> several(minutes / WEEK, "Week", "weeks")
        minutes % DAY == 0 -> several(minutes / DAY, "Day", "days")
        minutes % HOUR == 0 -> several(minutes / HOUR, "Hour", "hours")
        else -> "$minutes min"
    }
    return if (limit.scope.isEmpty()) name else "$name · ${limit.scope}"
}

/** "read just now", "read 4 min ago" */
fun Texts.readAgo(then: Instant?, now: Instant): String =
    when {
        then == null -> ""
        Duration.between(then, now) < Duration.ofMinutes(1) -> "read just now"
        else -> "read ${age(then, now)} ago"
    }

fun Texts.usageTrouble(trouble: UsageTrouble, agent: String): String = when (trouble) {
    UsageTrouble.NoPlan -> "No plan with limits"
    UsageTrouble.Unreadable -> "${agent(agent)}'s answer cannot be read"
    UsageTrouble.NoAnswer -> "No answer"
}

private fun startsAgain(time: Instant, now: Instant, zone: ZoneId): String =
    if (time.atZone(zone).toLocalDate() == now.atZone(zone).toLocalDate()) {
        "starts again at ${Texts.clock(time, zone)}, in ${Texts.duration(Duration.between(now, time).seconds)}"
    } else {
        "starts again on ${Texts.momentAhead(time, now, zone)}"
    }

private const val HOUR = 60
private const val DAY = 24 * HOUR
private const val WEEK = 7 * DAY
