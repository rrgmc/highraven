package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.notices.NoticeText
import java.time.Duration
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import java.time.temporal.ChronoUnit

/**
 * How the app writes what the collector says: short, and as the desktop does. In English, whatever
 * the language of the system, so nothing here comes from a formatter that asks for it.
 */
object Texts {
    const val UNCATEGORIZED = "Uncategorized"
    const val ALL_SESSIONS = "All sessions"

    /** The status of an archived session. */
    const val HIDDEN = "Hidden"

    /** The badge after the title of a session with news. */
    const val NEW_BADGE = "New"

    /** The same, as a screen reader says it. */
    const val UNSEEN = "New since you last looked"

    /** Between what is new in a timeline and what I have seen. */
    const val LOOKED_HERE = "You last looked here"
    private const val MAY_NEED_YOU = "May need you"
    private const val NEEDS_APPROVAL = "Needs approval"

    /** "shop" of "example/shop". Who owns a project says little, and takes much of a line. */
    fun project(name: String): String = name.trimEnd('/').substringAfterLast('/').ifEmpty { name }

    fun state(state: SessionState): String = when (state) {
        SessionState.Idle -> "Idle"
        SessionState.Working -> "Working"
        SessionState.NeedsInput -> "Needs you"
        SessionState.Background -> "Background"
        SessionState.Finished -> "Finished"
        SessionState.Error -> "Failed"
        SessionState.Ended -> "Ended"
        SessionState.Unknown -> "Unknown"
    }

    /** The state that its agent reported, that it is a guess, or that it waits for an approval. */
    fun state(session: Session): String = when {
        session.mayNeedInput -> MAY_NEED_YOU
        session.needsApproval -> NEEDS_APPROVAL
        else -> state(session.state)
    }

    fun state(entry: Activity): String =
        if (entry.isInferred && entry.state == SessionState.NeedsInput) MAY_NEED_YOU else state(entry.state)

    fun status(kind: StatusKind): String = when (kind) {
        StatusKind.NeedsYou -> state(SessionState.NeedsInput)
        StatusKind.Failed -> state(SessionState.Error)
        StatusKind.Working -> state(SessionState.Working)
        StatusKind.Background -> state(SessionState.Background)
        StatusKind.Waiting -> "Waiting"
        StatusKind.Finished -> state(SessionState.Finished)
        StatusKind.Idle -> state(SessionState.Idle)
        StatusKind.SetAside -> "Set aside"
        StatusKind.Ended -> state(SessionState.Ended)
        StatusKind.Unknown -> state(SessionState.Unknown)
    }

    /** A value of a filter's status. One that only a newer version knows is written as it is. */
    fun statusValue(value: String): String =
        if (value == SessionFilter.NEEDS_APPROVAL) NEEDS_APPROVAL else named<StatusKind>(value)?.let { status(it) } ?: value

    /** The status, that it is a guess, or that it waits for an approval. */
    fun badge(session: Session): String =
        if (session.status.kind == StatusKind.NeedsYou) state(session) else status(session.status.kind)

    /** What its work waits for: "#8: conflict", "cart: not pushed". Empty when its name says it all. */
    fun reason(work: WorkStatus): String {
        val what = if (work.pull.isEmpty()) work.tag.ifEmpty { work.branch } else pullNumber(work.pull)
        val why = when (work.reason) {
            WorkReason.None -> ""
            WorkReason.ChecksFailed -> "a check failed"
            WorkReason.Conflict -> "conflict"
            WorkReason.ChangesRequested -> "changes requested"
            WorkReason.NoPull -> "no pull request"
            WorkReason.NotPushed -> "not pushed"
        }
        return listOf(what, why).filter { it.isNotEmpty() }.joinToString(": ")
    }

    /** A tag or a branch as a badge has it: "v1.2.0" of "cli/v1.2.0", and never long. */
    fun shortRef(name: String): String {
        val last = name.substringAfterLast('/')
        return if (last.length <= 20) last else last.take(19) + "…"
    }

