package com.rangelreale.highraven.live

import com.rangelreale.highraven.connection.Address
import com.rangelreale.highraven.connection.Answer
import com.rangelreale.highraven.connection.PinnedClient
import com.rangelreale.highraven.connection.Reached
import com.rangelreale.highraven.connection.ServerEvent
import com.rangelreale.highraven.connection.StreamPart
import com.rangelreale.highraven.connection.Token
import com.rangelreale.highraven.meaning.ActivityPage
import com.rangelreale.highraven.meaning.AttentionChoices
import com.rangelreale.highraven.meaning.Categories
import com.rangelreale.highraven.meaning.ChosenLook
import com.rangelreale.highraven.meaning.FeedQuery
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.HoursDay
import com.rangelreale.highraven.meaning.HoursRequest
import com.rangelreale.highraven.meaning.NamedCollector
import com.rangelreale.highraven.meaning.NoticeList
import com.rangelreale.highraven.meaning.NoticeMarks
import com.rangelreale.highraven.meaning.PillLooks
import com.rangelreale.highraven.meaning.Refusal
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionHistory
import com.rangelreale.highraven.meaning.StreamEvent
import com.rangelreale.highraven.meaning.accountsFrom
import com.rangelreale.highraven.meaning.forgeTroublesFrom
import com.rangelreale.highraven.meaning.sessionsFrom
import com.rangelreale.highraven.meaning.streamEventOf
import com.rangelreale.highraven.meaning.usageFrom
import com.rangelreale.highraven.store.BoardData
import com.rangelreale.highraven.store.CollectorList
import com.rangelreale.highraven.store.Collectors
import com.rangelreale.highraven.store.Ended
import com.rangelreale.highraven.store.LastCopies
import com.rangelreale.highraven.store.LastCopy
import com.rangelreale.highraven.store.PairedCollector
import java.io.IOException
import java.time.Instant
import kotlin.time.Duration
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.CoroutineDispatcher
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.async
import kotlinx.coroutines.awaitCancellation
import kotlinx.coroutines.channels.BufferOverflow
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.collectLatest
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.coroutines.selects.select
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

/**
 * Follows the shown collector while somebody looks (docs/mobile.md, "Connection"). It keeps the last
 * copy at hand and on disk, and connects again by itself, at once when the network changes.
 */
