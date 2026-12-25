package com.rangelreale.highraven.meaning

import java.time.Duration
import java.time.Instant

/** A place in the strip that shows how a day was spent. */
data class StripPart(
    val left: Float,
    val right: Float,
    val spent: Spent,
    /** Of a long rest, which is only its duration: how many seconds. */
    val rest: Long? = null,
)

/** Of a spell in the strip, in dp. */
private const val LEAST_SPELL = 2f
private const val SPELL_GAP = 1f

/** Of a long rest that has no room for its duration. */
private const val REST_GAP = 6f

/**
 * Where these spells are in a strip of this [width]. Each has its share of it, but shows at least. A long
 * rest is cut out, so that the work around it can be seen: [widthOf] is that of its duration as text. With
 * many rests, or on a narrow screen, they are only gaps. No spell may still go on.
 */
fun stripOf(spells: List<Spell>, width: Float, widthOf: (seconds: Long) -> Float): List<StripPart> {
    val rests = spells.filter { it.isLongRest }
    val named = rests.sumOf { widthOf(it.length.seconds).toDouble() }.toFloat()
    val hasTimes = named <= width / 2
    val perGap = if (rests.isEmpty()) 0f else minOf(REST_GAP, width / 2 / rests.size)
    val room = width - if (hasTimes) named else perGap * rests.size
    val shown = spells.filterNot { it.isLongRest }.sumOf { it.length.toMillis() }

    val parts = mutableListOf<StripPart>()
    var at = 0f
    var rest = spells
    while (rest.isNotEmpty()) {
        val first = rest.first()
        if (first.isLongRest) {
            val seconds = first.length.seconds
            val end = at + if (hasTimes) widthOf(seconds) else perGap
            if (hasTimes) parts += StripPart(at, end, first.spent, seconds)
            at = end
            rest = rest.drop(1)
        } else {
            val run = rest.takeWhile { !it.isLongRest }
            val end = at + if (shown > 0) (room * run.sumOf { it.length.toMillis() } / shown) else room
            parts += run.placed(at, end)
            at = end
            rest = rest.drop(run.size)
        }
    }
    return parts
}

private val Spell.length: Duration get() = Duration.between(from, to ?: from)

private val Spell.isLongRest: Boolean get() = spent.isRest && length >= LONG_REST

private fun List<Spell>.placed(left: Float, right: Float): List<StripPart> {
    val least = LEAST_SPELL + SPELL_GAP
    val places = ((right - left) / least).toInt().coerceAtLeast(1)
    val spells = if (size > places) mostOf(places) else this
    val whole = spells.sumOf { it.length.toMillis() }
    val free = (right - left - spells.size * least).coerceAtLeast(0f)
    var at = left
    return spells.map { spell ->
        val end = at + least + if (whole > 0) free * spell.length.toMillis() / whole else 0f
        StripPart(at, minOf(end - SPELL_GAP, right), spell.spent).also { at = end }
    }.filter { it.left < it.right }
}

/** What took the most of the time in each of so many places. */
private fun List<Spell>.mostOf(places: Int): List<Spell> {
    val from = first().from.toEpochMilli()
    val until = last().let { it.to ?: it.from }.toEpochMilli()
    val merged = mutableListOf<Spell>()
    var next = 0
    for (place in 0 until places) {
        val begin = from + (until - from) * place / places
        val end = from + (until - from) * (place + 1) / places
        val spent = LongArray(Spent.entries.size)
        while (next < size) {
            val spell = this[next]
            val its = (spell.to ?: spell.from).toEpochMilli()
            spent[spell.spent.ordinal] += (minOf(its, end) - maxOf(spell.from.toEpochMilli(), begin)).coerceAtLeast(0)
            if (its > end) break
            next++
        }
        val most = Spent.entries.maxBy { spent[it.ordinal] }
        val before = merged.lastOrNull()
        if (before?.spent == most) {
            merged[merged.lastIndex] = before.copy(to = Instant.ofEpochMilli(end))
        } else {
            merged += Spell(Instant.ofEpochMilli(begin), Instant.ofEpochMilli(end), most)
        }
    }
    return merged
}
