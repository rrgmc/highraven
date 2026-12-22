package com.rangelreale.highraven.ui

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.RadioButton
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.tooling.preview.Preview
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.connection.Address
import com.rangelreale.highraven.connection.Token
import com.rangelreale.highraven.connection.USUAL_PORT
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.store.Collectors
import com.rangelreale.highraven.store.Ended
import com.rangelreale.highraven.store.PairedCollector

@Composable
internal fun CollectorsScreen(
    collectors: Collectors,
    onShow: (PairedCollector) -> Unit,
    onRemove: (PairedCollector) -> Unit,
    onPair: () -> Unit,
    onBack: () -> Unit,
    messages: SnackbarHostState = remember { SnackbarHostState() },
    /** What is below the collectors. */
    more: @Composable ColumnScope.() -> Unit = {},
) {
    var leaving by remember { mutableStateOf<PairedCollector?>(null) }
    Page(stringResource(R.string.collectors), onBack, messages) { modifier ->
        Reading(modifier) {
            if (collectors.all.size > 1) Explanation(stringResource(R.string.collectors_text))
            Column(Modifier.selectableGroup()) {
                collectors.all.forEach { collector ->
                    CollectorRow(
                        collector,
                        isShown = collector.fingerprint == collectors.shown?.fingerprint,
                        isOnly = collectors.all.size == 1,
                        onShow = { onShow(collector) },
                        onRemove = { leaving = collector },
                    )
                }
            }
            Button(onClick = onPair) {
                Text(stringResource(if (collectors.all.isEmpty()) R.string.pair_with else R.string.collectors_pair))
            }
            HorizontalDivider()
            Column(content = more)
        }
    }
    leaving?.let { collector ->
        AlertDialog(
            onDismissRequest = { leaving = null },
            confirmButton = {
                TextButton(
                    onClick = {
                        leaving = null
                        onRemove(collector)
                    },
                ) { Text(stringResource(R.string.remove_yes)) }
            },
            dismissButton = { TextButton(onClick = { leaving = null }) { Text(stringResource(R.string.cancel)) } },
            title = { Text(stringResource(R.string.remove_title, collector.name)) },
            text = { Text(stringResource(R.string.remove_text)) },
        )
    }
}

@Composable
private fun CollectorRow(
    collector: PairedCollector,
    isShown: Boolean,
    isOnly: Boolean,
    onShow: () -> Unit,
    onRemove: () -> Unit,
) {
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        // With one there is nothing to choose.
        val choice = if (isOnly) Modifier else Modifier.selectable(isShown, role = Role.RadioButton, onClick = onShow)
        Row(Modifier.weight(1f).then(choice).padding(vertical = 12.dp), verticalAlignment = Alignment.CenterVertically) {
            if (!isOnly) RadioButton(isShown, onClick = null, Modifier.padding(end = 16.dp))
            Column {
                Text(collector.name, style = MaterialTheme.typography.titleMedium)
                if (collector.needsPairing) {
                    Text(
                        stringResource(R.string.collector_needs_pairing),
                        color = MaterialTheme.colorScheme.error,
                        style = MaterialTheme.typography.bodyMedium,
                    )
                } else {
                    Text(
                        collector.addresses.firstOrNull()?.toString().orEmpty(),
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        style = MaterialTheme.typography.bodyMedium,
                    )
                }
            }
        }
        val spoken = stringResource(R.string.remove_from, collector.name)
        TextButton(onClick = onRemove, modifier = Modifier.semantics { contentDescription = spoken }) {
            Text(stringResource(R.string.remove))
        }
    }
}

@Preview
@Composable
internal fun CollectorsPreview() {
    fun one(digit: String, name: String, host: String, ended: Ended? = null) = PairedCollector(
        checkNotNull(Fingerprint.fromText(digit.repeat(64))), name, listOf(Address(host, USUAL_PORT)), Token(""), ended,
    )
    val all = listOf(one("1", "Home", "192.0.2.10"), one("2", "Laptop", "198.51.100.4"), one("3", "Old desk", "192.0.2.7", Ended.Removed))
    HighRavenTheme { CollectorsScreen(Collectors(all, all[0], isLoaded = true), {}, {}, {}, {}) }
}
