package com.rangelreale.highraven.notices

import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import com.rangelreale.highraven.HighRaven
import com.rangelreale.highraven.connection.Address
import com.rangelreale.highraven.connection.PinnedClient
import com.rangelreale.highraven.connection.Reached
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.Notice
import com.rangelreale.highraven.store.CollectorList
import kotlin.time.Duration
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive

/**
 * Tells a collector that the user acted on its notices here, so that the other devices take theirs
 * back (docs/collector.md, "Handled on one device"). It asks once: without an answer they keep them.
 * It needs neither the board nor the service, as a notification can be wiped away without both.
 */
class HandledWord(
    private val collectors: CollectorList,
    private val mayReach: (List<Address>) -> Boolean,
    /** For all of it: the system lets a receiver work for 10 s. */
    private val limit: Duration = 8.seconds,
) {
    /** One notice. [collector] is the text of a fingerprint. */
    suspend fun cleared(collector: String, id: Long) {
        // One that an older version has shown does not say which it is.
        if (id > 0) tell(collector, JsonObject(mapOf("notices" to JsonArray(listOf(JsonPrimitive(id))))))
    }

    /** Every notice of a session. Null is the collector that shows. */
    suspend fun opened(collector: String?, sessionId: String) {
        if (sessionId.isNotEmpty()) tell(collector, JsonObject(mapOf("session" to JsonPrimitive(sessionId))))
    }

    private suspend fun tell(fingerprint: String?, body: JsonObject) = withContext(Dispatchers.Default) {
        withTimeoutOrNull(limit) {
            val list = collectors.state.first { it.isLoaded }
            val collector = if (fingerprint == null) list.shown else Fingerprint.fromText(fingerprint)?.let(list::get)
            val token = collector?.token ?: return@withTimeoutOrNull
            if (collector.ended != null || !mayReach(collector.addresses)) return@withTimeoutOrNull
            val client = PinnedClient(collector.fingerprint)
            try {
                val address = collector.addresses.singleOrNull()
                    ?: (client.reach(collector.addresses) as? Reached.At)?.address ?: return@withTimeoutOrNull
                client.send("POST", address, listOf("notices", "handled"), body = body, token = token, limit = limit)
            } finally {
                client.close()
            }
        }
        Unit
    }
}

/** The user wiped a notification away. The system starts the app for it when it does not run. */
class NoticeCleared : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        val pending = goAsync()
        val notices = (context.applicationContext as HighRaven).notices
        notices.cleared(intent.getStringExtra(COLLECTOR).orEmpty(), intent.getLongExtra(ID, 0), pending::finish)
    }

    companion object {
        internal const val COLLECTOR = "com.rangelreale.highraven.COLLECTOR"
        internal const val ID = "com.rangelreale.highraven.NOTICE"

        fun of(context: Context, collector: Fingerprint, notice: Notice): PendingIntent = PendingIntent.getBroadcast(
            context, 0,
            Intent(context, NoticeCleared::class.java)
                // One for each session's place, where a newer notice takes over.
                .setIdentifier("${collector.text}/${notice.sessionId}")
                .putExtra(COLLECTOR, collector.text)
                .putExtra(ID, notice.id),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
        )
    }
}
