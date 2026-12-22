package com.rangelreale.highraven.meaning

import java.util.Locale
import java.util.TimeZone
import org.junit.rules.ExternalResource

/**
 * A system in Turkish, whose lower case of "I" is no "i", with Arabic digits and a time zone of
 * three quarters of an hour. Whatever asks the system for one of them gives another text.
 */
class ElsewhereRule : ExternalResource() {
    private val locale = Locale.getDefault()
    private val zone = TimeZone.getDefault()

    override fun before() {
        Locale.setDefault(Locale.forLanguageTag("tr-TR-u-nu-arab"))
        TimeZone.setDefault(TimeZone.getTimeZone("Asia/Kathmandu"))
    }

    override fun after() {
        Locale.setDefault(locale)
        TimeZone.setDefault(zone)
    }
}
