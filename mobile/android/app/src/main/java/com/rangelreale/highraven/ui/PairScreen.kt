package com.rangelreale.highraven.ui

import androidx.annotation.StringRes
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.text.TextAutoSize
import androidx.compose.material3.Button
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.tooling.preview.Preview
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.rangelreale.highraven.PairingState
import com.rangelreale.highraven.R
import com.rangelreale.highraven.connection.Address
import com.rangelreale.highraven.connection.PairingFailure
import com.rangelreale.highraven.connection.PairingStep
import com.rangelreale.highraven.connection.PairingTarget
import com.rangelreale.highraven.connection.USUAL_PORT

/** What a person does on the screens of a pairing. */
internal interface PairActions {
    fun scan()
    fun connect(target: PairingTarget)
    fun confirm()
    fun deny()

    /** Leaves the pairing, and ends it when it runs. */
    fun close()

    /** Back to the start, with what was typed. */
    fun again()

    object Nothing : PairActions {
        override fun scan() = Unit
        override fun connect(target: PairingTarget) = Unit
        override fun confirm() = Unit
        override fun deny() = Unit
        override fun close() = Unit
        override fun again() = Unit
    }
}

@Composable
internal fun PairScreen(
    state: PairingState,
    actions: PairActions,
    /** From a link that another app opened. Nothing happens before a yes to it. */
    offered: PairingTarget? = null,
    /** The camera was refused, so the code cannot be read. */
    isCameraRefused: Boolean = false,
    onSettings: () -> Unit = {},
) {
    // Kept here, so that it is still there after a try that failed.
    var host by rememberSaveable { mutableStateOf("") }
    var port by rememberSaveable { mutableStateOf(USUAL_PORT.toString()) }
    Page(stringResource(R.string.pair_title), actions::close) { modifier ->
        Reading(modifier) {
            when (state) {
                is PairingState.Running -> when (val step = state.step) {
                    PairingStep.Connecting -> Busy(connectingTo(state.target), actions::close)
                    is PairingStep.Comparing -> Compare(step, actions)
                    PairingStep.Finishing -> Busy(stringResource(R.string.pair_finishing), onCancel = null)
                }
                is PairingState.Paired -> Done(
                    stringResource(R.string.pair_done_title, state.name),
                    stringResource(R.string.pair_done),
                    actions::close,
                )
                is PairingState.AddressTaken -> Done(
                    stringResource(R.string.pair_known_title, state.name),
                    stringResource(R.string.pair_known),
                    actions::close,
                )
                is PairingState.Failed -> {
                    Heading(stringResource(R.string.pair_failed_title))
                    Explanation(failureText(state.why, state.target))
                    // A code that was read is still good, unless its key is the trouble.
                    val isCodeGood = state.target.fingerprint != null && state.why != PairingFailure.WrongKey
                    Button(onClick = { if (isCodeGood) actions.connect(state.target) else actions.again() }) {
                        Text(stringResource(R.string.pair_again))
                    }
                    QuietButton(stringResource(R.string.close), actions::close)
                }
                PairingState.None, is PairingState.NeedsPermission ->
                    if (offered != null) {
                        Offer(offered, actions)
                    } else {
                        ByCode(isCameraRefused, onSettings, actions::scan)
                        HorizontalDivider()
                        ByAddress(host, { host = it }, port, { port = it }, actions::connect)
                    }
            }
        }
    }
}

@Composable
private fun ByCode(isCameraRefused: Boolean, onSettings: () -> Unit, onScan: () -> Unit) {
    Heading(stringResource(R.string.pair_scan_title))
    Explanation(stringResource(R.string.pair_scan))
    Button(onClick = onScan) { Text(stringResource(R.string.pair_scan_button)) }
    if (isCameraRefused) {
        Explanation(stringResource(R.string.camera_refused))
        OutlinedButton(onClick = onSettings) { Text(stringResource(R.string.open_settings)) }
    } else {
        Text(
            stringResource(R.string.camera_why),
            color = MaterialTheme.colorScheme.onSurfaceVariant,
            style = MaterialTheme.typography.bodySmall,
        )
    }
}

@Composable
private fun ByAddress(
    host: String,
    onHost: (String) -> Unit,
    port: String,
    onPort: (String) -> Unit,
    onConnect: (PairingTarget) -> Unit,
) {
    var isWrong by rememberSaveable { mutableStateOf(false) }
    val connect = {
        val address = Address.typed(host, port)
        isWrong = address == null
        if (address != null) onConnect(PairingTarget(listOf(address)))
    }
    Heading(stringResource(R.string.pair_type_title))
    Explanation(stringResource(R.string.pair_type))
    OutlinedTextField(
        value = host,
        onValueChange = {
            onHost(it)
            isWrong = false
        },
        modifier = Modifier.fillMaxWidth(),
        label = { Text(stringResource(R.string.pair_host)) },
        supportingText = if (isWrong) ({ Text(stringResource(R.string.pair_wrong_address)) }) else null,
        isError = isWrong,
        singleLine = true,
        keyboardOptions = KeyboardOptions(
            capitalization = KeyboardCapitalization.None,
            autoCorrectEnabled = false,
            keyboardType = KeyboardType.Uri,
            imeAction = ImeAction.Next,
        ),
    )
    OutlinedTextField(
        value = port,
        onValueChange = {
            onPort(it)
            isWrong = false
        },
        modifier = Modifier.fillMaxWidth(),
        label = { Text(stringResource(R.string.pair_port)) },
        isError = isWrong,
        singleLine = true,
        keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number, imeAction = ImeAction.Go),
        keyboardActions = KeyboardActions(onGo = { connect() }),
    )
    Button(onClick = connect, enabled = host.isNotBlank()) { Text(stringResource(R.string.pair_connect)) }
}

