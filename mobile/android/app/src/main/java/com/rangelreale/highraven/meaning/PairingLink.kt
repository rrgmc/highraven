package com.rangelreale.highraven.meaning

import java.net.Inet6Address
import java.net.InetAddress
import java.net.UnknownHostException
import java.nio.ByteBuffer
import java.nio.charset.CharacterCodingException

/**
 * What the QR code of a collector says: where it is, and which key it has (docs/protocol.md, "The
 * pairing link"). It holds no secret, and proves nothing about this device.
 */
data class PairingLink(
    /** Addresses, never names, the likeliest first. */
    val hosts: List<String>,
    val port: Int,
    /** To show before the collector has said its name. */
    val name: String,
    val fingerprint: Fingerprint,
)

sealed interface ReadLink {
    data class Read(val link: PairingLink) : ReadLink

    /** Also one with a mistake in it. */
    data object NotALink : ReadLink

    /** This app has to be updated. */
    data object OtherVersion : ReadLink
}

private const val LINK_VERSION = 1
private const val LONGEST_LINK = 2048
private const val MOST_HOSTS = 8
private const val SCHEME = "highraven:"
private const val START = "pair?"
private val KnownKeys = setOf("v", "host", "port", "name", "key")

// Taken apart by hand: Android's Uri gives no parameters of a link without "//".
fun readPairingLink(text: String): ReadLink {
    if (text.length > LONGEST_LINK || !text.startsWith(SCHEME, ignoreCase = true) ||
        !text.startsWith(START, SCHEME.length) || !text.all(::isOfALink)
    ) {
        return ReadLink.NotALink
    }
    val values = mutableMapOf<String, String>()
    for (part in text.substring(SCHEME.length + START.length).split('&')) {
        val key = part.substringBefore('=')
        if (key !in KnownKeys) continue // of a later version, or nothing at all
        if ('=' !in part || key in values) return ReadLink.NotALink
        values[key] = part.substringAfter('=')
    }
    // First, as another version may write the rest in another way.
    val version = numberOf(values["v"], 99_999) ?: return ReadLink.NotALink
    if (version != LINK_VERSION) return ReadLink.OtherVersion
    return linkOf(values)?.let(ReadLink::Read) ?: ReadLink.NotALink
}

private fun linkOf(values: Map<String, String>): PairingLink? {
    val hosts = values["host"]?.let(::decoded)?.split(',') ?: return null
    if (hosts.size > MOST_HOSTS || !hosts.all(::leadsToAnother)) return null
    val port = numberOf(values["port"], 65_535) ?: return null
    val name = values["name"]?.let(::decoded)?.takeIf(::isShownName) ?: return null
    val fingerprint = values["key"]?.let(Fingerprint::fromText) ?: return null
    return PairingLink(hosts, port, name, fingerprint)
}

// What may stand in the query of a link (RFC 3986), with "%" for the rest.
private fun isOfALink(c: Char) =
    c in 'a'..'z' || c in 'A'..'Z' || c in '0'..'9' || c in "-._~!$&'()*+,;=:@/?%"

/** Digits alone, with no zero before them. */
private fun numberOf(text: String?, largest: Int): Int? =
    text?.takeIf { it.length in 1..5 && it[0] != '0' && it.all { c -> c in '0'..'9' } }?.toInt()?.takeIf { it <= largest }

/** Null when a "%" has no two digits after it, or when the bytes are no UTF-8. */
internal fun decoded(text: String): String? {
    val bytes = ByteBuffer.allocate(text.length)
    var at = 0
    while (at < text.length) {
        if (text[at] != '%') {
            bytes.put(text[at++].code.toByte())
            continue
        }
        val digits = text.substring(at + 1, minOf(at + 3, text.length))
        if (digits.length != 2 || !digits.all { it in '0'..'9' || it in 'a'..'f' || it in 'A'..'F' }) return null
        bytes.put(digits.toInt(16).toByte())
        at += 3
    }
    bytes.flip()
    return try {
        Charsets.UTF_8.newDecoder().decode(bytes).toString()
    } catch (_: CharacterCodingException) {
        null
    }
}

private val Ipv4 = Regex("(0|[1-9][0-9]{0,2})\\.(0|[1-9][0-9]{0,2})\\.(0|[1-9][0-9]{0,2})\\.(0|[1-9][0-9]{0,2})")
private val Ipv6 = Regex("[0-9A-Fa-f:.]*:[0-9A-Fa-f:.]*")

/**
 * The address that a text writes out, or null for a name and for what is neither. It never asks the
 * network. IPv6 has no brackets and no zone.
 */
fun literalAddress(text: String): InetAddress? {
    Ipv4.matchEntire(text)?.let { numbers ->
        val bytes = numbers.groupValues.drop(1).map { it.toInt() }
        return if (bytes.all { it <= 255 }) InetAddress.getByAddress(ByteArray(4) { bytes[it].toByte() }) else null
    }
    if (!Ipv6.matches(text)) return null
    return try {
        // IPv4 written as IPv6 comes back as IPv4, which is no address to connect to.
        InetAddress.getByName(text) as? Inet6Address
    } catch (_: UnknownHostException) {
        null
    }
}

/** Not this device, not only its own cable, not a group and not everybody. */
private fun leadsToAnother(host: String): Boolean {
    val address = literalAddress(host) ?: return false
    val first = address.address[0].toInt()
    val isIpv4 = address.address.size == 4
    return !address.isLoopbackAddress && !address.isLinkLocalAddress && !address.isMulticastAddress &&
        !address.isAnyLocalAddress && !(isIpv4 && first == 0) && !(isIpv4 && address.address.all { it == (-1).toByte() })
}
