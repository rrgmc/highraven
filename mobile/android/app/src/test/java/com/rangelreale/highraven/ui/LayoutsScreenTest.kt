package com.rangelreale.highraven.ui

import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.semantics.getOrNull
import androidx.compose.ui.test.SemanticsMatcher
import androidx.compose.ui.test.assert
import androidx.compose.ui.test.assertCountEquals
import androidx.compose.ui.test.assertHasNoClickAction
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsNotDisplayed
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertIsNotSelected
import androidx.compose.ui.test.assertIsOff
import androidx.compose.ui.test.assertIsOn
import androidx.compose.ui.test.assertIsSelected
import androidx.compose.ui.test.hasAnyAncestor
import androidx.compose.ui.test.hasClickAction
import androidx.compose.ui.test.hasSetTextAction
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.isDialog
import androidx.compose.ui.test.junit4.StateRestorationTester
import androidx.compose.ui.test.junit4.v2.createComposeRule
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performTextReplacement
import com.rangelreale.highraven.meaning.PillLook
import com.rangelreale.highraven.meaning.PillLooks
import com.rangelreale.highraven.meaning.ChosenLook
import com.rangelreale.highraven.meaning.RowsLook
import com.rangelreale.highraven.meaning.SessionLayouts
import com.rangelreale.highraven.meaning.SessionListSettings
import com.rangelreale.highraven.meaning.SessionLook
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.Views
import com.rangelreale.highraven.meaning.jsonObjectOf
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/** The page of the layouts, that of one, and its preview. */
@RunWith(RobolectricTestRunner::class)
// Wider than this, Robolectric never comes to rest while a dialog has a text field with the focus.
@Config(qualifiers = "w320dp-h891dp")
class LayoutsScreenTest {
    @get:Rule
    val compose = createComposeRule()

    private var layouts by mutableStateOf(SessionLayouts().added("mine", "Mine", SessionLook()))
    private val restoration = StateRestorationTester(compose)
    private var timesBack = 0

    private fun view(id: String, layout: String) = View(id, id, View.SESSIONS, SessionListSettings(layout = layout).toJson())
    private val views = Views(listOf(view("a", "mine"), view("b", ""), view("c", "gone"), view("d", "mine"), View("e", "e", View.ACTIVITY)))

    private fun show(looks: PillLooks = PillLooks()) = restoration.setContent {
        CompositionLocalProvider(LocalPillLooks provides looks) {
            HighRavenTheme { LayoutsScreen(layouts, views, { how -> layouts = how(layouts) }, { timesBack++ }) }
        }
    }

    private val mine get() = checkNotNull(layouts["mine"]).look

    private fun row(text: String) = compose.onNode(hasText(text) and hasClickAction()).performScrollTo()
    private fun open(name: String) = row(name).performClick()
    private fun back() = compose.onNodeWithContentDescription("Back").performClick()
    private fun more(name: String, action: String) {
        compose.onNodeWithContentDescription("More for $name").run { if (name == "Mine 2") this else performScrollTo() }.performClick()
        compose.onNodeWithText(action).performClick()
    }

    private fun inDialog(text: String) = compose.onNode(hasText(text) and hasClickAction() and hasAnyAncestor(isDialog()))

