package com.rangelreale.highraven.ui

import android.app.Activity
import android.content.Intent
import android.provider.Settings
import androidx.activity.compose.LocalActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.selection.toggleable
import androidx.compose.material3.Button
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.RadioButton
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.pluralStringResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.tooling.preview.Preview
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.LifecycleResumeEffect
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.rangelreale.highraven.R
import com.rangelreale.highraven.notices.NoticeMemory
import com.rangelreale.highraven.notices.NoticePermission
import com.rangelreale.highraven.notices.Notices
import com.rangelreale.highraven.notices.SystemNotices
import kotlin.time.Duration
import kotlin.time.Duration.Companion.minutes

/** A line that leads to another page. */
@Composable
internal fun MoreLine(title: String, about: String, onOpen: () -> Unit) {
    Column(Modifier.fillMaxWidth().clickable(role = Role.Button, onClick = onOpen).padding(vertical = 12.dp)) {
        Text(title, style = MaterialTheme.typography.titleMedium)
        Text(about, color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodyMedium)
    }
}

@Composable
internal fun NoticesLine(notices: Notices, onOpen: () -> Unit) {
    val inBackground by notices.memory.inBackground.collectAsStateWithLifecycle()
    var mayShow by remember { mutableStateOf(notices.system.mayShow()) }
    LifecycleResumeEffect(notices) {
        mayShow = notices.system.mayShow()
        onPauseOrDispose { }
    }
    val about = when {
        !mayShow -> R.string.notices_blocked
        inBackground -> R.string.notices_always
        else -> R.string.notices_while_open
    }
    MoreLine(stringResource(R.string.notices), stringResource(about), onOpen)
}

/** The permission as it is now, also after a visit to the system's settings, and the question for it. */
private class NoticeGate(val permission: NoticePermission, val ask: () -> Unit)

@Composable
private fun rememberNoticeGate(activity: Activity, notices: Notices, onAnswer: (isAllowed: Boolean) -> Unit): NoticeGate {
    fun now() = notices.system.permission(activity, notices.memory.wasRefused)
    var permission by remember { mutableStateOf(now()) }
    val question = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { isAllowed ->
        notices.memory.wasRefused = !isAllowed
        permission = now()
        onAnswer(isAllowed)
    }
    LifecycleResumeEffect(notices) {
        permission = now()
        onPauseOrDispose { }
    }
    return NoticeGate(permission) { question.launch(SystemNotices.PERMISSION) }
}

/** Once, after the first pairing: why, before the system asks. */
@Composable
internal fun NoticeQuestion(notices: Notices, onDone: (isRefused: Boolean) -> Unit) {
    val activity = LocalActivity.current ?: return
    fun done(isRefused: Boolean) {
        notices.memory.wasOffered = true
        onDone(isRefused)
    }
    val gate = rememberNoticeGate(activity, notices) { isAllowed -> done(!isAllowed) }
    NoticeQuestionScreen(gate.ask, onLater = { done(true) })
}

@Composable
private fun NoticeQuestionScreen(onAsk: () -> Unit, onLater: () -> Unit) {
    Page(stringResource(R.string.notices), onLater) { modifier ->
        Reading(modifier) {
            Heading(stringResource(R.string.notices_ask_title))
            Explanation(stringResource(R.string.notices_ask_text))
            Button(onClick = onAsk) { Text(stringResource(R.string.notices_ask)) }
            TextButton(onClick = onLater) { Text(stringResource(R.string.not_now)) }
        }
    }
}

@Composable
internal fun NoticesPage(notices: Notices, onBack: () -> Unit) {
    val activity = LocalActivity.current ?: return
    val isOn by notices.memory.inBackground.collectAsStateWithLifecycle()
    val warnAfter by notices.memory.warnAfter.collectAsStateWithLifecycle()
    val watching by notices.watching.collectAsStateWithLifecycle()
    val paused by notices.pausedSince.collectAsStateWithLifecycle()
    var wantsBackground by remember { mutableStateOf(false) }
    val gate = rememberNoticeGate(activity, notices) { isAllowed ->
        // The service for notifications that nobody sees would only cost battery.
        if (isAllowed && wantsBackground) notices.setInBackground(true)
        wantsBackground = false
    }
    val toSystem = {
        activity.startActivity(
            Intent(Settings.ACTION_APP_NOTIFICATION_SETTINGS).putExtra(Settings.EXTRA_APP_PACKAGE, activity.packageName),
        )
    }
    NoticesScreen(
        gate.permission,
        isOn,
        doing = if (paused != null) stringResource(R.string.notices_paused) else watching?.let(notices.system::textOf),
        onAsk = if (gate.permission == NoticePermission.Refused) toSystem else gate.ask,
        onChange = { on ->
            when {
                !on -> notices.setInBackground(false)
                gate.permission == NoticePermission.Allowed -> notices.setInBackground(true)
                gate.permission == NoticePermission.Refused -> toSystem()
                else -> {
                    wantsBackground = true
                    gate.ask()
                }
            }
        },
        warnAfter,
        onWarnAfter = notices::setWarnAfter,
        onHide = {
            activity.startActivity(
                Intent(Settings.ACTION_CHANNEL_NOTIFICATION_SETTINGS)
                    .putExtra(Settings.EXTRA_APP_PACKAGE, activity.packageName)
                    .putExtra(Settings.EXTRA_CHANNEL_ID, SystemNotices.SERVICE),
            )
        },
        onSystem = toSystem,
        onBattery = rememberOpenSettings(),
        onBack,
    )
}

