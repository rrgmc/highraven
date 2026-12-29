package com.rangelreale.highraven.meaning

import com.rangelreale.highraven.live.SAMPLE_IMAGE
import com.rangelreale.highraven.meaning.PillLook.Shows
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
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
    fun readsAnImage() {
        val id = "image:1c85ebe09688381734e6e621487ea5a0"
        fun looks(icon: String, image: String) =
            PillLooks.fromJson(json("""{"looks": [{"field": "project", "value": "example/shop", "icon": "$icon", "shows": "name", "image": "$image"}]}"""))
        val looks = looks(id, SAMPLE_IMAGE)
        assertEquals(PillLook(id), looks.of("project", "example/shop"))
        assertEquals(400, checkNotNull(looks.imageOf(id)).png.size)
        assertEquals("the last copy has it", looks, PillLooks.fromJson(looks.toJson()))
        assertTrue(PillImage.isId(id))
        // The collector knows it by its ID.
        assertFalse("image" in ChosenLook("project", "example/shop", PillLook(id)).toJson())
        // Changing another look keeps it.
        assertEquals(looks.imageOf(id), looks.with(ChosenLook("machine", "laptop", PillLook("lucide:laptop"))).imageOf(id))

        assertNull(looks.imageOf(""))
        val wrong = "image:" + "0".repeat(32)
        assertNull("another image than the ID says", looks(wrong, SAMPLE_IMAGE).imageOf(wrong))
        assertEquals("the look is kept without it", PillLook(wrong), looks(wrong, SAMPLE_IMAGE).of("project", "example/shop"))
        for (other in listOf("", "no base64!", "R0lGODlhAQABAAAAACw=", SAMPLE_IMAGE.take(40))) assertNull(other, looks(id, other).imageOf(id))
        assertNull("of the icon set", looks("lucide:laptop", SAMPLE_IMAGE).imageOf("lucide:laptop"))
    }

    @Test
    fun aHeadingSaysWhatThePillSaysAndIsNeverAnIconAlone() {
        val looks = listOf(PillLook(), PillLook(shows = Shows.Text, text = "Web shop"), PillLook(shows = Shows.Icon, text = "Web shop"))
        assertEquals(listOf("shop", "Web shop", ""), looks.map { it.labelFor("shop") })
        assertEquals(listOf("shop", "Web shop", "shop"), looks.map { it.headingFor("shop") })
    }

    @Test
    fun aProjectGoesByItsShortName() {
        val names = listOf("example/shop", "group/part/shop", "shop", "example/shop/", "/", "")
        assertEquals(listOf("shop", "shop", "shop", "shop", "/", ""), names.map(Texts::project))
    }

    /** With its account it has mostly more than 24 characters. */
    @Test
    fun aTextHasRoomForAFullName() {
        val name = "example-company/the-website-of-the-shop"
        val looks = PillLooks.fromJson(json("""{"looks": [{"field": "project", "value": "$name", "shows": "text", "text": "$name"}]}"""))
        assertEquals(name, looks.of("project", name).labelFor("the-website-of-the-shop"))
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
