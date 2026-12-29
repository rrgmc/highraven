package com.rangelreale.highraven.meaning

import kotlinx.serialization.json.JsonPrimitive
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** How the set of layouts is changed, and what is written back of it. */
class SessionLayoutsTest {
    private fun json(text: String) = checkNotNull(jsonObjectOf(text))
    private val noSummary = SessionLook(summary = false)
    private val SessionLayouts.names get() = own.map { it.name }

    @Test
    fun theBuiltInOnesKeepTheirNamesAndStay() {
        val layouts = SessionLayouts()
        assertEquals(listOf("full", "compact", "calm", "pull_requests"), layouts.all.map { it.id })
        assertEquals(4, layouts.all.map { it.look }.toSet().size)
        for (id in layouts.all.map { it.id }) {
            assertEquals(layouts, layouts.renamed(id, "Mine").without(id).reset(id))
        }
        assertEquals(SessionLook(), layouts.standard.look)
        assertEquals(emptyList<Any>(), layouts.toJson().objects("layouts"))
    }

    /** Else the old state would win over the choice at the next start. */
    @Test
    fun theOldStateIsNotWrittenBack() {
        val old = json("""{"state": "label", "status": "symbol"}""")
        val circle = SessionLook.fromJson(old).copy(status = SessionLook.Mark.Symbol)
        val written = circle.toJson(old)
        assertFalse("state" in written)
        assertEquals(circle, SessionLook.fromJson(written))
    }

    @Test
    fun aBuiltInOneIsChangedAndReset() {
        val came = SessionLayouts()
        val changed = came.withLook("calm", noSummary)
        assertEquals(listOf("full", "compact", "calm", "pull_requests"), changed.all.map { it.id })
        assertEquals("Calm" to noSummary, changed.used("calm").run { name to look })
        assertEquals(listOf("calm"), changed.all.map { it.id }.filter(changed::isChanged))
        assertTrue(changed.used("calm").isBuiltIn && changed.own.isEmpty())
        // It alone is written, as the others follow the version.
        assertEquals(listOf("calm"), changed.toJson().objects("layouts").map { it.text("id") })
        val read = SessionLayouts.fromJson(changed.toJson())
        assertEquals(changed.all.map { Triple(it.id, it.name, it.look) }, read.all.map { Triple(it.id, it.name, it.look) })
        assertEquals(changed.toJson(), read.toJson())
        // As it came, by itself or by hand.
        assertEquals(came, changed.reset("calm"))
        assertEquals(came, changed.withLook("calm", checkNotNull(came["calm"]).look))
        // A copy has the change, and stays.
        val copied = changed.duplicated("calm", "b").reset("calm")
        assertEquals("Calm 2" to noSummary, copied.own.single().run { name to look })
        assertFalse(copied.isChanged("b"))
        // Full is still what a view gets whose layout is gone.
        assertEquals(noSummary, came.withLook("full", noSummary).used("gone").look)
    }

    @Test
    fun eachNameIsThereOnce() {
        val layouts = SessionLayouts().added("a", "  Quiet\n one ", noSummary)
            .duplicated("a", "b")
            .duplicated("full", "c")
            .added("d", " ", noSummary)
        assertEquals(listOf("Quiet one", "Quiet one 2", "Full 2", "Layout"), layouts.names)
        assertEquals("Quiet one 3", layouts.duplicated("b", "e").names.last())
        assertEquals(layouts, layouts.duplicated("gone", "e"))
        assertEquals("Quiet one 2", layouts.renamed("b", "Quiet one")["b"]?.name)
        assertEquals(layouts, layouts.renamed("b", " ").renamed("b", "Quiet one 2").renamed("gone", "Other"))
        assertEquals("Calm 2", layouts.renamed("b", "Calm")["b"]?.name)
        assertTrue(layouts.own.none { it.isBuiltIn })
    }

    @Test
    fun aCopyChangesAlone() {
        val layouts = SessionLayouts().added("a", "Mine", noSummary)
            .duplicated("a", "b")
            .withLook("b", SessionLook(lastActivity = false))
        assertEquals(listOf(noSummary, SessionLook(lastActivity = false)), layouts.own.map { it.look })
    }

