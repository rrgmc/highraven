package com.rangelreale.highraven.ui

import androidx.compose.foundation.layout.Column
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.test.SemanticsMatcher
import androidx.compose.ui.test.assertCountEquals
import androidx.compose.ui.test.assertHasClickAction
import androidx.compose.ui.test.assertHasNoClickAction
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsNotSelected
import androidx.compose.ui.test.assertIsOff
import androidx.compose.ui.test.assertIsSelected
import androidx.compose.ui.test.hasScrollToNodeAction
import androidx.compose.ui.test.hasSetTextAction
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.junit4.v2.createComposeRule
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithContentDescription
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollToNode
import androidx.compose.ui.test.performTextInput
import com.rangelreale.highraven.OpenSession
import com.rangelreale.highraven.OpenSession.Found
import com.rangelreale.highraven.SessionTarget
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.live.Link
import com.rangelreale.highraven.live.SampleBoard
import com.rangelreale.highraven.live.Trouble
import com.rangelreale.highraven.live.busy
import com.rangelreale.highraven.meaning.Failure
import com.rangelreale.highraven.meaning.GroupLevel
import com.rangelreale.highraven.meaning.ListLook
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionHistory
import com.rangelreale.highraven.meaning.SessionListSettings
import com.rangelreale.highraven.meaning.SessionLook
import com.rangelreale.highraven.meaning.SessionState
import com.rangelreale.highraven.meaning.SymbolChoice
import com.rangelreale.highraven.meaning.SymbolLook
import com.rangelreale.highraven.meaning.Timeline
import com.rangelreale.highraven.meaning.View
import com.rangelreale.highraven.meaning.Views
import com.rangelreale.highraven.meaning.jsonObjectOf
import com.rangelreale.highraven.meaning.lookOfSwitches
import com.rangelreale.highraven.store.BoardData
import com.rangelreale.highraven.store.ViewList
import java.time.Instant
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode

@RunWith(RobolectricTestRunner::class)
@Config(qualifiers = "w411dp-h891dp")
class ScreensTest {
    @get:Rule
    val compose = createComposeRule()

    private var board by mutableStateOf(SampleBoard.connected)
    private val opened = mutableListOf<String>()

    private fun session(json: String) = Session.fromJson(checkNotNull(jsonObjectOf(json)))

    private fun having(vararg sessions: Session) = SampleBoard.connected.copy(data = BoardData(sessions.toList()))

    private fun show(content: @Composable () -> Unit) = compose.setContent {
        CompositionLocalProvider(LocalClock provides { SampleBoard.now }) { HighRavenTheme(content) }
    }

    private fun showShell(vararg shown: View = arrayOf(ViewList.nowView("Now"))) {
        var views by mutableStateOf(Views(shown.toList()))
        val actions = ShellActions(
            onOpen = { opened += it.id },
            onViews = { how -> views = how(views) },
            onPause = { pauses -> board = board.copy(link = if (pauses) Link.Paused(SampleBoard.now) else Link.Connected) },
        )
        show { Shell(board, actions, views = views, look = rememberLook()) }
    }

    private fun text(text: String) = compose.onNodeWithText(text, substring = true, useUnmergedTree = true)

    private fun scrollTo(text: String) {
        compose.onAllNodes(hasScrollToNodeAction())[0].performScrollToNode(hasText(text, substring = true))
        text(text).assertIsDisplayed()
    }

