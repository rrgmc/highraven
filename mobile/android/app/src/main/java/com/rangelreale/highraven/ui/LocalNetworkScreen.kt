package com.rangelreale.highraven.ui

import androidx.activity.compose.LocalActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.material3.Button
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.tooling.preview.Preview
import androidx.lifecycle.compose.LifecycleResumeEffect
import com.rangelreale.highraven.R
import com.rangelreale.highraven.system.LocalNetwork
import com.rangelreale.highraven.system.LocalNetworkState

/** Leads to the permission for the local network, and leaves by itself once there is one. */
@Composable
internal fun LocalNetworkGate(network: LocalNetwork, onAllowed: () -> Unit, onCancel: () -> Unit) {
    val activity = LocalActivity.current ?: return
    var state by remember { mutableStateOf(network.state(activity)) }
    val look = {
        state = network.state(activity)
        if (state == LocalNetworkState.Allowed) onAllowed()
    }
    val question = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { isGranted ->
        network.answered(isGranted)
        look()
    }
    // Also after a visit to the system's settings.
    LifecycleResumeEffect(network) {
        look()
        onPauseOrDispose { }
    }
    LocalNetworkScreen(state, { question.launch(LocalNetwork.PERMISSION) }, rememberOpenSettings(), onCancel)
}

@Composable
internal fun LocalNetworkScreen(state: LocalNetworkState, onAsk: () -> Unit, onSettings: () -> Unit, onCancel: () -> Unit) {
    val isRefused = state == LocalNetworkState.Refused
    Page(stringResource(R.string.network_title), onCancel) { modifier ->
        Reading(modifier) {
            Heading(stringResource(R.string.network_heading))
            Explanation(stringResource(R.string.network_why))
            Explanation(stringResource(if (isRefused) R.string.network_refused else R.string.network_question))
            if (isRefused) {
                Button(onClick = onSettings) { Text(stringResource(R.string.open_settings)) }
            } else {
                Button(onClick = onAsk) { Text(stringResource(R.string.network_ask)) }
            }
            TextButton(onClick = onCancel) { Text(stringResource(R.string.not_now)) }
        }
    }
}

@Preview
@Composable
internal fun LocalNetworkAskPreview() {
    HighRavenTheme { LocalNetworkScreen(LocalNetworkState.CanAsk, {}, {}, {}) }
}

@Preview
@Composable
internal fun LocalNetworkRefusedPreview() {
    HighRavenTheme { LocalNetworkScreen(LocalNetworkState.Refused, {}, {}, {}) }
}
