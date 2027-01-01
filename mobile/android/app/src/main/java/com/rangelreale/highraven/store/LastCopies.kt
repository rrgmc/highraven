package com.rangelreale.highraven.store

import com.rangelreale.highraven.meaning.Account
import com.rangelreale.highraven.meaning.AttentionChoices
import com.rangelreale.highraven.meaning.Categories
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.ForgeTrouble
import com.rangelreale.highraven.meaning.PillLooks
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.UsageReading
import com.rangelreale.highraven.meaning.accountsFrom
import com.rangelreale.highraven.meaning.flag
import com.rangelreale.highraven.meaning.forgeTroublesFrom
import com.rangelreale.highraven.meaning.jsonObjectOf
import com.rangelreale.highraven.meaning.jsonTexts
import com.rangelreale.highraven.meaning.obj
import com.rangelreale.highraven.meaning.say
import com.rangelreale.highraven.meaning.sessionsFrom
import com.rangelreale.highraven.meaning.time
import com.rangelreale.highraven.meaning.usageFrom
import java.io.File
import java.time.Instant
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject

/** All that a collector has said of its board. */
data class BoardData(
    val sessions: List<Session> = emptyList(),
    val categories: Categories = Categories(),
    /** The last active first. */
    val accounts: List<Account> = emptyList(),
    /** What the collector cannot ask GitHub and GitLab now. */
    val forgeTroubles: List<ForgeTrouble> = emptyList(),
    /**
     * The archived ones, which are not in [sessions]. Null while they are not loaded: they are many, so
     * they are only asked for while something shows them, and are never on disk.
     */
    val archived: List<Session>? = null,
    /** How pills look. */
    val looks: PillLooks = PillLooks(),
    /** The levels and switches that a session can have. Empty until they are loaded. */
    val attention: AttentionChoices = AttentionChoices(),
    /** How much of each account's plan is used. Null until it is loaded. */
    val usage: List<UsageReading>? = null,
    /** Whether the collector takes another title for a session. One from before 2027 does not. */
    val canRename: Boolean = false,
) {
    /** Also an archived one, while those are loaded. */
    fun find(sessionId: String): Session? =
        sessions.find { it.id == sessionId } ?: archived?.find { it.id == sessionId }
}

/** What showed last, of one collector. */
data class LastCopy(
    /** When it was known to be true. */
    val at: Instant,
    val data: BoardData,
)

/**
 * The last copy of each collector's board, a file each. They hold titles, questions and summaries,
 * so they are in the app's own storage alone, and go when their collector does, or takes this device
 * off its list.
 */
class LastCopies(
    private val folder: File,
    /** Whether this device may keep what that collector told it. */
    private val mayKeep: (Fingerprint) -> Boolean,
) {
    @Synchronized
    fun read(fingerprint: Fingerprint): LastCopy? {
        val json = readWhole(fileOf(fingerprint))?.let(::jsonObjectOf) ?: return null
        val data = BoardData(
            sessionsFrom(json),
            Categories.fromJson(json.obj("categories")),
            accountsFrom(json),
            forgeTroublesFrom(json),
            looks = PillLooks.fromJson(json),
            attention = AttentionChoices.fromJson(json.obj("attention")),
            usage = if ("usage" in json) usageFrom(json) else null,
            canRename = json.flag("can_rename"),
        )
        return LastCopy(json.time("at") ?: return null, data)
    }

    /** Writes nothing for a collector whose copy may not stay. */
    @Synchronized
    fun write(fingerprint: Fingerprint, copy: LastCopy) {
        if (mayKeep(fingerprint)) writeWhole(fileOf(fingerprint), jsonOf(copy).toString())
    }

    /** Deletes those that may not stay. */
    @Synchronized
    fun sweep() {
        folder.listFiles().orEmpty().forEach { file ->
            val fingerprint = Fingerprint.fromText(file.name.removeSuffix(".json"))
            if (fingerprint == null || !mayKeep(fingerprint)) file.delete()
        }
    }

    private fun fileOf(fingerprint: Fingerprint) = File(folder, "${fingerprint.text}.json")
}

// With the keys of the collector's own answers, so that the same functions read it.
private fun jsonOf(copy: LastCopy): JsonObject = buildJsonObject {
    say("at", copy.at)
    put("sessions", JsonArray(copy.data.sessions.map { it.toJson() }))
    put("categories", jsonOf(copy.data.categories))
    put("accounts", JsonArray(copy.data.accounts.map(::jsonOf)))
    put("troubles", JsonArray(copy.data.forgeTroubles.map(::jsonOf)))
    if (!copy.data.attention.isEmpty) put("attention", copy.data.attention.toJson())
    say("can_rename", copy.data.canRename)
    copy.data.usage?.let { usage -> put("usage", JsonArray(usage.map { it.toJson() })) }
    copy.data.looks.toJson().forEach { (key, value) -> put(key, value) }
}

private fun jsonOf(categories: Categories) = buildJsonObject {
    say(
        "categories",
        categories.categories.map {
            buildJsonObject {
                say("id", it.id)
                say("name", it.name)
                say("colour", it.color)
            }
        },
    )
    put("projects", JsonObject(categories.projects.mapValues { JsonPrimitive(it.value) }))
}

private fun jsonOf(account: Account) = buildJsonObject {
    say("id", account.id)
    say("agent", account.agent)
    say("name", account.name)
    say(
        "places",
        account.places.map {
            buildJsonObject {
                say("machine", it.machine)
                say("place", it.place)
            }
        },
    )
}

private fun jsonOf(trouble: ForgeTrouble) = buildJsonObject {
    say("host", trouble.host)
    say("kind", trouble.kind)
    if (trouble.owners.isNotEmpty()) put("owners", jsonTexts(trouble.owners))
    say("trouble", trouble.trouble)
    say("until", trouble.until)
}