    /** What goes on in the background: "2 subagents, waits on CI". Empty when nothing does. */
    fun background(subagents: Int, waitPr: String, background: Boolean): String = buildList {
        if (subagents > 0) add(if (subagents == 1) "1 subagent" else "$subagents subagents")
        if (background) add("a background task")
        when (waitPr) {
            "" -> {}
            WAIT_ON_CI, WAIT_ON_RUN -> add("waits on CI")
            else -> add("waits on CI of ${pullNumber(waitPr)}")
        }
    }.joinToString(", ")

    /** What happened, in a few words: "Started", "was working". */
    fun activity(entry: Activity, zone: ZoneId): String = when (entry.kind) {
        ActivityKind.Need -> need(entry, zone)
        ActivityKind.Steps -> steps(entry.steps)
        ActivityKind.Pull -> pullRequest(entry.pull)
        ActivityKind.Tag -> "Pushed the tag ${entry.tag}"
        ActivityKind.Compact -> "The context was compacted"
        ActivityKind.Start -> when (entry.detail) {
            "resume" -> "Resumed"
            "clear" -> "Started after a clear"
            else -> "Started"
        }
        ActivityKind.End -> "Ended"
        ActivityKind.Stuck -> "Possibly stuck"
        ActivityKind.Summary -> if (entry.summarySource == SummarySource.Manual) "Summary, on request" else "Summary"
        ActivityKind.Notice -> when (entry.detail) {
            "needs_input" -> if (entry.reason == Needs.APPROVAL) "Notified: needs approval" else "Notified: needs input"
            "may_need_input" -> "Notified: may need input"
            "error" -> "Notified: error"
            "stuck" -> "Notified: possibly stuck"
            "ci_failed" -> "Notified: CI failed"
            "pr_merged" -> "Notified: merged"
            "turn_finished" -> "Notified: turn finished"
            else -> "Notified"
        }
        ActivityKind.State -> activityReason(entry).ifEmpty { entry.from?.let { "was ${lowerCase(state(it))}" }.orEmpty() }
    }

    /** "Asked: Which one?", "Asked for approval: Bash", "Failed: The model's server failed" */
    private fun need(entry: Activity, zone: ZoneId): String {
        if (entry.failure != null) {
            // As it was then, so a limit says when it is over.
            val why = failure(entry.failure, entry.time.orOldest(), zone)
            return if (why.isEmpty()) "Failed" else "Failed: $why"
        }
        val asked = asked(entry.reason, entry.question)
        if (asked.isNotEmpty()) return "Asked: $asked"
        val what = if (entry.reason == Needs.APPROVAL) "Asked for approval" else "Asked for an answer"
        return if (entry.tool.isEmpty()) what else "$what: ${entry.tool}"
    }

    /** "Finished: Draw it", "Finished 2 steps: Draw it, Test it" */
    fun steps(steps: List<String>): String =
        if (steps.size == 1) "Finished: ${steps.first()}" else "Finished ${steps.size} steps: ${steps.joinToString(", ")}"

    /** "Pull request example/shop#8" */
    private fun pullRequest(url: String): String {
        if (!mayOpen(LinkKind.PullRequest, url)) return "Pull request"
        val path = url.substringAfter("://").substringAfter('/')
        val repo = path.substringBeforeLast('/').removeSuffix("/pull").removeSuffix("/-/merge_requests")
        return "Pull request $repo${pullNumber(url)}"
    }

    /** "waited 26 s" */
    fun waited(seconds: Long): String = "waited ${silence(seconds)}"

    /** "2 turns, waited for you once". Empty without any. */
    fun turnsOfDay(turns: Int, waits: Int): String {
        if (turns <= 0) return ""
        val text = if (turns == 1) "1 turn" else "$turns turns"
        return when {
            waits <= 0 -> text
            waits == 1 -> "$text, waited for you once"
            else -> "$text, waited for you $waits times"
        }
    }

