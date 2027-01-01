package com.rangelreale.highraven.live

import com.rangelreale.highraven.FakeCollector
import com.rangelreale.highraven.FakeCollector.Companion.refusal
import com.rangelreale.highraven.FakeStream
import com.rangelreale.highraven.LIMIT
import com.rangelreale.highraven.connection.Address
import com.rangelreale.highraven.connection.NewlyPaired
import com.rangelreale.highraven.connection.Token
import com.rangelreale.highraven.fingerprintOf
import com.rangelreale.highraven.meaning.FeedQuery
import com.rangelreale.highraven.meaning.HoursCount
import com.rangelreale.highraven.meaning.HoursRequest
import com.rangelreale.highraven.meaning.NamedCollector
import com.rangelreale.highraven.meaning.PillLook
import com.rangelreale.highraven.meaning.PillLooks
import com.rangelreale.highraven.meaning.ChosenLook
import com.rangelreale.highraven.meaning.SessionFilter
import com.rangelreale.highraven.newKey
import com.rangelreale.highraven.sampleAttention
import com.rangelreale.highraven.store.BoardData
import com.rangelreale.highraven.store.CollectorList
import com.rangelreale.highraven.store.Ended
import com.rangelreale.highraven.store.LastCopies
import com.rangelreale.highraven.store.MemoryKeys
import com.rangelreale.highraven.store.TokenSeal
import com.rangelreale.highraven.waitFor
import com.rangelreale.highraven.waitUntil
import java.io.File
import java.time.Instant
import java.time.LocalDate
import java.util.concurrent.TimeUnit
import kotlin.time.Duration
import kotlin.time.Duration.Companion.hours
import kotlin.time.Duration.Companion.milliseconds
import kotlin.time.Duration.Companion.seconds
import kotlin.time.toJavaDuration
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.CoroutineStart
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.async
import kotlinx.coroutines.cancel
import kotlinx.coroutines.cancelAndJoin
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.take
import kotlinx.coroutines.flow.toList
import kotlinx.coroutines.launch
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.withTimeout
import mockwebserver3.MockResponse
import mockwebserver3.SocketEffect
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import org.junit.rules.Timeout

class LiveBoardTest {
    @get:Rule
    val folder = TemporaryFolder()

