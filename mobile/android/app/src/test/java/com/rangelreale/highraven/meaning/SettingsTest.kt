package com.rangelreale.highraven.meaning

import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Test

/** What is written back of a view's settings. */
class SettingsTest {
    private fun json(text: String) = checkNotNull(jsonObjectOf(text))

    @Test
    fun whatIsNotKnownIsKept() {
        val stored = json(
            """
            {"filter": {"mood": {"include": ["calm"]}, "state": {"exclude": ["ended"]}, "max_age_seconds": 60},
             "group": ["project"], "order": "title", "reversed": true, "collapsed": ["project=shop"], "size": {"rows": 3}}
            """,
        )
        val settings = SessionListSettings.fromJson(stored)
        assertEquals(stored + json(DEFAULT_SWITCHES), settings.toJson().toMap())

        // Also when what is known changes, or says nothing any more.
        val changed = settings.copy(
            filter = SessionFilter(project = SessionFilter.Field(include = listOf("shop"))),
            reversed = false,
            collapsed = emptyList(),
            context = false,
        )
        assertEquals(
            json(
                """
                {"filter": {"mood": {"include": ["calm"]}, "project": {"include": ["shop"]}}, "group": ["project"],
                 "order": "title", "size": {"rows": 3}, "tasks": true, "summaries": true, "repositories": true, "pulls": true,
                 "context": false, "times": true, "archived": false, "needs_input_first": false}
                """,
            ),
            changed.toJson(),
        )
    }

    /** As the desktop writes it, so that an older version shows them with the others. */
    @Test
    fun onlyTheArchivedOnesIsAKeyBesideTheirs() {
        fun written(stored: String, choice: Choice?): JsonObject {
            val settings = SessionListSettings.fromJson(json(stored))
            return (if (choice == null) settings else settings.withArchived(choice)).toJson()
        }
        val both = """{"archived": true, "archived_only": true, "size": 3}"""
        for (choice in Choice.entries) {
            val json = written(both, choice)
            assertEquals(JsonPrimitive(choice != Choice.Not), json["archived"])
            assertEquals(JsonPrimitive(true).takeIf { choice == Choice.Only }, json["archived_only"])
            assertEquals(JsonPrimitive(3), json["size"])
            assertEquals(choice, SessionListSettings.fromJson(json).archivedChoice)
        }
        assertEquals(JsonPrimitive(true), written(both, null)["archived_only"])
        assertEquals("alone it says nothing", null, written("""{"archived_only": true}""", null)["archived_only"])
        assertEquals(Choice.Not, SessionListSettings().archivedChoice)
    }

    /** A view that was saved before the update shows as it did, and one with the new fields keeps them. */
    @Test
    fun attentionInAFilterAndInTheGroups() {
        val old = SessionListSettings.fromJson(json("""{"filter": {"state": {"exclude": ["ended"]}}, "group": ["status"]}"""))
        val none = SessionFilter.Field()
        assertEquals(none to none, old.filter.attention to old.filter.switches)
        assertEquals(setOf("state"), old.toJson().obj("filter").keys)

        val stored = json("""{"filter": {"attention": {"include": ["", "held"]}, "switches": {"exclude": ["endless"]}}, "group": ["attention", "project"]}""")
        val settings = SessionListSettings.fromJson(stored)
        assertEquals(listOf("", "held") to listOf("endless"), settings.filter.attention.include to settings.filter.switches.exclude)
        assertEquals(listOf(GroupLevel.Attention, GroupLevel.Project), settings.group)
        val written = settings.withCollapsed("attention=held", true).toJson()
        assertEquals(stored["filter"] to stored["group"], written["filter"] to written["group"])
        // What the Android and the desktop app send to the collector for the activity is the same text.
        assertEquals(stored["filter"].toString(), FeedQuery(settings.filter).parameters["filter"])
    }

    /** Folding a group must not take from the view what a newer version put there. */
    @Test
    fun groupsAndOrdersOfANewerVersionAreKeptUntilTheyAreChanged() {
        val stored = json("""{"group": ["mood", "project"], "order": "luck"}""")
        val settings = SessionListSettings.fromJson(stored)
        assertEquals(listOf(GroupLevel.Project) to SessionOrder.LastActivity, settings.group to settings.order)
        val folded = settings.withCollapsed("project=a", true).toJson()
        assertEquals(stored["group"] to stored["order"], folded["group"] to folded["order"])
        val changed = settings.copy(group = listOf(GroupLevel.Machine), order = SessionOrder.Title).toJson()
        assertEquals(json("""{"group": ["machine"], "order": "title"}""").toMap(), changed.filterKeys { it == "group" || it == "order" })
    }

