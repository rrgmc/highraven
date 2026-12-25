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
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertIsNotDisplayed
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertIsOff
import androidx.compose.ui.test.assertIsOn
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
        row("Show the summary").performClick()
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

    /** With the words of docs/milestones.md, M24, and nothing that it does not offer. */
    @Test
    fun everyChoiceCounts() {
        // With the first one of each menu.
        val full = SessionLook(project = SessionLook.Field.Always, account = SessionLook.Field.Always, machine = SessionLook.Field.Always)
        layouts = layouts.withLook("mine", full)
        show()
        open("Mine")
        fun check(row: String, choice: String, expected: SessionLook) {
            choose(row, choice)
            assertEquals("$row: $choice", expected, mine)
            row(row).assert(hasText(choice))
        }
        fun all(row: String, choices: List<Pair<String, SessionLook>>) {
            for ((choice, expected) in choices + choices.first()) if (mine != expected) check(row, choice, expected)
            row(row).performClick()
            val offered = compose.onAllNodes(SemanticsMatcher.keyIsDefined(SemanticsProperties.StateDescription) and hasAnyAncestor(SemanticsMatcher.keyIsDefined(SemanticsProperties.IsPopup)))
                .fetchSemanticsNodes().map { it.config[SemanticsProperties.Text].first().text }
            assertEquals(row, choices.map { it.first }, offered)
            compose.onNode(hasText(choices.first().first) and SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, "Chosen")).performClick()
        }
        all("Agent state", SessionLook.Mark.entries.zip(listOf("Label", "Colored circle", "Hidden")).map { (it, text) -> text to full.copy(state = it) })
        all("Work status", SessionLook.Mark.entries.zip(listOf("Label", "Colored square", "Hidden")).map { (it, text) -> text to full.copy(status = it) })
        all("Space between the rows", SessionLook.Spacing.entries.zip(listOf("Small", "Medium", "Large")).map { (it, text) -> text to full.copy(spacing = it) })
        val fields = SessionLook.Field.entries.zip(listOf("Always", "When the sessions differ", "As an icon", "Hidden"))
        all("Project", fields.map { (it, text) -> text to full.copy(project = it) })
        val ofAccount = SessionLook.Field.entries.zip(listOf("Always", "With more than one account", "As an icon", "Hidden"))
        all("Account", ofAccount.map { (it, text) -> text to full.copy(account = it) })
        all("Machine", fields.map { (it, text) -> text to full.copy(machine = it) })
        check("Agent", "Always", full.copy(agent = SessionLook.Field.Always))
        check("Agent", "Hidden", full)
        all("Context size", SessionLook.Context.entries.zip(listOf("Number", "Number, only from 80%", "Hidden")).map { (it, text) -> text to full.copy(context = it) })
        all("Progress", SessionLook.Progress.entries.zip(listOf("Bar and step", "Only the count", "Hidden")).map { (it, text) -> text to full.copy(progress = it) })
        all("Checks", SessionLook.ChecksShown.entries.zip(listOf("Always", "Unless all passed", "Hidden")).map { (it, text) -> text to full.copy(checks = it) })
        all("Pull requests", SessionLook.Pulls.entries.zip(listOf("All", "Only with a problem", "Hidden")).map { (it, text) -> text to full.copy(pulls = it) })
        choose("Pull requests", "Hidden")
        row("Checks").assertIsNotEnabled()
        choose("Pull requests", "All")
        row("Checks").assertIsEnabled()

        for (number in 1..5) check("Branches", "At most $number", full.copy(repositories = SessionLook.Repositories.AtMost, mostRepositories = number))
        compose.onAllNodesWithText("At most 6").assertCountEquals(0)
        compose.onNodeWithText("Those with a problem come first", substring = true).assertExists()
        check("Branches", "Hidden", full.copy(repositories = SessionLook.Repositories.Hidden, mostRepositories = 5))
        check("Branches", "One line", full.copy(mostRepositories = 5))

        layouts = layouts.withLook("mine", full)
        val switches = listOf<Pair<String, (SessionLook) -> Boolean>>(
            "Highlight the last active one" to { it.highlightsLatest },
            "Fade the highlight after 15 seconds" to { it.highlightFades }, // which has an effect now
            "Shade every other row" to { it.stripes },
            "Show the last activity" to { it.lastActivity },
            "Show the summary" to { it.summary },
        )
        for ((name, of) in switches) {
            val was = of(mine)
            row(name).run { if (was) assertIsOn() else assertIsOff() }.performClick()
            assertEquals(name, !was, of(mine))
        }
    }

    /** It shows what comes nearest, and the file keeps its own until another is chosen. */
    @Test
    fun whatOnlyTheDesktopOffersStays() {
        val stored = """{"version": 1, "layouts": [{"id": "mine", "name": "Mine", "choices":
            {"repositories": "at_most", "most_repositories": 12, "context": "bar", "title": "beside", "working_time": false}}]}"""
        layouts = SessionLayouts.fromJson(checkNotNull(jsonObjectOf(stored)))
        show()
        open("Mine")
        row("Context size").assert(hasText("Number"))
        row("Branches").assert(hasText("At most 5")).performClick()
        compose.onNode(hasText("At most 5") and SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, "Chosen")).performClick()
        row("Shade every other row").performClick()
        val choices = checkNotNull(layouts["mine"]).choices
        assertEquals(listOf("12", "\"bar\"", "\"beside\"", "false", "true"), listOf("most_repositories", "context", "title", "working_time", "stripes").map { choices[it].toString() })
        compose.onAllNodesWithText("Title").assertCountEquals(0)
        compose.onAllNodesWithText("Working time", substring = true, ignoreCase = true).assertCountEquals(0)
    }

    @Test
    fun thePreviewFollowsEachChoiceAndStaysInSight() {
        layouts = layouts.withLook("mine", SessionLook(account = SessionLook.Field.Always))
        show(PillLooks().with(ChosenLook("agent", "claude", PillLook(shows = PillLook.Shows.Text, text = "Cl"))))
        open("Mine")
        compose.onNodeWithText("Preview, with invented sessions").assertIsDisplayed()
        for (title in listOf(asking, atWork, branches, failed)) compose.onNode(hasText(title)).assertHasNoClickAction()
        fun has(title: String, vararg parts: String) = parts.forEach { assertTrue("$it: ${sample(title)}", it in sample(title)) }
        has(asking, "Should I change it?", "Needs input", "Project: shop", "Machine: air", "Account: work")
        has(atWork, "Use them in the code examples", "50%")
        has(branches, "All seven repositories", "shop · tax-rates", "+6")
        has(failed, "5-hour limit, resets")

        choose("Agent state", "Colored circle")
        choose("Work status", "Colored square")
        // Without a word on the screen TalkBack still has it.
        has(asking, "Needs input")
        choose("Branches", "At most 2")
        has(branches, "#41 conflict", "5 more")
        choose("Agent", "As an icon")
        has(asking, "Agent: Claude")
        choose("Account", "With more than one account")
        assertTrue("Account" !in sample(asking))
        // At the last choices the first session is still at the top.
        row("Checks").assertIsDisplayed()
        compose.onNode(hasText(asking)).assertIsDisplayed()
    }

    /** Nothing that a layout chooses hides why a session waits or failed. */
    @Test
    fun theWordsThatMatterAlwaysShow() {
        layouts = layouts.withLook(
            "mine",
            SessionLook(
                state = SessionLook.Mark.Hidden, status = SessionLook.Mark.Hidden, progress = SessionLook.Progress.Hidden, summary = false,
                repositories = SessionLook.Repositories.Hidden, pulls = SessionLook.Pulls.Hidden,
            ),
        )
        show()
        open("Mine")
        assertTrue("Should I change it?" in sample(asking))
        assertTrue("5-hour limit" in sample(failed))
        compose.onNodeWithText("The title, a question and the reason of a failure always show.", substring = true).assertExists()
    }

    private fun previewScrollsWithTheChoices() {
        show()
        open("Mine")
        compose.onNodeWithText("Preview, with invented sessions").assertIsDisplayed()
        row("Checks").assertIsDisplayed()
        compose.onNodeWithText("Preview, with invented sessions").assertIsNotDisplayed()
        choose("Checks", "Hidden")
        assertEquals(SessionLook.ChecksShown.Hidden, mine.checks)
    }

    @Test
    @Config(fontScale = 2f)
    fun withLargeTextThePreviewScrollsToo() = previewScrollsWithTheChoices()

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
        row("Agent state").assertExists()
    }
}
