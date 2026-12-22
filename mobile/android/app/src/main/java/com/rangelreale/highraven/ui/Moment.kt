package com.rangelreale.highraven.ui

import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.MutableState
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
import java.time.Instant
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
    return if (state.isLive) now else state.dataAt ?: now
}

/** No text here changes more often than each minute, and this is how late one can be. */
private val TICK = 10.seconds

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
