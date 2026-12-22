package com.rangelreale.highraven

import kotlin.time.Duration
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.withTimeout

/** Long enough for a busy computer: a test that passes never waits for it. */
val LIMIT: Duration = 30.seconds

suspend fun <Value> Flow<Value>.waitFor(isIt: (Value) -> Boolean): Value = withTimeout(LIMIT) { first(isIt) }

suspend fun waitUntil(what: String, isIt: () -> Boolean) {
    val end = System.nanoTime() + LIMIT.inWholeNanoseconds
    while (!isIt()) {
        check(System.nanoTime() < end) { "it never came to this: $what" }
        kotlinx.coroutines.delay(10)
    }
}
