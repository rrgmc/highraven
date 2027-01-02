package com.rangelreale.highraven.ui

import android.graphics.Bitmap
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshots.Snapshot
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.asAndroidBitmap
import androidx.compose.ui.graphics.toArgb
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.SemanticsActions
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.semantics.getOrNull
import androidx.compose.ui.test.SemanticsMatcher
import androidx.compose.ui.test.captureToImage
import androidx.compose.ui.test.hasClickAction
import androidx.compose.ui.test.hasContentDescription
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.junit4.v2.createComposeRule
import androidx.compose.ui.test.onAllNodesWithTag
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onRoot
import androidx.compose.ui.text.TextLayoutResult
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.SharedCases
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.live.SampleBoard
import com.rangelreale.highraven.live.busy
import com.rangelreale.highraven.meaning.AttentionChoices
import com.rangelreale.highraven.meaning.Categories
import com.rangelreale.highraven.meaning.Checks
import com.rangelreale.highraven.meaning.Confidence
import com.rangelreale.highraven.meaning.GroupLevel
import com.rangelreale.highraven.meaning.ListLook
import com.rangelreale.highraven.meaning.Needs
import com.rangelreale.highraven.meaning.Progress
import com.rangelreale.highraven.meaning.PullStatus
import com.rangelreale.highraven.meaning.RepoStatus
import com.rangelreale.highraven.meaning.RowGround
import com.rangelreale.highraven.meaning.RowsLook
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionAttention
import com.rangelreale.highraven.meaning.SessionLayouts
import com.rangelreale.highraven.meaning.SessionList
import com.rangelreale.highraven.meaning.SessionListSettings
import com.rangelreale.highraven.meaning.SessionLook
import com.rangelreale.highraven.meaning.SessionLook.Field
import com.rangelreale.highraven.meaning.SessionLook.Mark
import com.rangelreale.highraven.meaning.SessionOrder
import com.rangelreale.highraven.meaning.SessionSearch
import com.rangelreale.highraven.meaning.SessionState
import com.rangelreale.highraven.meaning.SessionStatus
import com.rangelreale.highraven.meaning.ShownProgress
import com.rangelreale.highraven.meaning.StatusKind
import com.rangelreale.highraven.meaning.TagStatus
import com.rangelreale.highraven.meaning.TaskStatus
import com.rangelreale.highraven.meaning.Texts
import com.rangelreale.highraven.meaning.WorkKind
import com.rangelreale.highraven.meaning.WorkStatus
import com.rangelreale.highraven.meaning.jsonObjectOf
import com.rangelreale.highraven.meaning.obj
import com.rangelreale.highraven.meaning.sessionListOf
import com.rangelreale.highraven.meaning.shownProgress
import com.rangelreale.highraven.meaning.text
import com.rangelreale.highraven.meaning.time
import com.rangelreale.highraven.sampleAttention
import java.time.ZoneOffset
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode
import java.time.Instant

/** What a row has with each choice of a session layout, as TalkBack says it, and how high it is. */
@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(qualifiers = "w411dp-h891dp")
class SessionRowTest {
    @get:Rule
    val compose = createComposeRule()

    private var session by mutableStateOf(sample("claude:search"))
    private var list by mutableStateOf(ListLook())
    private var attention by mutableStateOf(AttentionChoices())
    private var ground by mutableStateOf<RowGround?>(null)
    private var isShown = false

    private val hidesAll = SessionLook(
        status = Mark.Symbol,
        project = Field.Hidden,
        account = Field.Hidden,
        machine = Field.Hidden,
        progress = SessionLook.Progress.Hidden,
        branches = SessionLook.Branches.Hidden,
        pulls = SessionLook.Pulls.Hidden,
        context = SessionLook.Context.Hidden,
        summary = false,
        lastActivity = false,
    )

    private fun sample(id: String): Session = SampleBoard.busy.data.sessions.single { it.id == id }

    private fun withAccounts(look: SessionLook) = ListLook(look, hasSeveralAccounts = true)

    private fun show(one: Session, how: ListLook) {
        session = one
        list = how
        if (!isShown) {
            compose.setContent {
                CompositionLocalProvider(LocalClock provides { SampleBoard.now }, LocalAttention provides attention) {
                    HighRavenTheme { Column { SessionRow(session, list, SampleBoard.now, {}, ground = ground) } }
                }
            }
        }
        isShown = true
        compose.waitForIdle()
    }

    private fun said(one: Session, how: ListLook): String {
        show(one, how)
        return compose.onAllNodes(SemanticsMatcher("any") { true }, useUnmergedTree = true)
            .fetchSemanticsNodes()
            .flatMap { node ->
                node.config.getOrNull(SemanticsProperties.ContentDescription)
                    ?: node.config.getOrNull(SemanticsProperties.Text)?.map { it.text }.orEmpty()
            }
            .joinToString("; ")
    }

    private fun said(id: String, look: SessionLook) = said(sample(id), withAccounts(look))

    private fun height(one: Session, look: SessionLook) = height(one, withAccounts(look))

    private fun height(one: Session, how: ListLook): Float {
        show(one, how)
        return compose.onNode(hasClickAction()).fetchSemanticsNode().boundsInRoot.height
    }

    private fun has(text: String, vararg parts: String) = parts.forEach { assertTrue("$it: $text", it in text) }

    private fun hasNot(text: String, vararg parts: String) = parts.forEach { assertFalse("$it: $text", it in text) }

    @Test
    fun theStatusIsAlwaysSaid() {
        for (status in Mark.entries) {
            val look = SessionLook(status = status)
            has(said("claude:keys", look), "Finished")
            has(said("claude:tests", look), "Working")
            has(said("claude:search", look), "Needs you")
        }
    }

    @Test
    fun anApprovalHasWordsAndASymbolOfItsOwn() {
        val asks = sample("claude:search")
        val approval = asks.copy(needs = Needs("approval", tool = "Bash"))
        for (status in Mark.entries) {
            val how = withAccounts(SessionLook(status = status))
            has(said(approval, how), "Needs approval")
            hasNot(said(approval, how), "Needs you")
        }
        // The symbols differ too, not only what TalkBack says.
        fun drawn(needs: Needs): Bitmap {
            show(asks.copy(needs = needs), withAccounts(SessionLook(status = Mark.Symbol)))
            return picture()
        }
        assertFalse(drawn(Needs("approval", "Go on?")).sameAs(drawn(Needs("question", "Go on?"))))
    }

    /** The desktop's circle and label too. TalkBack says a symbol as its label. */
    @Test
    fun aStatusIsInWordsUnlessItsLayoutHasOnlyTheSymbol() {
        fun drawn(id: String, look: SessionLook): Bitmap {
            show(sample(id), withAccounts(look))
            return picture()
        }
        val both = SessionLook.fromJson(checkNotNull(jsonObjectOf("""{"status": "symbol_and_label"}""")))
        for (id in listOf("claude:tests", "claude:search")) {
            val label = drawn(id, SessionLook(status = Mark.Label))
            assertTrue(id, label.sameAs(drawn(id, both)))
            assertFalse(id, label.sameAs(drawn(id, SessionLook(status = Mark.Symbol))))
        }
    }

