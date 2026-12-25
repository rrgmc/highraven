package com.rangelreale.highraven.meaning

import kotlinx.serialization.json.JsonObject

/** What the live stream says to a viewer (docs/protocol.md, "The live stream"). */
sealed interface StreamEvent {
    /** Load everything again. Always the first of a connection. */
    data object Reset : StreamEvent
    data class SessionChanged(val session: Session) : StreamEvent
    data class CategoriesChanged(val categories: Categories) : StreamEvent
    data class LooksChanged(val looks: PillLooks) : StreamEvent
    data class AccountsChanged(val accounts: List<Account>) : StreamEvent

    /** The feed has something new. */
    data object ActivityChanged : StreamEvent
    data class ForgeTroublesChanged(val troubles: List<ForgeTrouble>) : StreamEvent

    /** The tokens for GitHub and GitLab that the app has may be old. */
    data object ForgeAccessChanged : StreamEvent
    data class Noticed(val notice: Notice) : StreamEvent

    /** The IDs of notices that I acted on at some device, so that no other one needs to show them. */
    data class NoticesHandled(val ids: Set<Long>) : StreamEvent

    /**
     * The sessions that wait for me now, by their IDs. Only on a stream of the notices alone, which
     * shows no sessions.
     */
    data class WaitingChanged(val waiting: Waiting) : StreamEvent

    /** This device has to be paired again: never try again with this token. */
    data object Removed : StreamEvent

    /** Another collector took this one's place: pair with it, and never try again with this token. */
    data class Moved(val primary: NamedCollector?) : StreamEvent
}

/** [needInput] are those that need input. Those [meanwhile] asked something, and go on without the answer for now. */
data class Waiting(val needInput: Set<String>, val meanwhile: Set<String> = emptySet()) {
    companion object {
        fun fromJson(json: JsonObject) = Waiting(json.texts("sessions").toSet(), json.texts("meanwhile").toSet())
    }
}

/** Null for an event that is not for a viewer, that only a newer version knows, or that makes no sense. */
fun streamEventOf(event: String, data: String): StreamEvent? {
    fun <Value> read(value: (JsonObject) -> Value?): Value? = jsonObjectOf(data)?.let(value)
    return when (event) {
        "reset" -> StreamEvent.Reset
        "session" -> read(Session::fromJson)?.takeIf { it.id.isNotEmpty() }?.let(StreamEvent::SessionChanged)
        "categories" -> read(Categories::fromJson)?.let(StreamEvent::CategoriesChanged)
        "looks" -> read(PillLooks::fromJson)?.let(StreamEvent::LooksChanged)
        "accounts" -> read(::accountsFrom)?.let(StreamEvent::AccountsChanged)
        "activity" -> StreamEvent.ActivityChanged
        "forges" -> read(::forgeTroublesFrom)?.let(StreamEvent::ForgeTroublesChanged)
        "forge_access" -> StreamEvent.ForgeAccessChanged
        "notice" -> read(Notice::fromJson)?.let(StreamEvent::Noticed)
        "handled" -> read { StreamEvent.NoticesHandled(it.longs("notices").toSet()) }
        "waiting" -> read(Waiting::fromJson)?.let(StreamEvent::WaitingChanged)
        "removed" -> StreamEvent.Removed
        "moved" -> StreamEvent.Moved(read { NamedCollector.fromJson(it.obj("primary")) })
        else -> null
    }
}

/** A collector that another one speaks of. */
data class NamedCollector(val name: String, val fingerprint: Fingerprint) {
    companion object {
        /** Null for one without a key, or with a name that may not be shown. */
        fun fromJson(json: JsonObject): NamedCollector? {
            val fingerprint = Fingerprint.fromText(json.text("fingerprint")) ?: return null
            return json.text("name").takeIf(::isShownName)?.let { NamedCollector(it, fingerprint) }
        }
    }
}

/** The body of an answer that is an error (docs/protocol.md, "Errors"). */
data class Refusal(
    /** "removed", "moved", "others_off", "pairing_closed" and so on; empty when it says none */
    val code: String,
    val message: String,
    /** The collector in its place, for "moved". */
    val primary: NamedCollector?,
    /** Why a pairing is over: "refused", "expired", "cancelled", "failed" or "unknown". */
    val reason: String,
    /** The collector's own, for "protocol_version". Null when it says none. */
    val version: Int?,
) {
    companion object {
        fun fromJson(json: JsonObject) = Refusal(
            json.text("error"),
            json.text("message"),
            NamedCollector.fromJson(json.obj("primary")),
            json.text("reason"),
            json.longOrNull("version")?.let { json.int("version") },
        )
    }
}
