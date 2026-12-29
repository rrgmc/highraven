package com.rangelreale.highraven.ui

import androidx.compose.material3.SnackbarHostState
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.ui.test.assert
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.hasAnyAncestor
import androidx.compose.ui.test.hasClickAction
import androidx.compose.ui.test.hasContentDescription
import androidx.compose.ui.test.hasSetTextAction
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.isDialog
import androidx.compose.ui.test.isSelectable
import androidx.compose.ui.test.junit4.v2.createComposeRule
import androidx.compose.ui.test.longClick
import androidx.compose.ui.test.onFirst
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performTextInput
import androidx.compose.ui.test.performTouchInput
import com.rangelreale.highraven.SessionMarks
import com.rangelreale.highraven.live.Link
import com.rangelreale.highraven.live.LookAnswer
import com.rangelreale.highraven.live.SAMPLE_IMAGE
import com.rangelreale.highraven.live.SampleBoard
import com.rangelreale.highraven.live.Trouble
import com.rangelreale.highraven.meaning.ChosenLook
import com.rangelreale.highraven.meaning.PillLook
import com.rangelreale.highraven.meaning.PillLook.Shows
import com.rangelreale.highraven.meaning.PillLooks
import com.rangelreale.highraven.meaning.Views
import com.rangelreale.highraven.meaning.jsonObjectOf
import com.rangelreale.highraven.store.ViewList
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

@RunWith(RobolectricTestRunner::class)
@Config(qualifiers = "w411dp-h891dp")
class PillPageTest {
    @get:Rule
    val compose = createComposeRule()

    private val board = SampleBoard()
    private val asked = mutableListOf<ChosenLook>()

    private fun having(looks: PillLooks) {
        board.state.value = board.state.value.let { it.copy(data = it.data.copy(looks = looks)) }
    }

    private fun answer(how: LookAnswer) {
        board.looks = { chosen ->
            asked += chosen
            if (how == LookAnswer.Done) having(board.state.value.data.looks.with(chosen))
            how
        }
    }

    private fun show() = compose.setContent {
        val scope = rememberCoroutineScope()
        val marks = remember { SessionMarks(scope, board) }
        val state by board.state.collectAsState()
        CompositionLocalProvider(LocalClock provides { SampleBoard.now }) {
            HighRavenTheme {
                WithSessionMenu(state, marks, setLook = board::setLook) {
                    Shell(state, ShellActions(), remember { SnackbarHostState() }, Views(listOf(ViewList.byProjectView("By project"))), remember { Look() })
                }
            }
        }
    }

    private fun text(text: String) = compose.onNodeWithText(text, substring = true, useUnmergedTree = true)

    private fun inMenu(text: String) = compose.onNode(hasText(text, substring = true) and hasClickAction() and hasAnyAncestor(isDialog()))

    private fun press(title: String) = compose.onNodeWithText(title, useUnmergedTree = true).performTouchInput { longClick() }

    private fun openMachine() {
        press("Add a search field")
        inMenu("Customize pills…").performClick()
        inMenu("Machine: laptop").performClick()
    }

    private fun choose(shows: String) = compose.onNode(hasText(shows) and isSelectable()).performScrollTo().performClick()

    @Test
    fun aMachineAndAnAgentGetALook() {
        answer(LookAnswer.Done)
        show()
        text("laptop").assertIsDisplayed()
        openMachine()
        text("The usual one").assertIsDisplayed()
        compose.onNode(hasText("Icon") and hasClickAction()).performClick()
        compose.waitUntil(READ) { compose.onAllNodes(hasText("Claude")).fetchSemanticsNodes().isNotEmpty() }
        compose.onNode(hasSetTextAction()).performTextInput("laptop")
        compose.waitUntil(READ) { compose.onAllNodes(hasText("Claude")).fetchSemanticsNodes().isEmpty() }
        compose.onAllNodes(hasText("Laptop") and hasClickAction() and !hasSetTextAction()).onFirst().performClick()

        choose("Short text")
        compose.onNodeWithText("Save").assertIsNotEnabled()
        compose.onNode(hasSetTextAction()).performScrollTo().performTextInput("Lap")
        // Over 64 characters nothing more is taken.
        compose.onNode(hasSetTextAction()).performTextInput(" and much more than there is room for, even with a very long text")
        compose.onNodeWithText("Save").performClick()
        assertEquals(listOf(ChosenLook("machine", "laptop", PillLook("lucide:laptop", Shows.Text, "Lap"))), asked)
        // Back on the view, where the pill has it, and TalkBack still says the name.
        text("Add a search field").assertIsDisplayed()
        text("Lap").assertIsDisplayed()
        compose.onNodeWithContentDescription("Machine: laptop", useUnmergedTree = true).assertIsDisplayed()

        // A layout can show the agent, so its pill can be customized too.
        press("Add a search field")
        inMenu("Customize pills…").performClick()
        inMenu("Agent: Claude").performClick()
        choose("Short text")
        compose.onNode(hasSetTextAction()).performScrollTo().performTextInput("Cl")
        compose.onNodeWithText("Save").performClick()
        assertEquals(ChosenLook("agent", "claude", PillLook(shows = Shows.Text, text = "Cl")), asked.last())
    }

