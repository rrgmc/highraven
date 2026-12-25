package com.rangelreale.highraven.live

import com.rangelreale.highraven.meaning.ActivityPage
import com.rangelreale.highraven.meaning.ChosenLook
import com.rangelreale.highraven.meaning.FeedQuery
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.HoursDay
import com.rangelreale.highraven.meaning.HoursRequest
import com.rangelreale.highraven.meaning.NamedCollector
import com.rangelreale.highraven.meaning.Notice
import com.rangelreale.highraven.meaning.NoticeMarks
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionHistory
import com.rangelreale.highraven.store.BoardData
import java.time.Instant
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.StateFlow

/**
 * What the screens show: the board of the shown collector, one copy for all of them. [LiveBoard] is
 * the real one, and [SampleBoard] has invented data for previews and tests.
 */
interface Board {
    val state: StateFlow<BoardState>

    /** The shown collector's, as they come. One can come again after a lost connection. */
    val notices: Flow<CollectorNews>

    /** Each time that something was added to the timelines, of any session. */
    val activity: Flow<Unit>

    /** Does not wait for the next try, as after a permission was given. */
    fun tryNow()

    /**
     * A page of a session's timeline, the newest without [before], which is the [more] of the page
     * before it. Null when the collector does not answer now, or has no such session.
     */
    suspend fun history(sessionId: String, before: String = ""): SessionHistory?

    /**
     * A page of what happened in all sessions, the newest without [before], which is the [more] of the
     * page before it. Null when [collector] does not answer now, or another one shows.
     */
    suspend fun feed(collector: Fingerprint, query: FeedQuery, before: String = "", limit: Int): ActivityPage?

    /** A day's hours, as the collector works them out now. */
    suspend fun hours(request: HoursRequest): HoursAnswer

    /** One session as the collector has it now, also an archived one, which [state] does not have. */
    suspend fun session(sessionId: String): FoundSession

    /** For as long as it runs, the collector is asked for the archived sessions too ([BoardData.archived]). */
    suspend fun keepArchived(): Nothing

    /**
     * Asks once for a change of a session, only of [collector], as the same ID can mean another
     * session elsewhere. [state] changes when the collector tells of it, before or after this answers.
     */
    suspend fun change(collector: Fingerprint, sessionId: String, change: SessionChange): ChangeAnswer

    /** Asks once for another look of a pill, for everyone who uses [collector]. [state] changes as after [change]. */
    suspend fun setLook(collector: Fingerprint, chosen: ChosenLook): LookAnswer
}

enum class LookAnswer {
    /** It is made. The stream tells of it. */
    Done,

    /** A secondary copies the looks from its primary, where they are changed. */
    ReadOnly,

    /** The collector has no looks, or takes none from a phone yet. */
    TooOld,

    /** It answered with another error. */
    Refused,

    /** Whether it was made is not known when the connection broke after it was sent. */
    NoAnswer,
}

sealed interface HoursAnswer {
    data class Here(val day: HoursDay) : HoursAnswer

    /** It answers, but not with this. */
    data object Refused : HoursAnswer

    /** It does not answer now. */
    data object NoAnswer : HoursAnswer
}

sealed interface FoundSession {
    data class Here(val session: Session) : FoundSession

    /** The collector knows none with that ID. */
    data object Unknown : FoundSession

    /** It does not answer now. */
    data object NoAnswer : FoundSession
}

/** What a collector says of its notices, and whose they are: an ID says nothing without that. */
sealed interface CollectorNews {
    val collector: Fingerprint
}

data class CollectorNotice(override val collector: Fingerprint, val notice: Notice) : CollectorNews

/** The IDs of those that I acted on at some device. */
data class HandledNotices(override val collector: Fingerprint, val ids: Set<Long>) : CollectorNews

data class BoardState(
    /** Null while this device is paired with none. */
    val collector: ShownCollector? = null,
    val link: Link = Link.Closed,
    /** The sessions that are not archived, in no order, and what goes with them. */
    val data: BoardData = BoardData(),
    /** When [data] was last known to be true. Null when there is none yet. Says nothing while connected. */
    val dataAt: Instant? = null,
    /** False only until the app has read its files. */
    val isLoaded: Boolean = false,
    /** Which sessions sent a notification a short while ago. Not in the last copy, as they soon go. */
    val notices: NoticeMarks = NoticeMarks(),
) {
    /** What shows is what is. Without it, an empty list is no news, and changes are disabled. */
    val isLive: Boolean get() = link is Link.Connected
}

data class ShownCollector(
    val fingerprint: Fingerprint,
    val name: String,
    /** There are others to choose from, so its name should show. */
    val isOneOfSeveral: Boolean = false,
)

/** How it stands between this device and the shown collector. */
sealed interface Link {
    /** Nobody looks, so there is no connection. */
    data object Closed : Link

    /** The user has paused the app, so there is no connection until they resume it. */
    data class Paused(val since: Instant) : Link

    /** With everything loaded. */
    data object Connected : Link

    /** Goes on by itself. */
    data class Trying(
        val since: Instant,
        /** Why the last try failed. Null while the first one runs. */
        val trouble: Trouble? = null,
    ) : Link

    /** Never again with this token: this device has to be paired again. */
    data object Removed : Link

    /** Another collector took its place, which this device can pair with. Null when it named none. */
    data class Moved(val primary: NamedCollector?) : Link

    /** The system has lost the key of the token, so this device has to be paired again. */
    data object KeyLost : Link
}

enum class Trouble {
    /** Nothing answers, or the connection broke. */
    NoAnswer,

    /** Something else answers at that address. Nothing was sent to it. */
    WrongKey,

    /** This app may not reach the local network. It has to ask. */
    NoPermission,

    /** A secondary that takes no other computers for now. */
    OthersOff,

    /** The collector speaks another version of the protocol. */
    OtherVersion,

    /** Another answer that is an error, or that makes no sense. */
    Refused,
}
