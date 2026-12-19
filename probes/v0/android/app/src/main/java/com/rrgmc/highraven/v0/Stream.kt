package com.rrgmc.highraven.v0

import okhttp3.Call
import okhttp3.OkHttpClient
import okhttp3.Response
import java.io.IOException
import java.time.Duration
import java.util.concurrent.TimeUnit
import java.util.concurrent.locks.ReentrantLock
import kotlin.concurrent.thread
import kotlin.concurrent.withLock

/** GET /stream, connected again for as long as it is open. It logs every connect, end and reset. */
class Stream(
    /** Of its lines in the log. */
    private val name: String,
    client: OkHttpClient,
    private val host: String,
    private val port: Int,
    private val token: String,
    /** Where the notices go on: those after this one, of the last hour. */
    private var lastNotice: String? = null,
    /** Each event and its data, on the stream's own thread. `reset` is the first of a connection. */
    private val onEvent: (String, String) -> Unit,
) {
    // The collector sends a comment every 25 s, so more silence than this is a dead connection.
    private val client = client.newBuilder().readTimeout(Duration.ofSeconds(40)).build()
    private val lock = ReentrantLock()
    private val wake = lock.newCondition()
    private var call: Call? = null
    private var hurry = false

    @Volatile private var isOpen = true
    @Volatile private var lastHeard = 0L

    private val opened = now()
    private var connects = 0
    private var ends = 0
    private var resets = 0
    private var events = 0
    private var comments = 0
    private var longestSilence = 0L

    init {
        thread(name = name) { run() }
    }

    /** Give up the connection, if there is one, and the wait before the next. */
    fun connectAgain(why: String) {
        log("connect again now, $why")
        lock.withLock {
            hurry = true
            wake.signalAll()
            call?.cancel()
        }
    }

    fun secondsSinceHeard(): Long? = if (lastHeard == 0L) null else (now() - lastHeard) / 1000

    fun close() {
        isOpen = false
        lock.withLock {
            wake.signalAll()
            call?.cancel()
        }
        log(summary())
    }

    fun summary() = "open ${(now() - opened) / 1000} s, $connects connects, $ends ends, $resets resets, " +
        "$events events, $comments comments, longest silence ${longestSilence / 1000} s"

    private fun run() {
        var wait = 1L
        while (isOpen) {
            val begin = now()
            val timing = Timing()
            val next = client.newBuilder().eventListener(timing).build()
                .newCall(requestTo(host, port, "/stream", token).newBuilder()
                    .apply { lastNotice?.let { header("Last-Event-ID", it) } }.build())
            lock.withLock {
                call = next
                hurry = false
            }
            try {
                next.execute().use { answer ->
                    if (answer.code == 200) {
                        connects++
                        wait = 1
                        log("CONNECTED to $host, $timing")
                        read(answer)
                        log("ENDED by the collector after ${(now() - begin) / 1000} s")
                    } else {
                        log("status ${answer.code}")
                    }
                }
            } catch (error: IOException) {
                val silence = secondsSinceHeard()?.let { ", last heard $it s ago" } ?: ""
                log("ENDED after ${(now() - begin) / 1000} s$silence: ${described(error)}")
            }
            ends++
            if (!isOpen) break
            lock.withLock {
                if (!hurry) {
                    log("next try in $wait s")
                    wake.await(wait, TimeUnit.SECONDS)
                }
            }
            wait = (wait * 2).coerceAtMost(30)
        }
    }

    private fun read(answer: Response) {
        val source = answer.body.source()
        var event = ""
        lastHeard = now()
        while (true) {
            val line = source.readUtf8Line() ?: return
            val silence = now() - lastHeard
            longestSilence = maxOf(longestSilence, silence)
            lastHeard = now()
            when {
                line.startsWith(":") -> comments++
                line.startsWith("event: ") -> event = line.removePrefix("event: ")
                line.startsWith("id: ") -> lastNotice = line.removePrefix("id: ")
                line.startsWith("data: ") -> {
                    events++
                    log("$event, ${line.length} characters")
                    if (event == "reset") resets++
                    if (event == "removed") isOpen = false
                    onEvent(event, line.removePrefix("data: "))
                }
            }
        }
    }

    private fun log(text: String) = ProbeLog.add("$name: $text")

    // Counts on while the device sleeps.
    private fun now() = android.os.SystemClock.elapsedRealtime()
}
