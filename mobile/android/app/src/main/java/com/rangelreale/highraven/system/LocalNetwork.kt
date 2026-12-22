package com.rangelreale.highraven.system

import android.Manifest
import android.annotation.SuppressLint
import android.app.Activity
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build
import androidx.core.content.edit
import com.rangelreale.highraven.connection.Address

/** From Android 17 on. Below it the permission does not exist, and asking is answered with no at once. */
private const val FIRST_WITH_PERMISSION = 37

/** What this app may do about the local network. */
enum class LocalNetworkState {
    /** Also where the system has no such permission. */
    Allowed,

    /** The system's question can come. It does not name the local network, so the app says why first. */
    CanAsk,

    /** Refused, and the system asks no more: only its settings help. */
    Refused,
}

fun localNetworkState(version: Int, isGranted: Boolean, wasRefused: Boolean, mayExplain: Boolean): LocalNetworkState = when {
    version < FIRST_WITH_PERMISSION || isGranted -> LocalNetworkState.Allowed
    // Before the first question the system says "do not explain" as well as after the last one.
    wasRefused && !mayExplain -> LocalNetworkState.Refused
    else -> LocalNetworkState.CanAsk
}

/**
 * The permission to reach the local network. Without it a connection fails after its whole time
 * limit, like one to a computer that is off, so it is looked at before each.
 */
class LocalNetwork(private val context: Context, private val version: Int = Build.VERSION.SDK_INT) {
    private val notes = context.getSharedPreferences("permissions", Context.MODE_PRIVATE)

    private val isGranted: Boolean
        get() = context.checkSelfPermission(PERMISSION) == PackageManager.PERMISSION_GRANTED

    fun mayReach(addresses: List<Address>): Boolean =
        version < FIRST_WITH_PERMISSION || isGranted || addresses.none { it.isLocal }

    fun state(activity: Activity): LocalNetworkState = localNetworkState(
        version,
        isGranted,
        notes.getBoolean(WAS_REFUSED, false),
        activity.shouldShowRequestPermissionRationale(PERMISSION),
    )

    /** What the system's question was answered with. */
    fun answered(isGranted: Boolean) = notes.edit { putBoolean(WAS_REFUSED, !isGranted) }

    companion object {
        // Only a name: an older system does not know it, and is not asked for it.
        @SuppressLint("InlinedApi")
        const val PERMISSION = Manifest.permission.ACCESS_LOCAL_NETWORK
        private const val WAS_REFUSED = "local_network_refused"
    }
}