    private fun choose(row: String, choice: String) {
        row(row).performClick()
        compose.onNode(hasText(choice) and SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, "Not chosen")).performClick()
    }

    /** The invented session with this title, as TalkBack reads it. */
    private fun sample(title: String): String = compose.onNode(hasText(title)).fetchSemanticsNode().config.let { config ->
        (config[SemanticsProperties.Text].map { it.text } + config.getOrNull(SemanticsProperties.ContentDescription).orEmpty()).joinToString("; ")
    }

    private val asking = "Fix the login button on phones"
    private val atWork = "Dark theme for the blog"
    private val branches = "Read the new tax rates"
    private val failed = "Make the search find older posts"

    @Test
    fun thePageListsTheLayoutsAndTheirUse() {
        show()
        for (name in listOf("Mine", "Everything", "Compact", "Pull requests")) row(name).assertExists()
        row("Mine").assert(hasText("2 views use this layout."))
        // One that follows the default counts for it, and so does one whose layout is gone.
        compose.onNode(hasText("Everything")).performScrollTo().assert(hasText("2 views use this layout.") and hasText("Default"))
        row("Calm").assert(hasText("No view uses this layout.") and hasText("What matters now"))
        choose("Default layout", "Mine")
        assertEquals("mine", layouts.defaultId)
        row("4 views use this layout.").assert(hasText("Mine") and hasText("Default"))
        back()
        assertEquals(1, timesBack)
    }

    @Test
    fun aLayoutIsAddedRenamedCopiedAndDeleted() {
        show()
        row("Add a layout…").performClick()
        compose.onNode(hasSetTextAction()).performTextReplacement("Calm")
        inDialog("Add").performClick()
        assertEquals("a name that is taken gets a number", listOf("Mine", "Calm 2"), layouts.own.map { it.name })
        // Its page opens.
        compose.onNodeWithText("No view uses this layout.").assertIsDisplayed()
        row("Name").performClick()
        compose.onNode(hasSetTextAction()).performTextReplacement(" ")
        inDialog("Rename").assertIsNotEnabled()
        compose.onNode(hasSetTextAction()).performTextReplacement("Quiet")
        inDialog("Rename").performClick()
        assertEquals(listOf("Mine", "Quiet"), layouts.own.map { it.name })
        back()

        more("Mine", "Duplicate")
        assertEquals(listOf("Mine", "Quiet", "Mine 2"), layouts.own.map { it.name })
        more("Mine 2", "Delete…")
        compose.onNode(hasText("No view uses this layout.") and hasAnyAncestor(isDialog())).assertExists()
        inDialog("Delete").performClick()
        // The page of the deleted one closes.
        compose.onNodeWithText("Session layouts").assertIsDisplayed()

        choose("Default layout", "Mine")
        more("Mine", "Delete…")
        compose.onNodeWithText("4 views use this layout, and follow the default then: Full. It is the default layout. Full takes its place.").assertExists()
        inDialog("Cancel").performClick()
        assertEquals(2, layouts.own.size)
        more("Mine", "Delete…")
        inDialog("Delete").performClick()
        assertEquals(listOf("Quiet") to "full", layouts.own.map { it.name } to layouts.defaultId)
    }

    @Test
    fun aBuiltInOneIsChangedAndReset() {
        val came = checkNotNull(layouts["compact"])
        show()
        open("Compact")
        compose.onNodeWithText("This layout is built in, so it keeps its name.", substring = true).performScrollTo().assertIsDisplayed()
        compose.onAllNodesWithText("Name").assertCountEquals(0)
        assertTrue(sample(atWork), "3 of 6" in sample(atWork))
        compose.onNodeWithContentDescription("More for Compact").performClick()
        for (missing in listOf("Rename…", "Delete…", "Reset…")) compose.onAllNodesWithText(missing).assertCountEquals(0)
        compose.onNodeWithText("Duplicate").performClick()
        val copy = layouts.own.last()
        assertEquals("Compact 2" to came.look, copy.name to copy.look)
        back()

        open("Compact")
        row("Summary").performClick()
        assertEquals(came.look.copy(summary = true), layouts["compact"]?.look)
        assertEquals("the copy stays", came.look, layouts.own.last().look)
        back()
        row("Compact").assert(hasText("Changed"))
        more("Compact", "Reset…")
        inDialog("Cancel").performClick()
        assertTrue(layouts.isChanged("compact"))
        more("Compact", "Reset…")
        inDialog("Reset").performClick()
        assertEquals(came, layouts["compact"])
        compose.onAllNodesWithText("Changed").assertCountEquals(0)
    }

    /** What a menu offers: each choice counts, and there is no other. The first one is chosen at first, and at the end. */
    private fun <Value> allCount(row: String, offered: List<Pair<String, Value>>, current: () -> Value) {
        val first = offered.first().first
        for ((choice, expected) in offered.drop(1) + offered.first()) {
            choose(row, choice)
            assertEquals("$row: $choice", expected, current())
            row(row).assert(hasText(choice))
        }
        row(row).performClick()
        val texts = compose.onAllNodes(SemanticsMatcher.keyIsDefined(SemanticsProperties.StateDescription) and hasAnyAncestor(SemanticsMatcher.keyIsDefined(SemanticsProperties.IsPopup)))
            .fetchSemanticsNodes().map { it.config[SemanticsProperties.Text].first().text }
        assertEquals(row, offered.map { it.first }, texts)
        compose.onNode(hasText(first) and SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, "Chosen")).performClick()
    }

    /** A pill and one of its choices, as TalkBack says it. */
    private fun segment(name: String) = compose.onNodeWithContentDescription(name).performScrollTo()

    /** With the words of docs/design.md, "The choices", and nothing that a phone does not offer. */
    @Test
    fun everyChoiceCounts() {
        val before = SessionLook() // the first of each menu
        layouts = layouts.withLook("mine", before)
        show()
        open("Mine")
        fun <Value> all(row: String, values: List<Value>, texts: List<String>, with: SessionLook.(Value) -> SessionLook) {
            assertEquals(row, values.size, texts.size)
            allCount(row, texts.zip(values.map { before.with(it) })) { mine }
        }
        all("Status", SessionLook.Mark.entries, listOf("Label", "Colored circle")) { copy(status = it) }
        all("Project's place", SessionLook.ProjectPlace.entries, listOf("With the other pills", "Also a picture at the left", "After the title")) { copy(projectPlace = it) }
        all("Progress", SessionLook.Progress.entries, listOf("On a line of its own", "On its own line, without text", "Only the count", "Hidden")) { copy(progress = it) }
        all("Branches", SessionLook.Branches.entries, listOf("One line", "Up to 1", "Up to 2", "Up to 3", "Up to 5", "Hidden")) { copy(branches = it) }
        all("Pull requests", SessionLook.Pulls.entries, listOf("With their checks", "With checks unless all passed", "Only with a problem", "Summary in one line", "Hidden")) { copy(pulls = it) }
        all("Context size", SessionLook.Context.entries, listOf("Always", "Only from 80%", "Hidden")) { copy(context = it) }

        val pills = listOf<Pair<String, SessionLook.(SessionLook.Field) -> SessionLook>>(
            "Project" to { copy(project = it) },
            "Account" to { copy(account = it) },
            "Agent" to { copy(agent = it) },
            "Machine" to { copy(machine = it) },
        )
        for ((pill, with) in pills) {
            val was = mine
            for ((field, text) in SessionLook.Field.entries.zip(listOf("Name", "Icon", "Hidden"))) {
                segment("$pill, $text").performClick()
                assertEquals("$pill: $text", was.with(field), mine)
                segment("$pill, $text").assertIsSelected()
            }
            segment("$pill, Name").assertIsNotSelected()
        }

        for ((name, of) in listOf<Pair<String, (SessionLook) -> Boolean>>("Summary" to { it.summary }, "Last activity" to { it.lastActivity })) {
            row(name).assertIsOn().performClick()
            assertEquals(name, false, of(mine))
            row(name).assertIsOff()
        }
        row("Wide progress bars").assertIsOff().performClick().assertIsOn()
        assertEquals(true, mine.wideBars)
    }

    /** A label would leave the title too little room. Its place comes back with the circle. */
    @Test
    fun onlyACircleHasTheTitleBesideIt() {
        layouts = layouts.withLook("mine", SessionLook(status = SessionLook.Mark.Symbol))
        show()
        open("Mine")
        val disabled = SemanticsMatcher.keyIsDefined(SemanticsProperties.Disabled)
        val looks = SessionLook.Title.entries.map { mine.copy(title = it) }
        allCount("Title", listOf("On its own line", "Beside the status").zip(looks)) { mine }
        choose("Title", "Beside the status")
        choose("Status", "Label")
        row("Title").assert(disabled and hasText("On its own line"))
        choose("Status", "Colored circle")
        row("Title").assert(!disabled and hasText("Beside the status"))
        assertEquals(looks.last(), mine)
    }

    /** The others wait for nothing, also where nothing shows. */
    @Test
    fun onlyTheWidthOfTheBarsNeedsThem() {
        val hidden = SessionLook.Field.Hidden
        layouts = layouts.withLook(
            "mine",
            SessionLook(
                status = SessionLook.Mark.Symbol, // the place of the title needs it
                project = hidden, account = hidden, agent = hidden, machine = hidden,
                progress = SessionLook.Progress.Hidden, branches = SessionLook.Branches.Hidden, pulls = SessionLook.Pulls.Hidden,
                context = SessionLook.Context.Hidden, summary = false, lastActivity = false,
            ),
        )
        show()
        open("Mine")
        val disabled = SemanticsMatcher.keyIsDefined(SemanticsProperties.Disabled)
        for ((choice, counts) in listOf("Only the count" to false, "On its own line, without text" to true, "On a line of its own" to true, "Hidden" to false)) {
            choose("Progress", choice)
            compose.onAllNodes(disabled).assertCountEquals(if (counts) 0 else 1)
            row("Wide progress bars").assert(if (counts) !disabled else disabled)
        }
    }

    /** It shows as in Full, and the file keeps its own until another is chosen. */
    @Test
    fun whatOnlyTheDesktopOffersStays() {
        val stored = """{"version": 1, "layouts": [{"id": "mine", "name": "Mine", "choices":
            {"branches": "all", "title": "below_with_state", "pills": "left", "working_time": false}}]}"""
        layouts = SessionLayouts.fromJson(checkNotNull(jsonObjectOf(stored)))
        show()
        open("Mine")
        row("Branches").assert(hasText("One line")).performClick()
        compose.onNode(hasText("One line") and SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, "Chosen")).performClick()
        row("Summary").performClick()
        val choices = checkNotNull(layouts["mine"]).choices
        assertEquals(
            listOf("\"all\"", "\"below_with_state\"", "\"left\"", "false", "false"),
            listOf("branches", "title", "pills", "working_time", "summary").map { choices[it].toString() },
        )
        // Shown as in Full, too.
        row("Title").assert(hasText("On its own line"))
        compose.onAllNodesWithText("Working time", substring = true, ignoreCase = true).assertCountEquals(0)
    }

    /** One setting for every view, whatever its layout is, and beside what a newer version wrote. */
    @Test
    fun theRowsOfAllListsAreSetAboveTheLayouts() {
        val stored = """{"version": 1, "rows": {"highlight": "blinks", "font": 3, "stripes": false}, "layouts": []}"""
        layouts = SessionLayouts.fromJson(checkNotNull(jsonObjectOf(stored)))
        val before = layouts
        show()
        compose.onNodeWithText("All lists").assertIsDisplayed()
        compose.onNodeWithText("A view sorted by last activity never shows the highlight.", substring = true).assertExists()
        row("Shade every other session").assertIsOff().performClick().assertIsOn()
        assertEquals("""{"highlight":"blinks","font":3,"stripes":true,"spacing":"tight","edges":true}""", layouts.toJson()["rows"].toString())

        val striped = RowsLook(stripes = true)
        allCount("Space between sessions", listOf("Small", "Medium", "Large").zip(RowsLook.Spacing.entries.map { striped.copy(spacing = it) })) { layouts.rows }
        allCount("Highlight the last active session", listOf("Off", "For 15 seconds", "Always").zip(RowsLook.Highlighted.entries.map { striped.copy(highlight = it) })) { layouts.rows }
        choose("Highlight the last active session", "Always")
        assertEquals("""{"highlight":"stays","font":3,"stripes":true,"spacing":"tight","edges":true}""", layouts.toJson()["rows"].toString())
        row("Color sessions that need you").assertIsOn().performClick().assertIsOff()
        assertEquals("""{"highlight":"stays","font":3,"stripes":true,"spacing":"tight","edges":false}""", layouts.toJson()["rows"].toString())
        assertEquals("no layout changes", before.all, layouts.all)
    }

    @Test
    fun thePreviewFollowsTheRowsOfAllLists() {
        fun height() = compose.onNode(hasText(asking)).fetchSemanticsNode().size.height
        show()
        open("Mine")
        val tight = height()
        back()
        choose("Space between sessions", "Large")
        open("Mine")
        assertTrue("$tight ${height()}", height() > tight)
    }

    @Test
    fun thePreviewFollowsEachChoiceAndStaysInSight() {
        show(PillLooks().with(ChosenLook("agent", "claude", PillLook(shows = PillLook.Shows.Text, text = "Cl"))))
        open("Mine")
        compose.onNodeWithText("Preview, with invented sessions").assertIsDisplayed()
        for (title in listOf(asking, atWork, branches, failed)) compose.onNode(hasText(title)).assertHasNoClickAction()
        fun has(title: String, vararg parts: String) = parts.forEach { assertTrue("$it: ${sample(title)}", it in sample(title)) }
        has(asking, "Should I change it?", "Needs you", "Project: shop", "Machine: air", "Account: work")
        has(atWork, "3/6 Use them in the code examples")
        has(branches, "All seven repositories", "shop-api · tax-rates", "+6")
        has(failed, "5-hour limit, resets")
        compose.onNodeWithText("The title, a question and the reason of a failure always show.", substring = true).assertExists()

        choose("Status", "Colored circle")
        // Without a word on the screen TalkBack still has it.
        has(asking, "Needs you")
        choose("Branches", "Up to 2")
        has(branches, "#41 conflict", "5 more")
        segment("Agent, Icon").performClick()
        has(asking, "Agent: Claude")
        segment("Account, Hidden").performClick()
        assertTrue("Account" !in sample(asking))
        // At the last choices the first session is still at the top.
        row("Last activity").assertIsDisplayed()
        compose.onNode(hasText(asking)).assertIsDisplayed()
    }

    private fun previewScrollsWithTheChoices() {
        show()
        open("Mine")
        compose.onNodeWithText("Preview, with invented sessions").assertIsDisplayed()
        row("Last activity").assertIsDisplayed()
        compose.onNodeWithText("Preview, with invented sessions").assertIsNotDisplayed()
        choose("Context size", "Hidden")
        assertEquals(SessionLook.Context.Hidden, mine.context)
    }

    @Test
    @Config(fontScale = 2f)
    fun withLargeTextThePreviewScrollsTooAndThePillsHaveMenus() {
        previewScrollsWithTheChoices()
        choose("Project", "Icon")
        assertEquals(SessionLook.Field.Icon, mine.project)
    }

    @Test
    @Config(qualifiers = "w891dp-h320dp-land")
    fun onItsSideThePreviewScrollsToo() = previewScrollsWithTheChoices()

    @Test
    fun thePageStaysWhenTheSystemTakesTheAppAway() {
        show()
        open("Mine")
        row("Name").performClick()
        compose.onNode(hasSetTextAction()).performTextReplacement("Half a na")
        restoration.emulateSavedInstanceStateRestore()
        inDialog("Rename").performClick()
        assertEquals("Half a na", layouts["mine"]?.name)
        row("Status").assertExists()
    }
}
