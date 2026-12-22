package com.rangelreale.highraven.scan

import com.google.zxing.BarcodeFormat
import com.google.zxing.qrcode.QRCodeWriter
import org.junit.Assert.assertEquals
import org.junit.Test

class QrReaderTest {
    private val link = "highraven:pair?v=1&host=192.0.2.10,198.51.100.4&port=47611&name=B%C3%BCro&key=" + "0123456789abcdef".repeat(4)
    private val width = 640
    private val height = 480
    private val rowSize = 704 // a camera's rows can be longer than its picture

    private fun picture(dark: Byte, light: Byte): ByteArray {
        val code = QRCodeWriter().encode(link, BarcodeFormat.QR_CODE, 300, 300)
        val points = ByteArray(rowSize * height) { light }
        for (y in 0 until 300) for (x in 0 until 300) if (code[x, y]) points[(y + 90) * rowSize + x + 170] = dark
        return points
    }

    @Test
    fun readsACode() {
        assertEquals(link, QrReader().read(picture(dark = 30, light = 200.toByte()), rowSize, width, height))
    }

    @Test
    fun readsALightCodeOnDark() {
        assertEquals(link, QrReader().read(picture(dark = 200.toByte(), light = 30), rowSize, width, height))
    }

    @Test
    fun aPictureWithoutACodeHasNone() {
        val reader = QrReader()
        assertEquals(null, reader.read(ByteArray(rowSize * height) { (it * 31 % 251).toByte() }, rowSize, width, height))
        assertEquals(link, reader.read(picture(dark = 30, light = 200.toByte()), rowSize, width, height))
    }
}
