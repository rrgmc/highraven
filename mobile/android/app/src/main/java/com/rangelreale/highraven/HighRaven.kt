package com.rangelreale.highraven

import android.app.Application
import android.os.Build
import android.provider.Settings
import androidx.lifecycle.DefaultLifecycleObserver
import androidx.lifecycle.LifecycleOwner
import androidx.lifecycle.ProcessLifecycleOwner
import com.rangelreale.highraven.connection.PinnedClient
import com.rangelreale.highraven.connection.removeThisDevice
import com.rangelreale.highraven.live.LiveBoard
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.notices.Notices
import com.rangelreale.highraven.store.CollectorList
import com.rangelreale.highraven.store.KeystoreKeys
import com.rangelreale.highraven.store.LastCopies
import com.rangelreale.highraven.store.LastView
import com.rangelreale.highraven.store.LayoutList
import com.rangelreale.highraven.store.Pause
import com.rangelreale.highraven.store.TextSize
import com.rangelreale.highraven.store.TokenSeal
import com.rangelreale.highraven.store.ViewList
import com.rangelreale.highraven.system.AgentNotices
import com.rangelreale.highraven.system.LocalNetwork
import com.rangelreale.highraven.system.hasNetwork
import com.rangelreale.highraven.system.networkChanges
import com.rangelreale.highraven.updates.ManifestSource
import com.rangelreale.highraven.updates.Updates
import java.io.IOException
import kotlin.time.Duration.Companion.seconds
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Deferred
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.MainScope
import kotlinx.coroutines.async
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/** What came of removing a collector. */
enum class Removal {
    Done,

    /** It is gone here, but the collector could not be told and still lists this device. */
    NotTold,

    /** The disk took no change, so it is still here. */
    NotStored,
}

/** The parts that live as long as the app's process, whatever screen shows. */
class HighRaven : Application() {
    private val scope: CoroutineScope = MainScope()

    lateinit var collectors: CollectorList
        private set
    lateinit var board: LiveBoard
        private set
    lateinit var pairing: PairingDesk
        private set
    lateinit var localNetwork: LocalNetwork
        private set
    lateinit var notices: Notices
        private set
    lateinit var agentNotices: AgentNotices
        private set
    lateinit var views: ViewList
        private set
    lateinit var lastView: LastView
        private set
    lateinit var layouts: LayoutList
        private set
    lateinit var updates: Updates
        private set
    lateinit var session: SessionDesk
        private set
    lateinit var marks: SessionMarks
        private set
    lateinit var pause: Pause
        private set
    lateinit var textSize: TextSize
        private set
    private lateinit var copies: LastCopies

    override fun onCreate() {
        super.onCreate()
        // The system leaves this folder out of every backup, whatever the manifest says.
        val folder = noBackupFilesDir
        // At once, as the activity needs it before it is made. It is one short line.
        textSize = TextSize(folder.resolve("textsize.json")).apply { load() }
        localNetwork = LocalNetwork(this)
        collectors = CollectorList(folder.resolve("collectors.json"), TokenSeal(KeystoreKeys()))
        copies = LastCopies(folder.resolve("copies")) { collectors.state.value.mayKeep(it) }
        pause = Pause(folder.resolve("pause.json"))
        board = LiveBoard(scope, collectors, copies, networkChanges(this), localNetwork::mayReach, pausedSince = pause.since)
        pairing = PairingDesk(scope, collectors, localNetwork::mayReach, ::deviceName)
        notices = Notices(
            this, scope, folder.resolve("notices.json"), collectors, board, networkChanges(this), { hasNetwork(this) }, localNetwork::mayReach,
            pause.since,
        )
        notices.follow()
        agentNotices = AgentNotices(this)
        views = ViewList(
            folder.resolve("views.json"),
            listOf(
                ViewList.nowView(getString(R.string.view_now)),
                ViewList.byProjectView(getString(R.string.view_by_project)),
                ViewList.activityView(getString(R.string.type_activity)),
            ),
        )
        lastView = LastView(folder.resolve("look.json"))
        layouts = LayoutList(folder.resolve("layouts.json"))
        val version = packageManager.getPackageInfo(packageName, 0).versionName ?: Updates.UNVERSIONED
        updates = Updates(scope, folder.resolve("updates.json"), version, fetch = ManifestSource(version)::fetch)
        session = SessionDesk(scope, board)
        marks = SessionMarks(scope, board, session::tryAgain)
        // It is there since the first pairing.
        val wasUsed = folder.resolve("collectors.json").exists()
        scope.launch {
            withContext(Dispatchers.IO) { lastView.load() }
            layouts.load()
            views.load(wasUsed)
        }
        scope.launch {
            withContext(Dispatchers.IO) { pause.load() }
            collectors.load()
            withContext(Dispatchers.IO) { copies.sweep() }
        }
        ProcessLifecycleOwner.get().lifecycle.addObserver(
            object : DefaultLifecycleObserver {
                override fun onStart(owner: LifecycleOwner) {
                    show(true)
                    scope.launch {
                        collectors.state.first { it.isLoaded } // and with it the pause
                        if (pause.since.value == null) updates.appOpened()
                    }
                }

                // The system ends the connections of an app some seconds after one leaves it.
                override fun onStop(owner: LifecycleOwner) = show(false)

                private fun show(isOpen: Boolean) {
                    board.setLookedAt(isOpen)
                    notices.setOpen(isOpen)
                    agentNotices.setOpen(isOpen)
                }
            },
        )
    }

    /**
     * Forgets a collector, its token and its sessions at once, whether or not it answers, and then
     * tells it. It goes on when the screen that asked for it is gone.
     */
    fun remove(fingerprint: Fingerprint): Deferred<Removal> = scope.async {
        val collector = collectors.state.value[fingerprint] ?: return@async Removal.Done
        try {
            collectors.remove(fingerprint)
        } catch (_: IOException) {
            return@async Removal.NotStored
        }
        withContext(Dispatchers.IO) { copies.sweep() }
        val token = collector.token
        if (collector.ended != null) return@async Removal.Done
        if (token == null) return@async Removal.NotTold
        val client = PinnedClient(fingerprint)
        val isTold = withContext(Dispatchers.Default) {
            try {
                collector.addresses.any { client.removeThisDevice(it, token, 5.seconds) }
            } finally {
                client.close()
            }
        }
        if (isTold) Removal.Done else Removal.NotTold
    }

    /** What the collector's user sees beside the number, and in the list later. */
    private fun deviceName(): String =
        Settings.Global.getString(contentResolver, Settings.Global.DEVICE_NAME)?.takeIf { it.isNotBlank() } ?: Build.MODEL
}
