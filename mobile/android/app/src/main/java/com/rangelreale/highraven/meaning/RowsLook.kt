package com.rangelreale.highraven.meaning

import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive

/**
 * How the rows of every list look, whatever its layout is (docs/design.md, "The rows of all lists"). The
 * keys and values are those of the desktop, which begins with another highlight. What this version does not know
 * shows as at first, and is written back.
 */
data class RowsLook(
    /** Of the session of each group that was active last. */
    val highlight: Highlighted = Highlighted.Off,
    val spacing: Spacing = Spacing.Tight,
    /** Every other session a little darker. */
    val stripes: Boolean = true,
    /** A color at the beginning of what needs me. */
    val edges: Boolean = true,
) {
    enum class Highlighted(override val wire: String) : Named {
        Off("off"),

        /** Some seconds after its last activity: see [Highlight]. */
        Fades("fades"),
        Stays("stays"),
    }

    enum class Spacing(override val wire: String) : Named {
        Tight("tight"),
        Medium("medium"),
        Wide("wide"),
    }

    /** Over [stored], what was read. */
    fun toJson(stored: JsonObject = NoJson): JsonObject = stored.withChanged(fromJson(stored).written, written)

    private val written: Map<String, JsonPrimitive>
        get() = mapOf(
            "highlight" to JsonPrimitive(highlight.wire),
            "spacing" to JsonPrimitive(spacing.wire),
            "stripes" to JsonPrimitive(stripes),
            "edges" to JsonPrimitive(edges),
        )

    companion object {
        fun fromJson(json: JsonObject): RowsLook {
            val first = RowsLook()
            return RowsLook(
                highlight = named<Highlighted>(json.text("highlight")) ?: first.highlight,
                spacing = named<Spacing>(json.text("spacing")) ?: first.spacing,
                stripes = json.flagOrNull("stripes") ?: first.stripes,
                edges = json.flagOrNull("edges") ?: first.edges,
            )
        }
    }
}
