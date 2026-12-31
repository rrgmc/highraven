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
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.saveable.listSaver
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.saveable.rememberSaveableStateHolder
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalResources
import androidx.compose.ui.res.stringResource
import androidx.lifecycle.compose.LifecycleStartEffect
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.rangelreale.highraven.HighRaven
import com.rangelreale.highraven.OpenSession
import com.rangelreale.highraven.PairingState
import com.rangelreale.highraven.R
import com.rangelreale.highraven.Removal
import com.rangelreale.highraven.SessionTarget
import com.rangelreale.highraven.connection.Address
import com.rangelreale.highraven.connection.PairingTarget
import com.rangelreale.highraven.meaning.LinkKind
import com.rangelreale.highraven.meaning.PairingLink
import com.rangelreale.highraven.meaning.ReadLink
import com.rangelreale.highraven.meaning.Session
import com.rangelreale.highraven.meaning.SessionLayouts
import com.rangelreale.highraven.meaning.Views
import com.rangelreale.highraven.meaning.readPairingLink
import java.time.Instant
import kotlin.math.roundToInt
import kotlin.time.Duration.Companion.minutes
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.conflate
import kotlinx.coroutines.flow.filterNotNull
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/** What is over the board, if anything. */
private enum class Over { Nothing, Collectors, Pair, Scan, Network, Session, NoticeQuestion, Notices, AgentNotices, Layouts, Updates, Licenses }

