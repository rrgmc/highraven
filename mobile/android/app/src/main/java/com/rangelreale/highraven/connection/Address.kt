package com.rangelreale.highraven.connection

import com.rangelreale.highraven.meaning.literalAddress
import java.net.Inet6Address
import okhttp3.HttpUrl

/** The port of a collector that has no other. */
const val USUAL_PORT = 47611

/** Where a collector may be. Whoever answers there has to have its key, so this is never trusted. */
data class Address(
    /** A name, or an address: IPv6 without brackets. */
    val host: String,
    val port: Int,
) {
    override fun toString() = if (':' in host) "[$host]:$port" else "$host:$port"

    /**
     * Whether Android asks for its permission before a connection to it, from Android 17 on. A name
     * can lead anywhere, so it counts as one that does.
     */
    val isLocal: Boolean
        get() {
            val address = literalAddress(host) ?: return true
            val bytes = address.address.map { it.toInt() and 0xff }
            return when {
                address.isLoopbackAddress -> false
                address is Inet6Address -> address.isLinkLocalAddress || bytes[0] and 0xfe == 0xfc // fc00::/7
                else -> address.isSiteLocalAddress || address.isLinkLocalAddress ||
                    (bytes[0] == 100 && bytes[1] in 64..127) // Tailscale's, and that of providers
            }
        }

    companion object {
        /** What a person typed, whose host may have the port behind it. Null when it cannot be one. */
        fun typed(host: String, port: String): Address? {
            val text = host.trim()
            val inBrackets = Bracketed.matchEntire(text)
            val named = text.takeIf { it.count { c -> c == ':' } == 1 }
            val (place, itsPort) = when {
                inBrackets != null -> inBrackets.groupValues[1] to inBrackets.groupValues[2]
                named != null -> named.substringBefore(':') to named.substringAfter(':')
                else -> text to ""
            }
            val number = itsPort.ifEmpty { port.trim() }.ifEmpty { USUAL_PORT.toString() }
                .takeIf { it.length <= 5 && it.all { c -> c in '0'..'9' } }?.toInt()?.takeIf { it in 1..65_535 }
                ?: return null
            return Address(place, number).takeIf { it.isPossible() }
        }

        private val Bracketed = Regex("\\[([^\\]]*)](?::([0-9]+))?")
    }

    private fun isPossible(): Boolean = host.isNotEmpty() && try {
        HttpUrl.Builder().scheme("https").host(host).port(port)
        host.none { it in "/?#@%\\" || it.isWhitespace() }
    } catch (_: IllegalArgumentException) {
        false
    }
}