    @Test
    fun aPillHasItsNameIsAnIconOrIsHidden() {
        val pills = arrayOf("Project: example/docs", "Agent: Codex", "Machine: desk")
        val groups = listOf(GroupLevel.Project, GroupLevel.Agent, GroupLevel.Machine)
        for (field in Field.entries) {
            val look = ListLook(SessionLook(project = field, agent = field, machine = field))
            val text = said(sample("codex:docs"), look)
            if (field == Field.Hidden) hasNot(text, *pills) else has(text, *pills)
            // The groups name them already.
            val grouped = said(sample("codex:docs"), look.copy(group = groups))
            hasNot(grouped, *pills)
        }
        // The account of the only one says nothing.
        for (field in listOf(Field.Name, Field.Icon)) {
            val look = ListLook(SessionLook(account = field))
            hasNot(said(sample("claude:keys"), look), "Account:")
            has(said(sample("claude:keys"), look.copy(hasSeveralAccounts = true)), "Account:")
        }
    }

    @Test
    fun theProgressIsALineACountOrNothing() {
        val pieces = said("claude:tests", SessionLook())
        has(pieces, "1/3 Share the database")
        hasNot(pieces, "33%")
        val count = SessionLook(progress = SessionLook.Progress.Count)
        val text = said("claude:tests", count)
        has(text, "1 of 3 done")
        hasNot(text, "Share the database")
        fun alone(progress: SessionLook.Progress) = height(sample("claude:tests"), hidesAll.copy(progress = progress))
        assertTrue(alone(SessionLook.Progress.Count) < alone(SessionLook.Progress.Line))
        has(said("claude:colors", count), "Tasks: 1 of 2 done")
        has(said("claude:links", SessionLook()), "13/20 · ~30 min left · The pages about maps · 10 min")
        has(said("claude:links", count), "13 of 20 done, ~30 min left")
        // It is only of the work that follows a wait.
        val waits = sample("claude:links").let { it.copy(progress = it.progress?.copy(etaSeconds = 1800, after = "!123 merges")) }
        has(said(waits, withAccounts(SessionLook())), "13/20 · ∞ + 30 min left after !123 merges · The pages about maps · 10 min")
        has(said(waits, withAccounts(count)), "13 of 20 done, ∞ + 30 min left after !123 merges")
        // The percentage and the time left stand out from the rest of their line, but not once they are old.
        fun marked(one: Session): List<String> {
            show(one, withAccounts(SessionLook()))
            return compose.onAllNodes(SemanticsMatcher("any") { true }, useUnmergedTree = true).fetchSemanticsNodes()
                .flatMap { it.config.getOrNull(SemanticsProperties.Text).orEmpty() }
                .flatMap { text -> text.spanStyles.map { text.text.substring(it.start, it.end) } }
        }
        assertEquals(listOf("~65%", "~30 min"), marked(sample("claude:links")))
        assertEquals(listOf("~65%", "∞ + 30 min"), marked(waits))
        assertEquals(emptyList<String>(), marked(sample("claude:tests").copy(compactedAt = SampleBoard.now)))
        // Its own figure beside its list, but not one that was counted.
        val both = sample("claude:tests").copy(progress = Progress(percent = 70, isGuess = true), progressAt = sample("claude:links").progressAt)
        has(said(both, withAccounts(SessionLook())), "~70%", "1/3 Share the database")
        hasNot(said(both.copy(progress = Progress(percent = 70)), withAccounts(SessionLook())), "70%")
        // After a compaction the pieces tell no percentage, and the rest is the report's.
        val lost = both.copy(progress = Progress(percent = 70, etaSeconds = 2400, now = "The indexes"), compactedAt = SampleBoard.now)
        has(said(lost, withAccounts(SessionLook())), "70%", "1/3 · ~30 min left · The indexes · 10 min")
        assertEquals(listOf("70%", "~30 min"), marked(lost))
        // Without a time of its own, the checks that run say the least that it takes.
        val links = sample("claude:links")
        val pull = PullStatus(state = "open", checks = Checks(running = 1, etaSeconds = 1700))
        val untimed = links.copy(progress = links.progress?.copy(etaSeconds = 0), forge = listOf(RepoStatus(pulls = listOf(pull))))
        has(said(untimed, withAccounts(SessionLook())), "13/20 · >28 min left · The pages about maps · 10 min")
        // It stays until they end: in the last minute, and once they take longer than usual.
        fun with(checks: Checks) = untimed.copy(forge = listOf(RepoStatus(pulls = listOf(pull.copy(checks = checks)))))
        has(said(with(Checks(running = 1, etaSeconds = 30)), withAccounts(SessionLook())), "13/20 · <1 min left · The pages")
        val late = said(with(Checks(running = 1, isOverdue = true)), withAccounts(SessionLook()))
        has(late, "13/20 · overdue · The pages about maps · 10 min")
        hasNot(late, "overdue left")
        // By how much, when the collector says it. TalkBack has it in full.
        val later = said(with(Checks(running = 1, isOverdue = true, overdueSeconds = 240)), withAccounts(SessionLook()))
        has(later, "13/20 · overdue by 4 min · The pages about maps · 10 min")
        for (id in listOf("claude:tests", "claude:colors", "claude:links")) {
            hasNot(said(id, SessionLook(progress = SessionLook.Progress.Hidden)), " done")
        }
    }

    @Test
    fun withoutItsTextTheProgressIsTheBarAndTheNumbers() {
        val numbers = SessionLook(progress = SessionLook.Progress.Numbers)
        val tests = said("claude:tests", numbers)
        has(tests, "1/3")
        hasNot(tests, "Share the database")
        has(said("claude:links", numbers), "13/20 · ~30 min left")
        hasNot(said("claude:links", numbers), "The pages about maps", "10 min;")
        val links = sample("claude:links")
        val waits = links.copy(progress = links.progress?.copy(etaSeconds = 1800, after = "!123 merges"))
        hasNot(said(waits, withAccounts(numbers)), "!123")
        val share = links.copy(progress = Progress(percent = 60, isGuess = true, now = "The pages about maps"))
        has(said(share, withAccounts(numbers)), "~60%")
        // The step of a list hides the summary only where it shows.
        val summed = sample("claude:tests").copy(summary = "The tests take half the time.")
        hasNot(said(summed, withAccounts(SessionLook())), "half the time")
        has(said(summed, withAccounts(numbers)), "half the time")
        hasNot(said(summed, withAccounts(numbers.copy(summary = false))), "half the time")
        assertEquals(1, bars().size)
        // A time left alone has no bar, but it is worth its line.
        val timed = links.copy(progress = Progress(etaSeconds = 2400, now = "The pages about maps"), summary = "")
        has(said(timed, withAccounts(numbers)), "~30 min left")
        hasNot(said(timed, withAccounts(numbers)), "The pages about maps")
        assertEquals(0, bars().size)
        // With only a text there is no line.
        val texted = links.copy(progress = Progress(now = "The pages about maps"), summary = "")
        has(said(texted, withAccounts(SessionLook())), "The pages about maps")
        hasNot(said(texted, withAccounts(numbers)), "The pages about maps")
        val line = hidesAll.copy(progress = SessionLook.Progress.Numbers)
        assertEquals(height(texted, hidesAll), height(texted, line), 0f)
        assertTrue(height(links, line) > height(texted, line))
        assertTrue(height(timed, line) > height(texted, line))
    }

