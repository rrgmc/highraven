package com.rangelreale.highraven

import android.content.Intent
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import com.rangelreale.highraven.notices.SessionToOpen
import com.rangelreale.highraven.ui.App
import com.rangelreale.highraven.ui.HighRavenTheme

class MainActivity : ComponentActivity() {
    /** The text of the link that opened the app, until it was looked at. */
    private var link by mutableStateOf<String?>(null)

    /** What a tap on a notification asked for, until it was opened. */
    private var tapped by mutableStateOf<SessionToOpen?>(null)

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        // Not again when the device was turned, or when the app is opened from the list of recent ones.
        val isOldNews = savedInstanceState != null || intent.flags and Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY != 0
        if (!isOldNews) take(intent)
        setContent {
            HighRavenTheme {
                App(application as HighRaven, link, onLinkTaken = { link = null }, tapped, onTapTaken = { tapped = null })
            }
        }
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        take(intent)
    }

    private fun take(intent: Intent) {
        if (intent.action == Intent.ACTION_VIEW) link = intent.dataString
        SessionToOpen.from(intent)?.let { tapped = it }
    }
}