class LiveBoard(
    scope: CoroutineScope,
    private val collectors: CollectorList,
    private val copies: LastCopies,
    /** Each change of the network that this device uses. */
    networkChanges: Flow<Unit>,
    /** Whether the system lets this app connect to these. */
    private val mayReach: (List<Address>) -> Boolean,
    private val timing: Timing = Timing(),
    private val clock: () -> Instant = Instant::now,
    /** Since when the user has paused the app. Null while it is not paused. */
    private val pausedSince: StateFlow<Instant?> = MutableStateFlow(null),
) : Board {
    data class Timing(
        /** Before the second try. It doubles with each. */
        val firstWait: Duration = 1.seconds,
        val lastWait: Duration = 30.seconds,
        val answer: Duration = 20.seconds,
        /** For the word that nobody follows any more, as the system soon cuts the network off. */
        val goodbye: Duration = 2.seconds,
        /** Before it says again that it follows, when that got no answer. */
        val followAgain: Duration = 15.seconds,
        val silence: Duration = 40.seconds,
    )

    private val told = MutableStateFlow(BoardState())
    override val state: StateFlow<BoardState> = told.asStateFlow()

    private val news =
        MutableSharedFlow<CollectorNews>(extraBufferCapacity = 64, onBufferOverflow = BufferOverflow.DROP_OLDEST)
    override val notices: Flow<CollectorNews> = news

    private val happened = MutableSharedFlow<Unit>(extraBufferCapacity = 1, onBufferOverflow = BufferOverflow.DROP_OLDEST)
    override val activity: Flow<Unit> = happened

    private val isLookedAt = MutableStateFlow(false)

    // One thread at a time, so what is below needs no lock.
    private val oneByOne: CoroutineDispatcher = Dispatchers.Default.limitedParallelism(1)
    private val networkChanged = Channel<Unit>(Channel.CONFLATED)
    private val hurry = Channel<Unit>(Channel.CONFLATED)

    /** How many show the archived sessions now. */
    private val archivedNeeds = MutableStateFlow(0)

    /** Where the shown collector answers now, for a question besides the stream. */
    @Volatile
    private var connection: Connection? = null

    private class Connection(val collector: Fingerprint, val client: PinnedClient, val address: Address, val token: Token)

    init {
        scope.launch(oneByOne) {
            networkChanges.collect {
                networkChanged.trySend(Unit)
                hurry.trySend(Unit)
            }
        }
        scope.launch(oneByOne) {
            collectors.state
                .combine(combine(isLookedAt, pausedSince, ::Pair)) { collectors, wish -> collectors to wish }
                // Of the list, only the shown one matters to the connection.
                .distinctUntilChanged { (old, oldWish), (new, newWish) ->
                    old.shown == new.shown && old.isLoaded == new.isLoaded && oldWish == newWish
                }
                .collectLatest { (collectors, wish) -> show(collectors, looks = wish.first, wish.second) }
        }
        scope.launch(oneByOne) {
            collectors.state.map { it.all.size > 1 }.distinctUntilChanged().collect { isOneOfSeveral ->
                told.update { it.copy(collector = it.collector?.copy(isOneOfSeveral = isOneOfSeveral)) }
            }
        }
    }

    /** Whether the app shows, on which everything here depends. */
    fun setLookedAt(looks: Boolean) {
        isLookedAt.value = looks
    }

    override fun tryNow() {
        hurry.trySend(Unit)
    }

    override suspend fun history(sessionId: String, before: String): SessionHistory? {
        val now = connection ?: return null
        val query = mapOf("details" to "1") + (if (before.isEmpty()) emptyMap() else mapOf("before" to before))
        val path = listOf("sessions", sessionId, "history")
        val answer = now.client.send("GET", now.address, path, query, token = now.token, limit = timing.answer)
        return (answer as? Answer.Ok)?.let { SessionHistory.fromJson(it.json) }
    }

    override suspend fun feed(collector: Fingerprint, query: FeedQuery, before: String, limit: Int): ActivityPage? {
        val now = connection?.takeIf { it.collector == collector } ?: return null
        val page = mapOf("limit" to "$limit") + (if (before.isEmpty()) emptyMap() else mapOf("before" to before))
        val answer = now.client.send("GET", now.address, listOf("activity"), page + query.parameters, token = now.token, limit = timing.answer)
        // Up to a thousand entries, and a screen waits for them.
        return (answer as? Answer.Ok)?.let { withContext(Dispatchers.Default) { ActivityPage.fromJson(it.json) } }
    }

    override suspend fun hours(request: HoursRequest): HoursAnswer {
        val now = connection ?: return HoursAnswer.NoAnswer
        return when (val answer = now.client.send("GET", now.address, listOf("hours"), request.query, token = now.token, limit = timing.answer)) {
            is Answer.Ok -> HoursAnswer.Here(HoursDay.fromJson(answer.json))
            is Answer.Refused, Answer.Nonsense -> HoursAnswer.Refused
            Answer.Unreachable, Answer.WrongKey -> HoursAnswer.NoAnswer
        }
    }

    override suspend fun session(sessionId: String): FoundSession {
        val now = connection ?: return FoundSession.NoAnswer
        val answer = now.client.send("GET", now.address, listOf("sessions", sessionId), token = now.token, limit = timing.answer)
        return when {
            answer is Answer.Ok -> FoundSession.Here(Session.fromJson(answer.json))
            answer is Answer.Refused && answer.status == 404 -> FoundSession.Unknown
            else -> FoundSession.NoAnswer
        }
    }

    override suspend fun keepArchived(): Nothing {
        archivedNeeds.update { it + 1 }
        try {
            awaitCancellation()
        } finally {
            archivedNeeds.update { it - 1 }
        }
    }

    override suspend fun change(collector: Fingerprint, sessionId: String, change: SessionChange): ChangeAnswer {
        val now = connection?.takeIf { it.collector == collector } ?: return ChangeAnswer.NoAnswer
        val path = listOf("sessions", sessionId, change.path)
        val answer = now.client.send("PUT", now.address, path, body = change.body, token = now.token, limit = timing.answer, once = true)
        return when {
            answer is Answer.Ok -> ChangeAnswer.Done
            answer is Answer.Refused && answer.status == 404 -> ChangeAnswer.Unknown
            answer is Answer.Refused && answer.status == 409 -> ChangeAnswer.Outdated
            answer is Answer.Refused -> ChangeAnswer.Refused
            else -> ChangeAnswer.NoAnswer
        }
    }

    override suspend fun setLook(collector: Fingerprint, chosen: ChosenLook): LookAnswer {
        val now = connection?.takeIf { it.collector == collector } ?: return LookAnswer.NoAnswer
        val body = chosen.toJson()
        val answer = now.client.send("PUT", now.address, listOf("looks"), body = body, token = now.token, limit = timing.answer, once = true)
        return when {
            answer is Answer.Ok -> LookAnswer.Done
            answer is Answer.Refused && answer.refusal.code == "read_only" -> LookAnswer.ReadOnly
            answer is Answer.Refused -> LookAnswer.Refused
            else -> LookAnswer.NoAnswer
        }
    }

    private suspend fun show(collectors: Collectors, looks: Boolean, paused: Instant?) {
        val shown = collectors.shown
        if (shown == null) {
            told.value = BoardState(isLoaded = collectors.isLoaded)
            return
        }
        val about = ShownCollector(shown.fingerprint, shown.name, collectors.all.size > 1)
        if (shown.ended == Ended.Removed) {
            told.value = BoardState(about, Link.Removed, isLoaded = true)
            withContext(Dispatchers.IO) { copies.sweep() }
            return
        }
        if (told.value.collector?.fingerprint == shown.fingerprint) {
            told.update { it.copy(collector = about) }
        } else {
            val copy = withContext(Dispatchers.IO) { copies.read(shown.fingerprint) }
            told.value = BoardState(about, Link.Closed, copy?.data ?: BoardData(), copy?.at, isLoaded = true)
        }
        val ended = shown.ended
        when {
            ended is Ended.Moved -> setLink(Link.Moved(ended.primary))
            shown.token == null -> setLink(Link.KeyLost)
            paused != null -> setLink(Link.Paused(paused))
            !looks -> setLink(Link.Closed)
            else -> Following(shown, shown.token).run()
        }
    }

    private fun setLink(link: Link) = told.update { it.copy(link = link) }

    /** How one connection ended, as an exception to leave everything that belongs to it. */
    private class Lost(val why: Answer?, val trouble: Trouble = troubleOf(why)) : Exception()

    /** The shown collector, for as long as it is shown and somebody looks. */
    private inner class Following(private val collector: PairedCollector, private val token: Token) {
        private val client = PinnedClient(collector.fingerprint)
        private val sessions = LinkedHashMap<String, Session>()

        /** Whether [sessions] were loaded with the archived ones. Those stay until they are loaded again. */
        private var hasArchived = false

        /** Where it answered last. */
        private var place: Address? = null
        private var lastNotice = ""
        private var lastHeard = clock()

        // While the list is loaded: what the stream says meanwhile counts after it. When the list
        // was the newer one, the stream says so again.
        private var loading: Job? = null
        private val meanwhile = mutableListOf<StreamEvent>()

        /** Says that this device follows, until the collector has answered. It ends with the stream too. */
        private var telling: Job? = null

        suspend fun run() {
            var since = clock()
            var trouble: Trouble? = null
            var wait = timing.firstWait
            try {
                while (true) {
                    setLink(Link.Trying(since, trouble))
                    networkChanged.tryReceive()
                    hurry.tryReceive()
                    val lost = when {
                        mayReach(collector.addresses) -> untilNetworkChanges { connect() }
                        else -> Lost(null, Trouble.NoPermission)
                    }
                    if (told.value.isLive) {
                        since = lastHeard
                        wait = timing.firstWait
                    }
                    trouble = lost?.trouble
                    pause(Link.Trying(since, trouble))
                    if (lost == null) continue // on another network, so nothing is known against it
                    val refused = lost.why as? Answer.Refused
                    if (refused?.status == 401) {
                        end(refused)
                        return // the list has changed, which begins anew
                    }
                    // It will hardly take next second what it refuses now.
                    if (refused != null && refused.status < 500) wait = timing.lastWait
                    withTimeoutOrNull(wait) { hurry.receive() }
                    wait = (wait * 2).coerceAtMost(timing.lastWait)
                }
            } finally {
                withContext(NonCancellable) {
                    val wasLive = told.value.isLive
                    // At once, not only after the goodbye.
                    pause(pausedSince.value?.let(Link::Paused) ?: Link.Closed)
                    if (wasLive) follow(false, timing.goodbye)
                    client.close()
                }
            }
        }

        /** Null when the network changed before it ended. */
        private suspend fun untilNetworkChanges(work: suspend () -> Lost): Lost? = coroutineScope {
            val working = async { work() }
            val why = select {
                working.onAwait { it }
                networkChanged.onReceive { null }
            }
            working.cancel()
            // Its idle connections are of the old network.
            if (why == null) client.close()
            why
        }

        private suspend fun connect(): Lost = try {
            val address = when (val reached = findPlace()) {
                is Reached.At -> reached.address
                is Reached.Nowhere -> throw Lost(reached.why)
            }
            place = address
            coroutineScope {
                val archived = launch {
                    archivedNeeds.collect { needs ->
                        val hasBegun = told.value.isLive || loading?.isActive == true
                        if (needs > 0 && !hasArchived && hasBegun) this@coroutineScope.startLoading()
                    }
                }
                client.follow(address, listOf("stream"), token, lastNotice, timing.silence).collect { part ->
                    when (part) {
                        StreamPart.Heard -> lastHeard = clock()
                        is StreamPart.Event -> take(part.event)
                        is StreamPart.Ended -> throw Lost(part.why)
                    }
                }
                archived.cancel()
            }
            Lost(null)
        } catch (lost: Lost) {
            lost
        } finally {
            loading = null
            meanwhile.clear()
        }

        private suspend fun findPlace(): Reached {
            // Where it was a moment ago is the likeliest.
            val places = (listOfNotNull(place) + collector.addresses).distinct()
            return places.singleOrNull()?.let { Reached.At(it, null) } ?: client.reach(places)
        }

        private fun CoroutineScope.take(event: ServerEvent) {
            if (event.id.isNotEmpty()) lastNotice = event.id
            when (val change = streamEventOf(event.name, event.data)) {
                null -> Unit
                StreamEvent.Reset -> {
                    startLoading()
                    // With each stream, as it counts for as long as that is open.
                    telling?.cancel()
                    telling = launch { sayItFollows() }
                }
                StreamEvent.Removed -> throw Lost(noMore("removed"))
                is StreamEvent.Moved -> throw Lost(noMore("moved", change.primary))
                is StreamEvent.Noticed -> {
                    news.tryEmit(CollectorNotice(collector.fingerprint, change.notice))
                    mark { it.with(change.notice, clock()) }
                }
                is StreamEvent.NoticesHandled -> {
                    news.tryEmit(HandledNotices(collector.fingerprint, change.ids))
                    mark { it.without(change.ids) }
                }
                StreamEvent.ActivityChanged -> happened.tryEmit(Unit)
                else -> if (loading?.isActive == true) meanwhile += change else apply(change)
            }
        }

        /** One that began before would miss what this one is for. */
        private fun CoroutineScope.startLoading() {
            loading?.cancel()
            meanwhile.clear()
            hasArchived = archivedNeeds.value > 0
            loading = launch { load() }
        }

        private fun CoroutineScope.apply(change: StreamEvent) {
            when (change) {
                is StreamEvent.SessionChanged -> {
                    keep(change.session)
                    val now = change.session.takeUnless { it.isArchived }
                    told.update { it.copy(data = it.data.withSessions(), notices = it.notices.lookedAt(change.session.id, now)) }
                }
                is StreamEvent.CategoriesChanged -> told.update { it.copy(data = it.data.copy(categories = change.categories)) }
                is StreamEvent.LooksChanged -> told.update { it.copy(data = it.data.copy(looks = change.looks)) }
                is StreamEvent.AccountsChanged -> told.update { it.copy(data = it.data.copy(accounts = change.accounts)) }
                is StreamEvent.UsageChanged -> told.update { it.copy(data = it.data.copy(usage = change.usage)) }
                is StreamEvent.ForgeTroublesChanged -> told.update { it.copy(data = it.data.copy(forgeTroubles = change.troubles)) }
                else -> Unit
            }
        }

        private fun mark(change: (NoticeMarks) -> NoticeMarks) = told.update { it.copy(notices = change(it.notices)) }

        private fun keep(session: Session) {
            if (session.isArchived && !hasArchived) sessions.remove(session.id) else sessions[session.id] = session
        }

        private fun BoardData.withSessions(): BoardData {
            val (archived, others) = this@Following.sessions.values.partition { it.isArchived }
            return copy(sessions = others, archived = archived.takeIf { hasArchived })
        }

        private suspend fun load() = coroutineScope {
            val categories = async { get("categories") }
            val accounts = async { get("accounts") }
            val troubles = async { get("forges") }
            val looks = async { get("looks") }
            val attention = async { get("attention") }
            val usage = async { get("usage") }
            val canRename = async { canRename() }
            // Also those that came while the app was closed, which the stream leaves out.
            val notices = async { get("notices") }
            val list = get("sessions", if (hasArchived) mapOf("archived" to "1") else emptyMap())
            val all = (list as? Answer.Ok)?.json?.let(::sessionsFrom) ?: throw Lost(list)
            val mine = categories.await().let { (it as? Answer.Ok)?.json?.let(Categories::fromJson) ?: throw Lost(it) }
            // Without them only those of the stream have a mark.
            val listed = (notices.await() as? Answer.Ok)?.json?.let(NoticeList::fromJson)
            sessions.clear()
            all.forEach(::keep)
            val before = told.value.data
            val data = BoardData(
                categories = mine,
                // Without these the board is still worth showing.
                accounts = (accounts.await() as? Answer.Ok)?.json?.let(::accountsFrom) ?: before.accounts,
                forgeTroubles = (troubles.await() as? Answer.Ok)?.json?.let(::forgeTroublesFrom) ?: before.forgeTroubles,
                looks = (looks.await() as? Answer.Ok)?.json?.let(PillLooks::fromJson) ?: before.looks,
                attention = (attention.await() as? Answer.Ok)?.json?.let(AttentionChoices::fromJson) ?: before.attention,
                usage = (usage.await() as? Answer.Ok)?.json?.let(::usageFrom) ?: before.usage,
                canRename = canRename.await() ?: before.canRename,
            ).withSessions()
            lastHeard = clock()
            connection = place?.let { Connection(collector.fingerprint, client, it, token) }
            told.update { it.copy(link = Link.Connected, data = data, dataAt = lastHeard) }
            loading = null
            if (listed != null) mark { it.with(listed, clock()) }
            meanwhile.toList().also { meanwhile.clear() }.forEach { change -> this@coroutineScope.apply(change) }
            mark { marks -> marks.lookedAt(sessions.filterValues { !it.isArchived }) }
            save()
        }

        /**
         * Whether the collector can rename a session: nothing in its other answers says so. It knows the address of
         * a title, for which there is only PUT. An older one looks for a session with that ID and finds none. Null
         * when it does not say.
         */
        private suspend fun canRename(): Boolean? {
            val address = place ?: return null
            val answer = client.send("GET", address, listOf("sessions", "any", "title"), token = token, limit = timing.answer)
            return when ((answer as? Answer.Refused)?.status) {
                405 -> true
                404 -> false
                else -> null
            }
        }

        private suspend fun get(what: String, query: Map<String, String> = emptyMap()): Answer {
            val address = place ?: return Answer.Unreachable
            return client.send("GET", address, listOf(what), query, token = token, limit = timing.answer)
        }

        /** Again after a pause when there was no answer or a failure, until it is canceled. */
        private suspend fun sayItFollows() {
            while (true) {
                when (val answer = follow(true, timing.answer)) {
                    is Answer.Ok, Answer.Nonsense -> return
                    // One that has lost the stream meanwhile answers 409: then the next stream says it again.
                    is Answer.Refused -> if (answer.status < 500) return
                    Answer.Unreachable, Answer.WrongKey -> Unit
                }
                delay(timing.followAgain)
            }
        }

        private suspend fun follow(does: Boolean, limit: Duration): Answer {
            val address = place ?: return Answer.Unreachable
            val body = buildJsonObject { put("following", JsonPrimitive(does)) }
            return client.send("PUT", address, listOf("following"), body = body, token = token, limit = limit)
        }

        /** The connection is over, or about to be: what shows is from when something was last heard. */
        private suspend fun pause(next: Link) {
            connection = null
            val wasLive = told.value.isLive
            told.update { it.copy(link = next, dataAt = if (wasLive) lastHeard else it.dataAt) }
            if (wasLive) save()
        }

        private suspend fun save() {
            val copy = LastCopy(told.value.dataAt ?: return, told.value.data)
            withContext(Dispatchers.IO) {
                try {
                    copies.write(collector.fingerprint, copy)
                } catch (_: IOException) {
                    // A full disk: the older copy stays.
                }
            }
        }

        private suspend fun end(refused: Answer.Refused) {
            val ended = if (refused.refusal.code == "moved") Ended.Moved(refused.refusal.primary) else Ended.Removed
            withContext(NonCancellable) { collectors.end(collector.fingerprint, ended) }
        }
    }
}

private fun troubleOf(why: Answer?): Trouble = when (why) {
    null, Answer.Unreachable, is Answer.Ok -> Trouble.NoAnswer
    Answer.WrongKey -> Trouble.WrongKey
    Answer.Nonsense -> Trouble.Refused
    is Answer.Refused -> when {
        why.refusal.code == "others_off" -> Trouble.OthersOff
        why.refusal.code == "protocol_version" -> Trouble.OtherVersion
        why.status >= 500 -> Trouble.NoAnswer // it stops, or cannot now
        else -> Trouble.Refused
    }
}

/** What the stream says as it ends for good, as the answer to a request would say it. */
private fun noMore(code: String, primary: NamedCollector? = null) = Answer.Refused(401, Refusal(code, "", primary, "", null))