@Composable
private fun NoticesScreen(
    permission: NoticePermission,
    isOn: Boolean,
    /** What the service does. Null while it does not run. */
    doing: String?,
    onAsk: () -> Unit,
    onChange: (Boolean) -> Unit,
    warnAfter: Duration?,
    onWarnAfter: (Duration?) -> Unit,
    onHide: () -> Unit,
    onSystem: () -> Unit,
    onBattery: () -> Unit,
    onBack: () -> Unit,
) {
    Page(stringResource(R.string.notices), onBack) { modifier ->
        Reading(modifier) {
            if (permission != NoticePermission.Allowed) {
                val isRefused = permission == NoticePermission.Refused
                Text(stringResource(if (isRefused) R.string.notices_refused else R.string.notices_can_ask))
                Button(onClick = onAsk) {
                    Text(stringResource(if (isRefused) R.string.open_settings else R.string.notices_allow))
                }
                HorizontalDivider()
            }
            Explanation(stringResource(R.string.notices_text))
            Column {
                Row(
                    Modifier.fillMaxWidth().toggleable(isOn, role = Role.Switch, onValueChange = onChange).padding(vertical = 12.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Text(
                        stringResource(R.string.notices_background),
                        Modifier.weight(1f).padding(end = 16.dp),
                        style = MaterialTheme.typography.titleMedium,
                    )
                    Switch(isOn, onCheckedChange = null)
                }
                if (isOn) {
                    Text(
                        doing ?: stringResource(R.string.notices_not_running),
                        Modifier.semantics { liveRegion = LiveRegionMode.Polite },
                        style = MaterialTheme.typography.bodyMedium,
                    )
                }
            }
            Explanation(stringResource(R.string.notices_background_text))
            if (isOn) {
                WarningChoice(warnAfter, onWarnAfter)
                Column {
                    Explanation(stringResource(R.string.notices_hide_text))
                    TextButton(onClick = onHide) { Text(stringResource(R.string.notices_hide)) }
                }
            }
            Explanation(stringResource(R.string.notices_background_number))
            Explanation(stringResource(R.string.notices_background_limits))
            Explanation(stringResource(R.string.notices_background_away))
            Column {
                TextButton(onClick = onSystem) { Text(stringResource(R.string.notices_system)) }
                TextButton(onClick = onBattery) { Text(stringResource(R.string.notices_battery)) }
            }
        }
    }
}

/** When a lost connection is worth a notification. */
@Composable
private fun WarningChoice(chosen: Duration?, onChoose: (Duration?) -> Unit) {
    Column(Modifier.selectableGroup()) {
        Text(stringResource(R.string.notices_warn), style = MaterialTheme.typography.titleMedium)
        for (wait in NoticeMemory.WARNINGS + null) {
            Row(
                Modifier.fillMaxWidth().selectable(wait == chosen, role = Role.RadioButton) { onChoose(wait) }.padding(vertical = 8.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                RadioButton(wait == chosen, onClick = null, Modifier.padding(end = 16.dp))
                val minutes = wait?.inWholeMinutes?.toInt()
                Text(if (minutes == null) stringResource(R.string.notices_warn_never) else pluralStringResource(R.plurals.notices_warn_after, minutes, minutes))
            }
        }
    }
}

@Preview
@Composable
internal fun NoticeQuestionPreview() {
    HighRavenTheme { NoticeQuestionScreen({}, {}) }
}

@Preview
@Composable
internal fun NoticesPreview() {
    HighRavenTheme { NoticesScreen(NoticePermission.Allowed, true, "Connected to Home", {}, {}, 15.minutes, {}, {}, {}, {}, {}) }
}

@Preview
@Composable
internal fun NoticesRefusedPreview() {
    HighRavenTheme { NoticesScreen(NoticePermission.Refused, false, null, {}, {}, 15.minutes, {}, {}, {}, {}, {}) }
}
