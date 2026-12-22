package com.rangelreale.highraven.notices

import com.rangelreale.highraven.meaning.Fingerprint
import com.rangelreale.highraven.meaning.Notice

/**
 * Every notice comes by here, from the app's own stream and from the service's, so that each shows
 * once, whichever brings it first. From any thread.
 */
class NoticeDesk(private val memory: NoticeMemory, private val show: (Fingerprint, Notice) -> Unit) {
    /** With the ID of the last one that was read, from the service, which goes on from there later. */
    @Synchronized
    fun take(collector: Fingerprint, notice: Notice, readTo: String? = null) {
        // An ID alone can come again, from a collector that has lost its database.
        val wait = notice.waitEventId.ifEmpty { "${collector.text}#${notice.id}#${notice.time}" }
        // First shown, then remembered: twice is better than never, and takes its own place.
        if (!memory.wasShown(wait)) show(collector, notice)
        memory.setShown(wait, collector, readTo)
    }
}
