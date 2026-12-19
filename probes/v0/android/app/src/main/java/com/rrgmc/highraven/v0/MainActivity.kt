package com.rrgmc.highraven.v0

import android.Manifest
import android.app.Activity
import android.content.ActivityNotFoundException
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Intent
import android.content.pm.PackageManager
import android.net.ConnectivityManager
import android.net.LinkProperties
import android.net.Network
import android.net.NetworkCapabilities
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Process
import android.os.SystemClock
import android.provider.Settings
import android.view.Choreographer
import android.view.View
import android.view.ViewGroup.LayoutParams.MATCH_PARENT
import android.view.ViewGroup.LayoutParams.WRAP_CONTENT
import android.view.WindowManager
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.CheckBox
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ListView
import android.widget.ScrollView
import android.widget.Spinner
import android.widget.TextView
import okhttp3.OkHttpClient
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.io.IOException
import java.util.concurrent.Executors
import java.util.zip.GZIPOutputStream

/** Android 16 can restrict an app for a test, and goes by the other permission. */
private val LOCAL_NETWORK =
    if (Build.VERSION.SDK_INT >= 37) "android.permission.ACCESS_LOCAL_NETWORK"
    else "android.permission.NEARBY_WIFI_DEVICES"

/** One plain screen: buttons, the sessions and a log. It answers questions, and is no start of an app. */
class MainActivity : Activity() {
    private val work = Executors.newSingleThreadExecutor()
    private val preferences by lazy { getSharedPreferences("v0", MODE_PRIVATE) }
    private val connectivity by lazy { getSystemService(ConnectivityManager::class.java) }

    private lateinit var setupText: EditText
    private lateinit var hosts: Spinner
    private lateinit var atStart: CheckBox
    private lateinit var keepInBackground: CheckBox
    private lateinit var streamButton: Button
    private lateinit var serviceType: Spinner
    private lateinit var sessions: ListView
    private lateinit var logText: TextView
    private lateinit var logScroll: ScrollView

    private var setup: Setup? = null
    private var client: OkHttpClient? = null
    private var stream: Stream? = null
    private var leftAt = 0L

    override fun onCreate(state: Bundle?) {
        super.onCreate(state)
        ProbeLog.open(this)
        buildScreen()
        ProbeLog.listener = { line -> runOnUiThread { show(line) } }
        log("--- started on Android ${Build.VERSION.RELEASE} (API ${Build.VERSION.SDK_INT}), " +
            "${Build.MANUFACTURER} ${Build.MODEL}, target ${applicationInfo.targetSdkVersion}")
        logPermission()
        preferences.getString("setup", null)?.let(::useSetup)
        watchNetwork()
        if (atStart.isChecked && setup != null && intent.data == null)
            openAndMeasure(Process.getStartElapsedRealtime(), "process start")
        take(intent)
    }

    override fun onDestroy() {
        ProbeLog.listener = null
        stopStream()
        super.onDestroy()
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        take(intent)
    }

    override fun onStart() {
        super.onStart()
        if (leftAt == 0L) return
        val away = (SystemClock.elapsedRealtime() - leftAt) / 1000
        val stream = stream
        log("screen: back after $away s" + (stream?.secondsSinceHeard()?.let { ", stream last heard $it s ago" } ?: ""))
        if (stream == null && streamWasOpen) startStream()
        else if (stream != null && (stream.secondsSinceHeard() ?: 0) > 30) stream.connectAgain("it was silent too long")
    }

    private var streamWasOpen = false

    override fun onStop() {
        super.onStop()
        leftAt = SystemClock.elapsedRealtime()
        streamWasOpen = stream != null
        log("screen: left")
        if (!keepInBackground.isChecked) stopStream()
    }

    // --- 1: the key --------------------------------------------------------------------------------

    private fun checkKey(all: Boolean) = withSetup { setup ->
        val chosen = if (all) setup.hosts else listOf(setup.hosts[hosts.selectedItemPosition])
        work.execute {
            for ((label, host) in chosen) {
                log("key check: $label")
                val collector = pinnedClient(setup.fingerprint)
                val impostor = pinnedClient(setup.impostorFingerprint)
                val new = setup.impostorPort
                val old = new + 1
                fun refusals(when_: String) {
                    ask(collector, setup, host, new, "  impostor, TLS 1.3$when_", wanted = false)
                    ask(collector, setup, host, old, "  impostor, TLS 1.2$when_", wanted = false)
                }
                ask(collector, setup, host, setup.port, "  collector", wanted = true)
                refusals("")
                // The impostor with its own fingerprint: it must log these two requests, or its
                // silence about the others proves nothing.
                ask(impostor, setup, host, new, "  control, TLS 1.3", wanted = true)
                ask(impostor, setup, host, old, "  control, TLS 1.2", wanted = true)
                // TLS may take up an earlier session, and then nobody looks at the key.
                refusals(", again")
            }
            log("key check: done")
        }
    }

