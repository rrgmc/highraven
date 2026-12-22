package com.rangelreale.highraven.ui

import android.Manifest
import android.content.pm.PackageManager
import androidx.activity.compose.BackHandler
import androidx.activity.compose.LocalActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.material3.SnackbarDuration
import androidx.compose.material3.SnackbarHostState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalResources
import androidx.compose.ui.res.stringResource
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.rangelreale.highraven.HighRaven
import com.rangelreale.highraven.PairingState
import com.rangelreale.highraven.R
import com.rangelreale.highraven.Removal
import com.rangelreale.highraven.connection.Address
import com.rangelreale.highraven.connection.PairingTarget
import com.rangelreale.highraven.meaning.PairingLink
import com.rangelreale.highraven.meaning.ReadLink
import com.rangelreale.highraven.meaning.readPairingLink
import com.rangelreale.highraven.notices.SessionToOpen
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch

/** What is over the board, if anything. */
private enum class Over { Nothing, Collectors, Pair, Scan, Network, NoticeQuestion, Notices, Licenses }

/** Every screen, and the ways between them. */
@Composable
fun App(app: HighRaven, link: String?, onLinkTaken: () -> Unit, tapped: SessionToOpen?, onTapTaken: () -> Unit) {
    val context = LocalContext.current
    val resources = LocalResources.current
    val activity = LocalActivity.current
    val scope = rememberCoroutineScope()
    val messages = remember { SnackbarHostState() }
    val board by app.board.state.collectAsStateWithLifecycle()
    val collectors by app.collectors.state.collectAsStateWithLifecycle()
    val pairing by app.pairing.state.collectAsStateWithLifecycle()

    var over by rememberSaveable { mutableStateOf(Over.Nothing) }
    var offered by rememberSaveable { mutableStateOf<String?>(null) }
    var taps by rememberSaveable { mutableIntStateOf(0) }
    var isCameraRefused by rememberSaveable { mutableStateOf(false) }

    fun mayUseCamera() = context.checkSelfPermission(Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED
    val askForCamera = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { isGranted ->
        isCameraRefused = !isGranted
        over = if (isGranted) Over.Scan else Over.Pair
    }
    fun openCamera() = if (mayUseCamera()) over = Over.Scan else askForCamera.launch(Manifest.permission.CAMERA)

    LaunchedEffect(link) {
        if (link == null) return@LaunchedEffect
        onLinkTaken()
        // Another app sent it, so it only offers. One that is no pairing link just opens the app.
        when (readPairingLink(link)) {
            is ReadLink.Read -> {
                app.pairing.close()
                offered = link
                over = Over.Pair
            }
            ReadLink.OtherVersion -> messages.showSnackbar(resources.getString(R.string.scan_other_version))
            ReadLink.NotALink -> Unit
        }
    }

    LaunchedEffect(tapped) {
        if (tapped == null) return@LaunchedEffect
        // It may have been removed meanwhile, and another app can send this too.
        val collectorsNow = app.collectors.state.first { it.isLoaded }
        if (collectorsNow[tapped.collector] != null) {
            if (collectorsNow.shown?.fingerprint != tapped.collector) app.collectors.show(tapped.collector)
            app.pairing.close()
            offered = null
            over = Over.Nothing
            taps++ // to Now, where Back leads from a session
            // Here the details of tapped.sessionId open, once there are any (V2, item 4).
        }
        onTapTaken() // last, as it ends this
    }

    val actions = object : PairActions {
        override fun scan() {
            offered = null
            openCamera()
        }

        override fun connect(target: PairingTarget) = app.pairing.start(target)
        override fun confirm() = app.pairing.confirm()
        override fun deny() = app.pairing.deny()

        override fun close() {
            // With a collector there is something to tell of, so this is the moment to ask.
            val mayAsk = pairing is PairingState.Paired && !app.notices.system.mayShow() && !app.notices.memory.wasOffered
            app.pairing.close()
            offered = null
            over = if (mayAsk) Over.NoticeQuestion else Over.Nothing
        }

        override fun again() {
            app.pairing.close()
            offered = null
        }
    }

    // While the token is stored there is nothing to go back to.
    BackHandler(enabled = over != Over.Nothing) {
        when (over) {
            Over.Pair -> actions.close()
            Over.Scan -> over = Over.Pair
            Over.Notices, Over.Licenses -> over = Over.Collectors
            else -> over = Over.Nothing
        }
    }

    when (over) {
        Over.Nothing -> key(taps) {
            Shell(
                board,
                ShellActions(
                    onCollectors = { over = Over.Collectors },
                    onPair = { over = Over.Pair },
                    onScan = {
                        over = Over.Pair
                        openCamera()
                    },
                    onAllow = { over = Over.Network },
                ),
                messages,
            )
        }
        Over.Collectors -> CollectorsScreen(
            collectors,
            onShow = { scope.launch { app.collectors.show(it.fingerprint) } },
            onRemove = { collector ->
                scope.launch {
                    val words = when (app.remove(collector.fingerprint).await()) {
                        Removal.Done -> return@launch
                        Removal.NotTold -> R.string.removed_not_told
                        Removal.NotStored -> R.string.not_removed
                    }
                    messages.showSnackbar(
                        resources.getString(words, collector.name),
                        withDismissAction = true,
                        duration = SnackbarDuration.Indefinite, // the only word of what is left to do
                    )
                }
            },
            onPair = { over = Over.Pair },
            onBack = { over = Over.Nothing },
            messages = messages,
        ) {
            NoticesLine(app.notices) { over = Over.Notices }
            MoreLine(stringResource(R.string.licenses), stringResource(R.string.licenses_about)) { over = Over.Licenses }
        }
        Over.NoticeQuestion -> NoticeQuestion(app.notices) { isRefused ->
            over = Over.Nothing
            if (isRefused) scope.launch { messages.showSnackbar(resources.getString(R.string.notices_later)) }
        }
        Over.Notices -> NoticesPage(app.notices, onBack = { over = Over.Collectors })
        Over.Licenses -> LicensesPage(onBack = { over = Over.Collectors })
        Over.Scan -> ScanScreen(
            onRead = {
                over = Over.Pair
                app.pairing.start(it.toTarget())
            },
            onBack = { over = Over.Pair },
        )
        Over.Network -> LocalNetworkGate(
            app.localNetwork,
            onAllowed = {
                over = Over.Nothing
                app.board.tryNow()
            },
            onCancel = { over = Over.Nothing },
        )
        Over.Pair -> {
            val waiting = pairing as? PairingState.NeedsPermission
            if (waiting != null) {
                LocalNetworkGate(app.localNetwork, { app.pairing.start(waiting.target) }, actions::again)
            } else {
                PairScreen(
                    pairing,
                    actions,
                    offered?.let { (readPairingLink(it) as? ReadLink.Read)?.link?.toTarget() },
                    isCameraRefused && !mayUseCamera(),
                    rememberOpenSettings(),
                )
            }
        }
    }
    // Set by the system when it took the app away while it was on a screen of its own.
    LaunchedEffect(activity) { if (over == Over.Scan && !mayUseCamera()) over = Over.Pair }
}

private fun PairingLink.toTarget() = PairingTarget(hosts.map { Address(it, port) }, fingerprint, name)