@Composable
private fun Offer(target: PairingTarget, actions: PairActions) {
    Heading(stringResource(R.string.pair_offer_title, target.name))
    Explanation(stringResource(R.string.pair_offer, target.addresses.joinToString()))
    Button(onClick = { actions.connect(target) }) { Text(stringResource(R.string.pair_connect)) }
    QuietButton(stringResource(R.string.cancel), actions::close)
}

@Composable
private fun Busy(text: String, onCancel: (() -> Unit)?) {
    Row(horizontalArrangement = Arrangement.spacedBy(16.dp), verticalAlignment = Alignment.CenterVertically) {
        CircularProgressIndicator()
        Text(text, Modifier.semantics { liveRegion = LiveRegionMode.Polite }, style = MaterialTheme.typography.bodyLarge)
    }
    if (onCancel != null) QuietButton(stringResource(R.string.cancel), onCancel)
}

@Composable
private fun Compare(step: PairingStep.Comparing, actions: PairActions) {
    KeepScreenOn()
    Heading(stringResource(R.string.compare_title, step.collectorName))
    // Digit by digit, as they are compared. In one line at any text size: they have to be seen at once.
    val spoken = stringResource(R.string.compare_spoken, step.number.toList().joinToString(" "))
    Text(
        step.number.take(3) + " " + step.number.drop(3),
        modifier = Modifier.fillMaxWidth().semantics { contentDescription = spoken },
        autoSize = TextAutoSize.StepBased(minFontSize = 24.sp, maxFontSize = 72.sp),
        fontFamily = FontFamily.Monospace,
        textAlign = TextAlign.Center,
        maxLines = 1,
    )
    if (!step.isConfirmed) {
        Explanation(stringResource(R.string.compare_text, step.collectorName))
        if (step.isAllowed) Explanation(stringResource(R.string.compare_allowed, step.collectorName))
        Button(onClick = actions::confirm, modifier = Modifier.fillMaxWidth()) { Text(stringResource(R.string.compare_match)) }
        OutlinedButton(onClick = actions::deny, modifier = Modifier.fillMaxWidth()) { Text(stringResource(R.string.compare_differ)) }
    } else {
        Busy(stringResource(R.string.compare_waiting, step.collectorName), actions::close)
    }
}

@Composable
private fun Done(title: String, text: String, onClose: () -> Unit) {
    Heading(title)
    Explanation(text)
    Button(onClick = onClose) { Text(stringResource(R.string.done)) }
}

@Composable
private fun connectingTo(target: PairingTarget): String =
    if (target.name.isEmpty()) {
        stringResource(R.string.pair_connecting_address, target.addresses.first().toString())
    } else {
        stringResource(R.string.pair_connecting, target.name)
    }

/** What went wrong and what to do about it, for a person who does not know the messages. */
@Composable
private fun failureText(why: PairingFailure, target: PairingTarget): String {
    val address = target.addresses.first().toString()
    return when (why) {
        PairingFailure.Unreachable -> stringResource(R.string.failed_unreachable, target.addresses.joinToString())
        PairingFailure.WrongKey -> stringResource(R.string.failed_wrong_key, address)
        else -> stringResource(textOf(why))
    }
}

@StringRes
private fun textOf(why: PairingFailure): Int = when (why) {
    PairingFailure.Unreachable, PairingFailure.WrongKey, PairingFailure.Failed -> R.string.failed_other
    PairingFailure.NotACollector -> R.string.failed_not_a_collector
    PairingFailure.NotOpen -> R.string.failed_not_open
    PairingFailure.Busy -> R.string.failed_busy
    PairingFailure.CollectorTooOld -> R.string.failed_collector_too_old
    PairingFailure.AppTooOld -> R.string.failed_app_too_old
    PairingFailure.DoesNotKnowPhones -> R.string.failed_does_not_know_phones
    PairingFailure.DoesNotKnowPhonesAndLists -> R.string.failed_does_not_know_phones_and_lists
    PairingFailure.Refused -> R.string.failed_refused
    PairingFailure.Expired -> R.string.failed_expired
    PairingFailure.NumbersDiffer -> R.string.failed_numbers_differ
    PairingFailure.Over -> R.string.failed_over
    PairingFailure.NotStoredThere -> R.string.failed_not_stored_there
    PairingFailure.NotStoredHere -> R.string.failed_not_stored_here
}

private val SampleTarget = PairingTarget(listOf(Address("192.0.2.10", USUAL_PORT)), name = "Home")

@Preview
@Composable
internal fun PairStartPreview() {
    HighRavenTheme { PairScreen(PairingState.None, PairActions.Nothing) }
}

@Preview
@Composable
internal fun PairOfferPreview() {
    HighRavenTheme { PairScreen(PairingState.None, PairActions.Nothing, offered = SampleTarget) }
}

@Preview
@Composable
internal fun PairComparePreview() {
    val step = PairingStep.Comparing("Home", "042317")
    HighRavenTheme { PairScreen(PairingState.Running(SampleTarget, step), PairActions.Nothing) }
}

@Preview
@Composable
internal fun PairFailedPreview() {
    HighRavenTheme { PairScreen(PairingState.Failed(SampleTarget, PairingFailure.NumbersDiffer), PairActions.Nothing) }
}