    private fun ask(client: OkHttpClient, setup: Setup, host: String, port: Int, what: String, wanted: Boolean) {
        val timing = Timing()
        val result = try {
            client.newBuilder().eventListener(timing).build()
                .newCall(requestTo(host, port, "/healthz", setup.token)).execute().use { answer ->
                    "status ${answer.code}, ${answer.handshake?.tlsVersion?.javaName}, " +
                        answer.body.string().take(60) to true
                }
        } catch (error: IOException) {
            described(error) to false
        }
        // A refusal counts only when it is about the key: a collector that is off says nothing.
        val isRight = if (wanted) result.second else !result.second && "wrong key" in result.first
        log("$what: ${if (isRight) "ok" else "NOT AS WANTED"}: ${result.first} ($timing)")
    }

    // --- 2: the local network ------------------------------------------------------------------------

    private fun logPermission() {
        val granted = checkSelfPermission(LOCAL_NETWORK) == PackageManager.PERMISSION_GRANTED
        log("permission: ${LOCAL_NETWORK.substringAfterLast('.')} ${if (granted) "granted" else "not granted"}, " +
            "explain first: ${shouldShowRequestPermissionRationale(LOCAL_NETWORK)}")
    }

    private fun askPermission() {
        logPermission()
        log("permission: asking")
        requestPermissions(arrayOf(LOCAL_NETWORK), 1)
    }

    override fun onRequestPermissionsResult(code: Int, names: Array<out String>, results: IntArray) {
        super.onRequestPermissionsResult(code, names, results)
        log("permission: answered ${results.joinToString { if (it == PackageManager.PERMISSION_GRANTED) "yes" else "no" }}")
        logPermission()
    }

