package com.rangelreale.highraven.ui

import androidx.compose.foundation.layout.Column
import androidx.compose.material3.SnackbarHostState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.compositionLocalOf
import androidx.compose.runtime.remember
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.tooling.preview.Preview
import com.rangelreale.highraven.R
import com.rangelreale.highraven.meaning.SymbolLook

/** How the lists of sessions show the state and the status, where a view does not say it. */
internal val LocalSymbolLook = compositionLocalOf { SymbolLook() }

/** The same two switches as in the desktop's settings. */
@Composable
internal fun SymbolsPage(
    look: SymbolLook,
    onChange: ((SymbolLook) -> SymbolLook) -> Unit,
    onBack: () -> Unit,
    messages: SnackbarHostState = remember { SnackbarHostState() },
) = Page(stringResource(R.string.symbols), onBack, messages) { modifier ->
    Reading(modifier) {
        Explanation(stringResource(R.string.symbols_text))
        Column {
            SwitchRow(stringResource(R.string.symbols_state), look.state) { isOn -> onChange { it.copy(state = isOn) } }
            SwitchRow(stringResource(R.string.symbols_status), look.status) { isOn -> onChange { it.copy(status = isOn) } }
        }
        Explanation(stringResource(R.string.symbols_views))
    }
}

@Preview
@Composable
internal fun SymbolsPreview() {
    HighRavenTheme { SymbolsPage(SymbolLook(state = true), {}, {}) }
}
