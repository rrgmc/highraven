package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.sampleAttention
import java.time.Duration
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** What the form offers, and what its taps make of the settings. */
class FilterFormTest {
    private fun session(json: String) = Session.fromJson(checkNotNull(jsonObjectOf(json)))

    private val sessions = listOf(
        session("""{"id": "1", "state": "finished", "project": "shop", "machine": "desk", "account": "work", "agent": "claude"}"""),
        session("""{"id": "2", "state": "working", "project": "Docs", "machine": "desk", "agent": "claude"}"""),
        session("""{"id": "3", "state": "working", "machine": "laptop", "account": "home", "agent": "claude"}"""),
    )
    private val categories = Categories(listOf(Category(7, "Work", "#4a7bd0"), Category(2, "Home", "#198754")))
    private val values = FilterValues.from(sessions, categories)

    private fun FilterValues.texts(field: FilterField, filter: SessionFilter = SessionFilter()) = of(field, filter).map { it.value }

    @Test
    fun offersWhatThereIs() {
        assertEquals(listOf("needs_input", "error", "working", "background", "idle", "ended", "unknown"), values.texts(FilterField.State))
        assertEquals(listOf("now"), values.texts(FilterField.Active))
        assertEquals(StatusKind.entries.map { it.wire }, values.texts(FilterField.Status))
        assertEquals("in my order, and Uncategorized", listOf("Work", "Home", ""), values.texts(FilterField.Category))
        assertEquals("by their letters, whatever their case", listOf("", "Docs", "shop"), values.texts(FilterField.Project))
        assertEquals(listOf("desk", "laptop"), values.texts(FilterField.Machine))
        assertEquals(listOf("", "home", "work"), values.texts(FilterField.Account))
    }

    @Test
    fun projectsAreInTheOrderOfTheirShortNames() {
        val projects = listOf("b/zebra", "z/api", "b/shop", "a/shop", "")
        val some = FilterValues.from(projects.map { Session(id = it, project = it) }, categories)
        assertEquals(listOf("", "z/api", "a/shop", "b/shop", "b/zebra"), some.texts(FilterField.Project))
    }

    @Test
    fun anOldProjectIsOnlyThereWhileItIsChosen() {
        val some = FilterValues.from(sessions, categories, oldProjects = setOf("Docs"))
        assertEquals(listOf("", "shop"), some.texts(FilterField.Project))
        val filter = SessionFilter(project = SessionFilter.Field(include = listOf("Docs", "gone")))
        assertEquals(
            listOf("" to false, "shop" to false, "Docs" to false, "gone" to true),
            some.of(FilterField.Project, filter).map { it.value to it.isGone },
        )
    }

    @Test
    fun theAgentIsAskedForOnlyWhenThereAreSeveral() {
        assertFalse(values.offers(FilterField.Agent, SessionFilter()))
        assertTrue(values.offers(FilterField.Agent, SessionFilter(agent = SessionFilter.Field(exclude = listOf("codex")))))
        val two = FilterValues.from(sessions + session("""{"id": "4", "agent": "codex"}"""), categories)
        assertTrue(two.offers(FilterField.Agent, SessionFilter()))
        val always = FilterField.entries - setOf(FilterField.Agent, FilterField.Attention, FilterField.Switches)
        assertTrue(always.all { FilterValues.from(emptyList(), Categories()).offers(it, SessionFilter()) })
    }

    @Test
    fun aChosenValueThatNothingHasStaysAndIsMarked() {
        val filter = SessionFilter(
            project = SessionFilter.Field(include = listOf("shop", "old"), exclude = listOf("older")),
            category = SessionFilter.Field(include = listOf("work", "Attic")),
        )
        assertEquals(
            listOf("" to false, "Docs" to false, "shop" to false, "old" to true, "older" to true),
            values.of(FilterField.Project, filter).map { it.value to it.isGone },
        )
        assertEquals(
            "a category whatever its case",
            listOf("Work" to false, "Home" to false, "" to false, "Attic" to true),
            values.of(FilterField.Category, filter).map { it.value to it.isGone },
        )
        // Also when it was just let go of.
        assertEquals("old", values.of(FilterField.Project, SessionFilter(), seen = listOf("old")).last().value)
        assertEquals(listOf("Attic"), categories.missingFrom(filter))
    }

