package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.meaning.PillLook.Shows
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class PillLookTest {
    private fun json(text: String) = checkNotNull(jsonObjectOf(text))

    @Test
    fun whatAPillSays() {
        assertEquals("laptop", PillLook().labelFor("laptop"))
        assertEquals("Lap", PillLook(shows = Shows.Text, text = "Lap").labelFor("laptop"))
        assertEquals("a short text that says nothing", "laptop", PillLook(shows = Shows.Text).labelFor("laptop"))
        assertEquals("", PillLook(shows = Shows.Icon, text = "Lap").labelFor("laptop"))
        assertTrue(PillLook(text = "Lap").isPlain)
        assertFalse(PillLook(icon = "lucide:laptop").isPlain)
    }

    @Test
    fun readsWhatACollectorSends() {
        val looks = PillLooks.fromJson(
            json(
                """
                {"looks": [
                  {"field": "machine", "value": "laptop", "icon": "lucide:laptop", "shows": "text", "text": " Lap "},
                  {"field": "project", "value": "example/shop", "shows": "icon"},
                  {"field": "account", "value": "work", "icon": "later:thing", "shows": "in a later version"},
                  {"field": "account", "value": "plain", "shows": "name"},
                  {"field": "machine", "icon": "lucide:laptop"}, 5
                ]}
                """,
            ),
        )
        assertEquals(PillLook("lucide:laptop", Shows.Text, "Lap"), looks.of("machine", "laptop"))
        assertEquals(PillLook(shows = Shows.Icon), looks.of("project", "example/shop"))
        assertEquals("an unknown icon is kept", PillLook("later:thing"), looks.of("account", "work"))
        assertEquals("another field", PillLook(), looks.of("account", "laptop"))
        assertEquals(3, looks.toJson().objects("looks").size)
        assertEquals(looks, PillLooks.fromJson(looks.toJson()))
        assertEquals(PillLooks(), PillLooks.fromJson(json("""{"looks": "none"}""")))
    }

    @Test
    fun aPlainLookTakesItAway() {
        val chosen = ChosenLook("machine", "laptop", PillLook("lucide:laptop"))
        assertEquals(json("""{"field": "machine", "value": "laptop", "shows": "name", "icon": "lucide:laptop"}"""), chosen.toJson())
        val looks = PillLooks().with(chosen)
        assertEquals(chosen.look, looks.of("machine", "laptop"))
        assertEquals(PillLooks(), looks.with(chosen.copy(look = PillLook())))
    }
}