    /** Of a change of state, what there is to say besides the two states: "waits on CI". Mostly empty. */
    fun activityReason(entry: Activity): String = when (entry.detail) {
        "cap" -> "gave up waiting on CI"
        "merged" -> "the wait on CI is over: merged"
        "closed" -> "the wait on CI is over: closed"
        "failed" -> "the wait on CI is over: a check failed"
        "conflict" -> "the wait on CI is over: a conflict"
        "changes_requested" -> "the wait on CI is over: changes requested"
        "quiet" -> "its work in the background went quiet"
        else -> background(entry.subagents, entry.waitPr, entry.background).ifEmpty {
            when {
                entry.from != entry.state -> ""
                // It was a guess until the agent said so itself.
                entry.state == SessionState.NeedsInput -> "it says so now"
                // The same state again: it moved after being possibly stuck.
                else -> "going on"
            }
        }
    }

    /** What a line of the activity says beside its title: "Finished after 2 min". */
    fun feed(row: Feed.Row.Entry, zone: ZoneId): String {
        val entry = row.entry
        val isWait = entry.kind == ActivityKind.Need || entry.kind == ActivityKind.State
        if (isWait && row.waited != null) return "Waited ${silence(row.waited)}"
        return when (entry.kind) {
            ActivityKind.Need -> when {
                entry.failure != null -> state(SessionState.Error)
                entry.isInferred -> state(entry)
                entry.reason == Needs.APPROVAL -> NEEDS_APPROVAL
                else -> state(SessionState.NeedsInput)
            }
            ActivityKind.Steps -> if (entry.steps.size == 1) "Finished a step" else "Finished ${entry.steps.size} steps"
            ActivityKind.Notice -> NoticeText.state(entry.detail, entry.reason)
            ActivityKind.State -> when {
                row.times > 1 -> "Finished ${row.times} times"
                row.worked != null -> "${state(entry)} after ${silence(row.worked)}"
                else -> state(entry)
            }
            else -> activity(entry, zone)
        }
    }

    /** What a session asks: its question, or that it has a plan to approve. Empty for any other wait. */
    fun asked(reason: String, question: String): String =
        if (question.isEmpty() && reason == Needs.PLAN) "Plan to approve" else question

    /** Why the last turn of a session failed. Empty when it did not, and when nothing is known of it. */
    fun failure(session: Session, now: Instant, zone: ZoneId): String =
        if (session.state == SessionState.Error) session.failure?.let { failure(it, now, zone) }.orEmpty() else ""

    /** "5-hour limit, resets at 07:00", and "5-hour limit, over since 07:00" afterwards. */
    fun failure(failure: Failure, now: Instant, zone: ZoneId): String = when (failure.reason) {
        Failure.LIMIT -> limit(failure, now, zone)
        "too_many" -> "Too many requests at once"
        "sign_in" -> "Its sign-in does not work"
        "billing" -> "Trouble with the payment"
        "server" -> "The model's server failed"
        "model" -> "The model is not available"
        "too_long" -> "The reply was too long"
        "refused" -> "The request was refused"
        "max_steps" -> "It reached its limit of steps"
        "max_tokens" -> "It reached its limit of tokens"
        else -> ""
    }

    private fun limit(failure: Failure, now: Instant, zone: ZoneId): String {
        val name = when (failure.limit) {
            "five_hours" -> "5-hour limit"
            "week" -> "Weekly limit"
            "model_week" -> "Weekly limit of the model"
            else -> "Usage limit"
        }
        val until = failure.until ?: return name
        if (until <= now) return "$name, over since ${moment(until, now, zone)}"
        val day = until.atZone(zone).toLocalDate()
        val on = if (day == now.atZone(zone).toLocalDate()) "" else "on ${shortDay(day)} "
        return "$name, resets ${on}at ${clock(until, zone)}"
    }

    /** "Claude Code" */
    fun agent(agent: String): String = when (agent) {
        "claude" -> "Claude Code"
        "gemini" -> "Gemini CLI"
        else -> agent.take(1).uppercase() + agent.drop(1)
    }

