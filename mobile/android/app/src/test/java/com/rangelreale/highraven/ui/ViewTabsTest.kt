package com.rangelreale.highraven.ui

import androidx.compose.foundation.layout.Column
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.SemanticsActions
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.test.SemanticsMatcher
import androidx.compose.ui.test.SemanticsNodeInteraction
import androidx.compose.ui.test.assert
import androidx.compose.ui.test.assertCountEquals
import androidx.compose.ui.test.assertHasNoClickAction
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertIsNotSelected
import androidx.compose.ui.test.assertIsOff
import androidx.compose.ui.test.assertIsOn
import androidx.compose.ui.test.assertIsSelected
import androidx.compose.ui.test.hasAnyAncestor
import androidx.compose.ui.test.hasClickAction
import androidx.compose.ui.test.hasContentDescription
import androidx.compose.ui.test.hasScrollToNodeAction
import androidx.compose.ui.test.hasSetTextAction
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.isDialog
import androidx.compose.ui.test.junit4.StateRestorationTester
import androidx.compose.ui.test.junit4.v2.createComposeRule
import androidx.compose.ui.test.longClick
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.onRoot
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performScrollToIndex
import androidx.compose.ui.test.performScrollToNode
import androidx.compose.ui.test.performTextReplacement
import androidx.compose.ui.test.performTouchInput
import androidx.compose.ui.test.swipeLeft
import com.rangelreale.highraven.R
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.live.SampleBoard
import com.rangelreale.highraven.live.busy
import com.rangelreale.highraven.meaning.FinishedPlace
import com.rangelreale.highraven.meaning.GroupLevel
import com.rangelreale.highraven.meaning.RowsLook
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionAttention
import com.rangelreale.highraven.meaning.SessionFilter
import com.rangelreale.highraven.meaning.SessionLayouts
import com.rangelreale.highraven.meaning.SessionListSettings
import com.rangelreale.highraven.meaning.SessionLook
import com.rangelreale.highraven.meaning.SessionOrder
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.Views
import com.rangelreale.highraven.meaning.jsonObjectOf
import com.rangelreale.highraven.sampleAttention
import com.rangelreale.highraven.store.BoardData
import com.rangelreale.highraven.store.ViewList
import kotlinx.coroutines.delay
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
// Wider than this, Robolectric never comes to rest while a dialog has a text field with the focus.
@Config(qualifiers = "w320dp-h891dp")
class ViewTabsTest {
    @get:Rule
    val compose = createComposeRule()

    private val sample = SampleBoard()
    private var board by mutableStateOf(SampleBoard.connected)
    private var views by mutableStateOf(Views(listOf(ViewList.byProjectView("By project"))))
    private val restoration = StateRestorationTester(compose)
    private lateinit var look: Look
    private var lastView: String? = null

    private var timesLayoutsOpened = 0

    private fun show(types: ViewTypes = viewTypesOf(sample), layouts: () -> SessionLayouts = { SessionLayouts() }, vararg more: View) {
        views = views.copy(views = views.views + more)
        restoration.setContent {
            CompositionLocalProvider(LocalClock provides { SampleBoard.now }, LocalLayouts provides ShownLayouts(layouts()) { timesLayoutsOpened++ }) {
                HighRavenTheme {
                    // The app has read none of its files yet as it starts, also when it comes back.
                    var hasRead by remember { mutableStateOf(false) }
                    LaunchedEffect(Unit) {
                        delay(100)
                        hasRead = true
                    }
                    Shell(
                        if (hasRead) board else BoardState(),
                        ShellActions(onViews = { how -> views = how(views) }),
                        views = views.takeIf { hasRead },
                        look = rememberLook().also { look = it },
                        types = types,
                        lastView = { lastView },
                    )
                }
            }
        }
        compose.mainClock.advanceTimeBy(200)
    }

    /** After the system took the app away. */
    private fun comeBack() {
        restoration.emulateSavedInstanceStateRestore()
        compose.mainClock.advanceTimeBy(200)
    }

    private fun flat(id: String, name: String, settings: SessionListSettings = SessionListSettings(group = emptyList())) =
        View(id, name, View.SESSIONS, settings.toJson())

    private val names get() = views.views.map { it.name }
    private fun settings(at: Int) = SessionListSettings.fromJson(views.views[at].settings)