    private fun openSettings() = startActivity(
        Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.fromParts("package", packageName, null)),
    )

    // --- 3: the live stream --------------------------------------------------------------------------

    private fun startStream() = withSetup { setup ->
        if (stream != null) return@withSetup
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        streamButton.text = "Stop stream"
        val host = host(setup)
        stream = Stream("stream", client!!, host, setup.port, setup.token) { event, _ ->
            if (event == "reset") loadSessions(setup, host, null, "")
        }
    }

    private fun stopStream() {
        stream?.close()
        stream = null
        streamButton.text = "Start stream"
        window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
    }

    private fun watchNetwork() {
        connectivity.registerDefaultNetworkCallback(object : ConnectivityManager.NetworkCallback() {
            private var last: Network? = null

            override fun onCapabilitiesChanged(network: Network, can: NetworkCapabilities) {
                if (network == last) return
                val isFirst = last == null && !lost
                last = network
                val kinds = mapOf(
                    NetworkCapabilities.TRANSPORT_WIFI to "Wi-Fi",
                    NetworkCapabilities.TRANSPORT_CELLULAR to "mobile",
                    NetworkCapabilities.TRANSPORT_ETHERNET to "cable",
                    NetworkCapabilities.TRANSPORT_VPN to "VPN",
                ).filterKeys(can::hasTransport).values
                log("network: now $network, ${kinds.joinToString(" + ")}")
                client?.connectionPool?.evictAll()
                if (!isFirst) stream?.connectAgain("the network changed")
            }

            private var lost = false

            override fun onLost(network: Network) {
                log("network: lost $network")
                last = null
                lost = true
            }

            override fun onLinkPropertiesChanged(network: Network, properties: LinkProperties) = Unit
        })
    }

    // --- 5: the time from opening --------------------------------------------------------------------

    /** As the design has it: the stream first, and its reset loads the sessions. */
    private fun openAndMeasure(begin: Long, from: String) = withSetup { setup ->
        log("opening: measured from $from, screen made after ${SystemClock.elapsedRealtime() - begin} ms")
        stopStream()
        client = pinnedClient(setup.fingerprint) // no connection left over
        val host = host(setup)
        var isFirst = true
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        streamButton.text = "Stop stream"
        stream = Stream("stream", client!!, host, setup.port, setup.token) { event, _ ->
            if (event == "reset") {
                if (isFirst) log("opening: reset after ${SystemClock.elapsedRealtime() - begin} ms")
                loadSessions(setup, host, begin.takeIf { isFirst }, from)
                isFirst = false
            }
        }
    }

    private fun loadSessions(setup: Setup, host: String, begin: Long?, from: String) {
        val timing = Timing()
        val bytes = try {
            // OkHttp asks for gzip by itself. The collector does not compress, and the log shows it.
            client!!.newBuilder().eventListener(timing).build()
                .newCall(requestTo(host, setup.port, "/sessions", setup.token)).execute().use { answer ->
                    if (answer.code != 200) return log("sessions: status ${answer.code}")
                    log("sessions: encoding ${answer.networkResponse?.header("Content-Encoding") ?: "none"}")
                    answer.body.bytes()
                }
        } catch (error: IOException) {
            return log("sessions: ${described(error)}")
        }
        val parsing = SystemClock.elapsedRealtime()
        val array = JSONObject(String(bytes)).getJSONArray("sessions")
        val rows = List(array.length()) { i ->
            val session = array.getJSONObject(i)
            "${session.optString("state")}  ${session.optString("title")}\n${session.optString("summary")}"
        }
        val parsed = SystemClock.elapsedRealtime() - parsing
        val packed = ByteArrayOutputStream().also { out -> GZIPOutputStream(out).use { it.write(bytes) } }.size()
        runOnUiThread {
            sessions.adapter = ArrayAdapter(this, android.R.layout.simple_list_item_1, rows)
            Choreographer.getInstance().postFrameCallback {
                // The next frame begins once this one is drawn.
                Choreographer.getInstance().postFrameCallback {
                    log("sessions: ${rows.size} in ${bytes.size} bytes ($packed with gzip), " +
                        "read in $parsed ms, request: $timing")
                    if (begin != null)
                        log("opening: LIST SHOWN ${SystemClock.elapsedRealtime() - begin} ms after $from")
                }
            }
        }
    }

    // --- 4: the notices while the app is closed --------------------------------------------------------

    private fun startNotices() = withSetup { setup ->
        if (checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED &&
            Build.VERSION.SDK_INT >= 33
        ) {
            requestPermissions(arrayOf(Manifest.permission.POST_NOTIFICATIONS), 2)
            return@withSetup log("service: allow the notifications, then start it again")
        }
        preferences.edit().putString("type", serviceType.selectedItem as String).putString("hostName", host(setup)).apply()
        startForegroundService(Intent(this, NoticeService::class.java))
    }

    private fun askBattery() {
        log("battery: ${batteryNow(this)}")
        startActivity(Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS, Uri.fromParts("package", packageName, null)))
    }

    // --- 6: a session's own app ------------------------------------------------------------------------

    /** Opens the address of a session with Remote Control on. The ID is the user's own: never logged. */
    private fun openInClaude(text: String) {
        val id = text.trim().substringAfterLast('/')
        if (id.isEmpty() || !id.all { it.isLetterOrDigit() || it == '_' || it == '-' })
            return log("claude: type the session's ID, or paste its address")
        val link = Intent(Intent.ACTION_VIEW, Uri.parse("https://claude.ai/code/$id")).addCategory(Intent.CATEGORY_BROWSABLE)
        val installed = try {
            packageManager.getPackageInfo("com.anthropic.claude", 0).versionName
        } catch (_: PackageManager.NameNotFoundException) {
            "not installed"
        }
        log("claude: the app is $installed")
        // Only an app that takes the address for itself. Without one the system says so, and then the
        // browser gets it, as with a plain open.
        try {
            startActivity(Intent(link).addFlags(Intent.FLAG_ACTIVITY_REQUIRE_NON_BROWSER))
            log("claude: OPENED IN AN APP")
        } catch (_: ActivityNotFoundException) {
            startActivity(link)
            log("claude: no app takes the address, OPENED IN THE BROWSER")
        }
    }

    // --- links -------------------------------------------------------------------------------------

    private fun take(intent: Intent) {
        val link = intent.dataString ?: return
        setIntent(Intent())
        if (":setup?" in link) {
            log("link: a setup line")
            return saveSetup(link)
        }
        log("link: OPENED WITH $link")
        val id = link.removePrefix("highraven:session/")
        if (id == link) return
        withSetup { setup ->
            val host = host(setup)
            work.execute {
                try {
                    client!!.newCall(requestTo(host, setup.port, "/sessions/${Uri.encode(id)}", setup.token))
                        .execute().use { answer ->
                            val title = JSONObject(answer.body.string()).optString("title")
                            log("link: status ${answer.code}, the session is \"$title\"")
                        }
                } catch (error: IOException) {
                    log("link: ${described(error)}")
                }
            }
        }
    }

    // --- the screen -----------------------------------------------------------------------------------

    private fun saveSetup(line: String) {
        if (!useSetup(line)) return log("setup: this is not a setup line")
        preferences.edit().putString("setup", line.trim()).apply()
        log("setup: saved, with ${setup!!.hosts.joinToString { it.first }}")
    }

    private fun useSetup(line: String): Boolean {
        val read = Setup.parse(line) ?: return false
        stopStream()
        setup = read
        client = pinnedClient(read.fingerprint)
        hosts.adapter = ArrayAdapter(
            this, android.R.layout.simple_spinner_dropdown_item, read.hosts.map { "${it.first}: ${it.second}" },
        )
        hosts.setSelection(preferences.getInt("host", 0).coerceIn(read.hosts.indices))
        setupText.setText("")
        return true
    }

    private fun host(setup: Setup) = setup.hosts[hosts.selectedItemPosition.coerceAtLeast(0)].second

    private fun withSetup(block: (Setup) -> Unit) {
        val setup = setup ?: return log("setup: paste the setup line first")
        preferences.edit().putInt("host", hosts.selectedItemPosition).apply()
        block(setup)
    }

    private fun shareLog() = startActivity(
        Intent.createChooser(
            Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, ProbeLog.text()), null,
        ),
    )

    private fun copyLog() = getSystemService(ClipboardManager::class.java)
        .setPrimaryClip(ClipData.newPlainText("log", ProbeLog.text()))

    private fun log(text: String) = ProbeLog.add(text)

    private fun show(line: String) {
        logText.append(line)
        logScroll.post { logScroll.fullScroll(View.FOCUS_DOWN) }
    }

    private fun buildScreen() {
        fun button(text: String, action: () -> Unit) = Button(this).apply {
            this.text = text
            isAllCaps = false
            setOnClickListener { action() }
        }

        fun check(text: String, key: String, byDefault: Boolean) = CheckBox(this).apply {
            this.text = text
            isChecked = preferences.getBoolean(key, byDefault)
            setOnCheckedChangeListener { _, on -> preferences.edit().putBoolean(key, on).apply() }
        }

        fun row(vararg views: View) = LinearLayout(this).apply {
            for (view in views) addView(view, LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f))
        }

        setupText = EditText(this).apply {
            hint = "Setup line"
            maxLines = 2
        }
        hosts = Spinner(this)
        atStart = check("Measure at start", "atStart", false)
        keepInBackground = check("Keep stream in background", "keep", true)
        streamButton = button("Start stream") { if (stream == null) startStream() else stopStream() }
        serviceType = Spinner(this).apply {
            adapter = ArrayAdapter(
                this@MainActivity, android.R.layout.simple_spinner_dropdown_item, NoticeService.TYPES.keys.toList(),
            )
        }
        sessions = ListView(this)
        logText = TextView(this).apply {
            textSize = 11f
            setTextIsSelectable(true)
        }
        logScroll = ScrollView(this).apply { addView(logText) }
        // The end of what earlier runs wrote.
        logText.text = ProbeLog.text().takeLast(20_000)

        setContentView(LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setOnApplyWindowInsetsListener { view, insets ->
                val bars = insets.getInsets(android.view.WindowInsets.Type.systemBars())
                view.setPadding(bars.left, bars.top, bars.right, bars.bottom)
                insets
            }
            addView(row(setupText, button("Save setup") { saveSetup(setupText.text.toString()) }))
            addView(hosts)
            addView(row(button("1 Key check") { checkKey(false) }, button("1 Key check, all") { checkKey(true) }))
            addView(row(button("2 Ask permission", ::askPermission), button("2 App settings", ::openSettings)))
            addView(row(streamButton, keepInBackground))
            addView(row(
                serviceType,
                button("4 Start service") { startNotices() },
                button("4 Stop service") { stopService(Intent(this@MainActivity, NoticeService::class.java)) },
                button("4 Battery") { askBattery() },
            ))
            addView(row(
                button("5 Measure opening") { openAndMeasure(SystemClock.elapsedRealtime(), "the tap") }, atStart,
            ))
            addView(row(
                button("Share log", ::shareLog), button("Copy log", ::copyLog),
                button("Clear log") {
                    ProbeLog.clear()
                    logText.text = ""
                },
            ))
            val claudeId = EditText(this@MainActivity).apply {
                hint = "Remote Control ID or address"
                maxLines = 1
            }
            addView(row(claudeId, button("6 Open in Claude") { openInClaude(claudeId.text.toString()) }))
            addView(sessions, LinearLayout.LayoutParams(MATCH_PARENT, 0, 1f))
            addView(logScroll, LinearLayout.LayoutParams(MATCH_PARENT, 0, 2f))
        })
    }
}
