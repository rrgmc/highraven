package com.rangelreale.highraven.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.ReadOnlyComposable
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.graphics.Color
import com.rangelreale.highraven.meaning.Activity
import com.rangelreale.highraven.meaning.ActivityKind
import com.rangelreale.highraven.meaning.Checks
import com.rangelreale.highraven.meaning.PullProblem
import com.rangelreale.highraven.meaning.PullStatus
import com.rangelreale.highraven.meaning.PullWait
import com.rangelreale.highraven.meaning.RowGround
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionState
import com.rangelreale.highraven.meaning.StatusKind
import com.rangelreale.highraven.meaning.TagStatus
import com.rangelreale.highraven.meaning.isLeftOut
import com.rangelreale.highraven.meaning.isRunning

/**
 * What a color says. The same kinds as on the desktop, whatever the system's own colors are, and
 * always beside a word: no state is told by its color alone.
 */
internal enum class Tone(private val light: Shades, private val dark: Shades) {
    /** Waits for me. */
    Attention(Shades(0xFFD97706, 0xFFFEF3C7, 0xFF78350F), Shades(0xFFFBBF24, 0xFF78350F, 0xFFFDE68A)),
    Bad(Shades(0xFFDC2626, 0xFFFEE2E2, 0xFF991B1B), Shades(0xFFF87171, 0xFF7F1D1D, 0xFFFECACA)),
    Good(Shades(0xFF15803D, 0xFFDCFCE7, 0xFF166534), Shades(0xFF4ADE80, 0xFF14532D, 0xFFBBF7D0)),
    Busy(Shades(0xFF2563EB, 0xFFDBEAFE, 0xFF1E40AF), Shades(0xFF60A5FA, 0xFF1E3A8A, 0xFFBFDBFE)),

    /** Goes on after the turn, in the background. */
    Elsewhere(Shades(0xFF0F766E, 0xFFCCFBF1, 0xFF115E59), Shades(0xFF2DD4BF, 0xFF134E4A, 0xFF99F6E4)),
    Merged(Shades(0xFF9333EA, 0xFFF3E8FF, 0xFF6B21A8), Shades(0xFFC084FC, 0xFF581C87, 0xFFE9D5FF)),

    /** Waits for CI, and then goes on by itself. */
    Waiting(Shades(0xFF9333EA, 0xFFF3E8FF, 0xFF6B21A8), Shades(0xFFC084FC, 0xFF581C87, 0xFFE9D5FF)),

    /** A time left that is over. Not amber or red, as it neither waits for me nor failed. */
    Late(Shades(0xFFDB2777, 0xFFFCE7F3, 0xFF9D174D), Shades(0xFFF472B6, 0xFF831843, 0xFFFBCFE8)),

    Neutral(Shades(0xFF71717A, 0xFFE4E4E7, 0xFF3F3F46), Shades(0xFFA1A1AA, 0xFF3F3F46, 0xFFE4E4E7)),
    ;

    class Shades(mark: Long, fill: Long, ink: Long) {
        /** Of a dot, a bar, an outline or an icon on the screen's own color. */
        val mark = Color(mark)

        /** Behind a word in [ink]. */
        val fill = Color(fill)
        val ink = Color(ink)
    }

    val shades: Shades
        @Composable @ReadOnlyComposable
        get() = if (isSystemInDarkTheme()) dark else light
}

internal fun toneOf(state: SessionState): Tone = when (state) {
    SessionState.NeedsInput -> Tone.Attention
    SessionState.Working -> Tone.Busy
    SessionState.Background -> Tone.Elsewhere
    SessionState.Error -> Tone.Bad
    SessionState.Finished -> Tone.Good
    SessionState.Idle, SessionState.Ended, SessionState.Unknown -> Tone.Neutral
}

internal fun toneOf(kind: StatusKind): Tone = when (kind) {
    StatusKind.NeedsYou -> Tone.Attention
    StatusKind.Failed -> Tone.Bad
    StatusKind.Working -> Tone.Busy
    StatusKind.Background -> Tone.Elsewhere
    StatusKind.Waiting -> Tone.Waiting
    StatusKind.Finished -> Tone.Good
    // One that is set aside is not to stand out.
    StatusKind.SetAside, StatusKind.Idle, StatusKind.Ended, StatusKind.Unknown -> Tone.Neutral
}

internal fun toneOf(session: Session): Tone = when (session.status.kind) {
    // One whose level leaves out what it waits for is not to stand out.
    StatusKind.NeedsYou, StatusKind.Failed -> if (session.isLeftOut) Tone.Neutral else toneOf(session.status.kind)
    else -> toneOf(session.status.kind)
}