    private fun tab(name: String) =
        compose.onNode(hasText(name) and SemanticsMatcher.expectValue(SemanticsProperties.Role, Role.Tab))

    private fun isShown(name: String) =
        assertTrue(name, tab(name).fetchSemanticsNode().config[SemanticsProperties.Selected])

    private fun menu(name: String, action: String) {
        tab(name).performScrollTo().performTouchInput { longClick() }
        compose.onNodeWithText(action).performClick()
    }

    private fun SemanticsNodeInteraction.can(): Map<String, () -> Boolean> =
        fetchSemanticsNode().config[SemanticsActions.CustomActions].associate { it.label to it.action }

    private fun inDialog(text: String) = compose.onNode(hasText(text) and hasClickAction() and hasAnyAncestor(isDialog()))

    private fun row(text: String) = compose.onNode(hasText(text) and hasClickAction()).performScrollTo()

    private fun choose(row: String, choice: String) {
        row(row).performClick()
        compose.onNode(hasText(choice) and SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, "Not chosen")).performClick()
    }

    private fun formTab(name: String) =
        compose.onNode(hasText(name) and SemanticsMatcher.expectValue(SemanticsProperties.Role, Role.Tab)).performScrollTo()

    private fun openForm() = compose.onNodeWithContentDescription("Filter and groups").performClick()
    private fun back() = compose.onNodeWithContentDescription("Back").performClick()

    @Test
    fun aViewIsAddedAndItsFormOpens() {
        show(ViewTypes(SessionsType(sample)))
        compose.onNodeWithContentDescription("Add a view").performClick()
        // There is only one type, so nothing to choose.
        compose.onAllNodesWithText("The sessions of every computer, in groups").assertCountEquals(0)
        compose.onNode(hasSetTextAction()).performTextReplacement("Client work")
        inDialog("Add").performClick()
        assertEquals(listOf("By project", "Client work"), names)
        assertEquals("the desktop's defaults", SessionListSettings.ofNewView().toJson(), settings(1).toJson())
        compose.onNodeWithText("Filter and groups").assertIsDisplayed()
        compose.onNodeWithText("Client work").assertIsDisplayed()
        back()
        isShown("Client work")
    }

    @Test
    fun aViewIsRenamedMovedCopiedAndDeleted() {
        show(more = arrayOf(flat("b", "Flat")))
        menu("Flat", "Rename…")
        compose.onNode(hasSetTextAction()).performTextReplacement("  ")
        inDialog("Rename").assertIsNotEnabled()
        compose.onNode(hasSetTextAction()).performTextReplacement(" All ")
        inDialog("Rename").performClick()
        assertEquals(listOf("By project", "All"), names)

        menu("All", "Move left")
        assertEquals(listOf("All", "By project"), names)
        // It stays for another step, and says where the tab is.
        compose.onNodeWithText("Tab 1 of 2").assertExists()
        compose.onNodeWithText("Move left").assertIsNotEnabled()
        compose.onNodeWithText("Duplicate").performClick()
        assertEquals(listOf("All", "All 2", "By project"), names)
        compose.waitForIdle()
        isShown("All 2")

        menu("All", "Delete…")
        inDialog("Cancel").performClick()
        assertEquals(3, names.size)
        menu("All", "Delete…")
        inDialog("Delete").performClick()
        menu("All 2", "Delete…")
        inDialog("Delete").performClick()
        assertEquals(listOf("By project"), names)
        menu("By project", "Delete…")
        compose.onNodeWithText("The last view cannot be deleted.").assertExists()
        assertEquals(listOf("By project"), names)
    }

    /** A long press and a look at the screen alone would reach nobody who uses TalkBack. */
    @Test
    fun aTabSaysWhatCanBeDoneWithIt() {
        show(more = arrayOf(flat("b", "Flat"), flat("c", "Third")))
        assertEquals(
            setOf("Rename…", "Move right", "Duplicate", "Delete…", "Session layout…", "Filter and groups"),
            tab("By project").can().keys,
        )
        assertEquals("Rename, move, duplicate or delete", tab("Flat").fetchSemanticsNode().config[SemanticsActions.OnLongClick].label)
        val move = tab("Flat").can().getValue("Move right")
        compose.runOnIdle { move() }
        assertEquals(listOf("By project", "Third", "Flat"), names)
        val edit = tab("Third").can().getValue("Filter and groups")
        compose.runOnIdle { edit() }
        compose.onNodeWithText("Third").assertIsDisplayed()
        compose.onNodeWithText("Hidden").assertExists()
    }

    @Test
    fun oneSwipesFromTabToTabAndMovesTakeTheShownOneAlong() {
        show(more = arrayOf(flat("b", "Flat"), flat("c", "Third")))
        compose.onRoot().performTouchInput { swipeLeft() }
        compose.waitForIdle()
        isShown("Flat")
        compose.runOnIdle { views = views.moved("b", 1) }
        compose.waitForIdle()
        isShown("Flat")
        assertEquals(listOf("By project", "Third", "Flat"), names)
    }

    /** As Back does. */
    @Test
    fun theFirstViewShowsAgain() {
        show(more = arrayOf(flat("b", "Flat")))
        tab("Flat").performClick()
        compose.waitForIdle()
        assertEquals("b", look.view)
        compose.runOnIdle { look.showFirst() }
        compose.waitForIdle()
        isShown("By project")
        assertEquals("by-project" to null, look.view to look.nextView)
    }

    /** As with a notification, whatever covers the tabs by then. */
    @Test
    fun aResetKeepsTheView() {
        show(more = arrayOf(flat("b", "Flat")))
        tab("Flat").performClick()
        openForm()
        compose.runOnIdle { look.reset() }
        compose.waitForIdle()
        isShown("Flat")
    }

    @Test
    fun itBeginsWithTheLastView() {
        lastView = "b"
        show(more = arrayOf(flat("b", "Flat")))
        isShown("Flat")
        assertEquals("b", look.view)
        // From then on it is where one goes.
        tab("By project").performClick()
        comeBack()
        isShown("By project")
    }

    @Test
    fun aLastViewThatIsGoneGivesWayToTheFirst() {
        lastView = "gone"
        show(more = arrayOf(flat("b", "Flat")))
        isShown("By project")
        assertEquals("by-project", look.view)
    }

    @Test
    fun eachTabKeepsItsPlaceInItsList() {
        val many = (1..60).map { Session.fromJson(checkNotNull(jsonObjectOf("""{"id": "s$it", "title": "Number $it", "state": "working"}"""))) }
        board = board.copy(data = BoardData(many))
        val byTitle = SessionListSettings(group = emptyList(), order = SessionOrder.Title)
        show(more = arrayOf(flat("b", "One", byTitle), flat("c", "Two", byTitle)))
        tab("One").performClick()
        compose.waitForIdle()
        compose.onNode(hasScrollToNodeAction() and hasAnyAncestor(hasScrollToNodeAction())).performScrollToIndex(40)
        fun top() = compose.onAllNodes(hasText("Number", substring = true)).fetchSemanticsNodes().first().config[SemanticsProperties.Text].toString()
        val before = top()
        tab("Two").performClick()
        compose.waitForIdle()
        assertTrue(top() != before)
        tab("One").performClick()
        compose.waitForIdle()
        assertEquals(before, top())
        // Also over the form, and when the system took the app away.
        openForm()
        back()
        assertEquals(before, top())
        comeBack()
        isShown("One")
        assertEquals(before, top())
    }

    @Test
    fun theFilterIsMadeOfWhatThereIs() {
        views = Views(listOf(flat("a", "Mine", SessionListSettings(SessionFilter(machine = SessionFilter.Field(include = listOf("attic")))))))
        show()
        compose.onNodeWithText("Change the filter…").performClick()
        compose.onNodeWithText("This shows 0 sessions").assertIsDisplayed()
        formTab("Status").assert(hasContentDescription("Filters by something here").not())
        formTab("Project and machine").assert(hasContentDescription("Filters by something here")).performClick()
        val gone = compose.onNodeWithContentDescription("attic, which no session has now").performScrollTo()
        compose.onNodeWithText("With a broken outline", substring = true).assertExists()
        repeat(2) { gone.performClick() }
        assertEquals(SessionFilter(), settings(0).filter)
        gone.assertExists() // a tap too many takes nothing away
        compose.onNodeWithText("This shows 3 sessions").assertIsDisplayed()

        row("desk").performClick()
        assertEquals(listOf("desk"), settings(0).filter.machine.include)
        compose.onNodeWithText("This shows 2 sessions").assertIsDisplayed()
        row("desk").performClick()
        assertEquals(listOf("desk"), settings(0).filter.machine.exclude)
        compose.onNodeWithText("This shows 1 session").assertIsDisplayed()
        formTab("Status").performClick()
        choose("Last active", "Last 4 h")
        assertEquals(4L, settings(0).filter.maxAge.toHours())
        formTab("Status").assert(hasContentDescription("Filters by something here"))
        row("Clear the filter").performClick()
        assertEquals(SessionFilter(), settings(0).filter)
        row("Clear the filter").assertIsNotEnabled()
    }

    @Test
    fun attentionIsInTheFilterAndInTheGroups() {
        val sessions = board.data.sessions.mapIndexed { at, session ->
            if (at == 0) session.copy(attention = SessionAttention("quiet", counts = false, dimmed = true), switches = listOf("endless", "favorite")) else session
        }
        board = board.copy(data = board.data.copy(sessions = sessions, attention = sampleAttention))
        views = Views(listOf(flat("a", "Mine")))
        show()
        openForm()
        compose.onNodeWithText("Marked as").performScrollTo().assertIsDisplayed()
        row("Muted").performClick()
        assertEquals(listOf("quiet"), settings(0).filter.attention.include)
        compose.onNodeWithText("This shows 1 session").assertIsDisplayed()
        row("Muted").performClick()
        compose.onNodeWithText("This shows 2 sessions").assertIsDisplayed()
        row("Clear the filter").performClick()
        row("Normal").performClick()
        assertEquals("the default level is an empty text", listOf(""), settings(0).filter.attention.include)
        compose.onNodeWithText("This shows 2 sessions").assertIsDisplayed()
        row("Clear the filter").performClick()
        row("Ongoing").performClick()
        assertEquals(listOf("endless"), settings(0).filter.switches.include)
        compose.onNodeWithText("This shows 1 session").assertIsDisplayed()
        row("Clear the filter").performClick()
        // Only the favorites, or all but them.
        row("Favorite").performScrollTo().performClick()
        assertEquals(listOf("favorite"), settings(0).filter.switches.include)
        compose.onNodeWithText("This shows 1 session").assertIsDisplayed()
        row("Favorite").performClick()
        assertEquals(listOf("favorite") to emptyList<String>(), settings(0).filter.switches.let { it.exclude to it.include })
        compose.onNodeWithText("This shows 2 sessions").assertIsDisplayed()
        row("Clear the filter").performClick()

        formTab("View").performClick()
        choose("Group by", "Attention")
        assertEquals(listOf(GroupLevel.Attention), settings(0).group)
        back()
        // In the order of the collector's list.
        val tops = listOf("Normal", "Muted").map { compose.onNodeWithText(it).assertIsDisplayed().fetchSemanticsNode().boundsInRoot.top }
        assertEquals(tops.sorted(), tops)
    }

    @Test
    fun theHiddenOnesAreAmongTheWorkStatuses() {
        val old = SampleBoard.connected.data.sessions.first().copy(id = "claude:old", isArchived = true)
        board = board.copy(data = board.data.copy(archived = listOf(old)))
        views = Views(listOf(flat("a", "Mine"), View("f", "Activity", View.ACTIVITY)))
        show()
        openForm()
        fun says(choice: String, count: String, isMarked: Boolean = false) {
            row("Hidden").assert(SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, choice))
            compose.onNodeWithText("This shows $count").assertIsDisplayed()
            val mark = hasContentDescription("Filters by something here")
            formTab("Status").assert(if (isMarked) mark else mark.not())
            row("Clear the filter").let { if (isMarked) it.assertIsEnabled() else it.assertIsNotEnabled() }
        }
        // The tab, and the one field of that name.
        compose.onAllNodesWithText("Status").assertCountEquals(2)
        says("Left out", "3 sessions")
        row("Hidden").performClick()
        says("Not filtered", "4 sessions")
        row("Hidden").performClick()
        says("Shown", "1 session", isMarked = true)
        assertEquals(SessionFilter(), settings(0).filter)
        assertEquals(true to true, settings(0).archived to settings(0).onlyArchived)
        row("Hidden").performClick()
        says("Left out", "3 sessions")

        repeat(2) { row("Hidden").performClick() }
        row("Clear the filter").performClick()
        says("Left out", "3 sessions")
        // With the others they are no filter, so they stay.
        row("Hidden").performClick()
        row("Set aside").performClick()
        row("Clear the filter").performClick()
        says("Not filtered", "4 sessions")

        back()
        tab("Activity").performClick()
        compose.onNodeWithContentDescription("Filter and view").performClick()
        compose.onAllNodesWithText("Status").assertCountEquals(2)
        compose.onAllNodesWithText("Hidden").assertCountEquals(0)
    }

    @Test
    fun theGroupsAndTheOrderAreThoseOfTheDesktop() {
        show()
        openForm()
        formTab("View").performClick()
        choose("Group by", "Machine")
        assertEquals(listOf(GroupLevel.Machine), settings(0).group)
        choose("Level 2 of the groups", "then Project")
        assertEquals(listOf(GroupLevel.Machine, GroupLevel.Project), settings(0).group)
        row("Level 3 of the groups").assertExists()
        choose("Group by", "Project")
        assertEquals("it comes out to here", listOf(GroupLevel.Project), settings(0).group)
        choose("Group by", "No groups")
        assertEquals(emptyList<GroupLevel>(), settings(0).group)
        compose.onAllNodesWithText("Level 2 of the groups").assertCountEquals(0)

        compose.onNodeWithText("Newest first").assertExists()
        choose("Sort by", "Title")
        choose("Direction", "Z to A")
        assertTrue(settings(0).isReversed)
        choose("Sort by", "Last activity")
        compose.onNodeWithText("Oldest first").assertExists()
        compose.onAllNodesWithText("Then by").assertCountEquals(0)
        choose("Sort by", "Status")
        choose("Finished", "Last")
        choose("Then by", "Start")
        choose("Direction", "Oldest first")
        val byStatus = settings(0)
        assertEquals(
            listOf(SessionOrder.Status, FinishedPlace.Last, SessionOrder.Start, true),
            listOf(byStatus.order, byStatus.finished, byStatus.thenBy, byStatus.thenReversed),
        )
        choose("Sort by", "Finishes soonest")
        row("Then by").assertExists()
        compose.onAllNodes(hasText("Finished") and hasText("Last")).assertCountEquals(0)
        row("Needs input first").assertIsOn().performClick()
        assertEquals(false to SessionOrder.Finish, settings(0).needsInputFirst to settings(0).order)
        row("Favorites first").performScrollTo().assertIsOn().performClick()
        assertFalse(settings(0).favoritesFirst)
        row("Muted and on hold last").performScrollTo().assertIsOn().performClick()
        assertFalse(settings(0).heldLast)
    }

    private fun leftOf(name: String) =
        compose.onNodeWithText(name, useUnmergedTree = true).assertIsDisplayed().fetchSemanticsNode().boundsInRoot.left

    @Test
    fun aHeadingHasTheIconOfItsPillWhenTheViewShowsThem() {
        views = Views(listOf(flat("a", "All", SessionListSettings(group = listOf(GroupLevel.Project)))))
        show()
        val before = leftOf("shop")
        openForm()
        formTab("View").performClick()
        row("Show the icons of the groups").performScrollTo().assertIsOff().performClick()
        assertTrue(settings(0).groupIcons)
        back()
        assertTrue("$before", leftOf("shop") >= before + 16)
    }

    @Test
    fun aLevelOfAttentionAlwaysHasItsIcon() {
        views = Views(listOf(flat("a", "All", SessionListSettings(group = listOf(GroupLevel.Attention)))))
        board = board.copy(data = board.data.copy(attention = sampleAttention))
        show()
        val withIcon = leftOf("Normal")
        val levels = sampleAttention.levels.map { it.copy(icon = "") }
        compose.runOnIdle { board = board.copy(data = board.data.copy(attention = sampleAttention.copy(levels = levels))) }
        assertTrue("$withIcon", withIcon >= leftOf("Normal") + 16)
    }

    private val layouts = SessionLayouts().added("mine", "Mine", SessionLook(summary = false))

    @Test
    fun aViewChoosesItsLayoutInItsForm() {
        views = Views(listOf(flat("a", "All")))
        show(layouts = { layouts })
        openForm()
        formTab("View").performClick()
        fun hasSample(text: String, isThere: Boolean = true) =
            compose.onAllNodes(hasText(text, substring = true)).assertCountEquals(if (isThere) 1 else 0)
        compose.onNodeWithText("Preview, with invented sessions").performScrollTo().assertIsDisplayed()
        hasSample("All seven repositories have the new rates now.")
        // Nothing in the preview can be tapped.
        compose.onNode(hasText("Read the new tax rates")).assertHasNoClickAction()

        row("Layout").assert(hasText("Default (Full)"))
        choose("Layout", "Mine")
        assertEquals("mine", settings(0).layout)
        row("Layout").assert(hasText("Mine"))
        hasSample("All seven repositories have the new rates now.", isThere = false)
        choose("Layout", "Default (Full)")
        assertEquals("", settings(0).layout)
        assertFalse("layout" in views.views[0].settings)
        row("Edit layouts…").performClick()
        assertEquals(1, timesLayoutsOpened)
    }

    @Test
    fun theMenuOfATabHasTheLayoutToo() {
        val gone = SessionListSettings(group = emptyList(), layout = "gone")
        views = Views(listOf(flat("a", "All", gone), View("f", "Activity", View.ACTIVITY)))
        show(layouts = { layouts.withDefault("calm") })
        menu("All", "Session layout…")
        // One whose layout is gone follows the default.
        inDialog("Default (Calm)").assertIsSelected()
        inDialog("Pull requests").assertIsNotSelected().performClick()
        assertEquals("pull_requests", settings(0).layout)
        compose.onAllNodes(isDialog()).assertCountEquals(0)
        val choose = tab("All").can().getValue("Session layout…")
        compose.runOnIdle { choose() }
        inDialog("Pull requests").assertIsSelected()
        inDialog("Cancel").performClick()
        assertEquals("pull_requests", settings(0).layout)
        assertFalse("Session layout…" in tab("Activity").can())
    }

    /** From the layout of the view down to the row. */
    @Test
    fun aListLooksAsItsLayoutSays() {
        board = SampleBoard.busy
        views = Views(listOf(flat("a", "All", SessionListSettings(group = emptyList())), flat("b", "Mine", SessionListSettings(group = emptyList(), layout = "mine"))))
        show(layouts = { layouts })
        val summary = "Each order has its invoice as a PDF"
        fun scroll() = compose.onNode(hasScrollToNodeAction() and hasAnyAncestor(hasScrollToNodeAction())).performScrollToNode(hasText("Send invoices as PDF", substring = true))
        scroll()
        compose.onNodeWithText(summary, substring = true, useUnmergedTree = true).assertExists()
        tab("Mine").performClick()
        compose.waitForIdle()
        scroll()
        compose.onNodeWithText(summary, substring = true, useUnmergedTree = true).assertDoesNotExist()
    }

    /** Each view by its own layout, and all of them by the rows that they share. */
    @Test
    fun everyViewHasTheSameRows() {
        val sessions = listOf("One", "Two").map { Session(id = it, title = it, lastEventAt = SampleBoard.now) }
        board = board.copy(data = board.data.copy(sessions = sessions))
        val all = listOf("" to "All", "mine" to "Mine", "calm" to "Quiet")
        views = Views(all.map { (layout, name) -> flat(name, name, SessionListSettings(group = emptyList(), layout = layout)) })
        var shown by mutableStateOf(layouts)
        show(layouts = { shown })
        fun heights() = all.map { (_, name) ->
            tab(name).performClick()
            compose.waitForIdle()
            compose.onNode(hasText("One") and hasClickAction()).fetchSemanticsNode().size.height
        }
        val before = heights()
        shown = layouts.copy(rows = RowsLook(spacing = RowsLook.Spacing.Wide))
        val more = heights().zip(before) { one, was -> one - was }
        assertEquals("$more", 1, more.distinct().size)
        assertTrue("$more", more.first() > 0)
    }

    @Test
    fun theArchivedOnesShowWhereTheyAreAskedFor() {
        val old = Session.fromJson(checkNotNull(jsonObjectOf("""{"id": "old", "title": "Long ago", "state": "finished", "archived": true}""")))
        views = Views(listOf(flat("a", "All", SessionListSettings(group = emptyList(), archived = true)), flat("b", "Open")))
        show()
        compose.onNodeWithText("The hidden sessions are not loaded yet.").assertIsDisplayed()
        board = board.copy(data = board.data.copy(archived = listOf(old)))
        compose.onNodeWithText("Long ago", useUnmergedTree = true).assertIsDisplayed()
        tab("Open").performClick()
        compose.waitForIdle()
        compose.onAllNodesWithText("Long ago", useUnmergedTree = true).assertCountEquals(0)
    }

    @Test
    fun aGroupIsPinnedAndAllAreFolded() {
        show()
        compose.onNodeWithText("docs", useUnmergedTree = true).performTouchInput { longClick() }
        compose.onNodeWithText("Pin to top").performClick()
        assertEquals(listOf("project=example%2Fdocs"), settings(0).pinned)
        compose.onNodeWithContentDescription("Pinned", useUnmergedTree = true).assertIsDisplayed()
        compose.onNodeWithText("docs", useUnmergedTree = true).performTouchInput { longClick() }
        compose.onNodeWithText("Fold all groups").performClick()
        assertEquals(setOf("project=example%2Fdocs", "project=example%2Fshop"), settings(0).collapsed.toSet())
        compose.onNodeWithText("docs", useUnmergedTree = true).performTouchInput { longClick() }
        compose.onNodeWithText("Unfold all groups").performClick()
        assertEquals(emptyList<String>(), settings(0).collapsed)
    }

    @Test
    fun theFormAndADialogStayWhenTheSystemTakesTheAppAway() {
        show()
        menu("By project", "Rename…")
        compose.onNode(hasSetTextAction()).performTextReplacement("Half a na")
        comeBack()
        compose.onNodeWithText("Half a na").assertExists()
        inDialog("Rename").performClick()
        assertEquals(listOf("Half a na"), names)
        openForm()
        comeBack()
        compose.onNodeWithText("Filter and groups").assertIsDisplayed()
        back()
        isShown("Half a na")
    }

    /** What item 3 of V3 does: the choice comes by itself, and nothing else changes. */
    @Test
    fun aSecondTypeIsOfferedAndOnlyTheOneThatShowsWorks() {
        val at = mutableListOf<String>()
        val notes = object : ViewType {
            override val id = "notes"
            override val label = R.string.app_name
            override val about = R.string.view_now
            override val formTitle = R.string.view_now

            @Composable
            override fun Content(shown: ShownView) {
                DisposableEffect(Unit) {
                    at += "comes"
                    onDispose { at += "goes" }
                }
                Text("Said: ${shown.settings["said"]}")
            }

            @Composable
            override fun Form(form: ShownForm) = Column {
                TextButton({ form.onChange { JsonObject(it + ("said" to JsonPrimitive(1))) } }) { Text("Say") }
            }
        }
        show(ViewTypes(SessionsType(sample), notes))
        compose.onNodeWithContentDescription("Add a view").performClick()
        inDialog("High Raven").performClick()
        compose.onNode(hasSetTextAction() and hasText("High Raven")).assertExists()
        inDialog("Add").performClick()
        assertEquals("notes", views.views[1].type)
        compose.onNodeWithText("Say").performClick()
        back()
        compose.onNodeWithText("Said: 1").assertIsDisplayed()
        assertEquals(listOf("comes"), at.takeLast(1))
        tab("By project").performClick()
        compose.waitForIdle()
        assertEquals("goes", at.last())
    }

    @Test
    fun aTypeThatIsNotKnownStays() {
        show(more = arrayOf(View("w", "Weather", "weather")))
        tab("Weather").performClick()
        compose.waitForIdle()
        compose.onNodeWithText("This view is of a kind", substring = true).assertIsDisplayed()
        compose.onAllNodes(SemanticsMatcher.expectValue(SemanticsProperties.ContentDescription, listOf("Filter and groups"))).assertCountEquals(0)
        assertEquals(setOf("Rename…", "Move left", "Duplicate", "Delete…"), tab("Weather").can().keys)
    }

    @Test
    @Config(fontScale = 2f)
    fun everythingIsReachedWithLargeText() {
        show(more = arrayOf(flat("b", "A name that is much longer than any tab can be on a phone")))
        menu("By project", "Delete…")
        inDialog("Cancel").performClick()
        openForm()
        row("Hidden").performClick()
        assertTrue(settings(0).archived)
        compose.onNodeWithText("This shows 3 sessions").assertIsDisplayed()
    }
}