    private fun bars(): List<Float> =
        compose.onAllNodesWithTag(BAR_TAG, useUnmergedTree = true).fetchSemanticsNodes().map { it.boundsInRoot.width }

    /** Whatever each line says, all bars of a list are as wide as each other. */
    @Test
    fun wideBarsAreAsWideAsEachOther() {
        val links = sample("claude:links")
        fun left(seconds: Int) = links.copy(progress = links.progress?.copy(etaSeconds = seconds))
        fun boardWith(vararg sessions: Session) = SampleBoard.busy.copy(data = SampleBoard.busy.data.copy(sessions = sessions.toList()))
        val tests = sample("claude:tests")
        var board by mutableStateOf(boardWith(tests, left(1800)))
        var look by mutableStateOf(SessionLook())
        compose.setContent {
            CompositionLocalProvider(LocalClock provides { SampleBoard.now }) {
                HighRavenTheme { SessionsView(board, SessionListSettings(group = emptyList()), SessionSearch(), {}, {}, {}, look = look) }
            }
        }
        fun width(): Float {
            compose.waitForIdle()
            val all = bars()
            assertEquals(2, all.size)
            assertEquals("$all", all[0], all[1], 0f)
            return all[0]
        }
        val room = compose.onRoot().fetchSemanticsNode().boundsInRoot.width
        val usual = width()
        look = SessionLook(wideBars = true)
        val half = width()
        assertTrue("$half of $room", half in room * 0.4f..room * 0.5f)
        look = SessionLook(progress = SessionLook.Progress.Numbers)
        assertEquals(usual, width(), 0f)
        look = SessionLook(progress = SessionLook.Progress.Numbers, wideBars = true)
        val whole = width()
        assertTrue("$whole of $room", whole > half)
        // Wider numbers make all narrower, and they stay so while the list is open.
        board = boardWith(tests, left(100 * 60 + 9 * 3600))
        val narrower = width()
        assertTrue("$narrower $whole", narrower < whole)
        board = boardWith(tests, left(1800))
        assertEquals(narrower, width(), 0f)
        // Another look starts again.
        look = SessionLook(wideBars = true)
        assertEquals(half, width(), 0f)
        look = SessionLook(progress = SessionLook.Progress.Numbers, wideBars = true)
        assertEquals(whole, width(), 0f)
    }

    private fun promotion(etaSeconds: Int) = sample("claude:links").copy(
        progress = Progress(percent = 10, isGuess = true, done = 2, total = 7, etaSeconds = etaSeconds, after = "the new checks pass"),
        progressAt = SampleBoard.now,
    )

    private fun boundsOf(text: String) =
        compose.onNode(hasText(text, substring = true), useUnmergedTree = true).fetchSemanticsNode().boundsInRoot

    private fun barBounds() = compose.onNodeWithTag(BAR_TAG, useUnmergedTree = true).fetchSemanticsNode().boundsInRoot

    /** The time left is not split between two lines beside the bar: it goes below, where there is more room. */
    @Test
    @Config(qualifiers = "w360dp-h780dp", fontScale = 1.35f)
    fun numbersThatDoNotFitBesideTheBarAreBelowIt() {
        for (progress in listOf(SessionLook.Progress.Line, SessionLook.Progress.Numbers)) {
            val look = SessionLook(progress = progress)
            val short = height(promotion(etaSeconds = 60), look)
            val usual = barBounds()
            assertTrue("$progress", boundsOf("2/7").left > usual.right)
            val long = height(promotion(etaSeconds = 11 * 3600 + 58 * 60), look)
            val bar = barBounds()
            val words = boundsOf("2/7")
            assertTrue("$progress: $words $bar", words.top >= bar.bottom)
            assertEquals("$progress", bar.left, words.left, 0f)
            assertTrue("$progress: one line", words.height < 1.5f * bar.height)
            assertTrue("$progress: the percentage is beside the bar", boundsOf("10%").let { it.left > bar.right && it.top < bar.bottom })
            assertEquals("$progress: as wide as the others", usual.width, bar.width, 0f)
            // The text beside the bar had two lines too.
            if (progress == SessionLook.Progress.Line) assertEquals(short, long, 1f)
        }
    }

    @Test
    @Config(qualifiers = "w360dp-h780dp")
    fun withTheUsualTextTheNumbersAreBesideTheBar() {
        show(promotion(etaSeconds = 11 * 3600 + 58 * 60), ListLook())
        assertTrue(boundsOf("2/7").left > barBounds().right)
    }

    /** The picture of the project is only in the line of the title. Only TalkBack says "left". */
    @Test
    @Config(qualifiers = "w360dp-h780dp")
    fun theNumbersOfACompactRowFitBesideTheBar() {
        val look = SessionLook(
            status = Mark.Symbol,
            title = SessionLook.Title.Beside,
            projectPlace = SessionLook.ProjectPlace.Picture,
            progress = SessionLook.Progress.Numbers,
        )
        val session = sample("claude:links").copy(
            progress = Progress(percent = 97, isGuess = true, done = 1, total = 5, etaSeconds = 46 * 60),
            progressAt = SampleBoard.now,
        )
        show(session, ListLook(look.copy(projectPlace = SessionLook.ProjectPlace.Pills)))
        val (bar, title) = barBounds() to title(session).fetchSemanticsNode().boundsInRoot
        show(session, ListLook(look.copy(title = SessionLook.Title.Below)))
        assertEquals(bar.left, barBounds().left)
        show(session, ListLook(look))
        assertEquals(bar, barBounds())
        assertTrue(title(session).fetchSemanticsNode().boundsInRoot.left > title.left)
        val words = boundsOf("1/5 · ~46 min")
        assertTrue("$words ${barBounds()}", words.left > barBounds().right && words.top < barBounds().bottom)
        compose.onNode(hasText("min left", substring = true), useUnmergedTree = true).assertDoesNotExist()
        has(said(session, ListLook(look)), "1/5 · ~46 min left")
    }

    /** With the largest text the time left can be wider than the row, and is still all there. */
    @Test
    @Config(qualifiers = "w320dp-h780dp", fontScale = 2f)
    fun theTimeLeftIsNeverCut() {
        show(promotion(etaSeconds = 11 * 3600 + 58 * 60), ListLook())
        val words = boundsOf("2/7")
        assertTrue(words.top >= barBounds().bottom)
        assertTrue(words.height > barBounds().height * 1.5f)
    }

    @Test
    @Config(qualifiers = "w360dp-h780dp", fontScale = 1.35f)
    fun wideBarsKeepTheirWidthOverTheNumbers() {
        val look = ListLook(SessionLook(wideBars = true))
        show(promotion(etaSeconds = 60), look)
        val beside = barBounds()
        show(promotion(etaSeconds = 11 * 3600 + 58 * 60), look)
        assertTrue(boundsOf("2/7").top >= barBounds().bottom)
        assertEquals(beside.width, barBounds().width, 0f)
    }

