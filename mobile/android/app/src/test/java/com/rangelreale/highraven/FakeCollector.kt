package com.rangelreale.highraven

import com.rangelreale.highraven.connection.Address
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.NoJson
import com.rangelreale.highraven.meaning.jsonObjectOf
import com.rangelreale.highraven.meaning.machineKeyOf
import com.rangelreale.highraven.meaning.fromHex
import com.rangelreale.highraven.meaning.pairingCommitment
import com.rangelreale.highraven.meaning.pairingNumber
import com.rangelreale.highraven.meaning.text
import com.rangelreale.highraven.meaning.toHex
import java.io.Closeable
import java.util.concurrent.CopyOnWriteArrayList
import java.util.concurrent.LinkedBlockingQueue
import kotlinx.serialization.json.JsonObject
import mockwebserver3.Dispatcher
import mockwebserver3.MockResponse
import mockwebserver3.MockResponseBody
import mockwebserver3.MockWebServer
import mockwebserver3.RecordedRequest
import mockwebserver3.SocketEffect
import okhttp3.TlsVersion
import okhttp3.tls.HandshakeCertificates
import okhttp3.tls.HeldCertificate
import okio.BufferedSink

/** A key as a collector has it: its certificate is self-signed and names no host. */
fun newKey(): HeldCertificate = HeldCertificate.Builder().commonName("collector").rsa2048().build()

fun fingerprintOf(key: HeldCertificate) = Fingerprint.ofPublicKey(key.certificate.publicKey.encoded)

/** Speaks as a collector does (docs/protocol.md), on this computer alone, and remembers what it was asked. */
class FakeCollector(val key: HeldCertificate = newKey(), port: Int = 0, tls: List<TlsVersion> = emptyList()) : Closeable {
    val asked = CopyOnWriteArrayList<String>()

    /** Of pairing, as "start" and "reveal". */
    val steps = CopyOnWriteArrayList<String>()
    val following = CopyOnWriteArrayList<String>()
    val sessionQueries = CopyOnWriteArrayList<String>()

    /** What the next words that somebody follows are answered, one for each. Without one it takes them. */
    val followingAnswers = LinkedBlockingQueue<MockResponse>()

    /** What was asked for with each day of hours. */
    val hourQueries = CopyOnWriteArrayList<Map<String, String>>()
    @Volatile var hours: () -> MockResponse = { json(200, """{"day": "2026-12-18", "today": "2026-12-18", "hours": []}""") }

    /** What was asked to change, as "archived {"archived":true}". */
    val changes = CopyOnWriteArrayList<String>()

    /** What a change is answered. */
    @Volatile var changed: () -> MockResponse = { MockResponse(204) }
    val lastEventIds = CopyOnWriteArrayList<String?>()

    /** What was said to be handled. */
    val handled = CopyOnWriteArrayList<String>()

    /** One from before sessions could be renamed does not know the address of a title. */
    @Volatile var knowsTitles = true

    @Volatile var notices = """{"notices": [], "newest": 0}"""

    /** The paths, as "/notices", for which it only has an error now. */
    val failing = CopyOnWriteArrayList<String>()

    /** What was asked for with each stream: "only=notices", or null for all of it. */
    val streamQueries = CopyOnWriteArrayList<String?>()
    val viewerToken = "hrv_" + "v".repeat(43)

    // What the test wants it to be.
    @Volatile var name = "Home"
    @Volatile var health = """{"app": "highraven-collector", "name": "Home", "protocol": 1}"""
    @Volatile var isOpen = true
    @Volatile var isAllowed = false
    @Volatile var answers: (step: String) -> MockResponse? = { null }
    @Volatile var refuses: MockResponse? = null
    @Volatile var sessions = """{"sessions": []}"""
    @Volatile var activity = """{"entries": [], "more": ""}"""
    val historyQueries = CopyOnWriteArrayList<String>()
    val activityQueries = CopyOnWriteArrayList<Map<String, String>>()
    @Volatile var beforeSessions: () -> Unit = {}
    @Volatile var removals = 0
    @Volatile var number = ""

    /** The streams that were opened, in order. */
    val streams = LinkedBlockingQueue<FakeStream>()
    private val everyStream = CopyOnWriteArrayList<FakeStream>()

    private var start = NoJson
    private val random = ByteArray(32) { 7 }

