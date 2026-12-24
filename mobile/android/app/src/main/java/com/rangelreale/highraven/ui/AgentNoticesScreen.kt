package com.rangelreale.highraven.ui

import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.tooling.preview.Preview
import androidx.lifecycle.compose.LifecycleResumeEffect
import com.rangelreale.highraven.R
import com.rangelreale.highraven.system.AgentNotices

/** Whether the system allows it, also after a visit to its settings, the only place to change it. */
@Composable
private fun mayRead(notices: AgentNotices): Boolean {
    var isAllowed by remember(notices) { mutableStateOf(notices.mayRead()) }
    LifecycleResumeEffect(notices) {
        isAllowed = notices.mayRead()
        onPauseOrDispose { }
    }
    return isAllowed
}

@Composable
internal fun AgentNoticesLine(notices: AgentNotices, onOpen: () -> Unit) {
    val about = if (mayRead(notices)) R.string.agent_notices_on else R.string.agent_notices_off
    MoreLine(stringResource(R.string.agent_notices), stringResource(about), onOpen)
}

@Composable
internal fun AgentNoticesPage(notices: AgentNotices, onBack: () -> Unit) {
    val context = LocalContext.current
    AgentNoticesScreen(mayRead(notices), { context.startActivity(notices.settings()) }, rememberOpenSettings(), onBack)
}

@Composable
internal fun AgentNoticesScreen(isOn: Boolean, onChange: () -> Unit, onAppSettings: () -> Unit, onBack: () -> Unit) =
    Page(stringResource(R.string.agent_notices), onBack) { modifier ->
        Reading(modifier) {
            Explanation(stringResource(R.string.agent_notices_why))
            SwitchRow(stringResource(R.string.agent_notices_switch), isOn) { onChange() }
            Explanation(stringResource(R.string.agent_notices_text))
            Explanation(stringResource(R.string.agent_notices_access))
            Explanation(stringResource(R.string.agent_notices_restricted))
            TextButton(onClick = onAppSettings) { Text(stringResource(R.string.agent_notices_app)) }
        }
    }

@Preview
@Composable
internal fun AgentNoticesPreview() {
    HighRavenTheme { AgentNoticesScreen(true, {}, {}, {}) }
}