    /** On the page of a session the two bars are apart, and a step that is done has not the color of the whole one. */
    @Test
    fun theBarsOfTheProgressAreToldApartOnThePage() {
        val session = sample("claude:tests").copy(progress = Progress(percent = 70, isGuess = true), progressAt = SampleBoard.now)
        val shown = checkNotNull(session.shownProgress(SampleBoard.now))
        var look by mutableStateOf(BarsLook.Row)
        val tones = mutableMapOf<Tone, Int>()
        compose.setContent {
            HighRavenTheme {
                for (tone in listOf(Tone.Good, Tone.Busy)) tones[tone] = tone.shades.mark.toArgb()
                ProgressBars(shown, look, Modifier.width(300.dp).testTag("bars"))
            }
        }
        fun drawn() = compose.onNodeWithTag("bars").captureToImage().asAndroidBitmap().copy(Bitmap.Config.ARGB_8888, false)
        /** Down the middle of the first step, which is done. */
        fun colors(): List<Int> = drawn().let { all -> (0 until all.height).map { all.getPixel(20, it) } }
        val row = colors()
        assertFalse(tones[Tone.Good] in row)
        look = BarsLook.Page
        val page = colors()
        assertTrue(page.size >= 2 * row.size)
        assertEquals(tones[Tone.Busy], page.first())
        assertEquals(tones[Tone.Good], page.last())
        assertTrue(page.count { it != tones[Tone.Busy] && it != tones[Tone.Good] } >= 4)
    }

    /** One job that runs is orange, and full up to where it is. */
    @Test
    fun aJobOfTheChecksIsFilled() {
        val shown = ShownProgress(
            source = ShownProgress.Source.Checks,
            percent = 50,
            done = 1,
            total = 2,
            steps = listOf(TaskStatus.Completed, TaskStatus.InProgress),
            shares = listOf(100, 50),
        )
        val tones = mutableMapOf<Tone, Int>()
        compose.setContent {
            HighRavenTheme {
                for (tone in listOf(Tone.Busy, Tone.Attention)) tones[tone] = tone.shades.mark.toArgb()
                ProgressBars(shown, BarsLook.Row, Modifier.width(300.dp).testTag("bars"))
            }
        }
        val drawn = compose.onNodeWithTag("bars").captureToImage().asAndroidBitmap().copy(Bitmap.Config.ARGB_8888, false)
        fun at(share: Float) = drawn.getPixel((drawn.width * share).toInt(), drawn.height / 2)
        assertEquals(tones[Tone.Busy], at(0.25f))
        assertEquals(tones[Tone.Attention], at(0.6f))
        assertFalse(at(0.9f) in tones.values)
    }

    @Test
    fun aSessionThatFollowsItsChecksHasTheirJobs() {
        val job = Checks.Job(name = "test", state = "running", steps = 4, stepsDone = 2)
        val checks = Checks(state = "running", total = 1, running = 1, jobs = listOf(job))
        val tag = TagStatus(name = "v1.0.0", checks = checks, polledAt = SampleBoard.now)
        val session = sample("claude:tests").copy(
            state = SessionState.Finished,
            tasks = emptyList(),
            progress = null,
            forge = listOf(RepoStatus(repo = "github.com/owner/project", tags = listOf(tag))),
        )
        assertEquals(listOf(50), session.shownProgress(SampleBoard.now)?.shares)
        for (progress in listOf(SessionLook.Progress.Line, SessionLook.Progress.Numbers, SessionLook.Progress.Count)) {
            has(said(session, ListLook(SessionLook(progress = progress))), "CI: 0 of 1 jobs done")
        }
    }

    /** As on the desktop, only where the bar and the numbers are without a text. Else it has a badge. */
    @Test
    fun aSessionThatStoppedBeforeItsListWasDoneHasAGrayBar() {
        val numbers = ListLook(SessionLook(progress = SessionLook.Progress.Numbers))
        val pull = PullStatus(state = "open", checks = Checks(running = 1, etaSeconds = 1700))
        val stopped = sample("claude:colors").copy(forge = listOf(RepoStatus(pulls = listOf(pull))))
        fun bars() = compose.onAllNodesWithTag(BAR_TAG, useUnmergedTree = true).fetchSemanticsNodes().size
        val text = said(stopped, numbers)
        has(text, "Tasks: 1 of 2 done, >28 min left")
        assertEquals("the count shows once", 2, text.split("1 of 2").size)
        assertEquals(1, bars())
        has(said(stopped, ListLook(SessionLook(progress = SessionLook.Progress.Line))), "Tasks: 1 of 2 done")
        assertEquals(0, bars())
        // What it asks has the place of the line, so the badge stays.
        val asks = stopped.copy(state = SessionState.NeedsInput, needs = Needs(message = "Which one?"))
        has(said(asks, numbers), "Which one?", "Tasks: 1 of 2 done")
        assertEquals(0, bars())
    }

    /** The list changed after the report, so both count. The badge shows only what the line does not say. */
    @Test
    fun aCountThatItsLineHasIsNotInABadgeToo() {
        fun reported(done: Int) = sample("claude:colors").copy(
            tasksAt = SampleBoard.now,
            progress = Progress(percent = 97, isGuess = true, done = done, total = 2),
            progressAt = SampleBoard.now.minusSeconds(600),
        )
        for (progress in listOf(SessionLook.Progress.Line, SessionLook.Progress.Numbers)) {
            val look = ListLook(SessionLook(progress = progress))
            val same = said(reported(1), look)
            has(same, "~97%", "1/2")
            hasNot(same, "Tasks:")
            has(said(reported(0), look), "0/2", "Tasks: 1 of 2 done")
            // What it asks has the place of the line.
            has(said(reported(1).copy(state = SessionState.NeedsInput, needs = Needs(message = "Which one?")), look), "Tasks: 1 of 2 done")
        }
        // There is no line.
        has(said(reported(1), ListLook(SessionLook(progress = SessionLook.Progress.Count))), "Tasks: 1 of 2 done")
    }

    @Test
    fun theSummaryTheContextAndTheAgeCanGo() {
        val parts = arrayOf("Seven apps use", "59%", "48 min")
        has(said("claude:keys", SessionLook()), *parts)
        hasNot(said("claude:keys", SessionLook(summary = false, context = SessionLook.Context.Hidden, lastActivity = false)), *parts)
        val from80 = SessionLook(context = SessionLook.Context.From80)
        hasNot(said("claude:keys", from80), "59%")
        // The same pie as without the limit.
        assertEquals(said("claude:login", SessionLook()), said("claude:login", from80))
        val pie = picture()
        show(sample("claude:login"), withAccounts(SessionLook()))
        assertTrue(pie.sameAs(picture()))
        has(said("claude:login", from80), "171k")
        // Where the window is not known, nobody can say how full it is.
        val unknown = sample("claude:login").let { it.copy(tokens = it.tokens?.copy(window = 0)) }
        has(said(unknown, ListLook()), "171k tokens in the context")
        hasNot(said(unknown, ListLook(from80)), "171k")
    }

    @Test
    fun eachBranchHasALineUpToANumber() {
        val five = SessionLook(branches = SessionLook.Branches.UpTo5)
        val text = said("claude:keys", five)
        // Those with a problem come first, and say which.
        has(text, "#21 conflict", "#12 changes requested", "2 failed", "and 2 more")
        hasNot(text, "with a problem")
        val two = SessionLook(branches = SessionLook.Branches.UpTo2)
        has(said("claude:keys", two), "and 5 more, 2 with a problem")
        val one = said("claude:keys", SessionLook())
        // The one whose checks run.
        has(one, "#64 open")
        hasNot(one, "conflict", "#21")
        assertTrue(height(sample("claude:keys"), five) > height(sample("claude:keys"), two) + 40)
    }

