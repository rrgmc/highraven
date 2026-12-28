package com.rangelreale.highraven.store

import com.rangelreale.highraven.connection.Address
import com.rangelreale.highraven.connection.NewlyPaired
import com.rangelreale.highraven.connection.Token
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.NamedCollector
import com.rangelreale.highraven.meaning.int
import com.rangelreale.highraven.meaning.isShownName
import com.rangelreale.highraven.meaning.jsonObjectOf
import com.rangelreale.highraven.meaning.obj
import com.rangelreale.highraven.meaning.objects
import com.rangelreale.highraven.meaning.text
import java.io.File
import java.io.IOException
import java.util.Base64
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

/** Why a collector takes this device's token no more, and never will again. */
sealed interface Ended {
    /** This device was taken off its list. */
    data object Removed : Ended

    /** Another one took its place, which this device can pair with. Null when it named none. */
    data class Moved(val primary: NamedCollector?) : Ended
}

/** A collector that this device is paired with. */
data class PairedCollector(
    val fingerprint: Fingerprint,
    val name: String,
    /** The likeliest first. */
    val addresses: List<Address>,
    /** Null when it cannot be decrypted, as the system has lost the key: then it has to pair again. */
    val token: Token?,
    val ended: Ended? = null,
) {
    val needsPairing: Boolean get() = token == null || ended != null
}

data class Collectors(
    val all: List<PairedCollector> = emptyList(),
    /** Chosen by hand. Null only while there is none. */
    val shown: PairedCollector? = null,
    /** False until the file was read. */
    val isLoaded: Boolean = false,
) {
    operator fun get(fingerprint: Fingerprint) = all.find { it.fingerprint == fingerprint }

    /** Whether its sessions may stay on this device: not once it was taken off that collector's list. */
    fun mayKeep(fingerprint: Fingerprint) = get(fingerprint)?.let { it.ended != Ended.Removed } ?: false
}

/** The paired collectors, in one file, with their tokens encrypted. */
class CollectorList(private val file: File, private val seal: TokenSeal) {
    private class Entry(val collector: PairedCollector, val sealed: String)

    private val mutex = Mutex()
    private var entries = emptyList<Entry>()
    private var shown: Fingerprint? = null
    private val told = MutableStateFlow(Collectors())
    val state: StateFlow<Collectors> = told.asStateFlow()

    suspend fun load() = change(save = false) {
        val json = readWhole(file)?.let(::jsonObjectOf)
        entries = json?.objects("collectors").orEmpty().mapNotNull(::entryOf).distinctBy { it.collector.fingerprint }
        shown = Fingerprint.fromText(json?.text("shown").orEmpty())
    }

    /**
     * Adds one, or takes the place of the entry that it had. A collector that has stepped down for
     * it leaves the list, and the new one shows if that one did. Otherwise what shows stays.
     */
    suspend fun add(new: NewlyPaired) = change {
        val sealed = Base64.getEncoder().encodeToString(seal.seal(new.token.text, new.fingerprint.text))
        val entry = Entry(PairedCollector(new.fingerprint, new.name, new.addresses.take(MOST_ADDRESSES), new.token), sealed)
        val replaced = entries.filter { (it.collector.ended as? Ended.Moved)?.primary?.fingerprint == new.fingerprint }
        if (replaced.any { it.collector.fingerprint == shown }) shown = new.fingerprint
        val at = entries.indexOfFirst { it.collector.fingerprint == new.fingerprint }
        entries = if (at < 0) entries + entry else entries.toMutableList().also { it[at] = entry }
        entries = entries - replaced.toSet()
    }

    suspend fun show(fingerprint: Fingerprint) = change(isVital = false) { shown = fingerprint }

    /**
     * It may be at these too now, and has just answered at the first. That one comes first. The others
     * come after those known already, as only the link names them, and it proves nothing.
     */
    suspend fun addAddresses(fingerprint: Fingerprint, addresses: List<Address>) = changeOne(fingerprint) {
        it.copy(addresses = (addresses.take(1) + it.addresses + addresses).distinct().take(MOST_ADDRESSES))
    }

    suspend fun end(fingerprint: Fingerprint, ended: Ended) = changeOne(fingerprint) { it.copy(ended = ended) }

    suspend fun remove(fingerprint: Fingerprint) = change {
        entries = entries.filter { it.collector.fingerprint != fingerprint }
    }

    private suspend fun changeOne(fingerprint: Fingerprint, how: (PairedCollector) -> PairedCollector) = change(isVital = false) {
        entries = entries.map {
            if (it.collector.fingerprint == fingerprint) Entry(how(it.collector), it.sealed) else it
        }
    }

    /**
     * What is vital happens as a whole, or it throws and nothing has changed. The rest counts at
     * once, and is lost with the process when the disk took no change.
     */
    private suspend fun change(save: Boolean = true, isVital: Boolean = true, how: () -> Unit) = withContext(Dispatchers.IO) {
        mutex.withLock {
            val before = entries to shown
            try {
                how()
                if (entries.none { it.collector.fingerprint == shown }) shown = entries.firstOrNull()?.collector?.fingerprint
                if (save) writeWhole(file, toJson().toString())
            } catch (error: Exception) {
                if (isVital || error !is IOException) {
                    entries = before.first
                    shown = before.second
                    throw error
                }
            }
            val all = entries.map { it.collector }
            told.value = Collectors(all, all.find { it.fingerprint == shown }, isLoaded = true)
        }
    }

    private fun toJson() = buildJsonObject {
        put("version", JsonPrimitive(1))
        shown?.let { put("shown", JsonPrimitive(it.text)) }
        put("collectors", JsonArray(entries.map(::jsonOf)))
    }

    private fun jsonOf(entry: Entry): JsonObject = buildJsonObject {
        val collector = entry.collector
        put("fingerprint", JsonPrimitive(collector.fingerprint.text))
        put("name", JsonPrimitive(collector.name))
        put(
            "addresses",
            JsonArray(
                collector.addresses.map {
                    buildJsonObject {
                        put("host", JsonPrimitive(it.host))
                        put("port", JsonPrimitive(it.port))
                    }
                },
            ),
        )
        put("token", JsonPrimitive(entry.sealed))
        when (val ended = collector.ended) {
            null -> Unit
            Ended.Removed -> put("ended", JsonPrimitive(REMOVED))
            is Ended.Moved -> {
                put("ended", JsonPrimitive(MOVED))
                ended.primary?.let {
                    put(
                        "primary",
                        buildJsonObject {
                            put("name", JsonPrimitive(it.name))
                            put("fingerprint", JsonPrimitive(it.fingerprint.text))
                        },
                    )
                }
            }
        }
    }

    private fun entryOf(json: JsonObject): Entry? {
        val fingerprint = Fingerprint.fromText(json.text("fingerprint")) ?: return null
        val name = json.text("name").takeIf(::isShownName) ?: return null
        val addresses = json.objects("addresses").mapNotNull { Address.typed(it.text("host"), it.int("port").toString()) }
        val sealed = json.text("token")
        val token = try {
            seal.open(Base64.getDecoder().decode(sealed), fingerprint.text)?.let(::Token)
        } catch (_: IllegalArgumentException) {
            null
        }
        val ended = when (json.text("ended")) {
            REMOVED -> Ended.Removed
            MOVED -> Ended.Moved(NamedCollector.fromJson(json.obj("primary")))
            else -> null
        }
        return Entry(PairedCollector(fingerprint, name, addresses, token, ended), sealed)
    }

    private companion object {
        const val MOST_ADDRESSES = 8
        const val REMOVED = "removed"
        const val MOVED = "moved"
    }
}
