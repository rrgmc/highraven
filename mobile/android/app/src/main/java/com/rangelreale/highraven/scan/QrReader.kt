package com.rangelreale.highraven.scan

import com.google.zxing.BinaryBitmap
import com.google.zxing.DecodeHintType
import com.google.zxing.LuminanceSource
import com.google.zxing.PlanarYUVLuminanceSource
import com.google.zxing.ReaderException
import com.google.zxing.common.HybridBinarizer
import com.google.zxing.qrcode.QRCodeReader

/** Finds a QR code in a picture of the camera, which stays on the device. */
class QrReader {
    private val reader = QRCodeReader()
    private val hints = mapOf(DecodeHintType.TRY_HARDER to true)

    /** The text of the code, or null when there is none. [light] has a byte for each point, row by row. */
    fun read(light: ByteArray, rowSize: Int, width: Int, height: Int): String? {
        val picture = PlanarYUVLuminanceSource(light, rowSize, height, 0, 0, width, height, false)
        // The second time as a negative, for a code that is light on dark.
        return read(picture) ?: read(picture.invert())
    }

    private fun read(picture: LuminanceSource): String? = try {
        reader.decode(BinaryBitmap(HybridBinarizer(picture)), hints).text
    } catch (_: ReaderException) {
        null
    } finally {
        reader.reset()
    }
}