    @Test
    fun pullRequestsAndChecksCanBeOnlyWhatNeedsALook() {
        val problems = SessionLook(pulls = SessionLook.Pulls.Problems)
        val text = said("claude:search", problems)
        has(text, "#42 changes requested")
        hasNot(text, "#40")
        hasNot(said("claude:invoice", problems), "#38")
        has(said("claude:invoice", SessionLook()), "9 passed")
        val unlessPassed = SessionLook(pulls = SessionLook.Pulls.ChecksUnlessPassed)
        has(said("claude:invoice", unlessPassed), "#38")
        hasNot(said("claude:invoice", unlessPassed), "9 passed")
        has(said("claude:style", unlessPassed), "2 running")
        val places = said("claude:style", SessionLook(pulls = SessionLook.Pulls.Hidden))
        has(places, "same-words")
        hasNot(places, "#7", "running")
    }

    /** Whatever the branches show, which then have only their names. */
    @Test
    fun allPullRequestsCanBeOneLine() {
        val summary = SessionLook(pulls = SessionLook.Pulls.Summary)
        val keys = sample("claude:keys")
        for (branches in SessionLook.Branches.entries) {
            val text = said(keys, withAccounts(summary.copy(branches = branches)))
            has(text, "of the checks are done", "3 failed", "~3 min left", "1 in conflict")
            hasNot(text, "#21", "2 running")
        }
        val alone = hidesAll.copy(pulls = SessionLook.Pulls.Summary)
        // What has no room is said, and takes no second line.
        fun lineOf(one: Session) = height(one, alone) - height(one, hidesAll)
        assertTrue(lineOf(keys) > 0)
        assertEquals(lineOf(sample("claude:style")), lineOf(keys), 1f)
        val none = keys.copy(pulls = emptyList(), forge = emptyList())
        assertEquals(height(none, hidesAll), height(none, alone))
    }

    @Test
    fun aRowHasOneOfThreeSpacings() {
        val heights = RowsLook.Spacing.entries.map { height(sample("claude:map"), ListLook(rows = RowsLook(spacing = it))) }
        assertEquals(listOf(8f, 8f), heights.zipWithNext { one, next -> next - one })
    }

    /** A pill has no line of its own where the first one has room for it, with an age or without. */
    @Test
    fun aPillIsOnTheFirstLine() {
        val plain = Session(id = "claude:1", title = "One", machine = "laptop", lastEventAt = SampleBoard.now)
        val full = height(plain, SessionLook())
        for (hasAge in listOf(true, false)) assertEquals(full, height(plain, SessionLook(lastActivity = hasAge, machine = Field.Hidden)))
        assertEquals(full, height(plain, SessionLook(lastActivity = false)))
    }

    private val besideTitle = hidesAll.copy(title = SessionLook.Title.Beside)

    private fun bounds(description: String) =
        compose.onNode(hasContentDescription(description), useUnmergedTree = true).fetchSemanticsNode().boundsInRoot

    /** The circle, the title and the age. What else the first line has otherwise is below them, with the pills. */
    @Test
    fun aTitleBesideTheCircleSavesALine() {
        val plain = Session(id = "claude:1", title = "One", machine = "laptop", lastEventAt = SampleBoard.now)
        val one = height(plain, besideTitle.copy(lastActivity = true))
        assertTrue("$one", one < height(plain, hidesAll))
        assertEquals("it has no empty line", 20f + 2 * 10f, one)
        assertTrue(height(plain, besideTitle.copy(machine = Field.Name)) > one)
        // Next to a label it stays on a line of its own.
        val label = SessionLook(title = SessionLook.Title.Beside)
        assertEquals(height(plain, SessionLook()), height(plain, label))
        // What needs a look is there in any case.
        has(said("claude:search", besideTitle), "Needs you", "Add a search field", "Should the search also look")
        has(said("claude:export", besideTitle), "5-hour limit, resets")
        assertTrue(said("claude:map", besideTitle).contains("possibly stuck", ignoreCase = true))
        has(said("claude:tests", besideTitle.copy(progress = SessionLook.Progress.Count)), "1 of 3 done")
    }

    /** All titles start at one place, and no row is higher for the picture. The pill says the project, or else the picture. */
    @Test
    fun aProjectCanBeAPictureAtTheLeft() {
        val plain = Session(id = "claude:1", title = "One", project = "example/shop", machine = "laptop", lastEventAt = SampleBoard.now)
        val picture = SessionLook.ProjectPlace.Picture
        fun left(of: Session, look: SessionLook): Float = show(of, withAccounts(look)).let { title(of).fetchSemanticsNode().boundsInRoot.left }
        for (look in listOf(SessionLook(), hidesAll, besideTitle)) {
            val with = look.copy(projectPlace = picture)
            assertTrue(left(plain, with) >= left(plain, look) + 28)
            assertEquals(left(plain, with), left(plain.copy(project = ""), with))
            assertEquals(height(plain, look), height(plain, with))
            val text = said(plain, withAccounts(with))
            assertEquals(text, 1, text.split("Project: example/shop").size - 1)
            // The heading has it.
            val grouped = withAccounts(with).copy(group = listOf(GroupLevel.Project))
            hasNot(said(plain, grouped), "Project:")
            assertEquals(left(plain, look), show(plain, grouped).let { title(plain).fetchSemanticsNode().boundsInRoot.left })
        }
    }

    /** Between the title and its badge. A long name leaves most of the line to the title. */
    @Test
    fun aProjectCanBeAfterTheTitle() {
        val plain = Session(id = "claude:1", title = "One", project = "example/shop", unseenSince = SampleBoard.now)
        val long = plain.copy(title = "Move the words ".repeat(12), project = "example/" + "a-very-long-name-".repeat(5))
        for (field in listOf(Field.Name, Field.Icon)) for (look in listOf(SessionLook(), besideTitle)) {
            val at = look.copy(projectPlace = SessionLook.ProjectPlace.AfterTitle, project = field)
            val text = said(plain, withAccounts(at))
            assertEquals(text, 1, text.split("Project: example/shop").size - 1)
            assertEquals("the name shows", field == Field.Name, compose.onAllNodes(hasText("shop"), useUnmergedTree = true).fetchSemanticsNodes().isNotEmpty())
            val badge = compose.onNodeWithTag(NEW_BADGE_TAG, useUnmergedTree = true).fetchSemanticsNode().boundsInRoot
            val drawn = title(plain).fetchSemanticsNode().boundsInRoot
            assertTrue(drawn.right < bounds("Project: example/shop").left && bounds("Project: example/shop").right < badge.left)
            // It is no higher once it is seen.
            assertEquals(height(long.copy(unseenSince = null), at), height(long, at))
            val width = title(long).fetchSemanticsNode().boundsInRoot.width
            assertTrue("$width", width > 411 * 0.4)
        }
        hasNot(said(plain, withAccounts(SessionLook(projectPlace = SessionLook.ProjectPlace.AfterTitle, project = Field.Hidden))), "Project:")
    }

