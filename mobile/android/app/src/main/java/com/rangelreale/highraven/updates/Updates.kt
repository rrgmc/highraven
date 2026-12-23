package com.rangelreale.highraven.updates

import com.rangelreale.highraven.meaning.NoJson
import com.rangelreale.highraven.meaning.flagOrNull
import com.rangelreale.highraven.meaning.jsonObjectOf
import com.rangelreale.highraven.meaning.text
import com.rangelreale.highraven.meaning.time
import com.rangelreale.highraven.meaning.timeToText
import com.rangelreale.highraven.store.readWhole
import com.rangelreale.highraven.store.writeWhole
import java.io.File
import java.io.IOException
import java.time.Instant
import kotlin.time.Duration
import kotlin.time.Duration.Companion.seconds
import kotlin.time.toJavaDuration
import kotlinx.coroutines.CoroutineDispatcher
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import okhttp3.OkHttpClient
import okhttp3.Request

/** What came of a check that was asked for. */
enum class Answer { None, Asking, Latest, Failed }

data class UpdateState(
    /** The version that runs. */
    val current: String,
    /** The automatic checks. */
    val isOn: Boolean = true,
    /** The newest one that is known, when it is newer. */
    val release: Release? = null,
    /** Whether [release] was not told yet. */
    val isNews: Boolean = false,
    val answer: Answer = Answer.None,
)

/**
 * Whether a newer version of the app is out (docs/mobile.md, "Updates"). It only tells: the browser
 * downloads the APK. What it knows is in one file, also the last manifest, as the system ends the
 * app's process at any time.
 *
 * Everything here runs in [scope], which has one thread.
 */
class Updates(
    private val scope: CoroutineScope,
    private val file: File,
    current: String,
    private val now: () -> Instant = Instant::now,
    private val disk: CoroutineDispatcher = Dispatchers.IO,
    /** The text of the latest release's update.json. Throws an IOException. */
    private val fetch: suspend () -> String,
) {
    private var stored: JsonObject? = null
    private var isAsking = false
    private val told = MutableStateFlow(UpdateState(current))
    val state: StateFlow<UpdateState> = told.asStateFlow()

    /** Each time that the app is opened: asks when it is on and a day has passed. */
    fun appOpened() {
        scope.launch {
            load()
            // One that was built by hand has no version to compare.
            if (told.value.isOn && told.value.current != UNVERSIONED && isDue(stored().time(LAST_CHECK), now())) ask()
        }
    }

    /** Asks now, and says what came of it. */
    fun checkNow() {
        told.update { it.copy(answer = Answer.Asking) }
        scope.launch {
            load()
            ask()
        }
    }

    fun setOn(isOn: Boolean) {
        scope.launch {
            load()
            keep(ENABLED to JsonPrimitive(isOn))
        }
    }

    /** The user has seen the notice, whatever they chose. It does not come again for this version. */
    fun dismiss() {
        val version = told.value.release?.version ?: return
        told.update { it.copy(isNews = false) }
        scope.launch {
            load()
            keep(DISMISSED to JsonPrimitive(version))
        }
    }

    private fun stored(): JsonObject = stored ?: NoJson

    private suspend fun load() {
        if (stored != null) return
        val read = withContext(disk) { readWhole(file) }?.let(::jsonObjectOf) ?: NoJson
        if (stored != null) return // another one was faster
        stored = read
        tell()
    }

    private suspend fun ask() {
        if (isAsking) return
        isAsking = true
        try {
            // Before it, so that a phone without a network does not ask each time that it is opened.
            keep(LAST_CHECK to JsonPrimitive(timeToText(now())))
            val text = try {
                fetch()
            } catch (_: IOException) {
                null
            }
            val manifest = text?.let(Manifest::read)
            if (manifest != null) keep(MANIFEST to JsonPrimitive(text))
            told.update {
                when {
                    it.answer != Answer.Asking -> it
                    manifest == null -> it.copy(answer = Answer.Failed)
                    else -> it.copy(answer = if (it.release == null) Answer.Latest else Answer.None)
                }
            }
        } finally {
            isAsking = false
        }
    }

    private suspend fun keep(change: Pair<String, JsonElement>) {
        val changed = JsonObject(stored() + change)
        stored = changed
        tell()
        try {
            withContext(disk) { writeWhole(file, changed.toString()) }
        } catch (_: IOException) {
            // It lasts until the app ends, and then costs one more check or notice.
        }
    }

    private fun tell() {
        val json = stored()
        told.update {
            val release = Manifest.read(json.text(MANIFEST))?.newerThan(it.current)
            it.copy(
                isOn = json.flagOrNull(ENABLED) ?: true,
                release = release,
                isNews = release != null && release.version != json.text(DISMISSED),
            )
        }
    }

    companion object {
        /** What build.gradle.kts gives a build without -PappVersion. */
        const val UNVERSIONED = "0.0.0"

        private const val ENABLED = "enabled"
        private const val LAST_CHECK = "last_check"
        private const val DISMISSED = "dismissed_version"
        private const val MANIFEST = "manifest"
    }
}

/** GitHub leads to the newest release that is no prerelease. */
const val MANIFEST_LINK = "https://github.com/rrgmc/highraven/releases/latest/download/update.json"

private const val LARGEST = 1024L * 1024

/** Asks for a manifest, and sends nothing but the version of the app. */
class ManifestSource(
    private val version: String,
    private val link: String = MANIFEST_LINK,
    limit: Duration = 15.seconds,
) {
    // Made when it is first used, which is once a day.
    private val http by lazy { OkHttpClient.Builder().callTimeout(limit.toJavaDuration()).build() }

    suspend fun fetch(): String = withContext(Dispatchers.IO) {
        val request = Request.Builder().url(link).header("User-Agent", "highraven/$version").build()
        http.newCall(request).execute().use { response ->
            if (!response.isSuccessful) throw IOException("HTTP ${response.code}")
            val source = response.body.source()
            if (source.request(LARGEST + 1)) throw IOException("The manifest is too large")
            source.readUtf8()
        }
    }
}
