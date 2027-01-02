package com.rangelreale.highraven

import com.rangelreale.highraven.live.Board
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.live.ChangeAnswer
import com.rangelreale.highraven.live.SessionChange
import com.rangelreale.highraven.meaning.CategorySource
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.isSetAside
import kotlin.time.Duration
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.coroutines.withTimeoutOrNull

/** A change of one session, on the collector that showed it when it was asked for. */
data class AskedChange(
    val collector: Fingerprint,
    val collectorName: String,
    val sessionId: String,
    val title: String,
    val change: SessionChange,
)

/** How a change ended. Not a data class, as the same can happen twice. */
class ChangeResult(val asked: AskedChange, val answer: ChangeAnswer) {
    /** What takes it back. Only for what can take the session out of the view, as by accident. */
    val undo: SessionChange?
        get() = when {
            answer != ChangeAnswer.Done -> null
            asked.change == SessionChange.Archive(true) -> SessionChange.Archive(false)
            asked.change is SessionChange.SetAside && asked.change.wait != null -> SessionChange.SetAside(null)
            else -> null
        }
}

data class MarksState(
    /** One at a time for each session. */
    val underWay: List<AskedChange> = emptyList(),
    /** The last one, until it was said. */
    val result: ChangeResult? = null,
) {
    fun of(collector: Fingerprint?, sessionId: String): SessionChange? =
        underWay.find { it.collector == collector && it.sessionId == sessionId }?.change
}

/**
 * Archives sessions, sets them aside, and sets their levels, switches, categories and titles. It changes nothing by itself: the
 * board does when the collector says so. Nothing is tried again or kept for later. It goes on when the screen is made anew.
 */
class SessionMarks(
    private val scope: CoroutineScope,
    private val board: Board,
    /** An archived session is not on the board, so whoever shows one has to ask for it again. */
    private val onChanged: () -> Unit = {},
    /** How long to wait for the board to show what was made, as something newer can have come instead. */
    private val patience: Duration = 5.seconds,
) {
    private val told = MutableStateFlow(MarksState())
    val state: StateFlow<MarksState> = told.asStateFlow()

    /** From the main thread. Without a connection it says so at once. */
    fun change(session: Session, change: SessionChange) {
        val collector = board.state.value.collector ?: return
        // What it is called once that is made, so that the message has the title that one sees.
        val title = if (change is SessionChange.SetTitle) change.title ?: session.originalTitle else session.title
        start(AskedChange(collector.fingerprint, collector.name, session.id, title, change))
    }

    fun undo(result: ChangeResult) {
        val change = result.undo ?: return
        start(result.asked.copy(change = change))
    }

    /** It was said, and is not said again. */
    fun said(result: ChangeResult) = told.update { if (it.result === result) it.copy(result = null) else it }

    private fun start(asked: AskedChange) {
        if (told.value.of(asked.collector, asked.sessionId) != null) return
        told.update { it.copy(underWay = it.underWay + asked, result = null) }
        scope.launch {
            val before = board.state.value
            val answer = board.change(asked.collector, asked.sessionId, asked.change)
            if (answer == ChangeAnswer.Done) {
                withTimeoutOrNull(patience) { board.state.first { asked.shows(it, before) } }
                onChanged()
            }
            told.update { it.copy(underWay = it.underWay - asked, result = ChangeResult(asked, answer)) }
        }
    }
}

/** Whether the board shows what was asked for, or will not. */
private fun AskedChange.shows(state: BoardState, before: BoardState): Boolean {
    fun BoardState.session() = data.find(sessionId)
    if (state.collector?.fingerprint != collector || !state.isLive) return true
    val session = state.session()
    return when (change) {
        is SessionChange.Archive -> state.data.sessions.none { it.id == sessionId } == change.isArchived
        // An archived one is seldom on the board.
        is SessionChange.SetCategory -> session == null || when (change.category) {
            null -> session.category.source != CategorySource.Manual
            else -> session.category.source == CategorySource.Manual && session.category.id == change.category
        } || before.session() == null
        is SessionChange.SetTitle -> session == null || if (change.title == null) !session.isRenamed else session.title == change.title
        is SessionChange.SetAside -> session == null || session.isSetAside == (change.wait != null)
        is SessionChange.SetLevel -> session == null || when {
            change.level.isDefault -> session.attention == null
            else -> session.attention?.level == change.level.id && change.note in setOf(null, session.attention.note)
        }
        is SessionChange.SetSwitch -> session == null || (change.choice.id in session.switches) == change.isOn
    }
}
