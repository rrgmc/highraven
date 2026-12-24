package com.rangelreale.highraven.store

import com.rangelreale.highraven.meaning.SessionLayouts
import com.rangelreale.highraven.meaning.SessionListSettings
import com.rangelreale.highraven.meaning.SessionLook
import com.rangelreale.highraven.meaning.SymbolChoice
import com.rangelreale.highraven.meaning.SymbolLook
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.Views
import com.rangelreale.highraven.meaning.jsonObjectOf
import com.rangelreale.highraven.meaning.lookOfSwitches
import java.io.File
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.runBlocking
import kotlinx.serialization.json.JsonObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

/** The file of the layouts, and what the first start of a version with layouts makes of the files before it. */
class LayoutListTest {
    @get:Rule
    val folder = TemporaryFolder()

    private val layoutsFile by lazy { File(folder.root, "layouts.json") }
    private val viewsFile by lazy { File(folder.root, "views.json") }
    private val settingsFile by lazy { File(folder.root, "settings.json") }

    /** The parts of one start of the app, as [com.rangelreale.highraven.HighRaven] has them. */
    private inner class Start {
        val layouts = LayoutList(layoutsFile) { !viewsFile.exists() && !settingsFile.exists() }
        val views = ViewList(viewsFile, ViewList.nowView("Now"), ViewList.byProjectView("By project")) { ViewList.activityView("Activity") }
        val all get() = checkNotNull(layouts.state.value)
        val shown get() = checkNotNull(views.state.value)

        /** The look of each view of the sessions. */
        val looks get() = shown.views.filter { it.type == View.SESSIONS }.associate { it.name to all.used(layoutOf(it)).look }

        fun load() = apply { runBlocking { loadViews(settingsFile, layouts, views) } }
    }

    private fun layoutOf(view: View) = SessionListSettings.fromJson(view.settings).layout
    private fun json(file: File): JsonObject = checkNotNull(jsonObjectOf(file.readText()))

    private fun write(vararg views: Pair<String, SessionListSettings>, symbols: SymbolLook = SymbolLook()) {
        val all = views.map { (name, settings) -> View("id of $name", name, View.SESSIONS, settings.toJson()) }
        viewsFile.writeText(JsonObject(Views(all).toJson() + checkNotNull(jsonObjectOf("""{"has_now": true}"""))).toString())
        settingsFile.writeText("""{"version": 1, "state_as_circle": ${symbols.state}, "status_as_square": ${symbols.status}, "later": 1}""")
    }

    private val some = arrayOf(
        "Now" to SessionListSettings(),
        "Short" to SessionListSettings(summaries = false),
        "Also short" to SessionListSettings(summaries = false),
        "Words" to SessionListSettings(symbols = SymbolChoice(state = false)),
    )
    private val circles = SymbolLook(state = true)

    @Test
    fun aNewInstallationStartsConverted() {
        val start = Start().load()
        assertEquals(SessionLayouts.FULL, start.all.standard.id)
        assertTrue(Start().load().all.isConverted)
        // They follow the default, whichever that is by then.
        assertEquals(listOf("", "", ""), start.shown.views.map(::layoutOf))
        assertEquals(json(layoutsFile), checkNotNull(jsonObjectOf("""{"version": 1, "default": "full", "converted": true, "layouts": []}""")))
        assertEquals(listOf("Now", "By project", "Activity"), start.shown.views.map { it.name })
    }

    /** The first file is that of the layouts, so that the views of the first start are not taken for old ones. */
    @Test
    fun aNewInstallationThatEndsBetweenItsFilesStaysNew() {
        runBlocking { Start().layouts.load() }
        assertFalse(viewsFile.exists())
        val start = Start().load()
        assertTrue(start.all.isConverted)
        assertEquals(listOf("", "", ""), start.shown.views.map(::layoutOf))
    }