    /** "Claude": the agent's own app or page. */
    fun app(agent: String): String = if (agent == "claude") "Claude" else agent(agent)

    /** "claude-opus-5-6, medium effort". Empty when the model is not known. */
    fun model(tokens: Tokens): String =
        if (tokens.model.isEmpty() || tokens.effort.isEmpty()) tokens.model else "${tokens.model}, ${tokens.effort} effort"

    /**
     * Until when the cache is warm, or what the next prompt costs since it went cold. Empty when that is not
     * known, while a turn uses it, and once the session has ended.
     */
    fun cache(session: Session, now: Instant, zone: ZoneId): String {
        val cache = session.cache
        if (cache == null || session.state == SessionState.Working || session.state == SessionState.Ended) return ""
        val until = moment(cache.until, now, zone)
        if (now < cache.until) return "The cache stays warm until $until."
        val cold = "The cache went cold at $until."
        return if (cache.tokens == 0L) cold else "$cold The next prompt writes about ${tokens(cache.tokens)} tokens to it again."
    }

    /** Which token does not work, what that means and when it is tried again, in sentences. */
    fun forgeTrouble(trouble: ForgeTrouble, now: Instant, zone: ZoneId): String {
        val host = trouble.host
        val owners = trouble.owners.joinToString(", ")
        // The time can be over while the collector is asking.
        val until = trouble.until?.takeIf { it > now }?.let { moment(it, now, zone) }
        if (trouble.trouble == ForgeTrouble.RATE_LIMITED) {
            val about = if (owners.isEmpty()) "" else " about $owners"
            val end = if (until == null) "" else " until $until"
            return "$host takes no more questions$about for now. Its pull requests and checks can be out of date$end."
        }
        val what = when {
            trouble.trouble == ForgeTrouble.REJECTED -> "$host rejects the collector's token" + if (owners.isEmpty()) "." else " for $owners."
            // From a newer collector.
            owners.isEmpty() -> "The collector's token for $host does not work."
            else -> "The collector's token for $host, $owners, does not work."
        }
        val next = if (until == null) "" else " Next try: $until."
        return "$what Its pull requests and checks are out of date.$next"
    }

    /** Of tokens: "870", "9.5k", "252k", "1.3M". Cut, never rounded up. */
    fun tokens(count: Long): String = when {
        count < 1_000 -> "$count"
        count < 10_000 -> oneDecimal(count, 1_000) + "k"
        count < 1_000_000 -> "${count / 1_000}k"
        count < 10_000_000 -> oneDecimal(count, 1_000_000) + "M"
        else -> "${count / 1_000_000}M"
    }

    fun percent(part: Long, all: Long): String = "${if (all > 0) (part * 100 / all).coerceIn(0, 100) else 0}%"

    /** How long ago: "now", "3 min", "2 h", "5 d". Empty when [then] is not known. */
    fun age(then: Instant?, now: Instant): String {
        if (then == null) return ""
        // A little in the future is another computer's clock, and reads as now.
        val seconds = Duration.between(then, now).toMillis() / 1_000
        return when {
            seconds < MINUTE -> "now"
            seconds < HOUR -> "${seconds / MINUTE} min"
            seconds < 2 * DAY -> "${seconds / HOUR} h"
            else -> "${seconds / DAY} d"
        }
    }

    /**
     * When a notice came: how long ago, and from 6 hours on the time of day, since several in a row would say
     * the same then.
     */
    fun noticeTime(then: Instant?, now: Instant, zone: ZoneId): String =
        if (then == null || Duration.between(then, now) < Duration.ofHours(6)) age(then, now) else clock(then, zone)

    /** "0 min", "45 min", "1 h 5 min" */
    fun duration(seconds: Long): String {
        val minutes = seconds.coerceAtLeast(0) / MINUTE
        return when {
            minutes < 60 -> "$minutes min"
            minutes % 60 == 0L -> "${minutes / 60} h"
            else -> "${minutes / 60} h ${minutes % 60} min"
        }
    }

