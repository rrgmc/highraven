package com.rangelreale.highraven.meaning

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
            ended = false,
        )
        assertEquals(
            json(
                """
                {"filter": {"mood": {"include": ["calm"]}, "project": {"include": ["shop"]}}, "group": ["project"],
                 "order": "title", "size": {"rows": 3}, "tasks": true, "summaries": true, "repositories": true,
                 "ended": false, "archived": false}
                """,
            ),
            changed.toJson(),
        )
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

    private companion object {
        const val DEFAULT_SWITCHES =
            """{"tasks": true, "summaries": true, "repositories": true, "ended": true, "archived": false}"""
    }
}
