package com.rangelreale.highraven.notices

import android.content.Context
import android.content.Intent
import com.rangelreale.highraven.MainActivity
import com.rangelreale.highraven.meaning.Fingerprint

/** What a tap on a notification asks for. */
data class SessionToOpen(val collector: Fingerprint, val sessionId: String) {
    /** For this app's own activity alone. */
    fun toIntent(context: Context): Intent = Intent(context, MainActivity::class.java)
        .setAction(ACTION)
        // One for each session: the system tells two intents apart by this, and not by the extras.
        .setIdentifier("${collector.text}/$sessionId")
        .putExtra(COLLECTOR, collector.text)
        .putExtra(SESSION, sessionId)

    companion object {
        private const val ACTION = "com.rangelreale.highraven.OPEN_SESSION"
        private const val COLLECTOR = "collector"
        private const val SESSION = "session"
        private const val LONGEST_ID = 500

        /**
         * Null for any other intent. Every app may send one here, so it is a wish and no more: whether
         * this device has that collector, and it that session, is still to be looked up.
         */
        fun from(intent: Intent): SessionToOpen? {
            if (intent.action != ACTION) return null
            return of(intent.getStringExtra(COLLECTOR), intent.getStringExtra(SESSION))
        }

        internal fun of(collector: String?, sessionId: String?): SessionToOpen? {
            val fingerprint = Fingerprint.fromText(collector.orEmpty()) ?: return null
            val id = sessionId.orEmpty()
            val isPossible = id.isNotEmpty() && id.length <= LONGEST_ID && id.none { it.isISOControl() }
            return if (isPossible) SessionToOpen(fingerprint, id) else null
        }
    }
}
