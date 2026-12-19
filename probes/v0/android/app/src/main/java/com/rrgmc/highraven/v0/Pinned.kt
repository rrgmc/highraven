package com.rrgmc.highraven.v0

import android.annotation.SuppressLint
import okhttp3.Call
import okhttp3.EventListener
import okhttp3.Handshake
import okhttp3.OkHttpClient
import okhttp3.Protocol
import okhttp3.Request
import java.io.IOException
import java.net.InetAddress
import java.net.InetSocketAddress
import java.net.Proxy
import java.security.MessageDigest
import java.security.cert.CertificateException
import java.security.cert.X509Certificate
import java.time.Duration
import javax.net.ssl.SSLContext
import javax.net.ssl.X509TrustManager

/** SHA-256 of the key's SubjectPublicKeyInfo, which is what `encoded` is. As src/secure/Fingerprint. */
fun fingerprintOf(certificate: X509Certificate): String =
    MessageDigest.getInstance("SHA-256").digest(certificate.publicKey.encoded)
        .joinToString("") { "%02x".format(it) }

/** Takes one key, whatever the certificate says about names and dates, and refuses in the handshake. */
@SuppressLint("CustomX509TrustManager")
class OneKey(private val fingerprint: String) : X509TrustManager {
    override fun checkServerTrusted(chain: Array<X509Certificate>, authType: String) {
        val found = fingerprintOf(chain.first())
        if (found != fingerprint) throw CertificateException("wrong key ${found.take(12)}…")
    }

    override fun checkClientTrusted(chain: Array<X509Certificate>, authType: String) =
        throw CertificateException("not a server")

    override fun getAcceptedIssuers(): Array<X509Certificate> = emptyArray()
}

/**
 * A client of its own for each fingerprint. They must not share an SSLContext: it keeps TLS sessions
 * by host and port, and a resumed one is not checked again.
 */
fun pinnedClient(fingerprint: String): OkHttpClient {
    val trust = OneKey(fingerprint)
    val context = SSLContext.getInstance("TLS").apply { init(null, arrayOf(trust), null) }
    return OkHttpClient.Builder()
        .sslSocketFactory(context.socketFactory, trust)
        .hostnameVerifier { _, _ -> true } // the key says who it is
        .protocols(listOf(Protocol.HTTP_1_1))
        .connectTimeout(Duration.ofSeconds(10))
        .readTimeout(Duration.ofSeconds(20))
        .retryOnConnectionFailure(false) // so that the log shows every failure
        .build()
}

fun requestTo(host: String, port: Int, path: String, token: String?): Request =
    Request.Builder().url("https://$host:$port$path")
        .header("Highraven-Protocol", "1")
        .apply { if (token != null) header("Authorization", "Bearer $token") }
        .build()

/** "SocketTimeoutException: … < ErrnoException: …": what the system said, down to the first cause. */
fun described(error: Throwable): String =
    generateSequence(error) { it.cause }.take(6).joinToString(" < ") {
        "${it.javaClass.simpleName}: ${it.message}"
    }

/** When each part of a request was done, in milliseconds since the call began. */
class Timing : EventListener() {
    private var begin = 0L
    private val parts = mutableListOf<String>()

    private fun note(what: String) {
        synchronized(parts) { parts += "$what ${(System.nanoTime() - begin) / 1_000_000}" }
    }

    override fun callStart(call: Call) {
        begin = System.nanoTime()
    }

    override fun dnsEnd(call: Call, domainName: String, inetAddressList: List<InetAddress>) = note("name")

    override fun secureConnectStart(call: Call) = note("tcp")

    override fun secureConnectEnd(call: Call, handshake: Handshake?) =
        note("tls (${handshake?.tlsVersion?.javaName})")

    override fun connectFailed(
        call: Call, inetSocketAddress: InetSocketAddress, proxy: Proxy, protocol: Protocol?, ioe: IOException,
    ) = note("failed at ${inetSocketAddress.address?.hostAddress}")

    override fun responseHeadersStart(call: Call) = note("first byte")

    override fun responseBodyEnd(call: Call, byteCount: Long) = note("last byte")

    override fun toString() = synchronized(parts) { parts.joinToString(", ") } + " ms"
}
