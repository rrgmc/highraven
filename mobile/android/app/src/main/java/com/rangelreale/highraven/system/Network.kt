package com.rangelreale.highraven.system

import android.content.Context
import android.net.ConnectivityManager
import android.net.Network
import kotlinx.coroutines.channels.awaitClose
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.callbackFlow

/** Whether there is one at all, with a way to the outside or without. */
fun hasNetwork(context: Context): Boolean =
    context.getSystemService(ConnectivityManager::class.java).activeNetwork != null

/** Each time that the device goes over to another network, or has one again. */
fun networkChanges(context: Context): Flow<Unit> = callbackFlow {
    val manager = context.getSystemService(ConnectivityManager::class.java)
    var current: Network? = manager.activeNetwork
    val callback = object : ConnectivityManager.NetworkCallback() {
        // The first call names the network that there is already.
        override fun onAvailable(network: Network) {
            if (network != current) trySend(Unit)
            current = network
        }

        override fun onLost(network: Network) {
            if (network == current) current = null
        }
    }
    manager.registerDefaultNetworkCallback(callback)
    awaitClose { manager.unregisterNetworkCallback(callback) }
}
