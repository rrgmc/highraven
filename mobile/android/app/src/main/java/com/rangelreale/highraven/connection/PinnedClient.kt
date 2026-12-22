package com.rangelreale.highraven.connection

import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.NoJson
import com.rangelreale.highraven.meaning.Refusal
import com.rangelreale.highraven.meaning.jsonObjectOf
import java.io.IOException
import java.net.Proxy
import java.security.cert.CertificateException
import java.security.cert.X509Certificate
import java.util.concurrent.TimeUnit
import javax.net.ssl.SSLContext
import javax.net.ssl.X509TrustManager
import kotlin.coroutines.resume
import kotlin.time.Duration
import kotlin.time.Duration.Companion.milliseconds
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.channels.ProducerScope
import kotlinx.coroutines.channels.awaitClose
import kotlinx.coroutines.channels.trySendBlocking
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.callbackFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlinx.coroutines.withTimeoutOrNull
import kotlinx.serialization.json.JsonObject
import okhttp3.Call
import okhttp3.Callback
import okhttp3.ConnectionSpec
import okhttp3.Dispatcher
import okhttp3.HttpUrl
import okhttp3.MediaType
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Protocol
import okhttp3.Request
import okhttp3.RequestBody
import okhttp3.Response
import okio.BufferedSink

/** What opens a collector to this device. It never shows itself in a text, so not in a log either. */
class Token(val text: String) {
    override fun toString() = "Token"
    override fun equals(other: Any?) = other is Token && other.text == text
    override fun hashCode() = text.hashCode()
}

/** How a request ended. */
sealed interface Answer {
    /** An answer without a body is an empty object. */
    data class Ok(val json: JsonObject) : Answer
    data class Refused(val status: Int, val refusal: Refusal) : Answer

    /** Another key than the expected one, so nothing was sent. */
    data object WrongKey : Answer

    /** No connection, no TLS, or it broke before the end of the answer. */
    data object Unreachable : Answer

    /** Not JSON, or far too much. */
    data object Nonsense : Answer
}

/** What comes on a stream. */
sealed interface StreamPart {
    /** Something arrived, if only a comment: the connection is alive. */
    data object Heard : StreamPart
    data class Event(val event: ServerEvent) : StreamPart

    /** The last one. Null when the collector ended a stream that it had opened. */
    data class Ended(val why: Answer?) : StreamPart
}

/**
 * Takes one key, whatever its certificate says about names, dates and who signed it, and refuses
 * every other in the handshake, before anything is sent. Without an [expected] one it takes the
 * first that it meets, and only that one from then on.
 */
@Suppress("CustomX509TrustManager") // the system's trust has no part in it: nobody signs a collector's key
private class OneKey(private var expected: Fingerprint?) : X509TrustManager {
    val takesFirst = expected == null

    /** Null until a server was met, without an expected key. */
    val key: Fingerprint? @Synchronized get() = expected

    @Synchronized
    override fun checkServerTrusted(chain: Array<out X509Certificate>?, authType: String?) {
        val certificate = chain?.firstOrNull() ?: throw CertificateException("no certificate")
        // This is the whole SubjectPublicKeyInfo.
        val found = Fingerprint.ofPublicKey(certificate.publicKey.encoded)
        if (expected == null) expected = found
        if (found != expected) throw CertificateException("another key than the expected one")
    }

    override fun checkClientTrusted(chain: Array<out X509Certificate>?, authType: String?) =
        throw CertificateException("not a server")

    override fun getAcceptedIssuers(): Array<X509Certificate> = emptyArray()
}

/**
 * Speaks HTTPS to one collector, which is known by its key and by nothing else. The address may
 * change: whoever answers there must have that key. No proxy, cookie, cache or redirect is used.
 *
 * Each has an SSLContext of its own, and so TLS sessions of its own: a resumed one is not checked
 * again, so it must never come from a client that takes another key.
 */
class PinnedClient private constructor(private val trust: OneKey) {
    /** Only a server with this key. */
    constructor(fingerprint: Fingerprint) : this(OneKey(fingerprint))

    /** The expected key, or the one that was met first. */
    val key: Fingerprint? get() = trust.key