    private val server = MockWebServer().apply {
        serverSocketFactory = ReusablePorts
        val certificates = HandshakeCertificates.Builder().heldCertificate(key).build()
        useHttps(if (tls.isEmpty()) certificates.sslSocketFactory() else Only(certificates.sslSocketFactory(), tls))
        protocols = listOf(okhttp3.Protocol.HTTP_1_1)
        dispatcher = object : Dispatcher() {
            override fun dispatch(request: RecordedRequest) = answer(request)
        }
        start(java.net.InetAddress.getByName("127.0.0.1"), port)
    }
    val port get() = server.port
    val address get() = Address("127.0.0.1", server.port)
    val fingerprint = fingerprintOf(key)
    val requests get() = server.requestCount

    private fun answer(request: RecordedRequest): MockResponse {
        val path = request.url.encodedPath
        // Nothing secret may be in an address.
        check(Regex("hr[a-z]_") !in request.url.query.orEmpty()) { request.url }
        asked += "${request.method} $path"
        val isAuthorized = request.headers["Authorization"] == "Bearer $viewerToken"
        val body = jsonObjectOf(request.body?.utf8().orEmpty()) ?: NoJson
        if (path == "/healthz") return json(200, health)
        if (path == "/pair") steps += body.text("step")
        if (path == "/pair") return answers(body.text("step")) ?: pair(body)
        if (path == "/machines/this") {
            removals++
            return MockResponse(204)
        }
        refuses?.let { return it }
        if (!isAuthorized) return refusal(401, "unauthorized")
        if (path in failing) return refusal(500, "store")
        return when (path) {
            "/stream" -> {
                lastEventIds += request.headers["Last-Event-ID"]
                streamQueries += request.url.query
                val stream = FakeStream()
                everyStream += stream
                streams += stream
                MockResponse.Builder().addHeader("Content-Type", "text/event-stream").body(stream)
                    .onResponseEnd(SocketEffect.ShutdownConnection).build()
            }
            "/notices/handled" -> {
                check(request.method == "POST") { asked.last() }
                handled += body.toString()
                MockResponse(204)
            }
            "/following" -> {
                following += body["following"].toString()
                followingAnswers.poll() ?: MockResponse(204)
            }
            "/sessions" -> {
                sessionQueries += request.url.query.orEmpty()
                val now = sessions
                beforeSessions()
                json(200, now)
            }
            "/sessions/claude:1/archived", "/sessions/claude:1/category", "/sessions/claude:1/aside",
            "/sessions/claude:1/attention", "/sessions/claude:1/switches", "/sessions/claude:1/title" -> {
                check(request.method == "PUT") { asked.last() }
                changes += "${path.substringAfterLast('/')} $body"
                changed()
            }
            "/sessions/any/title" -> {
                check(request.method == "GET") { asked.last() }
                if (knowsTitles) refusal(405, "method_not_allowed") else refusal(404, "not_found")
            }
            "/sessions/claude:1" -> json(200, """{"id": "claude:1", "title": "One, asked for", "state": "working"}""")
            "/sessions/claude:1/history" -> {
                historyQueries += request.url.query.orEmpty()
                json(200, """{"entries": [{"cursor": "7", "kind": "start"}], "more": "7"}""")
            }
            "/activity" -> {
                activityQueries += request.url.queryParameterNames.associateWith { request.url.queryParameter(it).orEmpty() }
                json(200, activity)
            }
            "/hours" -> {
                hourQueries += request.url.queryParameterNames.associateWith { request.url.queryParameter(it).orEmpty() }
                hours()
            }
            "/categories" -> json(200, """{"categories": [{"id": 3, "name": "Client work", "colour": "#aa0000"}], "projects": {}}""")
            "/accounts" -> json(200, """{"accounts": [{"id": "a1", "agent": "claude", "name": "work", "places": []}]}""")
            "/attention" -> json(200, SAMPLE_ATTENTION)
            "/looks" -> when {
                request.method == "PUT" -> {
                    changes += "looks $body"
                    changed()
                }
                else -> json(200, """{"looks": [{"field": "machine", "value": "laptop", "icon": "lucide:laptop", "shows": "icon"}]}""")
            }
            "/usage" -> json(200, """{"usage": [{"agent": "claude", "account_id": "a1", "taken_at": "2026-12-01T11:58:00Z", "limits": [{"minutes": 300, "used": 12}]}]}""")
            "/notices" -> json(200, notices)
            "/forges" -> json(200, """{"troubles": [{"host": "github.com", "kind": "github", "trouble": "rejected"}]}""")
            else -> refusal(404, "not_found")
        }
    }