    @Test
    fun nowHasWhatNeedsMeFirstAndFoldsTheIdleOnes() {
        showShell()
        val places = listOf("Should the search also look in old orders?", "Share the database").map {
            text(it).assertIsDisplayed().fetchSemanticsNode().boundsInRoot.top
        }
        assertEquals(places.sorted(), places)
        text("Write the install steps").assertDoesNotExist()
        compose.onNode(SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, "Folded")).performClick()
        text("Write the install steps").assertIsDisplayed()
        text("Speed up the tests").performClick()
        assertEquals(listOf("claude:2"), opened)
    }

    @Test
    fun oneTapPausesAndOneResumes() {
        showShell()
        compose.onNodeWithContentDescription("Pause updates and notifications").performClick()
        text("Paused since").assertIsDisplayed()
        text("Share the database").assertExists()
        compose.onNodeWithText("Resume").performClick()
        text("Paused since").assertDoesNotExist()
        // The same button of the bar goes both ways.
        compose.onNodeWithContentDescription("Pause updates and notifications").performClick()
        compose.onNodeWithContentDescription("Resume").performClick()
        text("Paused since").assertDoesNotExist()
        board = SampleBoard.with(Link.Removed)
        compose.onNodeWithContentDescription("Pause updates and notifications").assertDoesNotExist()
    }

    @Test
    fun nowIsWithoutWhatIsOver() {
        fun one(id: String, title: String, kind: String) =
            session("""{"id": "$id", "title": "$title", "state": "finished", "status": {"kind": "$kind"}}""")
        board = having(one("a", "One", "ready_to_merge"), one("b", "Two", "merged"), one("c", "Three", "ended"))
        showShell()
        text("One").assertIsDisplayed()
        text("Two").assertDoesNotExist()
        text("Three").assertDoesNotExist()
    }

    private val choice = session(
        """
        {"id": "claude:1", "title": "One", "state": "needs_input", "status": {"kind": "needs_you"},
         "needs": {"reason": "question", "message": "Which one?", "options": ["Now", "Later"], "questions": 3}}
        """,
    )
    private val plan = session(
        """
        {"id": "claude:2", "title": "Two", "state": "needs_input", "status": {"kind": "needs_you"},
         "needs": {"reason": "plan", "tool": "ExitPlanMode"}}
        """,
    )

    @Test
    fun aRowHasTheQuestionAndSaysThatAPlanWaits() {
        board = having(choice, plan)
        showShell()
        text("Which one? (1 of 3)").assertIsDisplayed()
        text("Plan to approve").assertIsDisplayed()
        text("ExitPlanMode").assertDoesNotExist()
    }

    private fun failed(rest: String) =
        session("""{"id": "claude:1", "title": "One", "state": "error", "status": {"kind": "needs_you"}, "summary": "The field is there."$rest}""")

    /** It has no zone, so that the text is the same on every computer. */
    private val ofTheServer = failed(""", "failure": {"reason": "server"}""")

    /** As in a list with these settings. */
    @Composable
    private fun SessionRow(session: Session, settings: SessionListSettings, now: Instant, onOpen: () -> Unit) =
        SessionRow(session, ListLook(lookOfSwitches(settings, SymbolLook()), settings.group), now, onOpen)

    @Test
    fun aRowSaysWhyItFailedWhateverItsViewLeavesOut() {
        val bare = SessionListSettings(
            tasks = false, summaries = false, repositories = false, pulls = false, context = false, times = false,
            symbols = SymbolChoice(state = true, status = true),
        )
        var shown by mutableStateOf(ofTheServer)
        var settings by mutableStateOf(SessionListSettings())
        show { SessionRow(shown, settings, SampleBoard.now, {}) }
        text("The model's server failed").assertIsDisplayed()
        text("The field is there.").assertDoesNotExist() // as below a question
        settings = bare
        text("The model's server failed").assertIsDisplayed()
        // One line for TalkBack, with the title before it.
        compose.onNode(hasText("One") and hasText("The model's server failed")).assertHasClickAction()
        settings = SessionListSettings()
        shown = failed(""", "failure": {"reason": "tired"}""")
        text("The field is there.").assertIsDisplayed()
        shown = ofTheServer.copy(state = SessionState.Working)
        text("The model's server failed").assertDoesNotExist()
        text("The field is there.").assertIsDisplayed()
    }

    @Test
    fun aLimitThatIsOverSaysSo() {
        val until = SampleBoard.now.plusSeconds(60)
        val limited = failed("").copy(failure = Failure("limit", "five_hours", until))
        var now by mutableStateOf(SampleBoard.now)
        show { SessionRow(limited, SessionListSettings(), now, {}) }
        text("5-hour limit, resets ").assertIsDisplayed()
        now = until
        text("5-hour limit, over since ").assertIsDisplayed()
    }

    @Test
    fun theDetailsSayWhyItFailed() {
        var shown by mutableStateOf(ofTheServer)
        show { SessionScreen(board, OpenSession(SessionTarget("claude:1"), Found.Here, shown, SampleBoard.now, null), "Office", SessionActions()) }
        text("Its turn failed").assertIsDisplayed()
        text("The model's server failed").assertIsDisplayed()
        text("Its last turn failed.").assertDoesNotExist()
        shown = failed("")
        text("Its last turn failed.").assertIsDisplayed()
    }

    /** So that most can be read without opening the session. What needs nobody stays short. */
    @GraphicsMode(GraphicsMode.Mode.NATIVE)
    @Test
    fun aQuestionHasUpToFourLines() {
        val long = "Which one of the many? ".repeat(30)
        board = having(
            session("""{"id": "a", "title": "One", "state": "needs_input", "needs": {"reason": "question", "message": "$long"}}"""),
            session("""{"id": "b", "title": "Two", "state": "working", "summary": "It was ${"long ".repeat(90)}"}"""),
        )
        showShell()
        fun height(of: String) = text(of).fetchSemanticsNode().boundsInRoot.height
        assertEquals(2f, height("Which one") / height("It was"), 0.1f)
    }

    @Test
    fun theDetailsListTheAnswers() {
        details(choice)
        text("Which one? (1 of 3)").assertIsDisplayed()
        text("• Now").assertIsDisplayed()
        text("• Later").assertIsDisplayed()
    }

    @Test
    fun anOldCopySaysSo() {
        showShell()
        text("has not answered since").assertDoesNotExist()
        board = board.copy(link = Link.Trying(SampleBoard.now, Trouble.NoAnswer), dataAt = SampleBoard.now.minusSeconds(600))
        text("has not answered since").assertIsDisplayed()
        text("Speed up the tests").assertIsDisplayed()
    }

    /** IDs come from other computers, and one that is there twice would end the list. */
    @Test
    fun strangeIdsAreNoTrouble() {
        board = having(
            session("""{"id": "/project=example%2Fshop", "title": "One", "project": "example/shop", "state": "error"}"""),
            session("""{"id": "top", "title": "Two", "state": "working"}"""),
        )
        showShell(ViewList.byProjectView("By project"))
        text("One").assertIsDisplayed()
        text("Two").assertIsDisplayed()
    }

    @Test
    fun aGroupFolds() {
        showShell(ViewList.byProjectView("By project"))
        text("example/shop").assertIsDisplayed()
        text("1 needs input").assertIsDisplayed()
        text("Add a search field").assertIsDisplayed()
        text("example/shop").performClick()
        text("Add a search field").assertDoesNotExist()
        text("Write the install steps").assertIsDisplayed()
        compose.onNode(SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, "Folded"))
            .assertIsDisplayed()
    }

    private val everyPill = SessionLook(project = SessionLook.Field.Always, account = SessionLook.Field.Always, machine = SessionLook.Field.Always)

    @Test
    fun aRowHasAPillForEachFieldThatItsGroupsDoNotName() {
        val placed = session("""{"id": "claude:1", "title": "One", "project": "example/shop", "machine": "laptop", "account": "work"}""")
        show { SessionRow(placed, ListLook(SessionLook(), listOf(GroupLevel.Machine), hasSeveralAccounts = true), Instant.EPOCH, {}) }
        fun pill(spoken: String) = compose.onNodeWithContentDescription(spoken, useUnmergedTree = true)
        pill("Project: example/shop").assertIsDisplayed()
        pill("Account: work").assertIsDisplayed()
        pill("Machine: laptop").assertDoesNotExist()
    }

    @Test
    fun thePillsAreInTheOrderOfTheDesktop() {
        val placed = session("""{"id": "claude:1", "title": "One", "project": "a", "machine": "b", "account": "c"}""")
        show { SessionRow(placed, ListLook(everyPill), Instant.EPOCH, {}) }
        val places = listOf("Project: a", "Account: c", "Machine: b").map {
            compose.onNodeWithContentDescription(it, useUnmergedTree = true).fetchSemanticsNode().boundsInRoot.left
        }
        assertEquals(places.sorted(), places)
        assertEquals(3, places.distinct().size)
    }

    // A letter has its real width only so.
    @GraphicsMode(GraphicsMode.Mode.NATIVE)
    @Test
    fun thePillsAreOnTheFirstLineOnlyWhereTheyFit() {
        var machine by mutableStateOf("laptop")
        var look by mutableStateOf(everyPill.copy(state = SessionLook.Mark.Symbol))
        show {
            SessionRow(
                session("""{"id": "claude:1", "title": "One", "state": "working", "machine": "$machine", "account": "work"}"""),
                ListLook(look), Instant.EPOCH, {},
            )
        }
        fun isAboveTheTitle(): Boolean {
            val pill = compose.onNodeWithContentDescription("Machine: $machine", useUnmergedTree = true).fetchSemanticsNode().boundsInRoot
            return pill.bottom <= text("One").fetchSemanticsNode().boundsInRoot.top
        }
        assertTrue(isAboveTheTitle())
        look = everyPill
        assertTrue("beside a label too", isAboveTheTitle())
        machine = "a machine with quite a long name in the office"
        assertFalse(isAboveTheTitle())
    }

    /** So its text starts further in than the title, and all of them in one column. */
    @GraphicsMode(GraphicsMode.Mode.NATIVE)
    @Test
    fun eachLineBelowTheTitleHasAnIcon() {
        val repo = """"repos": [{"dir": ".", "repo": "github.com/example/shop", "branch": "search"}]"""
        fun one(rest: String) = session("""{"id": "claude:1", "title": "One", $rest, $repo}""")
        val step = """"tasks": [{"text": "Draw it", "status": "in_progress"}], "summary": "The field is there.""""
        var shown by mutableStateOf(one(""""state": "working", $step"""))
        show { SessionRow(shown, SessionListSettings(), Instant.EPOCH, {}) }
        fun left(of: String) = text(of).fetchSemanticsNode().boundsInRoot.left
        fun check(line: String) {
            assertTrue(line, left(line) > left("One"))
            assertEquals(line, left(line), left("search"), 0.5f)
        }
        assertTrue(left("0%") > left("search")) // behind the bar
        assertTrue(left("0/1 Draw it") > left("0%"))
        shown = one(""""state": "finished", $step""")
        check("The field is there.")
        shown = one(""""state": "needs_input", "needs": {"kind": "question", "message": "Which one?"}, $step""")
        check("Which one?")
        val report = """"progress": {"percent": 40, "now": "Test it"}, "progress_at": "1970-01-01T00:00:00Z""""
        shown = one(""""state": "finished", $report, $step""")
        check("The field is there.")
        assertTrue(left("Test it") > left("40%"))
        assertTrue(left("40%") > left("search"))
    }

    /** All that a session has at hand, and a session need not know a percentage. */
    @Test
    fun theDetailsHaveWhatWasReported() {
        val report = """{"percent": 65, "guess": true, "done": 13, "total": 20, "goal": "Move the pages", "now": "Accounts page",
            "next": "Notifications page", "steps": [{"text": "General page", "status": "completed"}]}"""
        fun one(progress: String) = session(
            """{"id": "claude:1", "title": "One", "state": "finished", "progress": $progress, "progress_at": "2026-12-01T11:50:00Z",
                "last_prompt_at": "2026-12-01T11:55:00Z"}""",
        )
        var shown by mutableStateOf(one(report))
        show { SessionScreen(board, OpenSession(SessionTarget("claude:1"), Found.Here, shown, SampleBoard.now, null), "Office", SessionActions()) }
        val parts = listOf("Progress: ~65%, 13 of 20 done", "Goal: Move the pages", "Now: Accounts page", "Next: Notifications page", "General page", "It was asked something else since.")
        for (part in parts) {
            scrollTo(part)
        }
        shown = one("""{"goal": "Move the pages"}""")
        scrollTo("Goal: Move the pages")
        text("%").assertDoesNotExist()
    }

    /** The time left, and when it reports again. */
    @Test
    fun theDetailsHaveTheTimesThatWereReported() {
        val links = SampleBoard.busy.data.sessions.single { it.id == "claude:links" }
        show { SessionScreen(board, OpenSession(SessionTarget(links.id), Found.Here, links, SampleBoard.now, null), "Office", SessionActions()) }
        for (part in listOf("Progress: ~65%, 13 of 20 done, ~30 min left", "The next report is due in ~5 min.")) scrollTo(part)
    }

    /** TalkBack says what the label would have said. */
    @Test
    fun aRowHasSymbolsInPlaceOfLabelsWhereItsViewOrTheAppSaysSo() {
        val merged = session("""{"id": "claude:1", "title": "One", "state": "finished", "status": {"kind": "merged"}}""")
        val working = session(
            """
            {"id": "claude:2", "title": "Two", "state": "working", "status": {"kind": "working"},
             "status_after_work": {"kind": "pr_blocked", "reason": "conflict"}}
            """,
        )
        var look by mutableStateOf(SessionLook())
        show { Column { for (one in listOf(merged, working)) SessionRow(one, ListLook(look), Instant.EPOCH, {}) } }
        fun check(vararg labels: String) {
            val symbols = mapOf("Merged" to "Merged", "Working" to "Working", "PR blocked" to "Beside that: PR blocked")
            for ((label, spoken) in symbols) {
                compose.onAllNodesWithText(label, useUnmergedTree = true).assertCountEquals(if (label in labels) 1 else 0)
                if (label !in labels) compose.onNodeWithContentDescription(spoken, useUnmergedTree = true).assertIsDisplayed()
            }
        }
        check("Merged", "Working", "PR blocked")
        look = SessionLook(state = SessionLook.Mark.Symbol)
        check("Merged", "PR blocked")
        look = look.copy(status = SessionLook.Mark.Symbol)
        check()
    }

    /** Which would else read as its status. Alone, its circle is enough. */
    @Test
    fun oneThatNeedsMeIsInWordsBesideATroubleThatIs() {
        val asks = session(
            """
            {"id": "claude:1", "title": "One", "state": "needs_input", "status": {"kind": "needs_you"},
             "status_after_work": {"kind": "pr_blocked", "reason": "conflict"}}
            """,
        )
        var shown by mutableStateOf(asks)
        var look by mutableStateOf(SessionLook(state = SessionLook.Mark.Symbol))
        show { SessionRow(shown, ListLook(look), Instant.EPOCH, {}) }
        fun left(of: String) = text(of).fetchSemanticsNode().boundsInRoot.left
        fun checkSymbol() {
            compose.onAllNodesWithText("Needs input", useUnmergedTree = true).assertCountEquals(0)
            compose.onNodeWithContentDescription("Needs input", useUnmergedTree = true).assertIsDisplayed()
        }
        assertTrue(left("Needs input") < left("PR blocked"))
        look = look.copy(status = SessionLook.Mark.Symbol)
        checkSymbol()
        look = look.copy(status = SessionLook.Mark.Label)
        shown = asks.copy(statusAfterWork = null)
        checkSymbol()
    }

    @Test
    fun theSearchIsForEveryView() {
        showShell(ViewList.byProjectView("By project"), ViewList.nowView("Now"))
        compose.onNodeWithContentDescription("Search").performClick()
        compose.onNode(hasSetTextAction()).performTextInput("tests")
        text("Add a search field").assertDoesNotExist()
        text("Speed up the tests").assertIsDisplayed()
        compose.onNodeWithText("Now").performClick()
        compose.waitForIdle()
        text("Speed up the tests").assertIsDisplayed()
        text("Add a search field").assertDoesNotExist()
        compose.onNodeWithContentDescription("Close the search").performClick()
        text("Add a search field").assertIsDisplayed()
    }

    private fun details(session: Session?, found: Found = Found.Here, state: BoardState = board, timeline: Timeline? = null) = show {
        SessionScreen(state, OpenSession(SessionTarget("claude:1"), found, session, SampleBoard.now, timeline), "Office", SessionActions())
    }

    private val full = session(
        """
        {"id": "claude:1", "agent": "claude", "title": "Add a search field", "state": "finished", "project": "example/shop",
         "machine": "laptop", "account": "work", "state_since": "2026-12-01T11:52:00Z", "started_at": "2026-12-01T09:00:00Z",
         "status": {"kind": "pr_blocked", "reason": "checks_failed", "pull": "https://github.com/example/shop/pull/8"},
         "summary": "The field is there.", "summary_at": "2026-12-01T11:50:00Z", "worked_seconds": 3600,
         "tasks": [{"text": "Draw it", "status": "completed"}, {"text": "Test it", "status": "failed"}],
         "tokens": {"model": "opus", "context": 170000, "window": 200000, "input": 1200},
         "repos": [{"dir": ".", "repo": "github.com/example/shop", "branch": "search"}],
         "forge": [{"dir": ".", "repo": "github.com/example/shop", "pulls": [
           {"url": "https://github.com/example/shop/pull/8", "number": 8, "title": "A search field", "state": "open",
            "checks": {"total": 3, "passed": 1, "failed": 2, "failing": [
              {"name": "Linux", "url": "https://ci.example.com/1"},
              {"name": "Evil", "url": "https://me:secret@ci.example.com/2"}]}}]}]}
        """,
    )

    @Test
    fun theDetailsHaveEverything() {
        val history = checkNotNull(
            jsonObjectOf(
                """{"entries": [
                    {"cursor": "6", "time": "2026-12-01T11:52:00Z", "kind": "state", "state": "finished", "from": "working"},
                    {"cursor": "5", "time": "2026-12-01T11:51:30Z", "kind": "pull", "state": "working", "pull": "https://github.com/example/shop/pull/8"},
                    {"cursor": "4", "time": "2026-12-01T11:51:20Z", "kind": "state", "state": "working", "from": "needs_input"},
                    {"cursor": "3", "time": "2026-12-01T11:50:10Z", "kind": "need", "state": "needs_input", "reason": "question", "question": "Which name?"},
                    {"cursor": "2", "time": "2026-12-01T11:50:10Z", "kind": "state", "state": "needs_input", "from": "working"},
                    {"cursor": "1b", "time": "2026-12-01T11:50:00Z", "kind": "state", "state": "working", "from": "idle", "my_prompt": true},
                    {"cursor": "1", "time": "2026-12-01T09:00:00Z", "kind": "start", "detail": "resume"}], "more": "1"}""",
            ),
        )
        details(full, timeline = Timeline().withNewest(SessionHistory.fromJson(history)))
        text("Add a search field").assertIsDisplayed()
        text("A check of #8 failed.").assertIsDisplayed()
        for (part in listOf("Tasks: 1 of 2 done", "The field is there.", "1 passed, 2 failed", "Working time", "170k of 200k", "laptop", "Worked 50 s", "Asked: Which name?", "Resumed", "Show older")) {
            scrollTo(part)
        }
        scrollTo("Pull request example/shop#8")
        text("Pull request example/shop#8").assertIsDisplayed()
        // The turn opens into what happened in it, and closes.
        text("was working").assertDoesNotExist()
        text("Worked 50 s").performClick()
        scrollTo("was needs input")
        scrollTo("Worked 50 s")
        text("Worked 50 s").performClick()
        text("was needs input").assertDoesNotExist()
    }

    /** What another computer sent is opened only when it is a plain page. */
    @Test
    fun aFailedCheckOpensOnlyWhenItMay() {
        details(full)
        scrollTo("Failed: Linux")
        compose.onNodeWithText("Failed: Linux").assertHasClickAction()
        scrollTo("Failed: Evil")
        compose.onNodeWithText("Failed: Evil").assertHasNoClickAction()
    }

    @Test
    fun aSessionThatIsGoneStays() {
        details(full, Found.Unknown)
        text("does not know this session any more").assertIsDisplayed()
        text("The field is there.").assertIsDisplayed()
    }

    @Test
    fun aSessionThatWasNeverThereSaysSo() {
        details(null, Found.Unknown)
        text("Home does not know this session").assertIsDisplayed()
    }

    @Test
    fun aSessionOfAnotherCollectorOffersIt() {
        details(null, Found.OtherCollector)
        compose.onNodeWithText("Show Office").assertHasClickAction()
    }

    @Test
    fun aQuestionLeadsToWhereItIsAnswered() {
        val asks = """"id": "claude:1", "agent": "claude", "state": "needs_input", "needs": {"reason": "question", "message": "Which name?"}"""
        var shown by mutableStateOf(session("{$asks, \"open\": {\"web\": \"https://claude.ai/code/session_01AB\"}}"))
        show { SessionScreen(board, OpenSession(SessionTarget("claude:1"), Found.Here, shown, SampleBoard.now, null), "Office", SessionActions()) }
        compose.onNodeWithText("Open in Claude").assertHasClickAction()
        shown = session("{$asks}")
        compose.onAllNodesWithText("Open in Claude").assertCountEquals(0)
    }

    @Test
    fun thePageOfTheNotificationsOffersWhenToWarnAndHowToHide() {
        show { NoticesPreview() }
        compose.onNodeWithText("After 15 minutes").assertIsSelected()
        for (choice in listOf("After 5 minutes", "After 30 minutes", "After 60 minutes", "Never")) {
            compose.onNodeWithText(choice).assertIsNotSelected()
        }
        compose.onNodeWithText("Hide “Connected”…").assertExists()
    }

    @Test
    fun theSwitchForClaudesNotificationsLeadsToTheSystem() {
        var asked = 0
        show { AgentNoticesScreen(isOn = false, onChange = { asked++ }, onAppSettings = {}, onBack = {}) }
        compose.onNodeWithText("Open Claude’s notification").assertIsOff().performClick().assertIsOff()
        assertEquals(1, asked)
    }

    /** At 200% the words need more lines, and none may take the whole screen. */
    @Test
    @Config(fontScale = 2f)
    fun aRowFitsWithLargeText() {
        val long = "A very long title that goes on and on, ".repeat(8)
        board = having(
            session(
                """{"id": "claude:1", "agent": "claude", "title": "$long", "state": "needs_input", "project": "example/${"x".repeat(90)}",
                    "needs": {"reason": "question", "message": "${"Which one of the many? ".repeat(30)}"}}""",
            ),
            session("""{"id": "claude:2", "title": "The next one", "state": "working"}"""),
        )
        showShell()
        text("The next one").assertIsDisplayed()
    }
}