    private val http = OkHttpClient.Builder()
        .sslSocketFactory(
            SSLContext.getInstance("TLS").apply { init(null, arrayOf(trust), null) }.socketFactory,
            trust,
        )
        .hostnameVerifier { _, _ -> true } // the key says who it is
        .connectionSpecs(listOf(ConnectionSpec.MODERN_TLS)) // 1.3 and 1.2, and nothing without TLS
        .protocols(listOf(Protocol.HTTP_1_1))
        .proxy(Proxy.NO_PROXY)
        .followRedirects(false)
        .followSslRedirects(false)
        // Stays on: the collector closes a kept connection, which may then be used once more.
        .retryOnConnectionFailure(true)
        .dispatcher(Dispatcher().apply { maxRequestsPerHost = 16 }) // the stream takes one for itself
        .connectTimeout(CONNECT_LIMIT.inWholeMilliseconds, TimeUnit.MILLISECONDS)
        .build()

    /**
     * The whole answer to one request. A [once] is never sent again by itself, also not where a
     * second try is usual.
     */
    suspend fun send(
        method: String,
        address: Address,
        path: List<String>,
        query: Map<String, String> = emptyMap(),
        body: JsonObject? = null,
        token: Token? = null,
        limit: Duration = ANSWER_LIMIT,
        most: Long = LARGEST_ANSWER,
        once: Boolean = false,
    ): Answer {
        val content = when {
            body != null -> JsonBody(body, once)
            method == "GET" || method == "DELETE" -> null
            else -> JsonBody(NoJson, once)
        }
        val request = request(address, path, query, token).method(method, content).build()
        val call = http.newBuilder()
            .callTimeout(limit.inWholeMilliseconds, TimeUnit.MILLISECONDS)
            .readTimeout(limit.inWholeMilliseconds, TimeUnit.MILLISECONDS)
            .build().newCall(request)
        return suspendCancellableCoroutine { waiting ->
            waiting.invokeOnCancellation { call.cancel() }
            call.enqueue(object : Callback {
                override fun onFailure(call: Call, e: IOException) = waiting.resume(failureOf(e))

                override fun onResponse(call: Call, response: Response) {
                    val answer = try {
                        response.use { answerOf(it, most) }
                    } catch (error: IOException) {
                        failureOf(error)
                    }
                    waiting.resume(answer)
                }
            })
        }
    }

    /** Follows a stream until it ends, or until nobody collects this any more. */
    fun follow(
        address: Address,
        path: List<String>,
        token: Token,
        lastId: String = "",
        silence: Duration = LONGEST_SILENCE,
        query: Map<String, String> = emptyMap(),
    ): Flow<StreamPart> = callbackFlow {
        val request = request(address, path, query, token).header("Accept", "text/event-stream")
        if (lastId.isNotEmpty()) request.header("Last-Event-ID", lastId)
        val call = http.newBuilder().readTimeout(silence.inWholeMilliseconds, TimeUnit.MILLISECONDS).build()
            .newCall(request.build())
        call.enqueue(object : Callback {
            override fun onFailure(call: Call, e: IOException) = end(failureOf(e))

            override fun onResponse(call: Call, response: Response) {
                val why = try {
                    response.use {
                        if (it.code == 200) {
                            readEvents(it)
                            null
                        } else {
                            answerOf(it, LARGEST_REFUSAL)
                        }
                    }
                } catch (error: IOException) {
                    failureOf(error)
                }
                end(why)
            }

            private fun end(why: Answer?) {
                trySendBlocking(StreamPart.Ended(why))
                close()
            }
        })
        awaitClose { call.cancel() }
    }

    private fun ProducerScope<StreamPart>.readEvents(response: Response) {
        val reader = EventReader()
        val source = response.body.byteStream()
        val bytes = ByteArray(8 * 1024)
        while (true) {
            val count = source.read(bytes)
            if (count < 0) return
            // Waits when the parts are not taken, and ends when nobody wants them any more.
            if (trySendBlocking(StreamPart.Heard).isFailure) return
            for (event in reader.read(bytes, count)) {
                if (trySendBlocking(StreamPart.Event(event)).isFailure) return
            }
        }
    }

