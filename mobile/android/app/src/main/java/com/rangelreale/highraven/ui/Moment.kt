package com.rangelreale.highraven.ui

import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.tween
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.MutableState
import androidx.compose.runtime.State
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Modifier
import androidx.compose.ui.input.pointer.PointerEventPass
import androidx.compose.ui.input.pointer.pointerInput
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.compose.LocalLifecycleOwner
import androidx.lifecycle.repeatOnLifecycle
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.meaning.Highlight
import java.time.Instant
import kotlin.time.Duration
import kotlin.time.Duration.Companion.milliseconds
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.delay

/** What time it is. Tests and previews have a clock of their own. */
internal val LocalClock = staticCompositionLocalOf<() -> Instant> { Instant::now }

/**
 * The moment that what shows is from: now, which goes on while the screen is seen, or when the last
 * copy was true. An age is counted to it, so an old copy does not grow older by itself.
 */
@Composable
internal fun momentOf(state: BoardState): Instant {
    val now = currentMoment()
    return if (state.isLive) now else state.dataAt ?: now
}

/** Now, which goes on while the screen is seen, whatever the connection does. */
@Composable
internal fun currentMoment(): Instant {
    val clock = LocalClock.current
    val lifecycle = LocalLifecycleOwner.current.lifecycle
    var now by remember(clock) { mutableStateOf(clock()) }
    LaunchedEffect(lifecycle, clock) {
        lifecycle.repeatOnLifecycle(Lifecycle.State.STARTED) {
            while (true) {
                now = clock()
                delay(TICK)
            }
        }
    }
    return now
}

/** No text here changes more often than each minute, and this is how late one can be. */
private val TICK = 10.seconds

/**
 * How much of a highlight is left, from 1 to 0, of a session that was active last at [since]. It goes on by
 * itself while the screen is seen, unless the time stands still [at] a moment. The system's setting for no
 * animations lets it go at once.
 */
@Composable
internal fun fadingHighlight(since: Instant?, at: Instant?): State<Float> {
    val clock = LocalClock.current
    val lifecycle = LocalLifecycleOwner.current.lifecycle
    fun age() = if (since == null) Duration.INFINITE else ((at ?: clock()).toEpochMilli() - since.toEpochMilli()).milliseconds
    val strength = remember(since, at, clock) { Animatable(Highlight.strengthAt(age())) }
    LaunchedEffect(strength, lifecycle) {
        if (at != null) return@LaunchedEffect
        lifecycle.repeatOnLifecycle(Lifecycle.State.STARTED) {
            strength.snapTo(Highlight.strengthAt(age()))
            if (strength.value == 0f) return@repeatOnLifecycle
            delay(Highlight.STAYS - age()) // nothing when that is over
            val left = (Highlight.STAYS + Highlight.FADES - age()).inWholeMilliseconds.coerceAtLeast(0)
            strength.animateTo(0f, tween(left.toInt(), easing = LinearEasing))
        }
    }
    return strength.asState()
}

/** Says in [isTouched] whether a finger is on it, whatever it does there. */
internal fun Modifier.watchTouch(isTouched: MutableState<Boolean>): Modifier = pointerInput(isTouched) {
    awaitEachGesture {
        try {
            awaitFirstDown(requireUnconsumed = false, pass = PointerEventPass.Initial)
            isTouched.value = true
            do {
                val event = awaitPointerEvent(PointerEventPass.Final)
            } while (event.changes.any { it.pressed })
        } finally {
            isTouched.value = false
        }
    }
}

/** The newest [value], but while [isHeld] the one from before, so that nothing moves under a finger. */
@Composable
internal fun <Value> heldWhile(isHeld: Boolean, value: Value): Value {
    val held = remember { Held(value) }
    if (!isHeld) held.value = value
    return held.value
}

private class Held<Value>(var value: Value)
