package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.meaning.TimelineLine.Kind
import com.rangelreale.highraven.notices.NoticeText
import java.time.ZoneId

/** Something that happened in a turn, in a line under it. */
data class TimelineLine(
    val kind: Kind,
    val text: String,
    /** Of a pull request. */
    val link: String = "",
) {
    enum class Kind(val wire: String) {
        Summary("summary"),
        Failure("failure"),
        Steps("steps"),
        Pull("pull"),
        Tag("tag"),
        Need("need"),
        Notice("notice"),
        Compact("compact"),
        More("more"),
    }
}

/** Under a turn. */
private const val MOST_LINES = 6

/** What happened in a turn, the most telling first. */
internal fun linesOf(turn: SessionTurn, zone: ZoneId): List<TimelineLine> {
    // A line for each text, with how often it was, in the order of the first ones.
    fun counted(kinds: (Activity) -> TimelineLine.Kind?): List<TimelineLine> = turn.entries
        .mapNotNull { entry -> kinds(entry)?.let { TimelineLine(it, textOf(entry, zone).simplified(), entry.pull) } }
        .groupBy { it.kind to it.text }.values
        .map { same -> if (same.size > 1) same.first().run { copy(text = Texts.times(text, same.size)) } else same.first() }

    val steps = turn.entries.flatMap { it.steps }
    val lines = buildList {
        // The newest one says what the ones before it said.
        turn.entries.findLast { it.kind == ActivityKind.Summary }?.let { add(TimelineLine(Kind.Summary, it.summary.simplified())) }
        addAll(counted { entry -> Kind.Failure.takeIf { entry.kind == ActivityKind.Need && entry.failure != null } })
        if (steps.isNotEmpty()) add(TimelineLine(Kind.Steps, Texts.steps(steps).simplified()))
        addAll(
            counted {
                when (it.kind) {
                    ActivityKind.Pull -> Kind.Pull
                    ActivityKind.Tag -> Kind.Tag
                    else -> null
                }
            },
        )
        addAll(counted { entry -> Kind.Need.takeIf { entry.kind == ActivityKind.Need && entry.failure == null } })
        addAll(counted { entry -> Kind.Notice.takeIf { entry.kind == ActivityKind.Notice && entry.detail !in ToldByTheTurn } })
        addAll(counted { entry -> Kind.Compact.takeIf { entry.kind == ActivityKind.Compact } })
    }
    if (lines.size <= MOST_LINES) return lines
    val shown = lines.take(MOST_LINES - 1)
    return shown + TimelineLine(Kind.More, Texts.more(lines.size - shown.size))
}

/** The notices of what the turn says itself. */
private val ToldByTheTurn = setOf("needs_input", "may_need_input", "error", "stuck", "turn_finished")

private fun textOf(entry: Activity, zone: ZoneId): String =
    if (entry.kind == ActivityKind.Notice) {
        listOf(NoticeText.state(entry.detail, entry.reason), Texts.reason(entry.status)).filter { it.isNotEmpty() }.joinToString(": ")
    } else {
        Texts.activity(entry, zone)
    }

private val Whitespace = Regex("\\s+")

/** As one line. The bullets of a summary keep its lines apart. */
internal fun String.simplified() = trim().replace(Whitespace, " ")