    /** Each switch and symbol of a view with each of the whole app. */
    @Test
    fun everyOldChoiceLooksAsBefore() {
        val choices = listOf(null, false, true)
        val flags = listOf(false, true)
        val settings = (0 until 64).flatMap { bits ->
            fun isOn(bit: Int) = bits shr bit and 1 == 1
            choices.flatMap { state ->
                choices.map { status ->
                    SessionListSettings(
                        tasks = isOn(0), summaries = isOn(1), repositories = isOn(2), pulls = isOn(3), context = isOn(4), times = isOn(5),
                        symbols = SymbolChoice(state, status),
                    )
                }
            }
        }.withIndex().map { (at, one) -> "View $at" to one }
        for (inAll in flags.flatMap { state -> flags.map { SymbolLook(state, it) } }) {
            layoutsFile.delete()
            write(*settings.toTypedArray(), symbols = inAll)
            val start = Start().load()
            assertEquals(settings.associate { (name, old) -> name to lookOfSwitches(old, inAll) }, start.looks)
            assertEquals("a new view too", lookOfSwitches(SessionListSettings(), inAll), start.all.standard.look)
            // Each look once, and the old choices as they were.
            assertEquals(start.all.all.size, start.all.all.map { it.look }.toSet().size)
            assertEquals(settings.map { it.second.symbols to it.second.tasks }, start.shown.views.map { SessionListSettings.fromJson(it.settings) }.map { it.symbols to it.tasks })
        }
    }

    @Test
    fun whatWasConvertedIsThereAtTheNextStart() {
        write(*some, symbols = circles)
        val settings = settingsFile.readText()
        val first = Start().load()
        assertEquals(listOf("Now", "Short"), first.all.own.map { it.name })
        assertEquals("Now", first.all.standard.name)
        val files = json(layoutsFile) to json(viewsFile)
        val second = Start().load()
        assertEquals(first.looks, second.looks)
        assertTrue(second.all.isConverted)
        assertEquals(files, json(layoutsFile) to json(viewsFile))
        assertEquals("for an older version", settings, settingsFile.readText())
    }

    /** What an older version changes later, or a view that it adds, does not come back into the layouts. */
    @Test
    fun aViewOfAnOlderVersionFollowsTheDefaultLater() {
        write(*some)
        Start().load()
        write("Later" to SessionListSettings(times = false), symbols = circles)
        val start = Start().load()
        assertEquals(mapOf("Later" to SessionLook()), start.looks)
        assertEquals(1, start.all.own.size)
    }

    private fun expectAsWithoutAPause(start: Start) {
        assertEquals(some.associate { (name, old) -> name to lookOfSwitches(old, circles) }, start.looks)
        assertEquals(listOf("Now", "Short"), start.all.own.map { it.name })
        assertEquals("Now", start.all.standard.name)
        assertTrue(SessionLayouts.fromJson(json(layoutsFile)).isConverted)
        assertEquals(start.shown.toJson(), json(viewsFile))
    }

    @Test
    fun anAppThatEndsAfterTheLayoutsGoesOn() {
        write(*some, symbols = circles)
        val old = viewsFile.readText()
        val stopped = Start()
        runBlocking {
            stopped.layouts.load()
            try {
                stopped.views.load {
                    stopped.layouts.convert(it, circles)
                    throw CancellationException("the app ends")
                }
            } catch (_: CancellationException) {
            }
        }
        assertEquals(old, viewsFile.readText())
        assertEquals(2, SessionLayouts.fromJson(json(layoutsFile)).own.size)
        expectAsWithoutAPause(Start().load())
    }

    @Test
    fun anAppThatEndsAfterTheViewsGoesOn() {
        write(*some, symbols = circles)
        val stopped = Start()
        runBlocking {
            stopped.layouts.load()
            assertTrue(stopped.views.load { stopped.layouts.convert(it, circles) })
        }
        assertFalse(SessionLayouts.fromJson(json(layoutsFile)).isConverted)
        expectAsWithoutAPause(Start().load())
    }

    /** The default that was chosen since is not taken back. */
    @Test
    fun viewsThatCannotBeWrittenAreConvertedLater() {
        write(*some, symbols = circles)
        val stopped = Start()
        // The part file cannot be made, as a folder has its name.
        val inTheWay = File(viewsFile.path + ".part").apply { mkdir() }
        File(inTheWay, "full").writeText("")
        stopped.load()
        assertEquals("for as long as the app runs", lookOfSwitches(some[1].second, circles), stopped.looks["Short"])
        assertFalse(stopped.all.isConverted)
        assertTrue(runBlocking { stopped.layouts.change { it.withDefault("calm") } })
        inTheWay.deleteRecursively()
        val start = Start().load()
        assertEquals(some.associate { (name, old) -> name to lookOfSwitches(old, circles) }, start.looks)
        assertEquals("calm" to 2, start.all.defaultId to start.all.own.size)
        assertTrue(start.all.isConverted)
    }