internal fun toneOf(pull: PullStatus): Tone = when {
    pull.isOpen -> if (pull.isDraft) Tone.Neutral else Tone.Good
    pull.state == "merged" -> Tone.Merged
    pull.state == "closed" -> Tone.Bad
    else -> Tone.Neutral
}

internal fun toneOf(problem: PullProblem): Tone = if (problem == PullProblem.ChangesRequested) Tone.Attention else Tone.Bad

internal fun toneOf(wait: PullWait.Kind): Tone = when (wait) {
    PullWait.Kind.Conflict, PullWait.Kind.ChecksFailed -> Tone.Bad
    PullWait.Kind.ChangesRequested -> Tone.Attention
    PullWait.Kind.Approved -> Tone.Good
    PullWait.Kind.Queue -> Tone.Busy
}

internal fun toneOf(tag: TagStatus): Tone {
    val checks = tag.checks
    return when {
        checks == null || tag.status.isNotEmpty() -> Tone.Neutral
        checks.failed > 0 -> Tone.Bad
        checks.isRunning -> Tone.Busy
        else -> Tone.Good
    }
}

/** Of the checks that passed: green only once none runs or waits, so that green says that CI is done. */
internal fun toneOfPassed(checks: Checks): Tone = if (checks.isRunning) Tone.Busy else Tone.Good

internal fun toneOf(entry: Activity): Tone = when (entry.kind) {
    ActivityKind.Stuck -> Tone.Attention
    ActivityKind.Need -> if (entry.failure == null) Tone.Attention else Tone.Bad
    ActivityKind.Steps -> Tone.Good
    ActivityKind.Summary, ActivityKind.Notice, ActivityKind.End, ActivityKind.Pull, ActivityKind.Tag, ActivityKind.Compact -> Tone.Neutral
    ActivityKind.Start, ActivityKind.State -> toneOf(entry.state)
}

/**
 * Behind a row, faint enough for the text and the badges on it, and see-through. The last active one has
 * the desktop's cyan (`kLatest` in src/ui/rows/SessionDelegate.cpp), as much of it as [strength] says.
 */
@Composable
internal fun Modifier.ground(ground: RowGround?, strength: () -> Float): Modifier {
    if (ground == null) return this
    val isDark = isSystemInDarkTheme()
    val stripe = MaterialTheme.colorScheme.onSurface.copy(alpha = if (isDark) 0.05f else 0.04f)
    val latest = Color(0xFF06B6D4).copy(alpha = if (isDark) 0.09f else 0.06f)
    // The desktop's `attention`, and as much of it (src/ui/rows/RowDrawing.h).
    val needsMe = Color(0xFFD97706).copy(alpha = if (isDark) 0.2f else 0.14f)
    if (ground.needsMe) return background(needsMe)
    return drawBehind {
        val share = if (ground.isLatest) strength() else 0f
        if (ground.isStriped) drawRect(stripe, alpha = 1 - share)
        if (share > 0) drawRect(latest, alpha = share)
    }
}

/** Of the bell of a session that sent a notification: yellow, not the amber of [Tone.Attention], and dark enough on white. */
internal val notifiedColor: Color
    @Composable @ReadOnlyComposable
    get() = Color(if (isSystemInDarkTheme()) 0xFFFACC15 else 0xFFB88700)

/** Of a solid badge, under white text: [Tone.Attention], but dark enough for it. */
internal val urgentColor = Color(0xFFB45309)

/** Of the badge "New", under white text. */
internal val newsColor = Color(0xFF2563EB)

/** "#rrggbb", as a category has it. Null for anything else. */
internal fun colorFrom(text: String): Color? =
    text.takeIf { it.length == 7 && it[0] == '#' }?.drop(1)?.toLongOrNull(16)?.takeIf { it >= 0 }?.let { Color(0xFF000000 or it) }

/** Behind the heading of a group, a day or an hour, as on the desktop: a little of the text's own color. */
@Composable
internal fun Modifier.headingBand(): Modifier = background(headingBandColor())

@Composable
internal fun headingBandColor(): Color =
    MaterialTheme.colorScheme.onSurface.copy(alpha = if (isSystemInDarkTheme()) HEADING_BAND_DARK else HEADING_BAND)

// The desktop has 4.5 %, which is hard to see on a phone's screen, and hard to tell from the shade of
// every other session.
private const val HEADING_BAND = 0.1f
private const val HEADING_BAND_DARK = 0.13f