    /**
     * The first of these addresses where the collector answers. The others are asked a little later
     * each, or as soon as the one before has failed, so that one that is gone costs little.
     */
    suspend fun reach(addresses: List<Address>, apart: Duration = 300.milliseconds): Reached = coroutineScope {
        val answers = Channel<Pair<Address, Answer>>(addresses.size)
        val asking = launch {
            for (address in addresses) {
                val asked = launch {
                    answers.send(address to send("GET", address, listOf("healthz"), most = LARGEST_REFUSAL))
                }
                withTimeoutOrNull(apart) { asked.join() }
            }
        }
        val failures = mutableListOf<Answer>()
        repeat(addresses.size) {
            val (address, answer) = answers.receive()
            if (answer is Answer.Ok || answer is Answer.Refused) {
                asking.cancel()
                return@coroutineScope Reached.At(address, answer)
            }
            failures += answer
        }
        // The most telling one.
        Reached.Nowhere(failures.find { it == Answer.WrongKey } ?: failures.find { it == Answer.Nonsense } ?: Answer.Unreachable)
    }

    /** Leaves every connection, as after a change of the network. From any thread. */
    fun close() {
        http.dispatcher.cancelAll()
        // TLS says goodbye on the network, which Android forbids on the main thread.
        http.dispatcher.executorService.execute { http.connectionPool.evictAll() }
    }

    private fun request(address: Address, path: List<String>, query: Map<String, String>, token: Token?): Request.Builder {
        // One that takes the first key it meets does not know yet whom it speaks to.
        require(token == null || !trust.takesFirst) { "no token for a key that nobody has confirmed" }
        val url = HttpUrl.Builder().scheme("https").host(address.host).port(address.port)
        path.forEach(url::addPathSegment)
        query.forEach { (key, value) -> url.addQueryParameter(key, value) }
        return Request.Builder().url(url.build()).header("Highraven-Protocol", PROTOCOL_VERSION).apply {
            if (token != null) header("Authorization", "Bearer ${token.text}")
        }
    }

    companion object {
        /**
         * For pairing with an address that says nothing of its key: it takes the first key that it
         * meets, keeps to it from then on, and refuses to send a token.
         */
        fun takingFirstKey() = PinnedClient(OneKey(null))

        private const val PROTOCOL_VERSION = "1"
        private val CONNECT_LIMIT = 10.seconds
        private val ANSWER_LIMIT = 20.seconds

        // The collector sends a comment every 25 s, so more silence than this is a dead connection.
        private val LONGEST_SILENCE = 40.seconds
        private const val LARGEST_ANSWER = 64L * 1024 * 1024
        const val LARGEST_REFUSAL = 16L * 1024
    }
}

/** Where a collector answered, with what its `/healthz` said if it was asked, or why it did nowhere. */
sealed interface Reached {
    data class At(val address: Address, val health: Answer?) : Reached
    data class Nowhere(val why: Answer) : Reached
}

private class JsonBody(json: JsonObject, private val once: Boolean) : RequestBody() {
    private val bytes = json.toString().encodeToByteArray()

    override fun contentType(): MediaType = "application/json".toMediaType()
    override fun contentLength() = bytes.size.toLong()
    override fun isOneShot() = once
    override fun writeTo(sink: BufferedSink) {
        sink.write(bytes)
    }
}

private fun answerOf(response: Response, most: Long): Answer {
    val source = response.body.source()
    if (source.request(most + 1)) return Answer.Nonsense
    val text = source.readUtf8()
    val json = jsonObjectOf(text)
    return when {
        !response.isSuccessful -> Answer.Refused(response.code, Refusal.fromJson(json ?: NoJson))
        text.isEmpty() -> Answer.Ok(NoJson)
        json == null -> Answer.Nonsense
        else -> Answer.Ok(json)
    }
}

private fun failureOf(error: IOException): Answer =
    if (generateSequence<Throwable>(error) { it.cause }.any { it is CertificateException }) Answer.WrongKey else Answer.Unreachable
