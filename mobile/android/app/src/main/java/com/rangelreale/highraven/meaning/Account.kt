package com.rangelreale.highraven.meaning

import kotlinx.serialization.json.JsonObject

/** One of the accounts that sessions run under. Two can have one name, and are then shown as one. */
data class Account(
    val id: String,
    val agent: String,
    /** Mine; empty while it has none. */
    val name: String,
    val places: List<Place>,
) {
    /** Where it is signed in: "~/.claude-work" of a machine. */
    data class Place(val machine: String, val place: String)

    companion object {
        fun fromJson(json: JsonObject) = Account(
            json.text("id"),
            json.text("agent"),
            json.text("name"),
            json.objects("places").map { Place(it.text("machine"), it.text("place")) },
        )
    }
}

/** The answer of `GET /accounts`, the last active first. */
fun accountsFrom(answer: JsonObject): List<Account> = answer.objects("accounts").map(Account::fromJson)

/** Whether these are more than one as pills show them: those of one name are one, and so are all those without a name. */
internal fun areSeveral(accounts: List<Account>): Boolean = accounts.distinctBy { it.name }.size > 1