/** Every screen, and the ways between them. */
@Composable
fun App(
    app: HighRaven,
    link: String?,
    onLinkTaken: () -> Unit,
    target: SessionTarget? = null,
    onTargetTaken: () -> Unit = {},
    isNoticesAsked: Boolean = false,
    onNoticesTaken: () -> Unit = {},
) {
    val context = LocalContext.current
    val resources = LocalResources.current
    val activity = LocalActivity.current
    val scope = rememberCoroutineScope()
    val messages = remember { SnackbarHostState() }
    val board by app.board.state.collectAsStateWithLifecycle()
    val collectors by app.collectors.state.collectAsStateWithLifecycle()
    val pairing by app.pairing.state.collectAsStateWithLifecycle()

    val views by app.views.state.collectAsStateWithLifecycle()
    val layouts by app.layouts.state.collectAsStateWithLifecycle()
    val details by app.session.state.collectAsStateWithLifecycle()
    val updates by app.updates.state.collectAsStateWithLifecycle()
    val textSize by app.textSize.percent.collectAsStateWithLifecycle()

    var over by rememberSaveable { mutableStateOf(Over.Nothing) }
    /** Where the page of the layouts leads back to: the form of a view opens it too. */
    var layoutsFrom by rememberSaveable { mutableStateOf(Over.Collectors) }
    val look = rememberLook()
    val types = remember(app) { viewTypesOf(app.board) }
    val behind = rememberSaveableStateHolder()
    var opened by rememberSaveable(stateSaver = TargetSaver) { mutableStateOf<SessionTarget?>(null) }
    fun targetOf(session: Session) = SessionTarget(session.id, board.collector?.fingerprint?.text)
    val links = remember(context) {
        LinkOpener(context, app.agentNotices, onOpened = { app.notices.opened(targetOf(it)) }) { link ->
            scope.launch { messages.showSnackbar(resources.getString(R.string.cannot_open, link)) }
        }
    }
    var offered by rememberSaveable { mutableStateOf<String?>(null) }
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
            // Not in this effect, which the taken link ends.
            ReadLink.OtherVersion -> scope.launch { messages.showSnackbar(resources.getString(R.string.scan_other_version)) }
            ReadLink.NotALink -> Unit
        }
    }

    LaunchedEffect(target) {
        if (target == null) return@LaunchedEffect
        onTargetTaken()
        app.pairing.close()
        // Back leads to the view where one was before.
        look.reset()
        opened = target
        over = Over.Session
        app.notices.opened(target)
    }
    LaunchedEffect(isNoticesAsked) {
        if (!isNoticesAsked) return@LaunchedEffect
        onNoticesTaken()
        app.pairing.close()
        over = Over.Notices
    }
    val shownTarget = opened.takeIf { over == Over.Session }
    LaunchedEffect(shownTarget) { if (shownTarget != null) app.session.open(shownTarget) else app.session.close() }
    LaunchedEffect(look) {
        // While one is written, only the newest of those that follow waits.
        snapshotFlow { look.view }.filterNotNull().conflate().collect { withContext(Dispatchers.IO) { app.lastView.set(it) } }
    }
    // After a while away it opens on the same view, without the session and the search.
    AfterAWhile {
        if (target == null && (over == Over.Nothing || over == Over.Session)) {
            look.reset()
            over = Over.Nothing
        }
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

    // Back from the board: the search first, then to the first view.
    val isElsewhere = look.view != null && look.view != views?.views?.firstOrNull()?.id
    BackHandler(enabled = over == Over.Nothing && (look.isSearching || isElsewhere)) {
        if (look.isSearching) look.search = null else look.showFirst()
    }
    // While the token is stored there is nothing to go back to.
    BackHandler(enabled = over != Over.Nothing) {
        when (over) {
            Over.Pair -> actions.close()
            Over.Scan -> over = Over.Pair
            Over.Notices, Over.AgentNotices, Over.Updates, Over.Licenses -> over = Over.Collectors
            Over.Layouts -> over = layoutsFrom
            else -> over = Over.Nothing
        }
    }

    val shellActions = ShellActions(
        onCollectors = { over = Over.Collectors },
        onPair = { over = Over.Pair },
        onScan = {
            over = Over.Pair
            openCamera()
        },
        onAllow = { over = Over.Network },
        onPause = { pauses ->
            scope.launch {
                val isStored = withContext(Dispatchers.IO) { app.pause.set(if (pauses) Instant.now() else null) }
                if (!isStored) messages.showSnackbar(resources.getString(R.string.pause_not_kept))
            }
        },
        onOpen = {
            val session = targetOf(it)
            opened = session
            over = Over.Session
            app.notices.opened(session)
        },
        onViews = { how ->
            scope.launch { if (!app.views.change(how)) messages.showSnackbar(resources.getString(R.string.view_not_kept)) }
        },
    )

    fun openLayouts(from: Over) {
        layoutsFrom = from
        over = Over.Layouts
    }
    val shownLayouts = remember(layouts) { ShownLayouts(layouts ?: SessionLayouts()) { openLayouts(Over.Nothing) } }

    ChangeMessages(board, app.marks, messages)

    when (over) {
        // The board is where it was when one comes back to it. By name, as the hash of an enum is
        // another one in each process, and what was saved would not be found again.
        Over.Nothing -> behind.SaveableStateProvider(Over.Nothing.name) {
            CompositionLocalProvider(LocalLinks provides links, LocalLayouts provides shownLayouts) {
                WithSessionMenu(board, app.marks, setLook = app.board::setLook) {
                    Shell(board, shellActions, messages, views.takeIf { layouts != null }, look, types, lastView = { app.lastView.id })
                }
            }
        }
        Over.Session -> opened?.let { session ->
            val other = collectors.all.find { it.fingerprint.text == session.collector }
            CompositionLocalProvider(LocalLinks provides links) {
                val shown = details?.takeIf { it.target == session } ?: OpenSession(session)
                WithSessionMenu(board, app.marks, shown.session, app.board::setLook) {
                    SessionScreen(
                        board,
                        shown,
                        other?.name,
                        SessionActions(
                            onBack = { over = Over.Nothing },
                            onLoadOlder = app.session::loadOlder,
                            onTryAgain = app.session::tryAgain,
                            onShowCollector = { if (other != null) scope.launch { app.collectors.show(other.fingerprint) } },
                        ),
                        banner = { board.collector?.let { LinkBanner(board, it.name, shellActions) } },
                        messages = messages,
                    )
                }
            }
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
            AgentNoticesLine(app.agentNotices) { over = Over.AgentNotices }
            MoreLine(stringResource(R.string.layouts), stringResource(R.string.layouts_about)) { openLayouts(Over.Collectors) }
            // The app's own resources have the system's size, whatever the activity's have.
            TextSizeRow(textSize, (app.resources.configuration.fontScale * 100).roundToInt()) { percent ->
                scope.launch(Dispatchers.IO) { app.textSize.set(percent) }
            }
            UpdatesLine(updates) { over = Over.Updates }
            MoreLine(stringResource(R.string.licenses), stringResource(R.string.licenses_about)) { over = Over.Licenses }
        }
        Over.NoticeQuestion -> NoticeQuestion(app.notices) { isRefused ->
            over = Over.Nothing
            if (isRefused) scope.launch { messages.showSnackbar(resources.getString(R.string.notices_later)) }
        }
        Over.Notices -> NoticesPage(app.notices, onBack = { over = Over.Collectors })
        Over.AgentNotices -> AgentNoticesPage(app.agentNotices, onBack = { over = Over.Collectors })
        // The preview has the looks of the pills that were chosen for the collector that shows.
        Over.Layouts -> CompositionLocalProvider(LocalPillLooks provides board.data.looks) {
            LayoutsScreen(
                shownLayouts.all,
                views ?: Views(),
                onChange = { how ->
                    scope.launch { if (!app.layouts.change(how)) messages.showSnackbar(resources.getString(R.string.layouts_not_kept)) }
                },
                onBack = { over = layoutsFrom },
                messages = messages,
            )
        }
        Over.Updates -> UpdatesPage(
            updates,
            onChange = app.updates::setOn,
            onCheck = app.updates::checkNow,
            onDownload = { links.open(LinkKind.Web, it.link) },
            onBack = { over = Over.Collectors },
            messages = messages,
        )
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
    // Over the board alone, so that it never comes between two steps of something.
    updates.release?.takeIf { updates.isNews && over == Over.Nothing }?.let { release ->
        UpdateNotice(
            release,
            updates.current,
            onDownload = {
                app.updates.dismiss()
                links.open(LinkKind.Web, release.link)
            },
            onLater = app.updates::dismiss,
        )
    }
    // Set by the system when it took the app away while it was on a screen of its own.
    LaunchedEffect(activity) { if (over == Over.Scan && !mayUseCamera()) over = Over.Pair }
}

private val TargetSaver = listSaver<SessionTarget?, String?>({ listOf(it?.sessionId, it?.collector) }) { (session, collector) ->
    session?.let { SessionTarget(it, collector) }
}

/** Does it when the app comes back after a while in which one has forgotten where one was. */
@Composable
private fun AfterAWhile(work: () -> Unit) {
    var leftAt by rememberSaveable { mutableLongStateOf(0) }
    val latest by rememberUpdatedState(work)
    LifecycleStartEffect(Unit) {
        if (leftAt != 0L && System.currentTimeMillis() - leftAt > A_WHILE.inWholeMilliseconds) latest()
        leftAt = 0
        onStopOrDispose { leftAt = System.currentTimeMillis() }
    }
}

private val A_WHILE = 10.minutes

private fun PairingLink.toTarget() = PairingTarget(hosts.map { Address(it, port) }, fingerprint, name)