    /** The same, with short ones in seconds: "20 s". */
    fun silence(seconds: Long): String = if (seconds < 2 * MINUTE) "$seconds s" else duration(seconds)

    /**
     * Until the checks, or the work that a session reported, end: "<1 min", "~3 min", "~1 h 5 min". Below 0 they are
     * overdue by so much: "+5 min". "overdue" for 0, when nobody knows by how much.
     */
    fun checksLeft(seconds: Long): String = when {
        seconds < 0 -> "+${duration(MINUTE - 1 - seconds)}"
        seconds == 0L -> "overdue"
        seconds < MINUTE -> "<1 min"
        else -> "~${duration(seconds + MINUTE - 1)}"
    }

    /** An overdue time in full: "overdue by 5 min", or "overdue". */
    fun overdue(seconds: Long): String = if (seconds < 0) "overdue by ${duration(MINUTE - 1 - seconds)}" else "overdue"

    /** Rough, for a guess: "~20–60 min", "~40 min–3 h", "~1–3 h", or "<60 min" from less than a minute. */
    fun rangeLeft(least: Long, most: Long): String {
        // The longer, the rounder: the least down, and the most up.
        fun stepOf(minutes: Long) = if (minutes < 10) 1 else if (minutes < 60) 5 else 10
        val from = (least.coerceAtLeast(0) / MINUTE).let { it - it % stepOf(it) }
        val isInHours = most > 2 * HOUR
        val to = if (isInHours) {
            (most + HOUR - 1) / HOUR
        } else {
            ((most + MINUTE - 1) / MINUTE).let { (it + stepOf(it) - 1) / stepOf(it) * stepOf(it) }
        }
        val until = if (isInHours) "$to h" else "$to min"
        return when {
            from == 0L -> "<$until"
            !isInHours -> if (from >= to) "~$until" else "~$from–$until"
            from < 60 -> "~$from min–$until"
            else -> if (from / 60 >= to) "~$until" else "~${from / 60}–$until"
        }
    }

    /** The least that it takes, as more may follow: ">3 min". */
    fun leastLeft(seconds: Long): String = if (seconds < MINUTE) checksLeft(seconds) else ">${duration(seconds)}"

    /** Of the work that follows a wait whose end nobody knows: "∞ + 3 min". */
    fun waitLeft(seconds: Long): String = "∞ + ${checksLeft(seconds).removePrefix("~")}"

    /** Of a filter: "last 24 h". */
    fun maxAge(age: Duration): String {
        val seconds = age.seconds
        return when {
            seconds <= 0 -> "any time"
            seconds % DAY == 0L && seconds > DAY -> "last ${seconds / DAY} d"
            seconds % HOUR == 0L -> "last ${seconds / HOUR} h"
            else -> "last ${(seconds / MINUTE).coerceAtLeast(1)} min"
        }
    }

    /** The time of day in [zone]: "14:32". Empty when it is not known. */
    fun clock(time: Instant?, zone: ZoneId): String {
        val local = time?.atZone(zone) ?: return ""
        return twoDigits(local.hour) + ":" + twoDigits(local.minute)
    }

    /** The same, with its day when that is another one than today: "Sep 7 10:00". */
    fun moment(time: Instant?, now: Instant, zone: ZoneId): String {
        val day = time?.atZone(zone)?.toLocalDate() ?: return ""
        if (day == now.atZone(zone).toLocalDate()) return clock(time, zone)
        return "${shortDay(day)} ${clock(time, zone)}"
    }

    /** The same of a time to come, with its weekday while that says which day: "Sat 15:00". */
    fun momentAhead(time: Instant, now: Instant, zone: ZoneId): String {
        val local = time.atZone(zone)
        val days = ChronoUnit.DAYS.between(now.atZone(zone).toLocalDate(), local.toLocalDate())
        // Seven days ahead has the name of today.
        return if (days in 1..6) "${Days[local.dayOfWeek.value - 1].take(3)} ${clock(time, zone)}" else moment(time, now, zone)
    }

