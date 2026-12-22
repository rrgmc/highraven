package com.rangelreale.highraven.notices

import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.flag
import com.rangelreale.highraven.meaning.jsonObjectOf
import com.rangelreale.highraven.meaning.jsonTexts
import com.rangelreale.highraven.meaning.obj
import com.rangelreale.highraven.meaning.say
import com.rangelreale.highraven.meaning.text
import com.rangelreale.highraven.meaning.texts
import com.rangelreale.highraven.store.readWhole
import com.rangelreale.highraven.store.writeWhole
import java.io.File
import java.io.IOException
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

/**
 * What this device must not forget about its notices: which waits it has shown, how far the service
 * has read, whether the service is wanted, and what was asked about the permission. From any thread.
 */
class NoticeMemory(private val file: File) {
    /** How far the service has read, and in whose notices. */
    private class Place(val collector: String, val id: String)

    private val shown = LinkedHashSet<String>() // the oldest first
    private var place: Place? = null
    private var isOffered = false
    private var isRefused = false

    private val told = MutableStateFlow(false)

    /** Whether notices should come while the app is closed too. Off until somebody turns it on. */
    val inBackground: StateFlow<Boolean> = told.asStateFlow()

    /** Before anything else here. Without the file, or with a damaged one, it starts afresh. */
    @Synchronized
    fun load() {
        val json = readWhole(file)?.let(::jsonObjectOf) ?: return
        shown += json.texts("shown").takeLast(MOST_SHOWN)
        place = json.obj("read").let { Place(it.text("collector"), it.text("id")) }.takeIf { it.id.isNotEmpty() }
        isOffered = json.flag("offered")
        isRefused = json.flag("refused")
        told.value = json.flag("background")
    }

    /** Turned on again it starts from then on, not with what came meanwhile. */
    fun setInBackground(on: Boolean) = change {
        if (on != told.value) place = null
        told.value = on
    }

    /** Whether the user was led to the permission once. It is not asked for again without being asked. */
    var wasOffered: Boolean
        @Synchronized get() = isOffered
        set(value) = change { isOffered = value }

    /** Whether the last question of the system was answered with no. */
    var wasRefused: Boolean
        @Synchronized get() = isRefused
        set(value) = change { isRefused = value }

    @Synchronized
    fun wasShown(wait: String): Boolean = wait in shown

    /** And, when the service had it, the ID up to which it has read. */
    fun setShown(wait: String, collector: Fingerprint, readTo: String?) = change {
        shown += wait
        while (shown.size > MOST_SHOWN) shown.remove(shown.first())
        if (readTo != null) place = Place(collector.text, readTo)
    }

    /** The last notice that the service has read of this collector. Empty: from the next one on. */
    @Synchronized
    fun readTo(collector: Fingerprint): String = place?.takeIf { it.collector == collector.text }?.id.orEmpty()

    fun setReadTo(collector: Fingerprint, id: String) {
        if (readTo(collector) != id) change { place = Place(collector.text, id) }
    }

    @Synchronized
    private fun change(how: () -> Unit) {
        how()
        val json = buildJsonObject {
            put("version", JsonPrimitive(1))
            say("background", told.value)
            say("offered", isOffered)
            say("refused", isRefused)
            place?.let {
                put(
                    "read",
                    buildJsonObject {
                        say("collector", it.collector)
                        say("id", it.id)
                    },
                )
            }
            say("shown", jsonTexts(shown.toList()))
        }
        try {
            writeWhole(file, json.toString())
        } catch (_: IOException) {
            // A full disk: it is remembered until the app ends.
        }
    }

    private companion object {
        // The collector tells again of the last hour at most, and another one of the same waits.
        const val MOST_SHOWN = 300
    }
}