    @Test
    fun anImageStaysWhileTheTextIsChanged() {
        val id = "image:1c85ebe09688381734e6e621487ea5a0"
        val json = """{"looks": [{"field": "machine", "value": "laptop", "icon": "$id", "image": "$SAMPLE_IMAGE"}]}"""
        having(PillLooks.fromJson(checkNotNull(jsonObjectOf(json))))
        answer(LookAnswer.Done)
        show()
        openMachine()
        text("An image, chosen on a computer").assertIsDisplayed()
        choose("Short text")
        compose.onNode(hasSetTextAction()).performScrollTo().performTextInput("Lap")
        compose.onNodeWithText("Save").performClick()
        assertEquals(listOf(ChosenLook("machine", "laptop", PillLook(id, Shows.Text, "Lap"))), asked)
        text("Lap").assertIsDisplayed()
    }

    /** Two projects can have one short name, so the page says whose it is. */
    @Test
    fun aProjectHasItsFullNameUnderTheShortOne() {
        answer(LookAnswer.Done)
        show()
        press("Add a search field")
        inMenu("Customize pills…").performClick()
        inMenu("Project: shop").assert(hasText("example/shop")).performClick()
        text("Project: shop").assertIsDisplayed()
        compose.onNodeWithContentDescription("Project: example/shop", useUnmergedTree = true).assertIsDisplayed()
        text("example/shop").assertIsDisplayed()
        choose("Short text")
        compose.onNode(hasSetTextAction()).performScrollTo().performTextInput("Web shop")
        compose.onNodeWithText("Save").performClick()
        assertEquals(listOf(ChosenLook("project", "example/shop", PillLook(shows = Shows.Text, text = "Web shop"))), asked)
        // The heading of its group.
        text("Web shop").assertIsDisplayed()
        compose.onNodeWithContentDescription("example/shop", useUnmergedTree = true).assertExists()
    }

    @Test
    fun anIconAloneIsSpokenInFull() {
        having(PillLooks().with(ChosenLook("machine", "laptop", PillLook(shows = Shows.Icon))))
        show()
        text("laptop").assertDoesNotExist()
        compose.onNode(hasContentDescription("Machine: laptop"), useUnmergedTree = true).assertIsDisplayed()
    }

    @Test
    fun aRefusalSaysWhyAndKeepsWhatWasChosen() {
        answer(LookAnswer.ReadOnly)
        show()
        openMachine()
        choose("Icon only")
        compose.onNodeWithText("Save").performClick()
        text("Home copies the pills from its primary. Change them there.").assertIsDisplayed()
        answer(LookAnswer.Done)
        compose.onNodeWithText("Save").performClick()
        assertEquals(List(2) { ChosenLook("machine", "laptop", PillLook(shows = Shows.Icon)) }, asked)
        text("Add a search field").assertIsDisplayed()
    }

    @Test
    fun withoutAConnectionNothingIsSaved() {
        show()
        openMachine()
        compose.onNodeWithText("Save").assertIsEnabled()
        board.state.value = board.state.value.copy(link = Link.Trying(SampleBoard.now, Trouble.NoAnswer))
        text("Nothing can be changed while Home is not connected.").assertIsDisplayed()
        compose.onNodeWithText("Save").assertIsNotEnabled()
        compose.onNodeWithContentDescription("Back").performClick()
        text("Add a search field").assertIsDisplayed()
    }

    private companion object {
        /** Milliseconds, for the icon set to be read and searched on a slow computer. */
        const val READ = 30_000L
    }
}