    /** The same with the time of the oldest news: "New since you last looked (news from 14:02)". */
    fun unseen(since: Instant?, now: Instant, zone: ZoneId): String = "$UNSEEN (news from ${moment(since, now, zone)})"

    /** "Sep 7" */
    fun shortDay(day: LocalDate): String = "${ShortMonths[day.monthValue - 1]} ${day.dayOfMonth}"

    /** A heading: "Today", "Yesterday", "Monday, December 14". */
    fun day(day: LocalDate, today: LocalDate): String {
        if (day == today) return "Today"
        if (day.plusDays(1) == today) return "Yesterday"
        val name = "${Days[day.dayOfWeek.value - 1]}, ${Months[day.monthValue - 1]} ${day.dayOfMonth}"
        return if (day.year == today.year) name else "$name, ${day.year}"
    }

    /** The name of a level by its ID, where "" is the default one. One that is not in the list goes by its ID. */
    fun level(choices: AttentionChoices, id: String): String {
        val known = choices.levels.find { if (id.isEmpty()) it.isDefault else it.id == id }
        return known?.name.orEmpty().ifEmpty { if (id.isEmpty()) "(no level)" else asWords(id) }
    }

    fun switchName(choices: AttentionChoices, id: String): String =
        choices.switchOf(id)?.name.orEmpty().ifEmpty { asWords(id) }

    /** "On Hold for 12 days: waits for the design team" */
    fun attention(choices: AttentionChoices, attention: SessionAttention, now: Instant): String {
        val level = listOf(level(choices, attention.level), lasting(attention.since, now)).filter { it.isNotEmpty() }
        return listOf(level.joinToString(" "), attention.note).filter { it.isNotEmpty() }.joinToString(": ")
    }

    /** "since just now", "for 1 hour", "for 12 days". Empty when [since] is not known. */
    fun lasting(since: Instant?, now: Instant): String {
        if (since == null) return ""
        // A little in the future is another computer's clock.
        val seconds = Duration.between(since, now).seconds
        fun of(count: Long, unit: String) = "for $count $unit${if (count == 1L) "" else "s"}"
        return when {
            seconds < MINUTE -> "since just now"
            seconds < HOUR -> of(seconds / MINUTE, "minute")
            seconds < DAY -> of(seconds / HOUR, "hour")
            else -> of(seconds / DAY, "day")
        }
    }

    /** What a view of the hours counts, as the beginning of "Working, of all sessions together". */
    fun counted(count: HoursCount): String = buildList {
        add(if (count.waiting) "Working and waiting for my answer" else "Working")
        if (count.waiting && !count.longestWait.isZero) add("a wait for ${duration(count.longestWait.seconds)} at most")
        if (!count.background) add("not while only subagents or its own tasks run")
    }.joinToString(", ", postfix = ",")

    private const val MINUTE = 60L
    private const val HOUR = 60 * MINUTE
    private const val DAY = 24 * HOUR

    private val Days = listOf("Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday")
    private val Months = listOf(
        "January", "February", "March", "April", "May", "June", "July", "August", "September", "October",
        "November", "December",
    )
    private val ShortMonths =
        listOf("Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec")

    // Kotlin's own does not ask the system for its language.
    private fun lowerCase(text: String) = text.lowercase()

    /** "later_on" as "Later on" */
    private fun asWords(id: String) = id.replace('_', ' ').let { it.take(1).uppercase() + it.drop(1) }

    private fun twoDigits(number: Int) = number.toString().padStart(2, '0')

    /** Rounded down, and without the decimal when it is zero. */
    private fun oneDecimal(value: Long, unit: Long): String {
        val tenths = value * 10 / unit
        return if (tenths % 10 == 0L) "${tenths / 10}" else "${tenths / 10}.${tenths % 10}"
    }

    /** "#8", of a pull request's address. */
    private fun pullNumber(url: String) = "#" + url.substringAfterLast('/')
}