    private fun pair(message: JsonObject): MockResponse = when (message.text("step")) {
        "start" -> if (isOpen) {
            start = message
            json(200, """{"id": "p1", "name": "$name", "random": "${toHex(random)}"}""")
        } else {
            refusal(403, "pairing_closed")
        }
        "reveal" -> {
            val own = checkNotNull(fromHex(message.text("random")))
            val machineKey = checkNotNull(fromHex(start.text("machine_key")))
            check(toHex(pairingCommitment(start.text("name"), machineKey, own)) == start.text("commitment"))
            number = pairingNumber(fingerprint, name, start.text("name"), machineKey, own, random)
            json(200, """{"state": "waiting"}""")
        }
        "status" -> json(200, if (isAllowed) """{"state": "allowed"}""" else """{"state": "waiting"}""")
        "collect" -> when {
            !isAllowed -> refusal(409, "pairing_waiting")
            toHex(machineKeyOf(checkNotNull(fromHex(message.text("proof"))))) != start.text("machine_key") ->
                over("failed")
            else -> {
                check(start.text("kind") == "viewer") { start }
                json(200, """{"viewer_token": "$viewerToken"}""")
            }
        }
        else -> json(200, "{}")
    }

    override fun close() {
        everyStream.forEach { it.end() } // the server waits for them
        server.close()
    }

    companion object {
        fun json(status: Int, text: String) =
            MockResponse.Builder().code(status).addHeader("Content-Type", "application/json").body(text).build()

        fun refusal(status: Int, code: String, more: String = "") =
            json(status, """{"error": "$code", "message": "no"$more}""")

        fun over(reason: String) = refusal(410, "pairing_over", """, "reason": "$reason"""")
    }
}

/** A stream that says what the test wants, when it wants it. */
class FakeStream : MockResponseBody {
    private val parts = LinkedBlockingQueue<String>()

    override val contentLength = -1L

    fun send(text: String) {
        parts += text
    }

    fun event(name: String, data: String = "{}", id: String = "") =
        send("event: $name\n" + (if (id.isEmpty()) "" else "id: $id\n") + "data: $data\n\n")

    fun end() {
        parts += END
    }

    override fun writeTo(sink: BufferedSink) {
        while (true) {
            val part = parts.take()
            if (part === END) return
            sink.writeUtf8(part)
            sink.flush()
        }
    }

    private companion object {
        val END = String(CharArray(0))
    }
}

/**
 * Lets another server take the port as soon as this one is closed. Linux keeps the port for the
 * connections that have just ended, unless their server allowed this from the start, and
 * MockWebServer allows it only for a port that it was given.
 */
private object ReusablePorts : javax.net.ServerSocketFactory() {
    override fun createServerSocket() = object : java.net.ServerSocket() {
        override fun setReuseAddress(on: Boolean) = super.setReuseAddress(true)
    }
    override fun createServerSocket(port: Int) = throw UnsupportedOperationException()
    override fun createServerSocket(port: Int, backlog: Int) = throw UnsupportedOperationException()
    override fun createServerSocket(port: Int, backlog: Int, address: java.net.InetAddress) =
        throw UnsupportedOperationException()
}

/** Sockets with these versions of TLS alone. */
private class Only(private val inner: javax.net.ssl.SSLSocketFactory, private val tls: List<TlsVersion>) :
    javax.net.ssl.SSLSocketFactory() {
    private fun limit(socket: java.net.Socket) = socket.also {
        (it as javax.net.ssl.SSLSocket).enabledProtocols = tls.map { version -> version.javaName }.toTypedArray()
    }

    override fun getDefaultCipherSuites(): Array<String> = inner.defaultCipherSuites
    override fun getSupportedCipherSuites(): Array<String> = inner.supportedCipherSuites
    override fun createSocket(s: java.net.Socket, host: String, port: Int, autoClose: Boolean) =
        limit(inner.createSocket(s, host, port, autoClose))
    override fun createSocket(host: String, port: Int) = limit(inner.createSocket(host, port))
    override fun createSocket(host: String, port: Int, local: java.net.InetAddress, localPort: Int) =
        limit(inner.createSocket(host, port, local, localPort))
    override fun createSocket(host: java.net.InetAddress, port: Int) = limit(inner.createSocket(host, port))
    override fun createSocket(host: java.net.InetAddress, port: Int, local: java.net.InetAddress, localPort: Int) =
        limit(inner.createSocket(host, port, local, localPort))
}
