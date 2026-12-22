package com.rangelreale.highraven

import com.rangelreale.highraven.connection.Address
import com.rangelreale.highraven.connection.PairingEnd
import com.rangelreale.highraven.connection.PairingFailure
import com.rangelreale.highraven.connection.PairingStep
import com.rangelreale.highraven.connection.PairingTarget
import com.rangelreale.highraven.connection.ViewerPairing
import com.rangelreale.highraven.store.CollectorList
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Job
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.launch

/** What the pairing screen shows of the pairing that runs, or of how it ended. */
sealed interface PairingState {
    data object None : PairingState

    /** The app may not reach the local network yet. Start again once it may. */
    data class NeedsPermission(val target: PairingTarget) : PairingState
    data class Running(val target: PairingTarget, val step: PairingStep) : PairingState
    data class Paired(val name: String) : PairingState

    /** Only the address was new. */
    data class AddressTaken(val name: String) : PairingState
    data class Failed(val target: PairingTarget, val why: PairingFailure) : PairingState
}

/** One pairing at a time, which goes on when the device is turned and its screen is made anew. */
class PairingDesk(
    private val scope: CoroutineScope,
    private val collectors: CollectorList,
    /** Whether the system lets this app connect to these. */
    private val mayReach: (List<Address>) -> Boolean,
    private val deviceName: () -> String,
) {
    private val told = MutableStateFlow<PairingState>(PairingState.None)
    val state: StateFlow<PairingState> = told.asStateFlow()

    private var pairing: ViewerPairing? = null
    private var job: Job? = null

    /** From the main thread, as the rest. */
    fun start(target: PairingTarget) {
        job?.cancel()
        if (!mayReach(target.addresses)) {
            told.value = PairingState.NeedsPermission(target)
            return
        }
        val next = ViewerPairing(
            deviceName(),
            target,
            // One that has to be paired again is as good as unknown.
            isKnown = { collectors.state.value[it]?.needsPairing == false },
            keep = collectors::add,
        )
        pairing = next
        told.value = PairingState.Running(target, next.step.value)
        job = scope.launch {
            val steps = launch { next.step.collect { told.value = PairingState.Running(target, it) } }
            val end = next.run()
            steps.cancel()
            steps.join()
            told.value = when (end) {
                is PairingEnd.Paired -> PairingState.Paired(end.name)
                is PairingEnd.KnownAlready -> {
                    collectors.addAddresses(end.fingerprint, end.addresses)
                    PairingState.AddressTaken(collectors.state.value[end.fingerprint]?.name.orEmpty())
                }
                is PairingEnd.Failed -> PairingState.Failed(target, end.why)
            }
        }
    }

    fun confirm() {
        pairing?.confirm()
    }

    fun deny() {
        pairing?.deny()
    }

    /** Ends what runs, which tells the collector, or forgets how the last one ended. */
    fun close() {
        job?.cancel()
        job = null
        pairing = null
        told.value = PairingState.None
    }
}