    /** "needs_input" was an order of its own once. Each view keeps the order that it had. */
    @Test
    fun theOldOrderIsASwitchNow() {
        fun read(stored: String) = SessionListSettings.fromJson(json(stored))
        fun SessionListSettings.sorting() = Triple(needsInputFirst, order, isReversed)
        val first = Triple(true, SessionOrder.LastActivity, false)
        // A direction kept beside it did not count.
        for (stored in listOf("{}", """{"order": "needs_input"}""", """{"order": "needs_input", "reversed": true}""")) {
            assertEquals(stored, first, read(stored).sorting())
        }
        assertEquals(Triple(false, SessionOrder.Title, true), read("""{"order": "title", "reversed": true}""").sorting())
        // Turned round now, it is no longer the old one.
        val turned = read("""{"order": "needs_input"}""").copy(reversed = true)
        assertEquals(turned.sorting(), SessionListSettings.fromJson(turned.toJson()).sorting())
        val off = turned.copy(needsInputFirst = false)
        assertEquals(Triple(false, SessionOrder.LastActivity, true), SessionListSettings.fromJson(off.toJson()).sorting())
    }

    /** One saved before the pull requests had a switch keeps its look. */
    @Test
    fun thePullRequestsFollowTheRepositoriesUntilTheyAreSaid() {
        fun pulls(stored: String) = SessionListSettings.fromJson(json(stored)).pulls
        assertEquals(listOf(true, false, true), listOf("{}", """{"repositories": false}""", """{"repositories": false, "pulls": true}""").map(::pulls))
    }

    /** The keys are those of the desktop, and none means as in the whole app. */
    @Test
    fun aViewSaysHowTheStateAndTheStatusShowOnlyWhereItDiffers() {
        val stored = json("""{"state_as_circle": false, "status_as_square": "later"}""")
        val settings = SessionListSettings.fromJson(stored)
        assertEquals(SymbolChoice(state = false), settings.symbols)
        assertEquals(SymbolLook(state = false, status = true), settings.symbols.over(SymbolLook(state = true, status = true)))
        assertEquals(JsonPrimitive(false), settings.toJson()["state_as_circle"])
        val changed = settings.copy(symbols = SymbolChoice(status = true)).toJson()
        assertFalse("state_as_circle" in changed)
        assertEquals(SymbolChoice(status = true), SessionListSettings.fromJson(changed).symbols)
    }

    @Test
    fun aViewNamesItsLayoutOnlyWhenItHasOne() {
        fun read(stored: String) = SessionListSettings.fromJson(json(stored))
        assertEquals("" to false, read("{}").let { it.layout to ("layout" in it.toJson()) })
        val calm = read("""{"layout": "calm"}""")
        assertEquals("calm" to JsonPrimitive("calm"), calm.layout to calm.copy(tasks = false).toJson()["layout"])
        assertEquals(JsonPrimitive("full"), calm.copy(layout = "full").toJson()["layout"])
        assertFalse("layout" in calm.copy(layout = "").toJson())
        // Of a newer version, until another one is chosen.
        val newer = read("""{"layout": {"of": 2}}""")
        assertEquals("" to json("""{"of": 2}"""), newer.layout to newer.toJson()["layout"])
        assertEquals(JsonPrimitive("calm"), newer.copy(layout = "calm").toJson()["layout"])
    }

    @Test
    fun theSwitchForTheEndedOnesIsInTheFilterNow() {
        fun left(stored: String) = SessionListSettings.fromJson(json(stored))
        assertEquals(emptyList<String>(), left("""{"ended": true}""").filter.state.exclude)
        val hidden = left("""{"ended": false, "filter": {"state": {"exclude": ["idle"]}}}""")
        assertEquals(listOf("idle", "ended"), hidden.filter.state.exclude)
        assertFalse("ended" in hidden.toJson())
        assertEquals(hidden.filter, SessionListSettings.fromJson(hidden.toJson()).filter)
        assertEquals(listOf("ended"), left("""{"ended": false, "filter": {"state": {"exclude": ["ended"]}}}""").filter.state.exclude)
    }

