package com.rrgmc.highraven.v0

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.ServiceInfo
import android.net.ConnectivityManager
import android.net.Network
import android.net.Uri
import android.os.BatteryManager
import android.os.Build
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.os.PowerManager
import org.json.JSONObject
import java.time.Duration
import java.time.Instant

/** "83 %, 3412 mAh, unplugged, exemption: no": what a night costs is the difference of two. */
fun batteryNow(context: Context): String {
    val battery = context.getSystemService(BatteryManager::class.java)
    val power = context.getSystemService(PowerManager::class.java)
    return "${battery.getIntProperty(BatteryManager.BATTERY_PROPERTY_CAPACITY)} %, " +
        "${battery.getIntProperty(BatteryManager.BATTERY_PROPERTY_CHARGE_COUNTER) / 1000} mAh, " +
        (if (battery.isCharging) "charging" else "not charging") +
        ", exemption: ${if (power.isIgnoringBatteryOptimizations(context.packageName)) "yes" else "no"}" +
        ", deep sleep: ${if (power.isDeviceIdleMode) "yes" else "no"}"
}

/** A stream of notices alone, for as long as the system lets it. It holds no wake lock. */
class NoticeService : Service() {
    private var stream: Stream? = null
    private val handler = Handler(Looper.getMainLooper())
    private val notifications by lazy { getSystemService(NotificationManager::class.java) }
    private var network: Network? = null

    private val everyHour = object : Runnable {
        override fun run() {
            ProbeLog.add("service: battery ${batteryNow(this@NoticeService)}; ${stream?.summary()}")
            handler.postDelayed(this, 3_600_000)
        }
    }

    private val changes = object : BroadcastReceiver() {
        override fun onReceive(context: Context, intent: Intent) {
            ProbeLog.add("service: ${intent.action?.substringAfterLast('.')}, ${batteryNow(context)}")
        }
    }

    private val networks = object : ConnectivityManager.NetworkCallback() {
        override fun onAvailable(network: Network) {
            val isChange = this@NoticeService.network != null && this@NoticeService.network != network
            this@NoticeService.network = network
            ProbeLog.add("service: network now $network")
            if (isChange) stream?.connectAgain("the network changed")
        }

        override fun onLost(network: Network) = ProbeLog.add("service: network lost $network")

        override fun onBlockedStatusChanged(network: Network, blocked: Boolean) =
            ProbeLog.add("service: network ${if (blocked) "BLOCKED" else "not blocked"} by the system")
    }

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, id: Int): Int {
        ProbeLog.open(this)
        val preferences = getSharedPreferences("v0", MODE_PRIVATE)
        val type = preferences.getString("type", null) ?: TYPES.keys.first()
        val setup = preferences.getString("setup", null)?.let(Setup::parse)
        val host = preferences.getString("hostName", null)
        notifications.createNotificationChannel(
            NotificationChannel("running", "Running", NotificationManager.IMPORTANCE_LOW),
        )
        notifications.createNotificationChannel(
            NotificationChannel("notices", "Notices", NotificationManager.IMPORTANCE_LOW), // silent, for the night
        )
        try {
            startForeground(1, lasting("Started as $type"), TYPES.getValue(type))
        } catch (error: RuntimeException) { // each refusal is a class of its own
            ProbeLog.add("service: REFUSED as $type: ${described(error)}")
            stopSelf()
            return START_NOT_STICKY
        }
        if (setup == null || host == null || stream != null) return START_STICKY
        val from = if (intent == null) "the system" else intent.getStringExtra("from") ?: "the screen"
        ProbeLog.add("service: started as $type by $from, ${batteryNow(this)}")
        preferences.edit().putBoolean("service", true).apply()
        registerReceiver(changes, IntentFilter().apply {
            addAction(PowerManager.ACTION_DEVICE_IDLE_MODE_CHANGED)
            addAction(Intent.ACTION_POWER_CONNECTED)
            addAction(Intent.ACTION_POWER_DISCONNECTED)
        })
        getSystemService(ConnectivityManager::class.java).registerDefaultNetworkCallback(networks)
        handler.postDelayed(everyHour, 3_600_000)
        stream = Stream(
            "service", pinnedClient(setup.fingerprint), host, setup.port, setup.noticeToken,
            preferences.getString("notice", null),
        ) { event, data -> if (event == "notice") show(JSONObject(data)) }
        return START_STICKY
    }

    override fun onDestroy() {
        stream?.let {
            it.close()
            handler.removeCallbacks(everyHour)
            unregisterReceiver(changes)
            getSystemService(ConnectivityManager::class.java).unregisterNetworkCallback(networks)
            getSharedPreferences("v0", MODE_PRIVATE).edit().putBoolean("service", false).apply()
            ProbeLog.add("service: stopped, ${batteryNow(this)}")
        }
        super.onDestroy()
    }

    /** Android 15 and later stop some types after a time. */
    override fun onTimeout(startId: Int, type: Int) {
        ProbeLog.add("service: the system says that the time of type $type is up")
        stopSelf()
    }

    private fun show(notice: JSONObject) {
        val id = notice.getLong("id")
        val late = Duration.between(Instant.parse(notice.getString("time")), Instant.now()).toMillis()
        ProbeLog.add("service: NOTICE $id, $late ms after the collector made it, ${batteryNow(this)}")
        getSharedPreferences("v0", MODE_PRIVATE).edit().putString("notice", "$id").apply()
        val link = Intent(
            Intent.ACTION_VIEW, Uri.parse("highraven:session/" + notice.getString("session")),
            this, MainActivity::class.java,
        )
        notifications.notify(
            id.toInt() + 1000,
            Notification.Builder(this, "notices").setSmallIcon(android.R.drawable.stat_notify_chat)
                .setContentTitle(notice.optString("title")).setContentText(notice.optString("question"))
                .setAutoCancel(true)
                .setContentIntent(PendingIntent.getActivity(this, id.toInt(), link, PendingIntent.FLAG_IMMUTABLE))
                .build(),
        )
    }

    private fun lasting(text: String) = Notification.Builder(this, "running")
        .setSmallIcon(android.R.drawable.stat_notify_sync).setContentTitle("High Raven V0").setContentText(text)
        .setOngoing(true).build()

    companion object {
        val TYPES: Map<String, Int> = buildMap {
            if (Build.VERSION.SDK_INT >= 34) {
                put("specialUse", ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE)
                put("remoteMessaging", ServiceInfo.FOREGROUND_SERVICE_TYPE_REMOTE_MESSAGING)
            }
            put("connectedDevice", ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE)
        }
    }
}

/** After a restart of the phone, when the service ran before it. */
class StartWithPhone : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        if (intent.action != Intent.ACTION_BOOT_COMPLETED) return
        ProbeLog.open(context)
        val wasOn = context.getSharedPreferences("v0", Context.MODE_PRIVATE).getBoolean("service", false)
        ProbeLog.add("phone started, the service was ${if (wasOn) "on" else "off"}")
        if (wasOn)
            context.startForegroundService(
                Intent(context, NoticeService::class.java).putExtra("from", "the phone's start"),
            )
    }
}