    @Test
    fun layoutsThatCannotBeWrittenLeaveTheViewsAlone() {
        write(*some)
        val old = viewsFile.readText()
        val inTheWay = File(layoutsFile.path + ".part").apply { mkdir() }
        File(inTheWay, "full").writeText("")
        Start().load()
        assertEquals(old, viewsFile.readText())
        inTheWay.deleteRecursively()
        assertEquals(lookOfSwitches(some[1].second, SymbolLook()), Start().load().looks["Short"])
    }

    @Test
    fun aDamagedOrNewerFileOfTheLayoutsIsLeftAlone() {
        for (text in listOf("{", "[]", "{}", """{"version": 1, "layouts": [1]}""", """{"version": 2, "default": "calm", "layouts": []}""", """{"version": 2, "views": 3}""")) {
            write(*some, symbols = circles)
            layoutsFile.writeText(text)
            val old = viewsFile.readText()
            val start = Start().load()
            assertEquals(text, setOf(SessionLook()), start.looks.values.toSet())
            assertEquals(text, layoutsFile.readText())
            assertEquals(text, old, viewsFile.readText())
        }
    }

    @Test
    fun aChangeSetsADamagedFileAsideAndLeavesANewerOne() = runBlocking {
        write(*some)
        layoutsFile.writeText("{")
        assertTrue(Start().load().layouts.change { it.withDefault("calm") })
        assertEquals("{", File(layoutsFile.path + ".broken").readText())
        val next = Start().load()
        // Not converted after the choice.
        assertEquals("calm" to emptyList<Any>(), next.all.defaultId to next.all.own)

        val newer = """{"version": 2, "layouts": []}"""
        layoutsFile.writeText(newer)
        val start = Start().load()
        assertFalse(start.layouts.change { it.withDefault("compact") })
        assertEquals("until the app ends", "compact", start.all.defaultId)
        assertEquals(newer, layoutsFile.readText())
    }

    @Test
    fun aDamagedOrNewerFileOfTheViewsIsNotConverted() = runBlocking {
        val newer = """{"version": 2, "has_now": true, "views": [{"id": "a", "name": "Mine", "type": "sessions", "settings": {"summaries": false}}]}"""
        for (text in listOf("{", """{"version": 1, "views": []}""", """{"version": 2, "views": {}}""", newer)) {
            write(symbols = circles)
            viewsFile.writeText(text)
            layoutsFile.delete()
            assertFalse(Start().load().all.isConverted)
            assertEquals(text, viewsFile.readText())
            assertFalse(text, layoutsFile.exists())
        }
        // Once the views can be read, they are, and a default that was chosen meanwhile stays.
        assertTrue(Start().load().layouts.change { it.withDefault("calm") })
        write(*some, symbols = circles)
        val start = Start().load()
        assertEquals("calm", start.all.defaultId)
        assertEquals(lookOfSwitches(some[1].second, circles), start.looks["Short"])
    }

    @Test
    fun whatANewerVersionAddedIsWrittenBack() = runBlocking {
        write(*some)
        val stored = """
            {"version": 1, "default": "a", "converted": true, "later": {"b": 1}, "layouts": [
              {"id": "a", "name": "Mine", "colour": "red", "choices": {"context": "bar", "title": "below", "summary": false, "sound": 3}}]}
        """
        layoutsFile.writeText(stored)
        val start = Start().load()
        assertNull(start.all["b"])
        assertTrue(start.layouts.change { it.renamed("a", "Ours").withLook("a", checkNotNull(it["a"]).look.copy(stripes = true)) })
        val written = json(layoutsFile)
        val expected = checkNotNull(jsonObjectOf(stored))
        assertEquals(expected - "layouts", written - "layouts")
        val one = SessionLayouts.fromJson(written).own.single().stored
        assertEquals("\"red\"", one["colour"].toString())
        assertEquals("\"Ours\"", one["name"].toString())
        val choices = one["choices"] as JsonObject
        assertEquals(listOf("\"bar\"", "\"below\"", "false", "3", "true"), listOf("context", "title", "summary", "sound", "stripes").map { choices[it].toString() })
    }
}
