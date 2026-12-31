package com.rangelreale.highraven

import android.content.Context
import android.content.Intent
import android.content.res.Configuration
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.lifecycle.lifecycleScope
import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.sessionOfLink
import com.rangelreale.highraven.ui.App
import com.rangelreale.highraven.ui.HighRavenTheme
import kotlinx.coroutines.launch

class MainActivity : ComponentActivity() {
    /** The text of the link that opened the app, until it was looked at. */
    private var link by mutableStateOf<String?>(null)

    /** The session that was asked for, until its details are open. */
    private var target by mutableStateOf<SessionTarget?>(null)

    /** Whether the page about notifications was asked for, until it is open. */
    private var isNoticesAsked by mutableStateOf(false)

    /** The text size that this activity was made with, in percent. Null is the system's. */
    private var textSize: Int? = null

    /**
     * The text size is set for the whole activity and not in Compose, whose menus and dialogs have
     * windows of their own and would show in the system's size.
     */
    override fun attachBaseContext(newBase: Context) {
        super.attachBaseContext(newBase)
        // The activity's own application is not set yet.
        textSize = (newBase.applicationContext as HighRaven).textSize.percent.value
        textSize?.let { percent -> applyOverrideConfiguration(Configuration().apply { fontScale = percent / 100f }) }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        lifecycleScope.launch { (application as HighRaven).textSize.percent.collect { if (it != textSize) recreate() } }
        // Not again when the device was turned, or when the app is opened from the list of recent ones.
        val isOldNews = savedInstanceState != null || intent.flags and Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY != 0
        if (!isOldNews) take(intent)
        setContent {
            HighRavenTheme {
                App(application as HighRaven, link, { link = null }, target, { target = null }, isNoticesAsked, { isNoticesAsked = false })
            }
        }
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        take(intent)
    }

    private fun take(intent: Intent) {
        val session = targetOf(intent)
        if (session != null) {
            target = session
        } else if (isForNotices(intent)) {
            isNoticesAsked = true
        } else if (intent.action == Intent.ACTION_VIEW) {
            link = intent.dataString
        }
    }

    companion object {
        private const val SESSION = "com.rangelreale.highraven.SESSION"
        private const val COLLECTOR = "com.rangelreale.highraven.COLLECTOR"
        private const val NOTICES = "com.rangelreale.highraven.NOTICES"
        private const val LONGEST_ID = 500

        /**
         * The session that an intent asks for. Every app may send one here, so it is a wish and no more:
         * the details look up whether there is such a session.
         */
        internal fun targetOf(intent: Intent): SessionTarget? {
            val session = intent.getStringExtra(SESSION)
                ?: intent.dataString?.takeIf { intent.action == Intent.ACTION_VIEW }?.let(::sessionOfLink)
            if (session.isNullOrEmpty() || session.length > LONGEST_ID || session.any(Char::isISOControl)) return null
            return SessionTarget(session, intent.getStringExtra(COLLECTOR))
        }

        internal fun isForNotices(intent: Intent): Boolean = intent.getBooleanExtra(NOTICES, false)

        /** Opens the page about notifications. */
        fun openNotices(context: Context): Intent = Intent(context, MainActivity::class.java)
            .setIdentifier(NOTICES) // so that it is not the same to the system as one that opens the app
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
            .putExtra(NOTICES, true)

        /**
         * Opens a session's details, from where Back leads to the first view. When another collector than
         * [collector] shows by then, the details offer to change to it.
         */
        fun openSession(context: Context, collector: Fingerprint, sessionId: String): Intent =
            Intent(context, MainActivity::class.java)
                // So that the pending intents of two sessions are not the same to the system.
                .setIdentifier("${collector.text}/$sessionId")
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                .putExtra(COLLECTOR, collector.text)
                .putExtra(SESSION, sessionId)
    }
}
