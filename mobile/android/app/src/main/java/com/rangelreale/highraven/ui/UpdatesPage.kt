package com.rangelreale.highraven.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.tooling.preview.Preview
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.updates.Answer
import com.rangelreale.highraven.updates.Release
import com.rangelreale.highraven.updates.UpdateState

/** The line that leads to [UpdatesPage]. It says when there is a newer version. */
@Composable
internal fun UpdatesLine(state: UpdateState, onOpen: () -> Unit) {
    val about = state.release?.let { stringResource(R.string.updates_available, it.version) }
        ?: stringResource(R.string.updates_have, state.current)
    MoreLine(stringResource(R.string.updates), about, onOpen)
}

@Composable
internal fun UpdatesPage(
    state: UpdateState,
    onChange: (isOn: Boolean) -> Unit,
    onCheck: () -> Unit,
    onDownload: (Release) -> Unit,
    onBack: () -> Unit,
    messages: SnackbarHostState = remember { SnackbarHostState() },
) = Page(stringResource(R.string.updates), onBack, messages) { modifier ->
    Reading(modifier) {
        Explanation(stringResource(R.string.updates_have, state.current))
        SwitchRow(stringResource(R.string.updates_check), state.isOn, onChange = onChange)
        Explanation(stringResource(R.string.updates_text))
        OutlinedButton(onClick = onCheck, enabled = state.answer != Answer.Asking) { Text(stringResource(R.string.updates_now)) }
        val answer = when (state.answer) {
            Answer.None -> null
            Answer.Asking -> R.string.updates_asking
            Answer.Latest -> R.string.updates_latest
            Answer.Failed -> R.string.updates_failed
        }
        if (answer != null) {
            Text(stringResource(answer), Modifier.semantics { liveRegion = LiveRegionMode.Polite })
        }
        state.release?.let { release ->
            Heading(stringResource(R.string.updates_available, release.version))
            Button(onClick = { onDownload(release) }) { Text(stringResource(R.string.updates_download)) }
            if (release.notes.isNotEmpty()) Text(release.notes)
        }
    }
}

/** Once for each version. */
@Composable
internal fun UpdateNotice(release: Release, current: String, onDownload: () -> Unit, onLater: () -> Unit) = AlertDialog(
    onDismissRequest = onLater,
    confirmButton = { TextButton(onClick = onDownload) { Text(stringResource(R.string.updates_download)) } },
    dismissButton = { TextButton(onClick = onLater) { Text(stringResource(R.string.updates_later)) } },
    title = { Text(stringResource(R.string.updates_available, release.version)) },
    text = {
        Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Text(stringResource(R.string.updates_have, current))
            if (release.notes.isNotEmpty()) Text(release.notes)
        }
    },
)

@Preview
@Composable
internal fun UpdatesPreview() {
    val release = Release("1.4.0", "Added\n\n• A list can show the machine first.", "https://example.com/app.apk")
    HighRavenTheme { UpdatesPage(UpdateState("1.3.0", release = release), {}, {}, {}, {}) }
}