    @Test
    fun aRowThatHidesAllStillSaysWhatNeedsALook() {
        val asking = said("claude:search", hidesAll)
        has(asking, "Add a search field", "Should the search also look")
        hasNot(asking, "#42")
        has(said("claude:export", hidesAll), "5-hour limit, resets")
        assertTrue(said("claude:map", hidesAll).contains("possibly stuck", ignoreCase = true))
    }

    @Test
    fun oneThatIsReadyToMergeSaysSo() {
        val ready = sample("claude:invoice")
        has(said(ready, withAccounts(hidesAll)), "Finished", "Ready to merge")
        // It may still merge it.
        hasNot(said(ready.copy(work = ready.work?.copy(isLeft = false)), withAccounts(hidesAll)), "Ready to merge")
    }

    @Test
    fun oneThatFinishedWithAllMergedSaysSo() {
        val merged = sample("claude:start")
        has(said(merged, withAccounts(hidesAll)), "Finished", "Merged")
        hasNot(said(merged.copy(work = null), withAccounts(hidesAll)), "Merged")
    }

    @Test
    fun oneWhoseTagPassedOrThatPushedSaysSo() {
        val merged = sample("claude:start")
        val tagged = merged.copy(work = WorkStatus(WorkKind.TagPassed, isLeft = true, tag = "cli/v1.4.0"))
        has(said(tagged, withAccounts(hidesAll)), "Finished", "v1.4.0 passed")
        val pushed = merged.copy(work = WorkStatus(WorkKind.Pushed, branch = "main", isLeft = true))
        has(said(pushed, withAccounts(hidesAll)), "Finished", "Pushed to main")
    }

    @Test
    fun oneThatIsSetAsideDoesNotStandOut() {
        val aside = sample("claude:search").copy(status = SessionStatus(StatusKind.SetAside))
        has(said(aside, ListLook()), "Set aside")
        val amber = 0xFFD97706.toInt()
        fun isAmber() = picture().let { shown -> (0 until shown.width).any { x -> (0 until shown.height).any { shown.getPixel(x, it) == amber } } }
        show(aside, ListLook(hidesAll))
        assertFalse(isAmber())
        show(sample("claude:search"), ListLook(hidesAll))
        assertTrue(isAmber())
    }

    /** The star of a favorite once had a line to itself. */
    @Test
    fun theIconsOfTheLevelAndTheSwitchesAreAfterTheTitle() {
        attention = sampleAttention
        val plain = Session(id = "claude:1", title = "One", project = "example/shop", unseenSince = SampleBoard.now)
        val marked = plain.copy(attention = SessionAttention("held"), switches = listOf("favorite"))
        fun drawn(description: String) =
            compose.onNode(hasContentDescription(description, substring = true), useUnmergedTree = true).fetchSemanticsNode().boundsInRoot
        for (look in listOf(SessionLook(), hidesAll, besideTitle)) {
            val at = look.copy(projectPlace = SessionLook.ProjectPlace.AfterTitle, project = Field.Icon)
            assertEquals("they take no line", height(plain, at), height(marked, at))
            val places = listOf(
                title(marked).fetchSemanticsNode().boundsInRoot,
                drawn("Project: example/shop"),
                drawn("Attention: On Hold"),
                drawn("Marked as Favorite"),
                compose.onNodeWithTag(NEW_BADGE_TAG, useUnmergedTree = true).fetchSemanticsNode().boundsInRoot,
            )
            for ((one, next) in places.zipWithNext()) assertTrue("$places", one.right < next.left)
            for (one in places) assertEquals("$places", places.first().center.y, one.center.y, 1.5f)
            // A long title leaves room for them, and is no higher once the session is seen.
            for (length in 10..160 step 6) {
                val long = marked.copy(title = "Move words ".repeat(20).take(length).trim())
                assertEquals("$length letters", height(long.copy(unseenSince = null), at), height(long, at))
                assertTrue("$length letters", drawn("Marked as Favorite").let { it.width > 0 && it.right <= 411 })
            }
        }
    }

    /** No layout hides it, and it is the first of them. */
    @Test
    fun aTitleOfMineHasAPencil() {
        attention = sampleAttention
        val plain = Session(id = "claude:1", title = "One", attention = SessionAttention("held"))
        val renamed = plain.copy(isRenamed = true, originalTitle = "Uno")
        fun drawn(description: String) =
            compose.onNode(hasContentDescription(description, substring = true), useUnmergedTree = true).fetchSemanticsNode().boundsInRoot
        for (look in listOf(SessionLook(), hidesAll, besideTitle)) {
            assertEquals("it takes no line", height(plain, look), height(renamed, look))
            val places = listOf(title(renamed).fetchSemanticsNode().boundsInRoot, drawn("Renamed, was “Uno”"), drawn("Attention: On Hold"))
            for ((one, next) in places.zipWithNext()) assertTrue("$places", one.right < next.left)
        }
        has(said(renamed, ListLook(hidesAll)), "Renamed, was “Uno”")
        // Its agent had given it none.
        has(said(renamed.copy(originalTitle = ""), ListLook()), "Renamed, had no title")
        hasNot(said(plain, ListLook()), "Renamed")
    }

    private fun held(id: String, counts: Boolean, dimmed: Boolean, note: String = "") =
        sample(id).copy(attention = SessionAttention("held", note, SampleBoard.now.minusSeconds(7200), counts, dimmed))

    @Test
    fun theLevelTheNoteAndTheSwitchesAreSaid() {
        attention = sampleAttention
        val one = held("claude:keys", counts = false, dimmed = false, note = "waits for the design team").copy(switches = listOf("endless", "starred"))
        val text = said(one, ListLook())
        has(text, "Attention: On Hold for 2 hours", "Note: waits for the design team", "Marked as Ongoing", "Marked as Starred")
        // In place of what the agent wrote, and below what it asks or works on.
        hasNot(text, "Seven apps use")
        has(said(held("claude:search", counts = true, dimmed = false, note = "The vendor"), ListLook()), "Should the search also look", "Note: The vendor")
        has(said(held("claude:tests", counts = true, dimmed = false, note = "The vendor"), ListLook()), "Share the database", "Note: The vendor")
        // A layout without summaries has no line for it, and TalkBack still says it.
        val bare = said(one, ListLook(hidesAll))
        has(bare, "Attention: On Hold for 2 hours: waits for the design team", "Marked as Ongoing")
        hasNot(bare, "Note:")
        // The default level says nothing, and one that is not in the list goes by its ID.
        hasNot(said(sample("claude:keys"), ListLook()), "Attention:", "Marked as")
        has(said(one.copy(attention = SessionAttention("next_week"), switches = listOf("very_old")), ListLook()), "Attention: Next week", "Marked as Very old")
        // Before the list is loaded.
        attention = AttentionChoices()
        has(said(one, ListLook()), "Attention: Held for 2 hours", "Marked as Endless")
    }

