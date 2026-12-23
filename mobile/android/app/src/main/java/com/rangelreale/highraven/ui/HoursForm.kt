package com.rangelreale.highraven.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.unit.dp
import com.rangelreale.highraven.R
import com.rangelreale.highraven.live.BoardState
import com.rangelreale.highraven.live.HoursDesk
import com.rangelreale.highraven.meaning.HoursCount
import com.rangelreale.highraven.meaning.HoursList
import com.rangelreale.highraven.meaning.HoursRequest
import com.rangelreale.highraven.meaning.HoursSettings
import java.time.Duration

/** The desktop's "Filter and view" with its tab "Time". What it has in tooltips stands under each. */
@Composable
internal fun HoursForm(desk: HoursDesk, state: BoardState, settings: HoursSettings, onChange: ((HoursSettings) -> HoursSettings) -> Unit) =
    Column(Modifier.fillMaxSize()) {
        fun count(how: (HoursCount) -> HoursCount) = onChange { it.copy(count = how(it.count)) }
        val filters = filterTabs(state, settings.filter, { how -> onChange { it.copy(filter = how(it.filter)) } })
        val view = FormTab(R.string.form_view) {
            SwitchRow(stringResource(R.string.form_machine), settings.showsMachine) { isOn -> onChange { it.withMachine(isOn) } }
        }
        val time = FormTab(R.string.form_time) {
            Column {
                val counted = settings.count
                ChoiceRow(
                    stringResource(R.string.form_count),
                    listOf(false, true),
                    counted.waiting,
                    { stringResource(if (it) R.string.form_count_waiting else R.string.form_count_working) },
                ) { waiting -> count { it.copy(waiting = waiting) } }
                Hint(R.string.form_count_hint)
                MinutesRow(
                    stringResource(R.string.form_longest_wait),
                    counted.longestWait,
                    MOST_WAIT,
                    stringResource(R.string.form_no_limit),
                    isEnabled = counted.waiting,
                ) { wait -> count { it.copy(longestWait = wait) } }
                Hint(R.string.form_longest_wait_hint)
                SwitchRow(stringResource(R.string.form_background), counted.background) { isOn -> count { it.copy(background = isOn) } }
                Hint(R.string.form_background_hint)
                ChoiceRow(
                    stringResource(R.string.form_listed),
                    HoursList.entries,
                    counted.list,
                    { stringResource(if (it == HoursList.Worked) R.string.form_listed_worked else R.string.form_listed_summary) },
                ) { list -> count { it.copy(list = list) } }
                MinutesRow(stringResource(R.string.form_least), counted.least, MOST_LEAST) { least -> count { it.copy(least = least) } }
                Hint(R.string.form_least_hint)
            }
        }
        FormTabs(filters + view + time, Modifier.weight(1f))
        WhatCounts(desk, state, settings)
    }

// As on the desktop.
private const val MOST_WAIT = 24 * 60L
private const val MOST_LEAST = 60L

@Composable
private fun Hint(text: Int) = SmallText(stringResource(text), Modifier.padding(bottom = 8.dp), maxLines = Int.MAX_VALUE)

/** What comes of it today, while the hours themselves are behind the form. */
@Composable
private fun WhatCounts(desk: HoursDesk, state: BoardState, settings: HoursSettings) {
    val request = remember(settings.filter, settings.count) { HoursRequest(null, settings.filter, settings.count) }
    val day = loadedHours(desk, state, request).day
    val text = when {
        day != null -> totalText(day, settings.count)
        state.isLive -> stringResource(R.string.session_loading)
        else -> return
    }
    Surface(color = MaterialTheme.colorScheme.surfaceContainer, modifier = Modifier.fillMaxWidth()) {
        Text(
            stringResource(R.string.form_today, text),
            Modifier.padding(horizontal = 24.dp, vertical = 12.dp).semantics { liveRegion = LiveRegionMode.Polite },
            style = MaterialTheme.typography.titleSmall,
        )
    }
}

/** Any whole number of minutes, as the desktop takes it. */
@Composable
private fun MinutesRow(
    title: String,
    time: Duration,
    most: Long,
    /** What 0 is called, where that is no time but none. */
    zero: String? = null,
    isEnabled: Boolean = true,
    onChange: (Duration) -> Unit,
) {
    var isOpen by rememberSaveable { mutableStateOf(false) }
    val ink = MaterialTheme.colorScheme.onSurface
    Column(
        Modifier
            .fillMaxWidth()
            .clickable(isEnabled, stringResource(R.string.form_choose), Role.Button) { isOpen = true }
            .heightIn(min = 56.dp)
            .padding(vertical = 8.dp),
        Arrangement.Center,
    ) {
        Text(title, color = if (isEnabled) ink else ink.copy(alpha = 0.38f), style = MaterialTheme.typography.bodyLarge)
        Text(
            zero?.takeIf { time.toMinutes() == 0L } ?: stringResource(R.string.form_minutes, time.toMinutes()),
            color = if (isEnabled) MaterialTheme.colorScheme.primary else ink.copy(alpha = 0.38f),
            style = MaterialTheme.typography.bodyMedium,
        )
    }
    if (isOpen) {
        MinutesDialog(title, time.toMinutes(), most, zero != null, onDismiss = { isOpen = false }) {
            isOpen = false
            onChange(Duration.ofMinutes(it))
        }
    }
}

@Composable
private fun MinutesDialog(title: String, start: Long, most: Long, hasZero: Boolean, onDismiss: () -> Unit, onDone: (Long) -> Unit) {
    var written by rememberSaveable(stateSaver = TextFieldValue.Saver) { mutableStateOf("$start".let { TextFieldValue(it, TextRange(0, it.length)) }) }
    val minutes = written.text.takeIf { text -> text.isNotEmpty() && text.all { it in '0'..'9' } }?.toLongOrNull()?.takeIf { it <= most }
    AlertDialog(
        onDismissRequest = onDismiss,
        confirmButton = { TextButton({ minutes?.let(onDone) }, enabled = minutes != null) { Text(stringResource(R.string.done)) } },
        dismissButton = { TextButton(onDismiss) { Text(stringResource(R.string.cancel)) } },
        title = { Text(title) },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState())) {
                OutlinedTextField(
                    written,
                    { written = it },
                    Modifier.fillMaxWidth(),
                    label = { Text(stringResource(R.string.form_minutes_label)) },
                    supportingText = { Text(stringResource(if (hasZero) R.string.form_minutes_none else R.string.form_minutes_range, most)) },
                    isError = minutes == null,
                    singleLine = true,
                    keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number, imeAction = ImeAction.Done),
                    keyboardActions = KeyboardActions { minutes?.let(onDone) },
                )
            }
        },
    )
}