    @Test
    fun aViewWithoutALayoutFollowsTheDefault() {
        val layouts = SessionLayouts().added("a", "Mine", noSummary)
        assertEquals(listOf("full", "full", "a", "calm"), listOf("", "gone", "a", "calm").map { layouts.used(it).id })
        assertEquals(layouts, layouts.withDefault("gone"))
        val mine = layouts.withDefault("a")
        assertEquals(listOf("a", "a", "calm"), listOf("", "gone", "calm").map { mine.used(it).id })
        assertEquals(SessionLayouts(), mine.without("a"))
        assertEquals("a", mine.added("b", "Other", noSummary).without("b").defaultId)
        assertEquals("calm", mine.withDefault("calm").without("a").defaultId)
    }

    @Test
    fun whatIsNotKnownIsKept() {
        val stored = json(
            """
            {"version": 1, "default": "loud", "later": 2, "rows": {"highlight": "stays", "spacing": "none", "stripes": true, "edges": true, "font": 3}, "layouts": [
              {"id": "a", "name": "Mine", "later": [1], "choices": {"title": "below", "pulls": "mine", "summary": false}}]}
            """,
        )
        val layouts = SessionLayouts.fromJson(stored)
        assertEquals("full", layouts.standard.id)
        assertEquals(noSummary, layouts["a"]?.look)
        val same = layouts.toJson()
        assertEquals(stored - "layouts", same - "layouts")

        val changed = layouts.renamed("a", "Other").withLook("a", SessionLook()).toJson()
        assertEquals(stored - "layouts", changed - "layouts")
        val one = changed.objects("layouts").single()
        assertEquals(stored.objects("layouts").single()["later"], one["later"])
        assertEquals("Other", one.text("name"))
        assertEquals(SessionLook().toJson(json("""{"title": "below", "pulls": "mine"}""")), one.obj("choices"))
        assertEquals(JsonPrimitive("mine"), one.obj("choices")["pulls"])
        assertEquals(changed, SessionLayouts.fromJson(changed).toJson())
        // And so does a copy.
        assertEquals(JsonPrimitive("mine"), layouts.duplicated("a", "b")["b"]?.choices?.get("pulls"))
    }

    @Test
    fun aFileCanHaveWhatCannotBeUsed() {
        val layouts = SessionLayouts.fromJson(
            json(
                """
                {"layouts": [{"name": "No ID"}, 3, {"id": "full", "name": "Mine"}, {"id": "a", "name": "Calm"},
                  {"id": "a", "name": "Again"}, {"id": "b"}]}
                """,
            ),
        )
        assertEquals(listOf("a" to "Calm 2", "b" to "Layout"), layouts.own.map { it.id to it.name })
        assertEquals("full", layouts.defaultId)
        assertEquals(json("""{"version": 1, "default": "full", "rows": {"highlight": "off", "spacing": "tight", "stripes": false, "edges": true}, "layouts": []}"""), SessionLayouts().toJson())
    }

    /** Beside the layouts, and for all of them. */
    @Test
    fun theRowsOfAllListsAreKeptWithTheLayouts() {
        assertEquals("a file without them", RowsLook(), SessionLayouts.fromJson(json("""{"version": 1, "layouts": []}""")).rows)
        val stored = json("""{"version": 1, "rows": {"highlight": "blinks", "spacing": "wide", "font": 3}, "layouts": []}""")
        val layouts = SessionLayouts.fromJson(stored)
        assertEquals(RowsLook(spacing = RowsLook.Spacing.Wide), layouts.rows)
        fun written(all: SessionLayouts) = all.toJson().obj("rows")
        val striped = layouts.copy(rows = layouts.rows.copy(stripes = true))
        assertEquals(json("""{"highlight": "blinks", "spacing": "wide", "font": 3, "stripes": true, "edges": true}"""), written(striped))
        val chosen = striped.copy(rows = striped.rows.copy(highlight = RowsLook.Highlighted.Stays))
        assertEquals(json("""{"highlight": "stays", "spacing": "wide", "font": 3, "stripes": true, "edges": true}"""), written(chosen))
        assertEquals(chosen.rows, SessionLayouts.fromJson(chosen.toJson()).rows)
        // What is done to a layout leaves them alone.
        assertEquals(chosen.rows, chosen.added("a", "Mine", noSummary).withLook("full", noSummary).reset("full").without("a").rows)
    }
}