    /** One that this version does not have, or that is not in the list, is a flag. */
    @Test
    fun everyLevelHasItsIconAndAnUnknownOneIsAFlag() {
        attention = sampleAttention
        fun picture(said: String = "Attention"): List<Int> {
            val node = compose.onNode(hasContentDescription(said, substring = true), useUnmergedTree = true)
            val shown = node.captureToImage().asAndroidBitmap().copy(Bitmap.Config.ARGB_8888, false)
            return (0 until shown.width).flatMap { x -> (0 until shown.height).map { shown.getPixel(x, it) } }
        }
        fun pictureOf(level: String): List<Int> {
            show(sample("claude:keys").copy(attention = SessionAttention(level)), ListLook(hidesAll))
            return picture()
        }
        val flag = pictureOf("next_week")
        assertTrue(flag.distinct().size > 1)
        // The icon set is read in the background, and until then each is a flag.
        pictureOf("first")
        compose.waitUntil(30_000) { picture() != flag }
        val known = listOf("first", "held", "quiet").map { pictureOf(it) }
        assertEquals("each has its own", 4, (known + listOf(flag)).distinct().size)
        assertEquals(flag, pictureOf("later_on"))
        // A favorite has a star.
        show(sample("claude:keys").copy(switches = listOf("favorite")), ListLook(hidesAll))
        assertFalse(picture("Marked as Favorite") in known + listOf(flag))
    }

    private fun title(of: Session) = compose.onNode(hasText(of.title), useUnmergedTree = true)

    private fun drawnTitle(of: Session): TextLayoutResult {
        val results = mutableListOf<TextLayoutResult>()
        title(of).fetchSemanticsNode().config[SemanticsActions.GetTextLayoutResult].action?.invoke(results)
        return results.single()
    }

    private fun hasNewBadge(): Boolean = compose.onAllNodesWithTag(NEW_BADGE_TAG, useUnmergedTree = true).fetchSemanticsNodes().size == 1

    /** By the shared cases, in every layout that comes with the app. */
    @Test
    fun aTitleHasABadgeForNewsThatIHaveNotSeen() {
        attention = sampleAttention
        for (case in SharedCases.of("unseen.json", setOf("session", "now", "utc_offset"))) {
            val one = Session.fromJson(case.input.obj("session"))
            val words = Texts.unseen(one.unseenSince, checkNotNull(case.input.time("now")), ZoneOffset.of(case.input.text("utc_offset")))
            for (layout in SessionLayouts().all) {
                show(one, ListLook(layout.look))
                assertEquals(FontWeight.Bold, drawnTitle(one).layoutInput.style.fontWeight)
                // What TalkBack reads for the row, whose parts are one to it.
                val spoken = compose.onNode(hasClickAction()).fetchSemanticsNode().config.getOrNull(SemanticsProperties.ContentDescription).orEmpty()
                val said = spoken.count { Texts.UNSEEN in it }
                assertTrue("${layout.id}: $spoken", said == 0 || said == 1 && "${one.title}, ${Texts.UNSEEN}" in spoken)
                case.expect(
                    JsonObject(
                        mapOf(
                            "badge" to if (hasNewBadge()) JsonPrimitive(Texts.NEW_BADGE) else JsonNull,
                            // Without tooltips, the page of the session has it (ScreensTest).
                            "tooltip" to if (one.isUnseen) JsonPrimitive(words) else JsonNull,
                            "said" to if (said == 1) JsonPrimitive(Texts.UNSEEN) else JsonNull,
                        ),
                    ),
                )
            }
        }
    }

    /** The badge takes room from the title, which could then need another line. */
    @Test
    fun aRowIsNoHigherForItsNews() {
        var cut = 0
        // By a narrow letter at a time, over the ends of both lines.
        for (length in 1..150) {
            val seen = sample("claude:map").copy(title = "Move the words ".repeat(3) + "iiiiiiii ".repeat(20).take(length).trim())
            val unseen = seen.copy(unseenSince = SampleBoard.now)
            assertEquals("$length more letters", height(seen, SessionLook()), height(unseen, SessionLook()))
            val beside = drawnTitle(unseen)
            assertTrue(hasNewBadge())
            show(seen, withAccounts(SessionLook()))
            if (drawnTitle(seen).lineCount == 1 && beside.isLineEllipsized(0)) cut++
        }
        assertTrue("no title was where it matters", cut > 0)
    }

    /** Beside the title in every layout, for as long as the board says so, and spoken with its kind and its age. */
    @Test
    fun oneThatSentANotificationHasABell() {
        var now by mutableStateOf(SampleBoard.now)
        compose.setContent {
            CompositionLocalProvider(LocalClock provides { now }) {
                HighRavenTheme {
                    Column { SessionRow(sample("claude:search"), ListLook(hidesAll), now, {}, notice = SampleBoard.busy.notices.of("claude:search", now)) }
                }
            }
        }
        val bell = hasContentDescription("Sent a notification: Needs input, 3 min ago")
        compose.onNode(bell, useUnmergedTree = true).assertExists()
        now = now.plusSeconds(120)
        compose.waitForIdle()
        compose.onNode(hasContentDescription("Sent a notification", substring = true), useUnmergedTree = true).assertDoesNotExist()
    }

    /** From the board down to the row. */
    @Test
    fun aListHasTheBellsOfItsBoard() {
        val board = SampleBoard.busy.copy(data = SampleBoard.busy.data.copy(sessions = listOf(sample("claude:search"), sample("claude:tests"))))
        compose.setContent {
            CompositionLocalProvider(LocalClock provides { SampleBoard.now }) {
                HighRavenTheme { SessionsView(board, SessionListSettings(group = emptyList()), SessionSearch(), {}, {}, {}) }
            }
        }
        compose.onNode(hasContentDescription("Sent a notification", substring = true), useUnmergedTree = true).assertExists()
    }

    @Test
    fun aDimmedOneThatWasActiveLastIsHighlightedToo() {
        attention = sampleAttention
        val dimmed = held("claude:keys", counts = false, dimmed = true)
        fun ground(one: Session, latest: Boolean): Int {
            ground = RowGround(isLatest = latest)
            show(one, ListLook(hidesAll))
            return picture().let { it.getPixel(it.width / 2, 4) }
        }
        assertNotEquals(ground(dimmed, latest = false), ground(dimmed, latest = true))
        assertEquals(ground(sample("claude:keys"), latest = true), ground(dimmed, latest = true))
    }

    /** What a level leaves out does not stand out: no edge, no strong badge, and gray where the row is dimmed. */
    @Test
    fun oneThatIsLeftOutIsQuiet() {
        attention = sampleAttention
        val amber = 0xFFD97706.toInt()
        val red = 0xFFDC2626.toInt()
        fun hasColor(color: Int, one: Session): Boolean {
            show(one, ListLook(hidesAll))
            return picture().let { shown -> (0 until shown.width).any { x -> (0 until shown.height).any { shown.getPixel(x, it) == color } } }
        }
        assertFalse(hasColor(amber, held("claude:search", counts = false, dimmed = false)))
        assertTrue("a new question", hasColor(amber, held("claude:search", counts = true, dimmed = false)))
        val failed = held("claude:export", counts = false, dimmed = true)
        assertTrue(hasColor(red, failed.copy(attention = null)))
        assertFalse(hasColor(red, failed))
        // A blocked pull request keeps its edge, unless the session is out of my way.
        fun edge(one: Session): Int {
            show(one, ListLook(hidesAll))
            return picture().getPixel(1, 30)
        }
        assertEquals(red, edge(held("claude:keys", counts = false, dimmed = false)))
        assertEquals(red, edge(held("claude:keys", counts = true, dimmed = true)))
        assertNotEquals(red, edge(held("claude:keys", counts = false, dimmed = true)))
    }

