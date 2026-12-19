package com.rrgmc.highraven.v0

import java.net.URLDecoder

/** What v0.py says about the collector: `highraven:setup?a=local=…&p=…&f=…&t=…&r=…&ip=…&if=…`. */
class Setup private constructor(
    val line: String,
    /** Label and host, such as "local" and an address. */
    val hosts: List<Pair<String, String>>,
    val port: Int,
    val fingerprint: String,
    /** The UI's, which reads everything. */
    val token: String,
    /** Reporter's, whose stream has the notices alone. */
    val noticeToken: String,
    /** The impostor listens here with TLS 1.3, and on the next port with 1.2 only. */
    val impostorPort: Int,
    val impostorFingerprint: String,
) {
    companion object {
        fun parse(text: String): Setup? {
            val line = text.trim()
            val query = line.substringAfter(":setup?", "")
            val values = query.split('&').filter { '=' in it }.map {
                it.substringBefore('=') to URLDecoder.decode(it.substringAfter('='), "UTF-8")
            }
            fun one(key: String) = values.firstOrNull { it.first == key }?.second
            val hosts = values.filter { it.first == "a" && '=' in it.second }
                .map { it.second.substringBefore('=') to it.second.substringAfter('=') }
            return Setup(
                line,
                hosts.ifEmpty { return null },
                one("p")?.toIntOrNull() ?: return null,
                one("f") ?: return null,
                one("t") ?: return null,
                one("r") ?: return null,
                one("ip")?.toIntOrNull() ?: return null,
                one("if") ?: return null,
            )
        }
    }
}