    @Test
    fun attentionAndMarksAreTheCollectorsList() {
        val fields = listOf(FilterField.Attention, FilterField.Switches)
        // Before it is loaded nothing of it shows, unless the filter has it already.
        assertTrue(fields.none { values.offers(it, SessionFilter()) })
        val stored = SessionFilter(attention = SessionFilter.Field(include = listOf("held")), switches = SessionFilter.Field(exclude = listOf("endless")))
        assertTrue(fields.all { values.offers(it, stored) })
        assertEquals(listOf(FilterValue("held", isGone = true)), values.of(FilterField.Attention, stored))

        val known = FilterValues.from(sessions, categories, sampleAttention)
        assertTrue(fields.all { known.offers(it, SessionFilter()) })
        assertEquals("the default one has no ID in a filter", listOf("first", "", "held", "quiet", "later_on"), known.texts(FilterField.Attention))
        assertEquals(listOf("endless", "starred", "favorite"), known.texts(FilterField.Switches))
        assertTrue(known.of(FilterField.Attention, stored).none { it.isGone })
        assertEquals(Choice.Only, stored.choiceOf(FilterField.Attention, "Held"))
        assertEquals(Choice.Not, stored.choiceOf(FilterField.Switches, "endless"))
    }

    @Test
    fun aTapGoesFromAnyToOnlyToNot() {
        var filter = SessionFilter(category = SessionFilter.Field(include = listOf("work")))
        fun tap(field: FilterField, value: String): Choice {
            filter = filter.with(field, value, filter.choiceOf(field, value).next)
            return filter.choiceOf(field, value)
        }
        assertEquals(Choice.Only, tap(FilterField.Project, "shop"))
        assertEquals(Choice.Only, tap(FilterField.Project, ""))
        assertEquals(listOf("shop", ""), filter.project.include)
        assertEquals(Choice.Not, tap(FilterField.Project, "shop"))
        assertEquals(SessionFilter.Field(listOf(""), listOf("shop")), filter.project)
        assertEquals(Choice.Any, tap(FilterField.Project, "shop"))
        assertEquals(Choice.Not, tap(FilterField.Category, "Work"))
        assertEquals(SessionFilter.Field(exclude = listOf("Work")), filter.category)
    }

    /** They read as one, and a filter takes both for either. */
    @Test
    fun idleStandsForReadyToo() {
        val filter = SessionFilter(state = SessionFilter.Field(include = listOf("finished")))
        assertEquals(Choice.Only, filter.choiceOf(FilterField.State, "idle"))
        assertTrue(values.of(FilterField.State, filter).none { it.isGone })
        assertEquals(SessionFilter.Field(), filter.with(FilterField.State, "idle", Choice.Any).state)
    }

    @Test
    fun anAgeOfAnotherVersionIsAmongTheAges() {
        assertEquals(listOf(0L, 1, 4, 24, 72, 168, 720), filterAges(Duration.ZERO).map { it.toHours() })
        assertEquals(listOf(0L, 1, 2, 4, 24, 72, 168, 720), filterAges(Duration.ofHours(2)).map { it.toHours() })
    }

    @Test
    fun eachLevelOffersWhatTheOuterOnesDoNotHave() {
        val group = listOf(GroupLevel.Category, GroupLevel.Project, GroupLevel.Machine)
        assertEquals(GroupLevel.entries, levelsAt(group, 0, hasAttention = true))
        assertEquals(GroupLevel.entries - GroupLevel.Category, levelsAt(group, 1, hasAttention = true))
        assertEquals("the levels are not loaded", GroupLevel.entries - GroupLevel.Attention, levelsAt(group, 0, hasAttention = false))
        assertTrue("the groups go by it already", GroupLevel.Attention in levelsAt(group + GroupLevel.Attention, 0, hasAttention = false))
        assertEquals("one from further in comes out", listOf(GroupLevel.Machine, GroupLevel.Project), withLevel(group, 0, GroupLevel.Machine))
        assertEquals(group + GroupLevel.State, withLevel(group, 3, GroupLevel.State))
        assertEquals("the same one again changes nothing", group, withLevel(group, 1, GroupLevel.Project))
        assertEquals(listOf(GroupLevel.Category), withLevel(group, 1, null))
        assertEquals(emptyList<GroupLevel>(), withLevel(group, 0, null))
    }
}