    @Test
    fun anEmptyFilterIsLeftOut() {
        val settings = SessionListSettings.fromJson(json("""{"filter": {"state": {"include": ["idle"]}}}"""))
        assertFalse("filter" in settings.copy(filter = SessionFilter()).toJson())
    }

    @Test
    fun collapsedAndPinnedGroupsAreKeptOnceAndNotForEver() {
        var settings = SessionListSettings().withPinned("project=a", true).withCollapsed("project=a", true)
        settings = settings.withCollapsed("project=b", true).withCollapsed("project=a", true)
        assertEquals(listOf("project=b", "project=a"), settings.collapsed)
        settings = settings.withCollapsed("project=b", false).withPinned("project=a", false)
        assertEquals(listOf("project=a") to emptyList<String>(), settings.collapsed to settings.pinned)
        repeat(300) { settings = settings.withCollapsed("project=$it", true) }
        assertEquals(200, settings.collapsed.size)
        assertEquals("project=299", settings.collapsed.last())
    }

    @Test
    fun viewsOfAnotherTypeAreKept() {
        val stored = json(
            """
            {"version": 1, "chosen": "b", "views": [
              {"id": "a", "name": "By project", "type": "sessions", "settings": {"group": ["project"]}},
              {"id": "b", "name": "Weather", "type": "weather", "colour": "blue", "settings": {"days": [1, 2]}},
              {"id": "c", "name": "Odd", "type": "odd", "settings": [1]}
            ]}
            """,
        )
        val views = Views.fromJson(stored)
        assertEquals(listOf("sessions", "weather", "odd"), views.views.map { it.type })
        assertEquals(stored, views.toJson())

        val renamed = views.copy(views = views.views.map { if (it.id == "b") it.copy(name = "Rain") else it })
        assertEquals(
            json("""{"id": "b", "name": "Rain", "type": "weather", "colour": "blue", "settings": {"days": [1, 2]}}"""),
            renamed.toJson().objects("views")[1],
        )
        assertEquals(listOf(GroupLevel.Project), SessionListSettings.fromJson(views.views[0].settings).group)
    }

    private fun views(vararg names: String) = Views(names.map { View(it.lowercase(), it, View.SESSIONS) })
    private val Views.names get() = views.map { it.name }

    @Test
    fun viewsMoveOnlyWithinTheirRow() {
        val views = views("A", "B", "C")
        assertEquals(listOf("B", "A", "C"), views.moved("b", -1).names)
        assertEquals(listOf("A", "C", "B"), views.moved("b", 1).names)
        assertEquals(listOf("A", "B", "C"), views.moved("a", -1).names)
        assertEquals(listOf("A", "B", "C"), views.moved("c", 1).names)
        assertEquals(views, views.moved("gone", 1))
    }

    @Test
    fun aCopyStandsBesideItsViewWithAllThatItHas() {
        val stored = json("""{"id": "a", "name": "Mine", "type": "weather", "colour": "blue", "settings": {"days": [1]}}""")
        val views = Views(listOf(View.fromJson(stored), View("b", "Other", View.SESSIONS))).duplicated("a", "new")
        assertEquals(listOf("Mine", "Mine 2", "Other"), views.names)
        assertEquals(
            json("""{"id": "new", "name": "Mine 2", "type": "weather", "colour": "blue", "settings": {"days": [1]}}"""),
            views.views[1].toJson(),
        )
        assertEquals("Mine 3", views.duplicated("new", "newer").views[2].name)
        assertEquals(views, views.duplicated("gone", "x"))
    }

    @Test
    fun viewsAreAddedAndDeletedButForTheLast() {
        val views = views("A").added(View("b", "B", View.SESSIONS))
        assertEquals(listOf("A", "B"), views.names)
        assertEquals("A 2" to "C", views.freeName("A") to views.freeName("C"))
        assertEquals(listOf("B"), views.without("a").names)
        assertEquals(listOf("B"), views.without("a").without("b").names)
    }

    private companion object {
        const val DEFAULT_SWITCHES =
            """{"tasks": true, "summaries": true, "repositories": true, "pulls": true, "context": true, "times": true, "archived": false, "needs_input_first": false}"""
    }
}