    @get:Rule
    val limit: Timeout = Timeout.seconds(120)

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Default)
    private val collector = FakeCollector()
    private val closing = mutableListOf<AutoCloseable>(collector)
    private val list by lazy { CollectorList(File(folder.root, "collectors.json"), TokenSeal(MemoryKeys())) }
    private val copies by lazy { LastCopies(File(folder.root, "copies")) { list.state.value.mayKeep(it) } }
    private val network = MutableSharedFlow<Unit>(extraBufferCapacity = 8)

    @Volatile
    private var mayReach = true

    @After
    fun close() {
        scope.cancel()
        closing.forEach { it.close() }
    }

    private fun board(
        wait: Duration = 20.milliseconds,
        silence: Duration = 40.seconds,
        followAgain: Duration = 15.seconds,
        paused: StateFlow<Instant?> = MutableStateFlow(null),
    ) = LiveBoard(
        scope,
        list,
        copies,
        network,
        { mayReach },
        LiveBoard.Timing(firstWait = wait, lastWait = wait, followAgain = followAgain, silence = silence),
        pausedSince = paused,
    )

    private suspend fun pair(with: FakeCollector = collector, addresses: List<Address> = listOf(with.address)) =
        list.add(NewlyPaired(with.fingerprint, with.name, addresses, Token(with.viewerToken)))

    private fun nextStream(of: FakeCollector = collector): FakeStream =
        checkNotNull(of.streams.poll(LIMIT.inWholeSeconds, TimeUnit.SECONDS)) { "no stream was opened" }

    private fun session(id: Int, title: String, more: String = "") =
        """{"id": "claude:$id", "agent": "claude", "title": "$title", "state": "working"$more}"""

    private suspend fun connected(board: LiveBoard, of: FakeCollector = collector): FakeStream {
        val stream = nextStream(of)
        stream.event("reset")
        board.state.waitFor { it.isLive && it.collector?.fingerprint == of.fingerprint }
        return stream
    }

    private suspend fun LiveBoard.titles(vararg titles: String) =
        state.waitFor { state -> state.data.sessions.map { it.title } == titles.toList() }

    private fun test(work: suspend CoroutineScope.() -> Unit) = runBlocking(Dispatchers.Default) { work() }

    @Test
    fun givesTheHoursOfADay() = test {
        pair()
        val board = board()
        val request = HoursRequest(
            LocalDate.of(2026, 12, 18),
            // Its name has what an address could take for its own.
            SessionFilter(category = SessionFilter.Field(include = listOf("R&D + 50% = ü #1")), maxAge = 2.hours.toJavaDuration()),
            HoursCount(waiting = true),
        )
        assertEquals(HoursAnswer.NoAnswer, board.hours(request))
        board.setLookedAt(true)
        connected(board)
        val answer = board.hours(request) as HoursAnswer.Here
        assertEquals(LocalDate.of(2026, 12, 18), answer.day.today)
        assertEquals(
            mapOf(
                "day" to "2026-12-18",
                "filter" to """{"category":{"include":["R&D + 50% = ü #1"]},"max_age_seconds":7200}""",
                "count" to """{"waiting":true,"background":true,"longest_wait_seconds":1800,"least_seconds":60,"list":"worked"}""",
            ),
            collector.hourQueries.single(),
        )
        board.hours(HoursRequest(null, SessionFilter(), HoursCount()))
        assertEquals("today, and all sessions, are not named", setOf("count"), collector.hourQueries.last().keys)
        collector.hours = { refusal(400, "malformed") }
        assertEquals(HoursAnswer.Refused, board.hours(request))
        assertTrue(board.state.value.isLive)
    }

    @Test
    fun loadsEverythingAtResetAndFollows() = test {
        pair()
        collector.sessions = """{"sessions": [${session(1, "One")}, ${session(2, "Two")}]}"""
        val board = board()
        assertTrue(collector.asked.isEmpty()) // nobody looks yet
        board.setLookedAt(true)
        val stream = connected(board)
        val state = board.titles("One", "Two")
        assertEquals("Home", state.collector?.name)
        assertEquals("Client work", state.data.categories.categories.single().name)
        assertEquals("work", state.data.accounts.single().name)
        assertEquals("github.com", state.data.forgeTroubles.single().host)
        assertEquals(12, state.data.usage?.single()?.limits?.single()?.used)
        waitUntil("it says that it follows") { collector.following.toList() == listOf("true") }

        stream.event("session", session(2, "Two again"))
        board.titles("One", "Two again")
        stream.event("session", session(3, "Three"))
        board.titles("One", "Two again", "Three")
        stream.event("session", session(1, "One", ""","archived": true"""))
        board.titles("Two again", "Three")
        stream.event("categories", """{"categories": [], "projects": {}}""")
        stream.event("forges", """{"troubles": []}""")
        stream.event("usage", """{"usage": []}""")
        stream.event("accounts", """{"accounts": [{"id": "b2", "name": "home"}, {"id": "a1", "name": "work"}]}""")
        board.state.waitFor { it.data.categories.categories.isEmpty() && it.data.forgeTroubles.isEmpty() && it.data.usage?.isEmpty() == true && it.data.accounts.size == 2 }
        assertEquals(listOf("home", "work"), board.state.value.data.accounts.map { it.name })
        // What is for others, or only for a newer version, changes nothing.
        stream.event("settings")
        stream.event("later", "[1")
        stream.event("session", "hello")

        collector.sessions = """{"sessions": [${session(9, "All new")}]}"""
        stream.event("reset")
        board.titles("All new")
    }

    /** They are many, so only while something shows them, and never on disk. */
    @Test
    fun loadsTheArchivedOnesOnlyWhileTheyAreNeeded() = test {
        pair()
        val archived = session(2, "Two", ""","archived": true""")
        collector.sessions = """{"sessions": [${session(1, "One")}, $archived]}"""
        val board = board()
        board.setLookedAt(true)
        val stream = connected(board)
        assertNull(board.titles("One").data.archived)
        assertEquals(listOf(""), collector.sessionQueries.toList())

        val showing = launch { board.keepArchived() }
        val state = board.state.waitFor { it.data.archived != null }
        assertEquals(listOf("Two"), state.data.archived?.map { it.title })
        assertEquals("they are apart", listOf("One"), state.data.sessions.map { it.title })
        assertEquals(listOf("", "archived=1"), collector.sessionQueries.toList())
        stream.event("session", session(1, "One", ""","archived": true"""))
        board.state.waitFor { state -> state.data.sessions.isEmpty() && state.data.archived?.size == 2 }
        stream.event("session", session(2, "Two"))
        board.titles("Two")

        // The next connection still wants them, and then nobody does.
        board.setLookedAt(false)
        board.state.waitFor { it.link == Link.Closed }
        waitUntil("the copy is written") { copies.read(collector.fingerprint)?.data?.sessions?.map { it.title } == listOf("Two") }
        assertNull(copies.read(collector.fingerprint)?.data?.archived)
        board.setLookedAt(true)
        val next = connected(board)
        assertEquals("archived=1", collector.sessionQueries.last())
        showing.cancelAndJoin()
        next.event("reset")
        board.state.waitFor { it.data.archived == null }
        assertEquals("", collector.sessionQueries.last())
    }

    @Test
    fun asksForOneSessionAndItsTimeline() = test {
        pair()
        val board = board()
        assertEquals(FoundSession.NoAnswer, board.session("claude:1"))
        assertNull(board.history("claude:1"))
        board.setLookedAt(true)
        val stream = connected(board)
        assertEquals("One, asked for", (board.session("claude:1") as FoundSession.Here).session.title)
        assertEquals(FoundSession.Unknown, board.session("claude:9"))
        assertEquals("7", board.history("claude:1")?.page?.more)
        assertEquals("7", board.history("claude:1", "9")?.page?.more)
        assertEquals(listOf("details=1", "details=1&before=9"), collector.historyQueries)
        assertNull(board.history("claude:9"))

        val query = FeedQuery(
            SessionFilter(status = SessionFilter.Field(include = listOf("needs_you")), maxAge = java.time.Duration.ofMinutes(5)),
            onlyNotices = true,
        )
        collector.activity = """{"entries": [{"cursor": "7", "kind": "notice"}], "more": "7", "log_start": "2026-12-01T00:00:00Z"}"""
        assertEquals("7", board.feed(collector.fingerprint, query, "9", 200)?.more)
        assertEquals(
            // As the desktop's panel sends it.
            mapOf(
                "limit" to "200",
                "before" to "9",
                "filter" to """{"status":{"include":["needs_you"]},"max_age_seconds":300}""",
                "kind" to "notice",
            ),
            collector.activityQueries.single(),
        )
        assertEquals(1, board.feed(collector.fingerprint, FeedQuery(), limit = 100)?.entries?.size)
        assertEquals(mapOf("limit" to "100", "details" to "1"), collector.activityQueries.last())
        assertNull("another one's", board.feed(fingerprintOf(newKey()), FeedQuery(), limit = 100))

        val news = async(start = CoroutineStart.UNDISPATCHED) { board.activity.first() }
        stream.event("activity")
        withTimeout(LIMIT) { news.await() }
    }

    @Test
    fun asksForAChangeOnceAndShowsItWhenTheStreamSaysSo() = test {
        pair()
        collector.sessions = """{"sessions": [${session(1, "One")}, ${session(2, "Two")}]}"""
        val board = board()
        val archive = SessionChange.Archive(true)
        assertEquals(ChangeAnswer.NoAnswer, board.change(collector.fingerprint, "claude:1", archive))
        assertTrue(collector.changes.isEmpty())
        board.setLookedAt(true)
        val stream = connected(board)
        board.titles("One", "Two")

        assertEquals(ChangeAnswer.Done, board.change(collector.fingerprint, "claude:1", archive))
        assertEquals(2, board.state.value.data.sessions.size)
        stream.event("session", session(1, "One", ""","archived": true"""))
        board.titles("Two")
        board.change(collector.fingerprint, "claude:1", SessionChange.Archive(false))
        for (category in listOf(3L, 0L, null)) board.change(collector.fingerprint, "claude:1", SessionChange.SetCategory(category))
        for (wait in listOf("e1", null)) board.change(collector.fingerprint, "claude:1", SessionChange.SetAside(wait))
        val level = sampleAttention.levels[2]
        for (note in listOf(null, "The vendor", "")) board.change(collector.fingerprint, "claude:1", SessionChange.SetLevel(level, note))
        for (title in listOf("The cart", null)) board.change(collector.fingerprint, "claude:1", SessionChange.SetTitle(title))
        for (isOn in listOf(true, false)) board.change(collector.fingerprint, "claude:1", SessionChange.SetSwitch(sampleAttention.switches[0], isOn))
        assertEquals(
            listOf(
                """archived {"archived":true}""",
                """archived {"archived":false}""",
                """category {"category":3}""",
                """category {"category":0}""",
                """category {"category":null}""",
                """aside {"wait":"e1"}""",
                """aside {"wait":null}""",
                """attention {"level":"held"}""",
                """attention {"level":"held","note":"The vendor"}""",
                """attention {"level":"held","note":""}""",
                """title {"title":"The cart"}""",
                """title {"title":null}""",
                """switches {"endless":true}""",
                """switches {"endless":false}""",
            ),
            collector.changes.toList(),
        )
    }

    @Test
    fun aChangeThatFailsIsNotTriedAgain() = test {
        pair()
        val board = board()
        board.setLookedAt(true)
        connected(board)
        suspend fun change(id: String = "claude:1") = board.change(collector.fingerprint, id, SessionChange.Archive(true))
        assertEquals(ChangeAnswer.Unknown, change("claude:9"))
        for (refused in listOf(refusal(500, "store"), refusal(400, "malformed"))) {
            collector.changed = { refused }
            assertEquals(ChangeAnswer.Refused, change())
        }
        collector.changed = { refusal(409, "conflict") }
        assertEquals(ChangeAnswer.Outdated, change())
        // It takes the request, and then the connection breaks.
        collector.changed = {
            mockwebserver3.MockResponse.Builder().onResponseStart(mockwebserver3.SocketEffect.ShutdownConnection).build()
        }
        assertEquals(ChangeAnswer.NoAnswer, change())
        assertEquals(4, collector.changes.size)
        // The same ID can be another session on another collector.
        assertEquals(ChangeAnswer.NoAnswer, board.change(fingerprintOf(newKey()), "claude:1", SessionChange.Archive(true)))
        assertEquals(4, collector.changes.size)
    }

    @Test
    fun theLooksOfPillsAreLoadedFollowedAndChanged() = test {
        pair()
        val board = board()
        val chosen = ChosenLook("machine", "desk", PillLook("lucide:monitor", PillLook.Shows.Text, "D"))
        assertEquals(LookAnswer.NoAnswer, board.setLook(collector.fingerprint, chosen))
        board.setLookedAt(true)
        val stream = connected(board)
        assertEquals(PillLook("lucide:laptop", PillLook.Shows.Icon), board.state.value.data.looks.of("machine", "laptop"))
        stream.event("looks", PillLooks().with(chosen).toJson().toString())
        board.state.waitFor { it.data.looks == PillLooks().with(chosen) }

        assertEquals(LookAnswer.Done, board.setLook(collector.fingerprint, chosen))
        assertEquals("looks ${chosen.toJson()}", collector.changes.single())
        for ((answer, expected) in listOf(
            refusal(409, "read_only") to LookAnswer.ReadOnly,
            refusal(400, "malformed") to LookAnswer.Refused,
        )) {
            collector.changed = { answer }
            assertEquals(expected, board.setLook(collector.fingerprint, chosen))
        }
        assertEquals(LookAnswer.NoAnswer, board.setLook(fingerprintOf(newKey()), chosen))
        assertEquals(3, collector.changes.size)
    }

    @Test
    fun theLevelsAndSwitchesAreLoadedAndASessionHasThem() = test {
        pair()
        collector.sessions = """{"sessions": [${session(1, "One")}]}"""
        val board = board()
        board.setLookedAt(true)
        val stream = connected(board)
        assertEquals(sampleAttention, board.state.value.data.attention)
        stream.event("session", session(1, "One", ""","attention": {"level": "held", "note": "The vendor", "counts": false, "dimmed": false}, "switches": ["endless"]"""))
        val changed = board.state.waitFor { it.data.sessions.single().attention != null }.data.sessions.single()
        assertEquals("The vendor" to listOf("endless"), changed.attention?.note to changed.switches)
        // It cannot say now: what it said before still stands.
        collector.failing += "/attention"
        collector.sessions = """{"sessions": [${session(1, "Again")}]}"""
        stream.event("reset")
        board.titles("Again")
        assertEquals(sampleAttention, board.state.value.data.attention)
    }

    /** An old collector has no title to change, and nothing that it lists says so. */
    @Test
    fun itFindsOutWhetherSessionsCanBeRenamed() = test {
        pair()
        collector.sessions = """{"sessions": [${session(1, "One")}]}"""
        val board = board()
        board.setLookedAt(true)
        val stream = connected(board)
        assertTrue(board.state.value.data.canRename)
        assertTrue("nothing was changed", collector.changes.isEmpty())
        suspend fun again(title: String): Boolean {
            collector.sessions = """{"sessions": [${session(1, title)}]}"""
            stream.event("reset")
            return board.titles(title).data.canRename
        }
        // It cannot say now: what it said before still stands.
        collector.failing += "/sessions/any/title"
        assertTrue(again("Two"))
        collector.failing.clear()
        // An older one was installed.
        collector.knowsTitles = false
        assertEquals(false, again("Three"))
        collector.failing += "/sessions/any/title"
        assertEquals(false, again("Four"))
    }

    /** A change that comes while the list is on its way counts after it. */
    @Test
    fun aChangeDuringTheLoadIsKept() = test {
        pair()
        collector.sessions = """{"sessions": [${session(1, "Old")}]}"""
        val board = board()
        board.setLookedAt(true)
        val stream = nextStream()
        collector.beforeSessions = {
            stream.event("session", session(1, "New"))
            Thread.sleep(200)
        }
        stream.event("reset")
        board.titles("New")
        assertTrue(board.state.value.isLive)
    }

    @Test
    fun aPauseClosesTheStreamAndAsksNobodyUntilItEnds() = test {
        pair()
        collector.sessions = """{"sessions": [${session(1, "One")}]}"""
        val since = Instant.parse("2026-12-01T12:00:00Z")
        val paused = MutableStateFlow<Instant?>(null)
        val board = board(paused = paused)
        board.setLookedAt(true)
        connected(board)
        waitUntil("it follows") { collector.following.size == 1 }
        paused.value = since
        val state = board.state.waitFor { it.link == Link.Paused(since) }
        assertNotNull(state.dataAt)
        assertEquals("One", state.data.sessions.single().title)
        waitUntil("it says that it does not follow any more") { collector.following.toList() == listOf("true", "false") }

        // Neither another network nor a look at the app ends it.
        val before = collector.asked.size
        network.emit(Unit)
        board.tryNow()
        board.setLookedAt(false)
        board.setLookedAt(true)
        delay(300.milliseconds)
        assertEquals(before, collector.asked.size)
        assertEquals(Link.Paused(since), board.state.value.link)

        paused.value = null
        connected(board)
        board.titles("One")
    }

    @Test
    fun leavingSaysSoClosesTheStreamAndKeepsACopy() = test {
        pair()
        collector.sessions = """{"sessions": [${session(1, "One")}]}"""
        val board = board()
        board.setLookedAt(true)
        connected(board)
        waitUntil("it follows") { collector.following.size == 1 }
        board.setLookedAt(false)
        val left = board.state.waitFor { it.link == Link.Closed }
        assertNotNull(left.dataAt)
        assertEquals("One", left.data.sessions.single().title) // still there for the eye
        waitUntil("it says that it does not follow any more") { collector.following.toList() == listOf("true", "false") }
        waitUntil("the copy is written") { copies.read(collector.fingerprint)?.data?.sessions?.size == 1 }

        // The next start of the app has it before the collector answers.
        collector.refuses = refusal(503, "stopping")
        val next = board()
        next.setLookedAt(true)
        val state = next.state.waitFor { (it.link as? Link.Trying)?.trouble == Trouble.NoAnswer }
        assertEquals("One", state.data.sessions.single().title)
        assertEquals(left.dataAt?.toEpochMilli(), state.dataAt?.toEpochMilli())
    }

    @Test
    fun saysAgainThatItFollowsUntilThereIsAnAnswer() = test {
        pair()
        collector.followingAnswers += MockResponse.Builder().onResponseStart(SocketEffect.ShutdownConnection).build()
        collector.followingAnswers += refusal(503, "stopping")
        val board = board(followAgain = 20.milliseconds)
        board.setLookedAt(true)
        connected(board)
        waitUntil("it is told a third time") { collector.following.size == 3 }
        delay(300.milliseconds)
        assertEquals(listOf("true", "true", "true"), collector.following.toList())
    }

    @Test
    fun aRefusalToBeFollowedIsNotAskedAgain() = test {
        pair()
        val board = board(followAgain = 20.milliseconds)
        board.setLookedAt(true)
        var stream: FakeStream? = null
        for ((count, status) in listOf(400, 409).withIndex()) {
            collector.followingAnswers += refusal(status, "no")
            stream?.end()
            stream = connected(board)
            waitUntil("it follows") { collector.following.size == count + 1 }
            delay(300.milliseconds)
            assertEquals("after $status", count + 1, collector.following.size)
        }
    }

    @Test
    fun saysItNoMoreOnceTheStreamOrTheLookIsOver() = test {
        pair()
        repeat(100) { collector.followingAnswers += refusal(503, "stopping") }
        val board = board(followAgain = 500.milliseconds)
        board.setLookedAt(true)
        val first = connected(board)
        waitUntil("it follows") { collector.following.isNotEmpty() }
        first.end()
        val second = nextStream()
        val before = collector.following.size
        delay(800.milliseconds)
        assertEquals(before, collector.following.size)

        second.event("reset")
        board.state.waitFor { it.isLive }
        waitUntil("it follows again") { collector.following.size > before }
        board.setLookedAt(false)
        waitUntil("it says that it does not follow any more") { collector.following.last() == "false" }
        val after = collector.following.size
        delay(800.milliseconds)
        assertEquals(after, collector.following.size)
    }

    @Test
    fun connectsAgainByItselfAndAsksForMissedNotices() = test {
        pair()
        val board = board()
        board.setLookedAt(true)
        val stream = connected(board)
        stream.event("notice", """{"id": 7, "kind": "needs_input"}""", id = "7")
        stream.event("session", session(1, "One"))
        board.titles("One")
        collector.sessions = """{"sessions": [${session(2, "Two")}]}"""
        stream.end()
        board.state.waitFor { !it.isLive }
        connected(board)
        board.titles("Two")
        assertEquals(listOf(null, "7"), collector.lastEventIds.toList())
    }

    @Test
    fun tellsOfNoticesInTheOrderInWhichTheyCame() = test {
        pair()
        val board = board()
        val news = async(start = CoroutineStart.UNDISPATCHED) { board.notices.take(2).toList() }
        board.setLookedAt(true)
        val stream = connected(board)
        stream.event("notice", """{"id": 7, "kind": "needs_input"}""", id = "7")
        stream.event("handled", """{"notices": [7]}""")
        val (first, second) = withTimeout(LIMIT) { news.await() }
        assertEquals(7L, (first as CollectorNotice).notice.id)
        assertEquals(HandledNotices(collector.fingerprint, setOf(7)), second)
    }

    /** Also of a notification that came while the app was closed, and until it was handled, here or elsewhere. */
    @Test
    fun knowsWhichSessionsSentANotification() = test {
        pair()
        fun notice(id: Int, session: Int, kind: String = "turn_finished") =
            """{"id": $id, "kind": "$kind", "session": "claude:$session", "time": "${Instant.now()}"}"""
        collector.sessions = """{"sessions": [${session(1, "One")}, ${session(2, "Two")}, ${session(3, "Three")}]}"""
        // The third one works again, so nobody has to answer it.
        collector.notices = """{"notices": [${notice(1, 1)}, ${notice(2, 3, "needs_input")}], "newest": 2}"""
        val board = board()
        suspend fun marked(vararg ids: Int) = board.state.waitFor { state ->
            state.isLive && (1..3).filter { state.notices.of("claude:$it", Instant.now()) != null } == ids.toList()
        }
        board.setLookedAt(true)
        val stream = connected(board)
        marked(1)
        stream.event("notice", notice(3, 2, "needs_input"), id = "3")
        marked(1, 2)
        stream.event("session", session(2, "Two"))
        marked(1)
        stream.event("notice", notice(4, 2), id = "4")
        marked(1, 2)
        stream.event("handled", """{"notices": [1]}""")
        marked(2)
        // Nobody listened when that was handled.
        collector.notices = """{"notices": [${notice(5, 3)}], "newest": 5}"""
        stream.end()
        board.state.waitFor { !it.isLive }
        val next = connected(board)
        marked(3)
        // It cannot say now: what is known stays.
        collector.failing += "/notices"
        next.end()
        board.state.waitFor { !it.isLive }
        connected(board)
        marked(3)
    }

    @Test
    fun aSilentConnectionIsGivenUp() = test {
        pair()
        val board = board(silence = 1.seconds)
        board.setLookedAt(true)
        connected(board)
        connected(board)
        assertEquals(2, collector.lastEventIds.size)
    }

    /** Neither a wait nor an old connection holds it up. */
    @Test
    fun aChangeOfTheNetworkConnectsAtOnce() = test {
        pair()
        val board = board(wait = 1.hours)
        board.setLookedAt(true)
        connected(board)
        network.emit(Unit)
        val stream = connected(board) // with the old stream still open
        collector.refuses = refusal(503, "stopping")
        stream.end()
        board.state.waitFor { (it.link as? Link.Trying)?.trouble == Trouble.NoAnswer }
        collector.refuses = null
        network.emit(Unit)
        connected(board)
        Unit
    }

    @Test
    fun withoutThePermissionNothingIsTried() = test {
        pair()
        mayReach = false
        val board = board(wait = 1.hours)
        board.setLookedAt(true)
        board.state.waitFor { (it.link as? Link.Trying)?.trouble == Trouble.NoPermission }
        assertEquals(0, collector.requests)
        mayReach = true
        board.tryNow()
        connected(board)
        Unit
    }

    @Test
    fun aRemovedDeviceNeverAsksAgain() = test {
        pair()
        val board = board()
        board.setLookedAt(true)
        connected(board).event("removed")
        board.state.waitFor { it.link == Link.Removed }
        assertEquals(Ended.Removed, list.state.value.shown?.ended)
        val before = collector.requests
        network.emit(Unit)
        board.tryNow()
        kotlinx.coroutines.delay(300)
        assertEquals(before, collector.requests)
    }

    /** What it showed of the sessions goes, from the screen and from the disk. */
    @Test
    fun aRemovedDeviceKeepsNoSessions() = test {
        pair()
        collector.sessions = """{"sessions": [${session(1, "Shop")}]}"""
        val board = board()
        board.setLookedAt(true)
        val stream = connected(board)
        board.titles("Shop")
        waitUntil("the copy is written") { copies.read(collector.fingerprint) != null }
        stream.event("removed")
        board.state.waitFor { it.link == Link.Removed && it.data == BoardData() && it.dataAt == null }
        waitUntil("the copy is deleted") { File(folder.root, "copies").list().orEmpty().isEmpty() }
        assertEquals(collector.name, list.state.value.shown?.name) // to pair again
    }

    @Test
    fun aRefusedTokenEndsItToo() = test {
        pair()
        collector.refuses = refusal(401, "removed")
        val board = board()
        board.setLookedAt(true)
        board.state.waitFor { it.link == Link.Removed }
        Unit
    }

    @Test
    fun aCollectorThatSteppedDownNamesTheNewOne() = test {
        val next = NamedCollector("Laptop", fingerprintOf(newKey()))
        val primary = """"primary": {"name": "Laptop", "fingerprint": "${next.fingerprint}"}"""
        pair()
        val board = board()
        board.setLookedAt(true)
        connected(board).event("moved", "{$primary}")
        board.state.waitFor { it.link == Link.Moved(next) }
        list.remove(collector.fingerprint)

        pair()
        collector.refuses = refusal(401, "moved", ", $primary")
        board.state.waitFor { it.link == Link.Moved(next) }
        Unit
    }

    @Test
    fun aSecondaryThatTakesNobodyIsTriedAgain() = test {
        pair()
        collector.refuses = refusal(503, "others_off")
        val board = board()
        board.setLookedAt(true)
        board.state.waitFor { (it.link as? Link.Trying)?.trouble == Trouble.OthersOff }
        collector.refuses = null
        connected(board)
        assertNull(list.state.value.shown?.ended)
    }

    @Test
    fun anotherKeyGetsNoToken() = test {
        val other = FakeCollector().also(closing::add)
        pair(addresses = listOf(other.address))
        val board = board()
        board.setLookedAt(true)
        board.state.waitFor { (it.link as? Link.Trying)?.trouble == Trouble.WrongKey }
        assertEquals(0, other.requests)
    }

    @Test
    fun findsItAtAnyOfItsAddresses() = test {
        val other = FakeCollector().also(closing::add)
        pair(addresses = listOf(other.address, Address("127.0.0.1", 1), collector.address))
        val board = board()
        board.setLookedAt(true)
        connected(board)
        assertEquals(0, other.requests)
    }

    @Test
    fun showsTheOneThatIsChosen() = test {
        val other = FakeCollector().also(closing::add)
        other.name = "Laptop"
        pair()
        pair(other)
        collector.sessions = """{"sessions": [${session(1, "At home")}]}"""
        val board = board()
        board.setLookedAt(true)
        connected(board)
        assertTrue(board.state.value.collector?.isOneOfSeveral == true)
        list.show(other.fingerprint)
        connected(board, other)
        assertEquals(emptyList<Any>(), board.state.value.data.sessions)
        waitUntil("the first one is not followed any more") { collector.following.lastOrNull() == "false" }

        list.remove(other.fingerprint)
        board.titles("At home") // its copy, at once
        list.remove(collector.fingerprint)
        assertEquals(BoardState(isLoaded = true), board.state.waitFor { it.collector == null })
    }
}