    private fun hasSolidBadge(): Boolean = picture().let { shown ->
        val urgent = urgentColor.toArgb()
        (0 until shown.width).any { x -> (0 until shown.height).any { shown.getPixel(x, it) == urgent } }
    }

    /** Only what surely needs me has a solid badge. */
    @Test
    fun whatNeedsMeHasASolidBadge() {
        attention = sampleAttention
        val asks = sample("claude:search")
        fun isSolid(one: Session, look: SessionLook = SessionLook()): Boolean {
            show(one, ListLook(look))
            return hasSolidBadge()
        }
        assertTrue(isSolid(asks))
        assertFalse("a symbol", isSolid(asks, SessionLook(status = Mark.Symbol)))
        assertFalse("a guess", isSolid(asks.copy(stateConfidence = Confidence.Inferred)))
        assertFalse("left out", isSolid(held("claude:search", counts = false, dimmed = false)))
        assertFalse("at work", isSolid(sample("claude:tests")))
    }

    /** So that it is seen when the group is folded too. */
    @Test
    fun aGroupThatNeedsMeHasASolidCount() {
        var asks by mutableStateOf(sample("claude:search"))
        val byProject = SessionListSettings(group = listOf(GroupLevel.Project))
        val group = sessionListOf(listOf(asks), Categories(), byProject, SampleBoard.now).rows.first() as SessionList.GroupRow
        val folded = byProject.withCollapsed(group.path, true)
        compose.setContent {
            CompositionLocalProvider(LocalClock provides { SampleBoard.now }) {
                val board = SampleBoard.busy.copy(data = SampleBoard.busy.data.copy(sessions = listOf(asks)))
                HighRavenTheme { SessionsView(board, folded, SessionSearch(), {}, {}, {}) }
            }
        }
        compose.onNode(hasText("Needs you"), useUnmergedTree = true).assertDoesNotExist()
        assertTrue(hasSolidBadge())
        asks = asks.copy(stateConfidence = Confidence.Inferred)
        compose.waitForIdle()
        assertFalse(hasSolidBadge())
    }

    private fun picture(): Bitmap = compose.onRoot().captureToImage().asAndroidBitmap().copy(Bitmap.Config.ARGB_8888, false)

    @Test
    fun theEdgeStaysAndTheGroundIsBehindTheRow() {
        show(sample("claude:search"), ListLook(hidesAll))
        /** Of the edge, and of what is beside it. */
        fun colors(): Pair<Int, Int> = compose.runOnIdle {}.let { picture() }.let { it.getPixel(1, 30) to it.getPixel(10, 30) }
        val plain = colors()
        assertNotEquals(plain.first, plain.second)
        val grounds = listOf(RowGround(isStriped = true), RowGround(isStriped = true, isLatest = true), RowGround(needsMe = true)).map {
            ground = it
            colors().second
        }
        assertEquals(4, (grounds + plain.second).distinct().size)
        // The rows of all lists can go without the edge.
        ground = null
        show(sample("claude:search"), ListLook(hidesAll, RowsLook(edges = false)))
        assertEquals(plain.second to plain.second, colors())
    }

    /** From the rows of all lists down to each: the sessions of a group have the ground that their places give them. */
    @Test
    fun aListHasStripesAndItsLastActiveOne() {
        fun one(id: String, minutesAgo: Long) =
            Session(id = id, title = id, lastEventAt = SampleBoard.now.minusSeconds(60 * minutesAgo))
        val board = SampleBoard.busy.copy(data = SampleBoard.busy.data.copy(sessions = listOf(one("a", 9), one("b", 8), one("c", 5))))
        var look by mutableStateOf(RowsLook(stripes = false))
        val settings = SessionListSettings(group = emptyList(), order = SessionOrder.Title)
        compose.setContent {
            CompositionLocalProvider(LocalClock provides { SampleBoard.now }) {
                HighRavenTheme { SessionsView(board, settings, SessionSearch(), {}, {}, {}, rows = look) }
            }
        }
        fun grounds(): List<Int> {
            compose.waitForIdle()
            val rows = compose.onAllNodes(hasClickAction()).fetchSemanticsNodes().map { it.boundsInRoot }
            return picture().let { picture -> rows.map { picture.getPixel(10, it.center.y.toInt()) } }
        }
        val plain = grounds()
        assertEquals(1, plain.distinct().size)
        look = RowsLook(RowsLook.Highlighted.Stays, stripes = true)
        val (first, second, third) = grounds()
        assertEquals(plain[0], first)
        assertEquals(3, setOf(first, second, third).size)
    }

    /** By itself, and it comes back with the next activity. What was active minutes ago has none. */
    @Test
    fun theHighlightOfTheLastActiveOneFades() {
        var now = SampleBoard.now
        fun boardWith(last: Instant): BoardState {
            val sessions = listOf("a" to last, "b" to SampleBoard.now.minusSeconds(600)).map { (id, at) -> Session(id = id, title = id, lastEventAt = at) }
            return SampleBoard.busy.copy(data = SampleBoard.busy.data.copy(sessions = sessions))
        }
        var board by mutableStateOf(boardWith(now.minusSeconds(300)))
        val settings = SessionListSettings(group = emptyList(), order = SessionOrder.Title)
        val clock = { now }
        compose.setContent {
            CompositionLocalProvider(LocalClock provides clock) {
                HighRavenTheme { SessionsView(board, settings, SessionSearch(), {}, {}, {}, rows = RowsLook(RowsLook.Highlighted.Fades, stripes = false)) }
            }
        }
        compose.mainClock.autoAdvance = false
        fun isHighlighted(): Boolean {
            compose.mainClock.advanceTimeByFrame()
            val rows = compose.onAllNodes(hasClickAction()).fetchSemanticsNodes().map { it.boundsInRoot }
            val (first, second) = picture().let { picture -> rows.map { picture.getPixel(10, it.center.y.toInt()) } }
            return first != second
        }
        fun pass(seconds: Long) {
            Snapshot.sendApplyNotifications() // of another board, which else waits for the main thread
            now = now.plusSeconds(seconds)
            compose.mainClock.advanceTimeBy(1000 * seconds)
        }
        assertEquals(false, isHighlighted())
        board = boardWith(now)
        pass(1)
        assertEquals(true, isHighlighted())
        pass(12)
        assertEquals(true, isHighlighted())
        pass(6)
        assertEquals(false, isHighlighted())
        board = boardWith(now)
        pass(1)
        assertEquals(true, isHighlighted())
    }

    /** Green says that CI is done: what passed is blue while others run or wait. */
    @Test
    fun whatPassedIsGreenOnceNoCheckRuns() {
        assertEquals(Tone.Busy, toneOfPassed(Checks(passed = 8, running = 1)))
        assertEquals(Tone.Busy, toneOfPassed(Checks(passed = 8, queued = 1)))
        assertEquals(Tone.Good, toneOfPassed(Checks(passed = 8)))
        assertEquals(Tone.Good, toneOfPassed(Checks(passed = 8, failed = 1)))
    }
}
